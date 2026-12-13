#include "problemspanel.h"

#include "cli.h"
#include "kbldocument.h"
#include "reportmodel.h"
#include "ui.h"

#include <QAbstractTableModel>
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QPlainTextEdit>
#include <QResizeEvent>
#include <QScrollBar>
#include <QStackedWidget>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QTabBar>
#include <QToolButton>
#include <QTreeView>
#include <QVBoxLayout>

namespace kbl {

namespace {

// Severity as a shape in the text colour (never colour alone): error = filled circle, warning = filled triangle,
// the rest = hollow circle.
QIcon severityIcon(const QString &severity, const QPalette &palette)
{
    const qreal dpr = qApp->devicePixelRatio();
    const int side = 12;
    QPixmap pm(QSize(side, side) * dpr);
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    const QColor c = palette.color(QPalette::Text);
    if (severity == QLatin1String("warning")) {
        QPainterPath tri;
        tri.moveTo(side / 2.0, 0.5);
        tri.lineTo(side - 0.5, side - 0.5);
        tri.lineTo(0.5, side - 0.5);
        tri.closeSubpath();
        p.fillPath(tri, c);
    } else {
        p.setPen(QPen(c, 2));
        p.setBrush(severity == QLatin1String("error") ? QBrush(c) : Qt::NoBrush);
        p.drawEllipse(QRectF(1, 1, side - 2, side - 2));
    }
    return QIcon(pm);
}

// Where an entry comes from: the command whose report holds it ("import" for the conversion that made the open
// document, whose entries stay through later checks), or the editor's own note.
QString sourceText(const QString &source)
{
    if (source == QLatin1String("import"))
        return QCoreApplication::translate("ProblemsPanel", "import");
    if (source == QLatin1String("editor"))
        return QCoreApplication::translate("ProblemsPanel", "editor");
    return source; // the yakbd command: validate, compile, installer, pin
}

// The report as columns: severity, message, kind, location, source. The report model only resets, so this one does
// too. Every cell's tooltip is its whole text (Kind and Location may be elided, Message wraps).
class ReportColumns : public QAbstractTableModel
{
public:
    enum Column { Severity, Message, Kind, Location, Source, Count };

    ReportColumns(ReportModel *report, QObject *parent) : QAbstractTableModel(parent), m_report(report)
    {
        connect(report, &QAbstractItemModel::modelAboutToBeReset, this, &ReportColumns::beginResetModel);
        connect(report, &QAbstractItemModel::modelReset, this, &ReportColumns::endResetModel);
    }
    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : m_report->rowCount(); }
    int columnCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : Count; }
    QVariant headerData(int section, Qt::Orientation o, int role) const override
    {
        if (o != Qt::Horizontal || role != Qt::DisplayRole)
            return {};
        switch (section) {
        case Severity: return QCoreApplication::translate("ProblemsPanel", "Severity");
        case Message: return QCoreApplication::translate("ProblemsPanel", "Message");
        case Kind: return QCoreApplication::translate("ProblemsPanel", "Kind");
        case Location: return QCoreApplication::translate("ProblemsPanel", "Location");
        case Source: return QCoreApplication::translate("ProblemsPanel", "From");
        }
        return {};
    }
    QVariant data(const QModelIndex &index, int role) const override
    {
        const QModelIndex src = m_report->index(index.row(), 0);
        auto at = [&](int r) { return m_report->data(src, r); };
        if (role == Qt::ToolTipRole) {
            switch (index.column()) {
            case Kind: return at(ReportModel::KindRole);
            case Location: return at(ReportModel::LocationRole);
            case Source:
                return at(ReportModel::SourceRole).toString() == QLatin1String("import")
                           ? QCoreApplication::translate("ProblemsPanel", "Reported by the conversion that made this "
                                                                          "file; shown until it is saved")
                           : QCoreApplication::translate("ProblemsPanel", "Reported by %1")
                                 .arg(sourceText(at(ReportModel::SourceRole).toString()));
            default: return at(ReportModel::MessageRole);
            }
        }
        if (role >= Qt::UserRole)
            return at(role);
        const QString severity = at(ReportModel::SeverityRole).toString();
        switch (index.column()) {
        case Severity:
            if (role == Qt::DecorationRole)
                return severityIcon(severity, QApplication::palette());
            if (role == Qt::DisplayRole)
                return severity;
            if (role == Qt::AccessibleTextRole)
                return severity + QStringLiteral(": ") + at(ReportModel::MessageRole).toString();
            break;
        case Message:
            if (role == Qt::DisplayRole || role == Qt::AccessibleTextRole)
                return at(ReportModel::MessageRole);
            break;
        case Kind:
            if (role == Qt::DisplayRole)
                return at(ReportModel::KindRole);
            break;
        case Location:
            if (role == Qt::DisplayRole)
                return at(ReportModel::LocationRole);
            if (role == Qt::FontRole && at(ReportModel::NavigableRole).toBool()) {
                QFont f = QApplication::font();
                f.setUnderline(true);
                return f;
            }
            if (role == Qt::ForegroundRole && at(ReportModel::NavigableRole).toBool())
                return QApplication::palette().brush(QPalette::Link);
            break;
        case Source:
            if (role == Qt::DisplayRole)
                return sourceText(at(ReportModel::SourceRole).toString());
            break;
        }
        return {};
    }

private:
    ReportModel *m_report;
};

