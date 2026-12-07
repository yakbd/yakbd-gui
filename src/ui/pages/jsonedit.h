// The JSON page's text editor. Indentation is presentation, not text: each line holds no leading white space and is
// drawn indented by its nesting depth (jsontext::lineDepths), so it cannot be selected, typed into or moved through;
// Copy adds it back, Paste drops what is pasted. Enter adds a comma where one belongs (jsontext::commaOnEnter).
// Pending changes against the original (setOriginal) are drawn over the text: added lines, changed values with
// the old value struck through after them, removed lines as struck-through ghost lines that are not text, each
// with a mark in the gutter (+, ~, −). The text undo/redo of the editor is the document's own; nothing drawn here
// enters it.
#pragma once

#include "jsontext.h"

#include <QPlainTextEdit>
#include <QTextBlock>

namespace kbl {

class JsonEdit : public QPlainTextEdit
{
    Q_OBJECT

public:
    explicit JsonEdit(QWidget *parent = nullptr);

    void setJson(const QString &text); // shows text (its indentation becomes presentation); a new undo history
    QString json() const;              // the text with its indentation (2 spaces a level)
    void setOriginal(const QString &text);
    const jsontext::Changes &changes() const { return m_changes; }
    int depth(int line) const { return line >= 0 && line < m_depths.size() ? m_depths[line] : 0; }
    // The pending-change tints (a hue mixed into Base); off under high contrast, where the gutter marks and the
    // strikethrough remain.
    bool tinted() const { return m_tinted; }
    void setTinted(bool on);
    qreal indentUnit() const { return m_unit; }
    int gutterWidth() const;

protected:
    void keyPressEvent(QKeyEvent *e) override;
    void paintEvent(QPaintEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;
    void changeEvent(QEvent *e) override;
    QMimeData *createMimeDataFromSelection() const override;
    void insertFromMimeData(const QMimeData *source) override;

private:
    class Layout;
    class Gutter;
    friend class Layout;
    friend class Gutter;

    void textChanged();
    void recompute();
    void measure();
    int ghostsBefore(int line) const { return int(m_changes.removed.value(line).size()); }
    qreal lineHeight() const { return m_lineHeight; }
    QColor tint(const QColor &hue) const;
    void paintGutter(QPaintEvent *e);
    void dropLeadingSpace(const QTextBlock &block);

    Layout *m_layout;
    Gutter *m_gutter;
    QList<int> m_depths;
    QString m_original;
    jsontext::Changes m_changes;
    qreal m_unit = 0, m_lineHeight = 0;
    bool m_tinted = true, m_tintForced = false; // forced: setTinted (tests)
};

} // namespace kbl
