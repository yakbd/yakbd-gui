#include "iconsection.h"

#include "appsettings.h"
#include "cli.h"
#include "kbldocument.h"
#include "reportmodel.h"
#include "schemamodel.h"
#include "ui/asker.h"
#include "ui/ui.h"

#include <QBuffer>
#include <QComboBox>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFile>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QMimeData>
#include <QPainter>
#include <QProcess>
#include <QPushButton>
#include <QSaveFile>
#include <QVBoxLayout>

namespace kbl {

namespace {

const QString kIco = QStringLiteral("/targets/windows/indicatorIcon/ico");
const QString kPlacement = QStringLiteral("/targets/windows/indicatorIcon/placement");

struct Scaling {
    int percent;
    int drawn; // px: the small-icon size Windows draws the indicator icon at
};
const Scaling kScalings[] = {{100, 16}, {125, 20}, {150, 24}, {200, 32}};

// The preview's taskbars: a fixed light and dark taskbar colour, the one place the section paints a colour that is not
// the palette's (the icon is drawn as is on both, whatever the editor's own theme or contrast).
const QColor kLightTaskbar(0xEE, 0xEE, 0xEE);
const QColor kDarkTaskbar(0x1C, 0x1C, 0x1C);

bool acceptedImage(const QString &path)
{
    const QString s = QFileInfo(path).suffix().toLower();
    return s == QLatin1String("png") || s == QLatin1String("ico");
}

} // namespace

// The frame Windows takes at each scaling, from guest measurements on Windows 11 (kbl-spec targets/windows.md §2.2,
// "about twice the drawn size"): the frame of the target size below if the icon has it, else the one closest to it
// (the smaller on a tie), and a 256 frame from 175 % on. With yakbd's frame set (16 … 80) this is 32, 48, 48 and 64,
// as measured; it matches every measured icon except one without a 32 frame, which Windows drew from 40 (not 48) at
// 125 % and from 64 (not 256) at 200 %.
int IndicatorIconSection::previewFrame(const QList<int> &frameSizes, int scalePercent)
{
    if (frameSizes.isEmpty())
        return -1;
    const int target = scalePercent <= 100 ? 32 : scalePercent <= 150 ? 48 : 64;
    if (scalePercent >= 175)
        for (int i = 0; i < frameSizes.size(); ++i)
            if (frameSizes[i] >= 256)
                return i;
    int best = 0;
    for (int i = 1; i < frameSizes.size(); ++i) {
        const int d = qAbs(frameSizes[i] - target), bd = qAbs(frameSizes[best] - target);
        if (d < bd || (d == bd && frameSizes[i] < frameSizes[best]))
            best = i;
    }
    return best;
}

// The icon at 100, 125, 150 and 200 %, each on a light and a dark taskbar button, drawn in device pixels (a 16 px
// icon is 16 pixels of the screen, as on the taskbar).
class IconPreview : public QWidget
{
public:
    explicit IconPreview(QWidget *parent) : QWidget(parent)
    {
        setObjectName(QStringLiteral("indicatorIconPreview"));
        setAccessibleName(tr("Taskbar icon preview"));
        setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    }