// Rows as tall as their wrapped Message at the column's current width (QTreeView asks the delegate without one).
class WrapDelegate : public QStyledItemDelegate
{
public:
    WrapDelegate(QHeaderView *header, QObject *parent) : QStyledItemDelegate(parent), m_header(header) {}
    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        QSize s = QStyledItemDelegate::sizeHint(option, index);
        if (index.column() != ReportColumns::Message)
            return s;
        QStyleOptionViewItem o(option);
        initStyleOption(&o, index);
        const int margin = o.widget ? o.widget->style()->pixelMetric(QStyle::PM_FocusFrameHMargin, &o, o.widget) + 1 : 3;
        const int width = m_header->sectionSize(ReportColumns::Message) - 2 * margin - 8;
        if (width <= 0)
            return s;
        const QRect text = QFontMetrics(o.font).boundingRect(QRect(0, 0, width, 100000), Qt::TextWordWrap, o.text);
        const int oneLine = QFontMetrics(o.font).height();
        if (text.height() > oneLine) // a little air between wrapped entries
            s.setHeight(s.height() + text.height() - oneLine + oneLine / 3);
        return s;
    }

private:
    QHeaderView *m_header;
};

} // namespace

QStringList ProblemsPanel::filters()
{
    return {QStringLiteral("problems"), QStringLiteral("losses"), QStringLiteral("defaults"), QStringLiteral("all")};
}

QSize ProblemsPanel::sizeHint() const
{
    // The header row, the list's column header and six one-line entries at the style's row height (WinUI pads rows
    // to about twice the font height).
    QSize s = QWidget::sizeHint();
    if (!m_list)
        return s;
    const int row = qMax(m_list->sizeHintForRow(0), fontMetrics().height() * 2);
    const int header = qMax(m_tabs->sizeHint().height(), m_validate->sizeHint().height()) + 4;
    s.setHeight(qMax(s.height(), header + m_list->header()->sizeHint().height() + 6 * row + 2 * m_list->frameWidth()));
    return s;
}

// Kind, Location and From as wide as their longest text in the list (with the header's), each at most a quarter of
// the list, so that Message keeps the rest; the tooltips have what is cut.
void ProblemsPanel::fitColumns()
{
    QHeaderView *h = m_list->header();
    const QFontMetrics fm = m_list->fontMetrics();
    // Cell padding: the style's margins on both sides plus room for WinUI's larger insets.
    const int pad = 2 * m_list->style()->pixelMetric(QStyle::PM_FocusFrameHMargin, nullptr, m_list) + 4 * fm.averageCharWidth();
    const int cap = qMax(120, m_list->viewport()->width() / 4);
    QAbstractItemModel *model = m_list->model();
    for (int c : {int(ReportColumns::Kind), int(ReportColumns::Location), int(ReportColumns::Source)}) {
        int want = fm.horizontalAdvance(model->headerData(c, Qt::Horizontal).toString());
        for (int r = 0; r < model->rowCount(); ++r) {
            QFont f = m_list->font();
            const QVariant rf = model->index(r, c).data(Qt::FontRole);
            if (rf.isValid())
                f = rf.value<QFont>();
            want = qMax(want, QFontMetrics(f).horizontalAdvance(model->index(r, c).data().toString()));
        }
        h->resizeSection(c, qMin(cap, want + pad));
    }
}

