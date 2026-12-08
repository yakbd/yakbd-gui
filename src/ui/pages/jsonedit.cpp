#include "jsonedit.h"

#include "ui/platform.h"

#include <QAbstractTextDocumentLayout>
#include <QKeyEvent>
#include <QMimeData>
#include <QPainter>
#include <QPlainTextDocumentLayout>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextLayout>

namespace kbl {

// QPlainTextDocumentLayout puts every line at the document margin and ignores block margins. This layout moves
// each block's lines right by its depth and down by the ghost lines drawn above it, after the base layout placed
// them; the positions of QTextLines drive painting, the cursor and hit testing alike.
class JsonEdit::Layout : public QPlainTextDocumentLayout
{
public:
    Layout(QTextDocument *doc, JsonEdit *edit) : QPlainTextDocumentLayout(doc), m_edit(edit) {}

    void place(const QTextBlock &block) const
    {
        QTextLayout *tl = block.layout();
        if (!tl || !tl->lineCount())
            return;
        const int n = block.blockNumber();
        qreal y = m_edit->ghostsBefore(n) * m_edit->lineHeight();
        const qreal x = document()->documentMargin() + m_edit->depth(n) * m_edit->indentUnit();
        for (int i = 0; i < tl->lineCount(); ++i) {
            QTextLine line = tl->lineAt(i);
            if (line.position() != QPointF(x, y))
                line.setPosition(QPointF(x, y));
            y += line.height();
        }
    }

    void relayout()
    {
        for (QTextBlock b = document()->begin(); b.isValid(); b = b.next())
            place(b);
        emit documentSizeChanged(documentSize());
        emit update();
    }

    QRectF blockBoundingRect(const QTextBlock &block) const override
    {
        const QRectF base = QPlainTextDocumentLayout::blockBoundingRect(block); // lays the block out when needed
        if (!block.isValid() || !block.isVisible())
            return base;
        place(block);
        const QTextLayout *tl = block.layout();
        QRectF br(QPointF(0, 0), tl->boundingRect().bottomRight());
        if (tl->lineCount() == 1)
            br.setWidth(qMax(br.width(), tl->lineAt(0).x() + tl->lineAt(0).naturalTextWidth()));
        const qreal margin = document()->documentMargin();
        br.adjust(0, 0, margin, 0);
        if (!block.next().isValid())
            br.adjust(0, 0, 0, margin + m_edit->ghostsBefore(document()->blockCount()) * m_edit->lineHeight());
        return br;
    }