    // frames: every frame of the .ico; empty: nothing to show.
    void setFrames(const QList<QImage> &frames)
    {
        QList<int> sizes;
        for (const QImage &f : frames)
            sizes << f.width();
        m_drawn.clear();
        QVariantList used;
        QStringList described;
        for (const Scaling &s : kScalings) {
            const int i = IndicatorIconSection::previewFrame(sizes, s.percent);
            QImage img = i < 0 ? QImage() : frames[i].convertToFormat(QImage::Format_ARGB32_Premultiplied);
            // Windows squeezes the frame into the square and smooths it down; halving steps keep the smoothing even.
            while (!img.isNull() && img.width() >= 2 * s.drawn && img.height() >= 2 * s.drawn)
                img = img.scaled(img.width() / 2, img.height() / 2, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
            if (!img.isNull() && img.size() != QSize(s.drawn, s.drawn))
                img = img.scaled(s.drawn, s.drawn, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
            m_drawn << img;
            used << (i < 0 ? 0 : sizes[i]);
            if (i >= 0)
                described << tr("%1 %: the %2 px frame drawn at %3 px").arg(s.percent).arg(sizes[i]).arg(s.drawn);
        }
        setProperty("frames", used); // the frame size used per scaling (tests)
        setAccessibleDescription(described.join(QStringLiteral("; ")));
        updateGeometry();
        update();
    }

    QSize sizeHint() const override
    {
        int w = 0, h = 0;
        for (const Scaling &s : kScalings) {
            const QSizeF b = button(s);
            w += qCeil(qMax(b.width(), qreal(captionWidth(s)))) + gap();
            h = qMax(h, qCeil(2 * b.height()) + rowGap() + gap() / 2 + fontMetrics().height());
        }
        return {w, h};
    }
    QSize minimumSizeHint() const override { return sizeHint(); }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::SmoothPixmapTransform, false);
        const qreal dpr = devicePixelRatioF();
        qreal x = 0;
        for (int k = 0; k < int(std::size(kScalings)); ++k) {
            const Scaling &s = kScalings[k];
            const QSizeF b = button(s);
            const qreal colW = qMax(b.width(), qreal(captionWidth(s)));
            const qreal bx = x + (colW - b.width()) / 2;
            for (int row = 0; row < 2; ++row) {
                const QRectF r(bx, row * (b.height() + rowGap()), b.width(), b.height());
                p.fillRect(r, row == 0 ? kLightTaskbar : kDarkTaskbar);
                if (k < m_drawn.size() && !m_drawn[k].isNull()) {
                    QPixmap pix = QPixmap::fromImage(m_drawn[k]);
                    pix.setDevicePixelRatio(dpr);
                    // On whole device pixels, centred in the button.
                    const qreal side = s.drawn / dpr;
                    const QPointF at(std::round((r.center().x() - side / 2) * dpr) / dpr,
                                     std::round((r.center().y() - side / 2) * dpr) / dpr);
                    p.drawPixmap(at, pix);
                }
            }
            p.setPen(palette().color(QPalette::WindowText));
            const QRectF cap(x, 2 * b.height() + rowGap() + gap() / 2, colW, fontMetrics().height());
            p.drawText(cap, Qt::AlignHCenter | Qt::AlignTop, caption(s));
            x += colW + gap();
        }
    }

private:
    // The taskbar button the indicator stands in: 44 × 48 px at 100 %, in proportion at the others.
    QSizeF button(const Scaling &s) const
    {
        const qreal dpr = devicePixelRatioF();
        return {44.0 * s.percent / 100 / dpr, 48.0 * s.percent / 100 / dpr};
    }
    QString caption(const Scaling &s) const { return tr("%1 % · %2 px").arg(s.percent).arg(s.drawn); }
    int captionWidth(const Scaling &s) const { return fontMetrics().horizontalAdvance(caption(s)); }
    int gap() const { return 12; }
    int rowGap() const { return 4; }