ProblemsPanel::ProblemsPanel(ReportModel *report, Cli *cli, KblDocument *doc, QAction *validate, QWidget *parent)
    : QWidget(parent), m_report(report), m_cli(cli), m_doc(doc)
{
    setObjectName(QStringLiteral("problemsPanel"));
    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);

    auto *header = new QHBoxLayout;
    header->setContentsMargins(4, 2, 4, 2);
    m_tabs = new QTabBar(this);
    m_tabs->setObjectName(QStringLiteral("problemsTabs"));
    m_tabs->setAccessibleName(tr("Report"));
    m_tabs->setDrawBase(false);
    m_tabs->setExpanding(false);
    for (int i = 0; i < 5; ++i)
        m_tabs->addTab(QString());
    header->addWidget(m_tabs);
    m_state = new ui::ElidedLabel(this); // ends in "…" when narrow; the tooltip has the whole text
    m_state->setObjectName(QStringLiteral("reportState"));
    m_state->setForegroundRole(QPalette::PlaceholderText);
    m_state->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_state->setMinimumWidth(1); // gives way to the picker and Validate in a narrow window
    header->addWidget(m_state, 1);
    m_picker = new QComboBox(this);
    m_picker->setObjectName(QStringLiteral("targetPicker"));
    m_picker->setAccessibleName(tr("Target"));
    m_picker->setToolTip(tr("Target: what Validate checks and Layout › Build builds"));
    m_picker->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    header->addWidget(m_picker);
    m_fix = new QToolButton(this);
    m_fix->setObjectName(QStringLiteral("fixButton"));
    m_fix->setAutoRaise(true);
    m_fix->setToolButtonStyle(Qt::ToolButtonTextOnly);
    m_fix->setVisible(false);
    header->addWidget(m_fix);
    m_validate = new QToolButton(this);
    m_validate->setObjectName(QStringLiteral("validateButton"));
    m_validate->setDefaultAction(validate);
    m_validate->setAutoRaise(true);
    m_validate->setToolButtonStyle(Qt::ToolButtonTextOnly);
    header->addWidget(m_validate);
    v->addLayout(header);

    m_pages = new QStackedWidget(this);
    m_listOrEmpty = new QStackedWidget(m_pages);
    m_list = new QTreeView(m_listOrEmpty);
    m_list->setObjectName(QStringLiteral("problemsList"));
    m_list->setAccessibleName(tr("Report entries"));
    m_list->setModel(new ReportColumns(report, this));
    m_list->setItemDelegate(new WrapDelegate(m_list->header(), m_list));
    m_list->setRootIsDecorated(false);
    m_list->setItemsExpandable(false);
    // Message wraps (rows as tall as their message); the other cells end in "…" with the whole text in the tooltip.
    m_list->setUniformRowHeights(false);
    m_list->setWordWrap(true);
    m_list->setAllColumnsShowFocus(true);
    m_list->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_list->setSelectionMode(QAbstractItemView::SingleSelection);
    m_list->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_list->setTextElideMode(Qt::ElideRight);
    m_list->header()->setStretchLastSection(false);
    // Wide enough for "warning" with its mark in every style (WinUI pads cells more than the size hint says, so
    // ResizeToContents elided it to "w…g").
    m_list->header()->setSectionResizeMode(ReportColumns::Severity, QHeaderView::Interactive);
    {
        const QFontMetrics fm = m_list->fontMetrics();
        int text = fm.horizontalAdvance(tr("Severity"));
        for (const char *s : {"error", "warning", "info", "notice"})
            text = qMax(text, fm.horizontalAdvance(QLatin1String(s)));
        m_list->header()->resizeSection(ReportColumns::Severity, text + 16 + 4 * fm.averageCharWidth() + 24);
    }
    m_list->header()->setSectionResizeMode(ReportColumns::Message, QHeaderView::Stretch);
    m_list->header()->setSectionResizeMode(ReportColumns::Kind, QHeaderView::Interactive);
    m_list->header()->setSectionResizeMode(ReportColumns::Location, QHeaderView::Interactive);
    m_list->header()->setSectionResizeMode(ReportColumns::Source, QHeaderView::Interactive);
    m_list->header()->resizeSection(ReportColumns::Kind, 200);
    m_list->header()->resizeSection(ReportColumns::Location, 220);
    connect(report, &QAbstractItemModel::modelReset, this, &ProblemsPanel::fitColumns);
    // A wrapped Message gets its row heights again when its width changes (QTreeView keeps them otherwise).
    connect(m_list->header(), &QHeaderView::sectionResized, this, [this](int section, int, int) {
        if (section == ReportColumns::Message)
            m_list->doItemsLayout();
    });
    m_list->viewport()->installEventFilter(this);
    m_list->installEventFilter(this);
    connect(m_list, &QAbstractItemView::doubleClicked, this, [this](const QModelIndex &i) { go(i.row()); });
    connect(m_list->selectionModel(), &QItemSelectionModel::currentChanged, this, &ProblemsPanel::syncFix);
    connect(report, &QAbstractItemModel::modelReset, this, &ProblemsPanel::syncFix);
    connect(doc, &KblDocument::changed, this, &ProblemsPanel::syncFix);
    connect(m_fix, &QToolButton::clicked, this, [this] {
        const QModelIndex i = m_list->currentIndex();
        if (i.isValid()) {
            const QModelIndex e = m_report->index(i.row(), 0);
            if (m_fixIsNote)
                m_noteAction->trigger();
            else
                m_doc->applyFix(e.data(ReportModel::PointerRole).toString(), e.data(ReportModel::DetailRole).toString());
        }
    });
    m_listOrEmpty->addWidget(m_list);
    m_empty = new QLabel(m_listOrEmpty);
    m_empty->setObjectName(QStringLiteral("problemsEmpty"));
    m_empty->setAlignment(Qt::AlignCenter);
    m_empty->setWordWrap(true);
    m_empty->setForegroundRole(QPalette::PlaceholderText);
    m_listOrEmpty->addWidget(m_empty);
    m_pages->addWidget(m_listOrEmpty);
    m_output = new QPlainTextEdit(m_pages);
    m_output->setObjectName(QStringLiteral("outputLog"));
    m_output->setReadOnly(true);
    m_output->setLineWrapMode(QPlainTextEdit::NoWrap);
    m_output->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    m_output->setPlaceholderText(tr("The commands the editor runs and what yakbd prints."));
    m_output->setAccessibleName(tr("Output of yakbd"));
    m_pages->addWidget(m_output);
    v->addWidget(m_pages, 1);

    connect(m_tabs, &QTabBar::currentChanged, this, [this](int i) {
        if (i < 4)
            m_report->setFilter(filters().at(i));
        m_pages->setCurrentIndex(i < 4 ? 0 : 1);
    });
    connect(m_picker, &QComboBox::activated, this, [this](int i) { m_cli->setTarget(m_picker->itemData(i).toString()); });
    connect(report, &ReportModel::countsChanged, this, [this] { syncTabs(); syncState(); syncEmpty(); });
    connect(report, &ReportModel::staleChanged, this, &ProblemsPanel::syncState);
    connect(report, &ReportModel::filterChanged, this, [this] {
        const int i = int(filters().indexOf(m_report->filter()));
        if (i >= 0 && m_tabs->currentIndex() < 4)
            m_tabs->setCurrentIndex(i);
        syncEmpty();
    });
    connect(report, &QAbstractItemModel::modelReset, this, &ProblemsPanel::syncEmpty);
    connect(cli, &Cli::busyChanged, this, &ProblemsPanel::syncState);
    connect(cli, &Cli::programChanged, this, [this] { syncTargets(); syncState(); syncEmpty(); });
    connect(cli, &Cli::targetChanged, this, &ProblemsPanel::syncTargets);
    connect(cli, &Cli::addedTargetsChanged, this, &ProblemsPanel::syncTargets);
    connect(cli, &Cli::reportTargetChanged, this, &ProblemsPanel::syncEmpty);
    connect(cli, &Cli::logChanged, this, [this] {
        m_output->setPlainText(m_cli->log());
        m_output->verticalScrollBar()->setValue(m_output->verticalScrollBar()->maximum());
    });
    m_output->setPlainText(cli->log());
    m_tabs->setCurrentIndex(qMax(0, int(filters().indexOf(report->filter()))));
    syncTabs();
    syncState();
    syncTargets();
    syncEmpty();
}