    QSizeF documentSize() const override
    {
        QSizeF s = QPlainTextDocumentLayout::documentSize();
        int deepest = 0;
        for (int d : std::as_const(m_edit->m_depths))
            deepest = qMax(deepest, d);
        s.rwidth() += deepest * m_edit->indentUnit();
        return s;
    }

protected:
    void documentChanged(int from, int removed, int added) override
    {
        QPlainTextDocumentLayout::documentChanged(from, removed, added);
        relayout();
    }

private:
    JsonEdit *m_edit;
};

class JsonEdit::Gutter : public QWidget
{
public:
    explicit Gutter(JsonEdit *edit) : QWidget(edit), m_edit(edit) { setObjectName(QStringLiteral("jsonGutter")); }

protected:
    void paintEvent(QPaintEvent *e) override { m_edit->paintGutter(e); }

private:
    JsonEdit *m_edit;
};

namespace {

const QColor addedHue(0x2d, 0xa4, 0x4e), removedHue(0xcf, 0x22, 0x2e), changedHue(0xd4, 0xa0, 0x17);
const QChar addedMark(u'+'), changedMark(u'~'), removedMark(u'−');

QString withoutLeadingSpace(const QString &s)
{
    qsizetype i = 0;
    while (i < s.size() && (s[i] == QLatin1Char(' ') || s[i] == QLatin1Char('\t')))
        ++i;
    return s.mid(i);
}

} // namespace

JsonEdit::JsonEdit(QWidget *parent) : QPlainTextEdit(parent)
{
    auto *doc = new QTextDocument(this);
    m_layout = new Layout(doc, this);
    doc->setDocumentLayout(m_layout);
    setDocument(doc);
    m_gutter = new Gutter(this);
    m_tinted = !ui::highContrast();
    measure();
    // contentsChange comes before the layout hears of the change: depths and changes are ready when it places lines.
    connect(doc, &QTextDocument::contentsChange, this, [this] { recompute(); });
    connect(this, &QPlainTextEdit::updateRequest, this, [this](const QRect &r, int dy) {
        if (dy)
            m_gutter->scroll(0, dy);
        else
            m_gutter->update(0, r.y(), m_gutter->width(), r.height());
    });
    setViewportMargins(gutterWidth(), 0, 0, 0);
    recompute();
}

int JsonEdit::gutterWidth() const
{
    return qCeil(QFontMetricsF(font()).horizontalAdvance(removedMark)) + 10;
}

void JsonEdit::measure()
{
    const QFontMetricsF fm(font());
    m_unit = jsontext::indentWidth * fm.horizontalAdvance(QLatin1Char(' '));
    // A ghost line is exactly as tall as a text line: QPlainTextDocumentLayout lays lines out with their leading
    // included, and QTextLine rounds the height up to whole pixels, which QFontMetricsF::lineSpacing does not (macOS).
    QTextLayout probe(QStringLiteral("0"), font());
    probe.beginLayout();
    QTextLine line = probe.createLine();
    line.setLeadingIncluded(true);
    probe.endLayout();
    m_lineHeight = line.isValid() ? line.height() : fm.lineSpacing();
}

void JsonEdit::setJson(const QString &text)
{
    setPlainText(jsontext::stripIndent(text));
}

QString JsonEdit::json() const
{
    return jsontext::indent(toPlainText());
}

void JsonEdit::setOriginal(const QString &text)
{
    if (text == m_original)
        return;
    m_original = text;
    recompute();
    m_layout->relayout();
    viewport()->update();
    m_gutter->update();
}

void JsonEdit::setTinted(bool on)
{
    m_tintForced = true;
    m_tinted = on;
    viewport()->update();
    m_gutter->update();
}

void JsonEdit::recompute()
{
    QStringList lines;
    lines.reserve(document()->blockCount());
    for (QTextBlock b = document()->begin(); b.isValid(); b = b.next())
        lines << b.text();
    m_depths = jsontext::lineDepths(lines);
    m_changes = jsontext::changes(m_original, lines.join(QLatin1Char('\n')));
    m_gutter->update();
}

QColor JsonEdit::tint(const QColor &hue) const
{
    const QColor base = palette().color(QPalette::Base);
    const qreal a = base.lightness() > 128 ? 0.22 : 0.3;
    return QColor::fromRgbF(base.redF() * (1 - a) + hue.redF() * a, base.greenF() * (1 - a) + hue.greenF() * a,
                            base.blueF() * (1 - a) + hue.blueF() * a);
}

// ---------------------------------------------------------------------------------------------------------------
// Keys, copy and paste

void JsonEdit::keyPressEvent(QKeyEvent *e)
{
    const Qt::KeyboardModifiers mods = e->modifiers() & ~(Qt::KeypadModifier | Qt::ShiftModifier);
    if (!isReadOnly() && (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) && mods == Qt::NoModifier) {
        QTextCursor c = textCursor();
        c.beginEditBlock();
        c.removeSelectedText();
        const int comma = jsontext::commaOnEnter(toPlainText(), c.position());
        if (comma >= 0) {
            QTextCursor k(document());
            k.setPosition(comma);
            k.insertText(QStringLiteral(","));
        }
        c.insertText(QStringLiteral("\n"));
        dropLeadingSpace(c.block()); // Enter after "a": in "a": 1
        c.endEditBlock();
        setTextCursor(c);
        ensureCursorVisible();
        e->accept();
        return;
    }
    // Indentation cannot be typed into: white space typed at the start of a line is dropped.
    const QString text = e->text();
    if (!isReadOnly() && !text.isEmpty() && text.trimmed().isEmpty() && !textCursor().hasSelection()
        && textCursor().positionInBlock() == 0 && mods == Qt::NoModifier) {
        e->accept();
        return;
    }
    // An edit that can leave a line starting with white space runs with its removal as one undo step. Only those:
    // an edit block of its own stops Qt from merging typed characters into one step.
    const QTextCursor c = textCursor();
    const QString line = c.block().text();
    const int at = c.positionInBlock();
    auto spaceAt = [&](int i) { return i < line.size() && (line[i] == QLatin1Char(' ') || line[i] == QLatin1Char('\t')); };
    const bool editing = !isReadOnly() && (!text.isEmpty() || e->key() == Qt::Key_Backspace || e->key() == Qt::Key_Delete)
                         && !e->matches(QKeySequence::Undo) && !e->matches(QKeySequence::Redo);
    const bool risky = editing
                       && (c.hasSelection() || mods != Qt::NoModifier
                           || (e->key() == Qt::Key_Backspace && at == 1 && spaceAt(1))
                           || (e->key() == Qt::Key_Delete && at == 0 && spaceAt(1)));
    if (!risky) {
        QPlainTextEdit::keyPressEvent(e);
        return;
    }
    QTextCursor group(document());
    group.beginEditBlock();
    QPlainTextEdit::keyPressEvent(e);
    dropLeadingSpace(textCursor().block());
    group.endEditBlock();
}

// A line never starts with white space (deleting the first word of "a b" would leave " b").
void JsonEdit::dropLeadingSpace(const QTextBlock &block)
{
    const QString t = block.text();
    qsizetype n = 0;
    while (n < t.size() && (t[n] == QLatin1Char(' ') || t[n] == QLatin1Char('\t')))
        ++n;
    if (!n)
        return;
    QTextCursor k(block);
    k.movePosition(QTextCursor::NextCharacter, QTextCursor::KeepAnchor, int(n));
    k.removeSelectedText();
}

QMimeData *JsonEdit::createMimeDataFromSelection() const
{
    const QTextCursor c = textCursor();
    const int start = c.selectionStart(), end = c.selectionEnd();
    QString out;
    for (QTextBlock b = document()->findBlock(start); b.isValid() && b.position() <= end; b = b.next()) {
        const int from = qMax(0, start - b.position());
        const int to = qMin(b.length() - 1, end - b.position());
        if (b.position() > start)
            out += QLatin1Char('\n');
        const QString part = b.text().mid(from, to - from);
        if (from == 0 && !part.isEmpty())
            out += QString(depth(b.blockNumber()) * jsontext::indentWidth, QLatin1Char(' '));
        out += part;
    }
    auto *data = new QMimeData;
    data->setText(out);
    return data;
}

void JsonEdit::insertFromMimeData(const QMimeData *source)
{
    if (isReadOnly() || !source || !source->hasText()) {
        QPlainTextEdit::insertFromMimeData(source);
        return;
    }
    QTextCursor c = textCursor();
    c.beginEditBlock();
    c.removeSelectedText();
    QString t = source->text();
    t.replace(QLatin1String("\r\n"), QLatin1String("\n"));
    t.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    QStringList lines = t.split(QLatin1Char('\n'));
    for (qsizetype i = 0; i < lines.size(); ++i)
        if (i > 0 || c.positionInBlock() == 0)
            lines[i] = withoutLeadingSpace(lines[i]);
    c.insertText(lines.join(QLatin1Char('\n')));
    dropLeadingSpace(c.block()); // the rest of the line after a pasted line break
    c.endEditBlock();
    setTextCursor(c);
    ensureCursorVisible();
}

// ---------------------------------------------------------------------------------------------------------------
// Painting

void JsonEdit::paintEvent(QPaintEvent *e)
{
    const qreal lh = lineHeight();
    const int w = viewport()->width();
    const QPointF offset = contentOffset();
    const int blocks = document()->blockCount();
    struct Row {
        QTextBlock block;
        QRectF rect;
    };
    QList<Row> rows;
    for (QTextBlock b = firstVisibleBlock(); b.isValid(); b = b.next()) {
        const QRectF r = blockBoundingGeometry(b).translated(offset);
        if (r.top() > e->rect().bottom())
            break;
        rows << Row{b, r};
    }
    if (m_tinted && !m_changes.isEmpty()) {
        QPainter p(viewport());
        for (const Row &row : std::as_const(rows)) {
            const int n = row.block.blockNumber();
            const int ghosts = ghostsBefore(n);
            if (ghosts)
                p.fillRect(QRectF(0, row.rect.top(), w, ghosts * lh), tint(removedHue));
            if (n + 1 == blocks && ghostsBefore(blocks))
                p.fillRect(QRectF(0, row.rect.top() + (ghosts + 1) * lh, w, ghostsBefore(blocks) * lh), tint(removedHue));
            const auto mark = m_changes.marks.value(n);
            if (mark != jsontext::Changes::Same)
                p.fillRect(QRectF(0, row.rect.top() + ghosts * lh, w, lh),
                           tint(mark == jsontext::Changes::Added ? addedHue : changedHue));
        }
    }
    QPlainTextEdit::paintEvent(e);
    if (m_changes.isEmpty())
        return;
    QPainter p(viewport());
    QFont struck = font();
    struck.setStrikeOut(true);
    p.setFont(struck);
    const QFontMetricsF fm(struck);
    const qreal margin = document()->documentMargin();
    auto ghost = [&](const QString &line, qreal top) {
        const QString text = withoutLeadingSpace(line);
        const qsizetype spaces = line.size() - text.size();
        const qreal x = offset.x() + margin + qreal(spaces) / jsontext::indentWidth * m_unit;
        p.setPen(palette().color(QPalette::Text));
        p.drawText(QPointF(x, top + fm.ascent()), text);
    };
    for (const Row &row : std::as_const(rows)) {
        const int n = row.block.blockNumber();
        const QStringList ghosts = m_changes.removed.value(n);
        for (qsizetype i = 0; i < ghosts.size(); ++i)
            ghost(ghosts[i], row.rect.top() + i * lh);
        if (n + 1 == blocks) {
            const QStringList after = m_changes.removed.value(blocks);
            for (qsizetype i = 0; i < after.size(); ++i)
                ghost(after[i], row.rect.top() + (ghosts.size() + 1 + i) * lh);
        }
        const auto was = m_changes.was.constFind(n);
        if (was != m_changes.was.constEnd() && row.block.layout() && row.block.layout()->lineCount()) {
            const QTextLine line = row.block.layout()->lineAt(0);
            const qreal x = row.rect.left() + line.x() + line.naturalTextWidth() + m_unit;
            p.setPen(palette().color(QPalette::PlaceholderText));
            p.drawText(QPointF(x, row.rect.top() + line.y() + fm.ascent()),
                       fm.elidedText(*was, Qt::ElideRight, qMax(qreal(40), w - x - margin)));
        }
    }
}

void JsonEdit::paintGutter(QPaintEvent *e)
{
    QPainter p(m_gutter);
    p.fillRect(e->rect(), palette().color(QPalette::Base));
    const qreal lh = lineHeight();
    const qreal gw = m_gutter->width();
    const int blocks = document()->blockCount();
    const qreal y0 = contentOffset().y();
    p.setPen(palette().color(QPalette::Text));
    auto draw = [&](QChar mark, const QColor &hue, qreal top) {
        if (m_tinted)
            p.fillRect(QRectF(gw - 4, top, 3, lh), hue);
        p.drawText(QRectF(0, top, gw - 5, lh), Qt::AlignCenter, QString(mark));
    };
    for (QTextBlock b = firstVisibleBlock(); b.isValid(); b = b.next()) {
        const QRectF r = blockBoundingGeometry(b).translated(0, y0);
        if (r.top() > e->rect().bottom())
            break;
        const int n = b.blockNumber();
        const int ghosts = ghostsBefore(n);
        for (int i = 0; i < ghosts; ++i)
            draw(removedMark, removedHue, r.top() + i * lh);
        const auto mark = m_changes.marks.value(n);
        if (mark == jsontext::Changes::Added)
            draw(addedMark, addedHue, r.top() + ghosts * lh);
        else if (mark == jsontext::Changes::Changed)
            draw(changedMark, changedHue, r.top() + ghosts * lh);
        if (n + 1 == blocks)
            for (int i = 0; i < ghostsBefore(blocks); ++i)
                draw(removedMark, removedHue, r.top() + (ghosts + 1 + i) * lh);
    }
}

void JsonEdit::resizeEvent(QResizeEvent *e)
{
    QPlainTextEdit::resizeEvent(e);
    const QRect cr = contentsRect();
    m_gutter->setGeometry(QRect(cr.left(), cr.top(), gutterWidth(), cr.height()));
}

void JsonEdit::changeEvent(QEvent *e)
{
    QPlainTextEdit::changeEvent(e);
    if ((e->type() == QEvent::PaletteChange || e->type() == QEvent::StyleChange) && !m_tintForced)
        m_tinted = !ui::highContrast();
    if (e->type() == QEvent::FontChange) {
        measure();
        setViewportMargins(gutterWidth(), 0, 0, 0);
        m_layout->relayout();
    }
}

} // namespace kbl