    QList<QImage> m_drawn;
};

IndicatorIconSection::IndicatorIconSection(KblDocument *doc, Cli *cli, ReportModel *report, AppSettings *settings,
                                           std::function<Asker &()> asker, QWidget *parent)
    : QGroupBox(tr("Taskbar icon"), parent), m_doc(doc), m_cli(cli), m_report(report), m_settings(settings),
      m_asker(std::move(asker))
{
    setObjectName(QStringLiteral("indicatorIcon"));
    setAcceptDrops(true);
    auto *v = new QVBoxLayout(this);

    auto *note = new QLabel(tr("Windows shows this icon in a small square instead of the language's abbreviation "
                               "(such as \"ENG\") in the taskbar and the Windows key + Space list, for the user who "
                               "installs the layout, after they sign out and in. Microsoft does not document this, so "
                               "it may stop working. Choose a .png (at least 80 px, square) or an .ico file, or drop "
                               "one here."),
                            this);
    note->setObjectName(QStringLiteral("indicatorIconNote"));
    note->setWordWrap(true);
    note->setForegroundRole(QPalette::PlaceholderText);
    v->addWidget(note);

    m_preview = new IconPreview(this);
    v->addWidget(m_preview);
    m_empty = new QLabel(tr("No icon: Windows shows the language's abbreviation."), this);
    m_empty->setObjectName(QStringLiteral("indicatorIconEmpty"));
    v->addWidget(m_empty);

    m_message = new QLabel(this);
    m_message->setObjectName(QStringLiteral("indicatorIconMessage"));
    m_message->setWordWrap(true);
    m_message->setTextFormat(Qt::PlainText);
    m_message->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_message->hide();
    v->addWidget(m_message);

    auto *buttons = new QHBoxLayout;
    m_choose = new QPushButton(tr("Choose…"), this);
    m_choose->setObjectName(QStringLiteral("indicatorIconChoose"));
    m_choose->setAccessibleName(tr("Choose taskbar icon"));
    m_save = new QPushButton(tr("Save icon as…"), this);
    m_save->setObjectName(QStringLiteral("indicatorIconSave"));
    m_save->setAccessibleName(tr("Save taskbar icon as"));
    m_remove = new QPushButton(tr("Remove"), this);
    m_remove->setObjectName(QStringLiteral("indicatorIconRemove"));
    m_remove->setAccessibleName(tr("Remove taskbar icon"));
    buttons->addWidget(m_choose);
    buttons->addWidget(m_save);
    buttons->addWidget(m_remove);
    buttons->addStretch(1);
    v->addLayout(buttons);

    auto *form = new QFormLayout;
    form->setContentsMargins(0, 0, 0, 0);
    m_placement = new QComboBox(this);
    m_placement->setObjectName(kPlacement);
    m_placement->setAccessibleName(tr("Placement"));
    const QString dllHelp = tr("Built into the layout's DLL. A new icon shows after a restart.");
    const QString fileHelp = tr("Installed as an .ico file of its own, which can be replaced without a restart.");
    m_placement->addItem(tr("In the layout DLL"), QStringLiteral("dll"));
    m_placement->setItemData(0, dllHelp, Qt::ToolTipRole);
    m_placement->addItem(tr("As a separate file"), QStringLiteral("file"));
    m_placement->setItemData(1, fileHelp, Qt::ToolTipRole);
    auto *placementBox = new QWidget(this);
    auto *pv = new QVBoxLayout(placementBox);
    pv->setContentsMargins(0, 0, 0, 0);
    pv->setSpacing(2);
    pv->addWidget(m_placement, 0, Qt::AlignLeft);
    for (const QString &line : {tr("In the layout DLL (default) — %1").arg(dllHelp), tr("As a separate file — %1").arg(fileHelp)}) {
        auto *help = new QLabel(line, placementBox);
        help->setWordWrap(true);
        help->setFont(ui::font(ui::Caption));
        help->setForegroundRole(QPalette::PlaceholderText);
        pv->addWidget(help);
    }
    m_placement->setAccessibleDescription(tr("In the layout DLL (default) — %1 As a separate file — %2").arg(dllHelp, fileHelp));
    auto *placementLabel = new QLabel(tr("Placement"), this);
    placementLabel->setBuddy(m_placement);
    form->addRow(placementLabel, placementBox);
    v->addLayout(form);

    connect(m_choose, &QPushButton::clicked, this, &IndicatorIconSection::choose);
    connect(m_save, &QPushButton::clicked, this, &IndicatorIconSection::saveAs);
    connect(m_remove, &QPushButton::clicked, this, &IndicatorIconSection::remove);
    connect(m_placement, &QComboBox::activated, this, &IndicatorIconSection::setPlacement);
    connect(doc, &KblDocument::changed, this, &IndicatorIconSection::sync);
    connect(doc, &KblDocument::loadedChanged, this, &IndicatorIconSection::reset);
    connect(doc, &KblDocument::filePathChanged, this, [this] {
        // A Save As keeps the document; Open and New start again with an empty undo stack.
        if (m_doc->undoStack()->count() == 0)
            reset();
    });
    sync();
}

IndicatorIconSection::~IndicatorIconSection()
{
    if (m_proc) {
        m_proc->kill();
        m_proc->waitForFinished(1000);
    }
}

QString IndicatorIconSection::currentIco() const
{
    return m_doc->typeAt(kIco) == QLatin1String("string") ? m_doc->valueAt(kIco).toString() : QString();
}

void IndicatorIconSection::reset()
{
    ++m_generation;
    m_madeIco.clear();
    m_warnings.clear();
    m_raised = false;
    m_note.clear();
    sync();
}

QString IndicatorIconSection::message() const
{
    return m_message->text();
}

void IndicatorIconSection::showMessage()
{
    QStringList lines;
    const bool made = !m_madeIco.isEmpty() && currentIco() == m_madeIco;
    if (made) {
        if (m_raised && m_doc->formatVersion() == QLatin1String("0.5"))
            lines << tr("The file is now format 0.5 (\"kbl\" and \"$schema\"): the taskbar icon is new in 0.5.");
        for (const QString &w : m_warnings)
            lines << tr("Warning: %1").arg(w);
    }
    if (!m_note.isEmpty())
        lines << m_note;
    m_message->setText(lines.join(QLatin1Char('\n')));
    m_message->setVisible(!lines.isEmpty());
}

void IndicatorIconSection::sync()
{
    const QString ico = m_doc->loaded() ? currentIco() : QString();
    const bool has = !ico.isEmpty();
    if (ico != m_shownIco) {
        m_shownIco = ico;
        QList<QImage> frames;
        QByteArray bytes = QByteArray::fromBase64(ico.toLatin1());
        QBuffer buf(&bytes);
        QImageReader reader(&buf, "ico");
        if (has && reader.canRead())
            for (int i = 0; i < reader.imageCount(); ++i) {
                if (i > 0 && !reader.jumpToImage(i))
                    break;
                const QImage img = reader.read();
                if (!img.isNull())
                    frames << img;
            }
        m_preview->setFrames(frames);
        m_preview->setVisible(!frames.isEmpty());
        m_empty->setText(has && frames.isEmpty() ? tr("The icon in the file cannot be shown (see Problems).")
                                                 : tr("No icon: Windows shows the language's abbreviation."));
        m_empty->setVisible(frames.isEmpty());
    }
    // The CLI's warnings belong to the icon it made: shown (here and in Problems) while the file holds that icon.
    std::vector<ReportEntry> entries;
    if (has && ico == m_madeIco)
        for (const QString &w : m_warnings) {
            ReportEntry e;
            e.entryClass = QStringLiteral("diagnostic");
            e.severity = QStringLiteral("warning");
            e.kind = m_kinds.value(int(entries.size()));
            e.message = w;
            e.pointer = kIco;
            e.source = QStringLiteral("icon");
            entries.push_back(e);
        }
    m_report->setToolEntries(entries);
    m_choose->setEnabled(m_doc->loaded() && !m_proc);
    m_save->setEnabled(has);
    m_remove->setEnabled(has && !m_proc);
    m_placement->setEnabled(has && !m_proc);
    m_placement->setCurrentIndex(m_doc->valueAt(kPlacement).toString() == QLatin1String("file") ? 1 : 0);
    showMessage();
}

void IndicatorIconSection::choose()
{
    m_asker().openFile(this, tr("Choose Taskbar Icon"), m_settings->startFolder(QStringLiteral("iconImage")),
                       {tr("Icons and PNG images (*.png *.ico)")}, [this](const QString &path) {
                           if (!path.isEmpty())
                               useImage(path);
                       });
}

void IndicatorIconSection::useImage(const QString &path)
{
    if (!m_doc->loaded() || m_proc)
        return;
    m_note.clear();
    if (!acceptedImage(path)) {
        m_note = tr("%1 is not a .png or .ico file; only those can be the taskbar icon.").arg(QFileInfo(path).fileName());
        showMessage();
        emit iconRunFinished(false);
        return;
    }
    if (!m_cli->available()) {
        m_note = m_cli->problem().isEmpty() ? tr("The yakbd tool is not available.") : m_cli->problem();
        showMessage();
        emit iconRunFinished(false);
        return;
    }
    m_settings->setOutputFolder(QStringLiteral("iconImage"), m_settings->folderOf(path));
    m_procFile = path;
    m_procGeneration = m_generation;
    m_proc = new QProcess(this);
    connect(m_proc, &QProcess::finished, this, &IndicatorIconSection::onFinished);
    connect(m_proc, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart)
            onFinished();
    });
    m_note = tr("Making the icon from %1…").arg(QFileInfo(path).fileName());
    m_proc->start(m_cli->program(), {QStringLiteral("icon"), QFileInfo(path).absoluteFilePath(), QStringLiteral("-json")});
    sync();
}

