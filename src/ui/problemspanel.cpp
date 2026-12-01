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
#include <QScrollBar>
#include <QStackedWidget>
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

// The report as columns: severity, message, kind, location. The report model only resets, so this one does too.
class ReportColumns : public QAbstractTableModel
{
public:
    enum Column { Severity, Message, Kind, Location, Count };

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
        }
        return {};
    }
    QVariant data(const QModelIndex &index, int role) const override
    {
        const QModelIndex src = m_report->index(index.row(), 0);
        auto at = [&](int r) { return m_report->data(src, r); };
        if (role == Qt::ToolTipRole)
            return at(ReportModel::DetailRole).toString().isEmpty() ? at(ReportModel::MessageRole) : at(ReportModel::DetailRole);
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
        }
        return {};
    }

private:
    ReportModel *m_report;
};

} // namespace

QStringList ProblemsPanel::filters()
{
    return {QStringLiteral("problems"), QStringLiteral("losses"), QStringLiteral("defaults"), QStringLiteral("all")};
}

QSize ProblemsPanel::sizeHint() const
{
    QSize s = QWidget::sizeHint();
    s.setHeight(qMax(s.height(), fontMetrics().height() * 9));
    return s;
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
    m_list->setRootIsDecorated(false);
    m_list->setItemsExpandable(false);
    m_list->setUniformRowHeights(true);
    m_list->setAllColumnsShowFocus(true);
    m_list->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_list->setSelectionMode(QAbstractItemView::SingleSelection);
    m_list->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_list->setTextElideMode(Qt::ElideMiddle);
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
    m_list->header()->resizeSection(ReportColumns::Kind, 200);
    m_list->header()->resizeSection(ReportColumns::Location, 220);
    m_list->installEventFilter(this);
    connect(m_list, &QAbstractItemView::doubleClicked, this, [this](const QModelIndex &i) { go(i.row()); });
    connect(m_list->selectionModel(), &QItemSelectionModel::currentChanged, this, &ProblemsPanel::syncFix);
    connect(report, &QAbstractItemModel::modelReset, this, &ProblemsPanel::syncFix);
    connect(doc, &KblDocument::changed, this, &ProblemsPanel::syncFix);
    connect(m_fix, &QToolButton::clicked, this, [this] {
        const QModelIndex i = m_list->currentIndex();
        if (i.isValid()) {
            const QModelIndex e = m_report->index(i.row(), 0);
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
        text = m_report->source() == QLatin1String("import") ? tr("conversion report") : tr("from yakbd %1").arg(m_report->source());
    m_state->setText(text);
    m_state->setToolTip(text);
}

void ProblemsPanel::syncTargets()
{
    const QVariantList targets = m_cli->targets();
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
        text = tr("No problems. The layout builds for %1.")
                   .arg(m_cli->targetLabel(m_cli->reportTarget().isEmpty() ? QStringLiteral("windows") : m_cli->reportTarget()));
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
    const QString fix = e.isValid() ? m_doc->fixFor(e.data(ReportModel::PointerRole).toString(), e.data(ReportModel::DetailRole).toString())
                                    : QString();
    m_fix->setText(fix.isEmpty() ? QString() : tr("Fix: %1").arg(fix));
    m_fix->setAccessibleName(m_fix->text());
    m_fix->setVisible(!fix.isEmpty());
}

void ProblemsPanel::changeEvent(QEvent *event)
{
    if (event->type() == QEvent::PaletteChange)
        syncTabs(); // the error mark is drawn in the text colour
    QWidget::changeEvent(event);
}

bool ProblemsPanel::eventFilter(QObject *watched, QEvent *event)
{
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