void ProblemsPanel::syncTabs()
{
    auto title = [](const QString &name, int count) {
        return count > 0 ? QStringLiteral("%1 (%2)").arg(name).arg(count) : name;
    };
    m_tabs->setTabText(0, title(tr("Problems"), m_report->problemCount()));
    m_tabs->setTabText(1, title(tr("Losses"), m_report->lossCount()));
    m_tabs->setTabText(2, title(tr("Defaults"), m_report->defaultCount()));
    m_tabs->setTabText(3, tr("All"));
    m_tabs->setTabText(4, tr("Output"));
    // Errors show on the Problems tab as the error mark, not as a colour.
    m_tabs->setTabIcon(0, m_report->errorCount() > 0 ? severityIcon(QStringLiteral("error"), palette()) : QIcon());
    m_tabs->setTabToolTip(0, m_report->errorCount() > 0 ? tr("%n error(s)", nullptr, m_report->errorCount()) : QString());
}

void ProblemsPanel::syncState()
{
    QString text;
    if (m_cli->busy())
        text = tr("checking…");
    else if (m_report->stale())
        text = tr("changed since the last check");
    else if (m_report->total() > 0)
        text = m_report->source() == QLatin1String("import") ? tr("conversion report")
               : m_report->hasImport()                         ? tr("from yakbd %1 and the conversion").arg(m_report->source())
                                                                : tr("from yakbd %1").arg(m_report->source());
    m_state->setText(text);
    m_state->setToolTip(text);
}