void IndicatorIconSection::onFinished()
{
    if (!m_proc)
        return;
    QProcess *p = m_proc;
    m_proc = nullptr;
    p->deleteLater();
    const bool ran = p->exitStatus() == QProcess::NormalExit && p->error() != QProcess::FailedToStart;
    const int code = ran ? p->exitCode() : -1;
    const QByteArray out = p->readAllStandardOutput();
    const QString err = QString::fromUtf8(p->readAllStandardError()).trimmed();
    const QString name = QFileInfo(m_procFile).fileName();
    m_note.clear();
    if (m_procGeneration != m_generation || !m_doc->loaded()) { // another document by now
        sync();
        emit iconRunFinished(false);
        return;
    }
    QJsonParseError pe;
    const QJsonObject o = QJsonDocument::fromJson(out, &pe).object();
    const bool json = pe.error == QJsonParseError::NoError && o.contains(QStringLiteral("diagnostics"));
    const QString ico = o.value(QStringLiteral("ico")).toString();
    QStringList warnings, errors, kinds;
    for (const QJsonValue &d : o.value(QStringLiteral("diagnostics")).toArray()) {
        const QJsonObject e = d.toObject();
        const QString sev = e.value(QStringLiteral("severity")).toString();
        if (sev == QLatin1String("error"))
            errors << e.value(QStringLiteral("message")).toString();
        else if (sev == QLatin1String("warning")) {
            warnings << e.value(QStringLiteral("message")).toString();
            kinds << e.value(QStringLiteral("kind")).toString();
        }
    }
    if (!json || (code != 0 && code != 1)) {
        // A yakbd before 0.8.0 has no `icon` command (a usage error).
        const QString last = err.section(QLatin1Char('\n'), -1);
        m_note = tr("yakbd did not make the icon; the taskbar icon needs yakbd 0.8.0 or later.")
                 + (last.isEmpty() ? QString() : QStringLiteral(" (") + last + QLatin1Char(')'));
        sync();
        emit iconRunFinished(false);
        return;
    }
    if (code != 0 || ico.isEmpty()) {
        m_note = tr("%1 was not used: %2").arg(name, errors.isEmpty() ? tr("yakbd reported an error") : errors.join(QStringLiteral("; ")));
        sync();
        emit iconRunFinished(false);
        return;
    }

    // One undo step: the icon (an existing placement stays), and "kbl" and a 0.4 "$schema" raised to 0.5.
    std::vector<Edit> edits;
    Edit e;
    if (currentIco() != ico && m_doc->planSet(kIco, JNode::makeString(ico), &e))
        edits.push_back(e);
    bool raised = false;
    if (!edits.empty() && m_doc->formatVersion() == QLatin1String("0.4")) {
        if (m_doc->planSet(QStringLiteral("/kbl"), JNode::makeString(QStringLiteral("0.5")), &e))
            edits.push_back(e);
        const QString schema = m_doc->valueAt(QStringLiteral("/$schema")).toString();
        if (!schema.isEmpty() && schema == SchemaModel::schemaIdOf(QStringLiteral("0.4"))
            && m_doc->planSet(QStringLiteral("/$schema"), JNode::makeString(SchemaModel::schemaIdOf(QStringLiteral("0.5"))), &e))
            edits.push_back(e);
        raised = true;
    }
    m_madeIco = ico;
    m_warnings = warnings;
    m_kinds = kinds;
    m_raised = raised || (m_raised && currentIco() == ico);
    if (!edits.empty())
        m_doc->applyEdits(edits, tr("Set taskbar icon"));
    sync();
    emit iconRunFinished(true);
}