void ProblemsPanel::syncTargets()
{
    const QVariantList targets = m_cli->addedTargets(); // the build targets the file adds
    m_picker->clear();
    for (const QVariant &v : targets) {
        const QVariantMap t = v.toMap();
        m_picker->addItem(t.value(QStringLiteral("label")).toString(), t.value(QStringLiteral("name")));
    }
    m_picker->setCurrentIndex(m_picker->findData(m_cli->target()));
    m_picker->setVisible(targets.size() > 1);
}

void ProblemsPanel::syncEmpty()
{
    QString text;
    if (!m_cli->available())
        text = tr("Checking needs the yakbd tool (Preferences).");
    else if (m_report->total() == 0)
        text = tr("Not checked yet. Validate (F7) runs yakbd on the open layout.");
    else if (m_report->filter() == QLatin1String("problems"))
        text = m_cli->reportTarget().isEmpty()
                   ? tr("No problems in the core. Layout › Add Build Target… adds a target to check it for.")
                   : tr("No problems. The layout builds for %1.").arg(m_cli->targetLabel(m_cli->reportTarget()));
    else if (m_report->filter() == QLatin1String("losses"))
        text = tr("Nothing is lost.");
    else
        text = tr("Nothing to show.");
    m_empty->setText(text);
    const bool empty = m_report->rowCount() == 0;
    const bool listHadFocus = m_list->hasFocus();
    m_listOrEmpty->setCurrentWidget(empty ? static_cast<QWidget *>(m_empty) : m_list);
    if (!empty && listHadFocus)
        m_list->setFocus();
}

void ProblemsPanel::go(int row)
{
    const QModelIndex i = m_report->index(row, 0);
    if (i.isValid() && i.data(ReportModel::NavigableRole).toBool())
        m_doc->navigate(i.data(ReportModel::PointerRole).toString());
}

void ProblemsPanel::syncFix()
{
    const QModelIndex i = m_list->currentIndex();
    const QModelIndex e = i.isValid() ? m_report->index(i.row(), 0) : QModelIndex();
    QString fix = e.isValid() ? m_doc->fixFor(e.data(ReportModel::PointerRole).toString(), e.data(ReportModel::DetailRole).toString())
                              : QString();
    m_fixIsNote = fix.isEmpty() && e.isValid() && m_noteAction && m_noteAction->isEnabled()
                  && e.data(ReportModel::SourceRole).toString() == QLatin1String("editor");
    if (m_fixIsNote)
        fix = QString(m_noteAction->text()).remove(QLatin1Char('&'));
    m_fix->setText(fix.isEmpty() ? QString() : tr("Fix: %1").arg(fix));
    m_fix->setAccessibleName(m_fix->text());
    m_fix->setToolTip(m_fixIsNote ? m_noteAction->toolTip() : QString());
    m_fix->setVisible(!fix.isEmpty());
}

void ProblemsPanel::setNoteAction(QAction *action)
{
    m_noteAction = action;
    connect(action, &QAction::changed, this, &ProblemsPanel::syncFix);
    syncFix();
}

void ProblemsPanel::changeEvent(QEvent *event)
{
    if (event->type() == QEvent::PaletteChange)
        syncTabs(); // the error mark is drawn in the text colour
    QWidget::changeEvent(event);
}

bool ProblemsPanel::eventFilter(QObject *watched, QEvent *event)
{
    // The caps of Kind, Location and From follow the list's width.
    if (watched == m_list->viewport() && event->type() == QEvent::Resize
        && static_cast<QResizeEvent *>(event)->oldSize().width() != static_cast<QResizeEvent *>(event)->size().width())
        fitColumns();
    if (watched == m_list && event->type() == QEvent::KeyPress) {
        const int key = static_cast<QKeyEvent *>(event)->key();
        if ((key == Qt::Key_Return || key == Qt::Key_Enter) && m_list->currentIndex().isValid()) {
            go(m_list->currentIndex().row());
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

} // namespace kbl