void IndicatorIconSection::saveAs()
{
    const QByteArray bytes = QByteArray::fromBase64(currentIco().toLatin1());
    if (bytes.isEmpty())
        return;
    QString base = m_doc->fileNameForCli();
    if (base.endsWith(QLatin1String(".kbl.json")))
        base.chop(int(qstrlen(".kbl.json")));
    const QString suggested = QDir(m_settings->startFolder(QStringLiteral("icon"))).filePath(base + QStringLiteral(".ico"));
    m_asker().saveFile(this, tr("Save Taskbar Icon As"), suggested, {tr("Icons (*.ico)")}, QStringLiteral("ico"),
                       [this, bytes](const QString &path) {
                           if (path.isEmpty())
                               return;
                           QSaveFile f(path);
                           if (!f.open(QIODevice::WriteOnly) || f.write(bytes) != bytes.size() || !f.commit()) {
                               m_asker().error(this, tr("Could not write %1: %2").arg(path, f.errorString()));
                               return;
                           }
                           m_settings->setOutputFolder(QStringLiteral("icon"), m_settings->folderOf(path));
                       });
}

void IndicatorIconSection::remove()
{
    m_note.clear();
    if (m_doc->exists(QLatin1String(pointer)))
        m_doc->removeAt(QLatin1String(pointer), tr("Remove taskbar icon"));
}

void IndicatorIconSection::setPlacement(int index)
{
    if (currentIco().isEmpty())
        return;
    // The default ("dll") is written as no member, as the page's other fields do.
    if (index == 0) {
        if (m_doc->exists(kPlacement))
            m_doc->removeAt(kPlacement, tr("Clear placement"));
        return;
    }
    if (m_doc->valueAt(kPlacement).toString() != QLatin1String("file"))
        m_doc->setValueAt(kPlacement, QStringLiteral("file"), tr("Set placement"));
}

void IndicatorIconSection::dragEnterEvent(QDragEnterEvent *e)
{
    const QList<QUrl> urls = e->mimeData()->urls();
    if (urls.size() == 1 && urls.front().isLocalFile() && m_doc->loaded() && !m_proc)
        e->acceptProposedAction();
}

void IndicatorIconSection::dropEvent(QDropEvent *e)
{
    const QList<QUrl> urls = e->mimeData()->urls();
    if (urls.size() != 1 || !urls.front().isLocalFile())
        return;
    e->acceptProposedAction();
    useImage(urls.front().toLocalFile());
}

} // namespace kbl
