#include "charpicker.h"

#include "appsettings.h"
#include "ucdnames.h"
#include "ui/icons.h"
#include "ui/settingswindow.h"

#include <QAbstractTableModel>
#include <QApplication>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScreen>
#include <QToolButton>
#include <QTreeView>
#include <QVBoxLayout>
#include <QWindow>

#include <algorithm>

namespace kbl {

namespace {

const char kMode[] = "charPickerMode"; // the dynamic property attach() sets: CharPicker::Mode
constexpr int kLimit = 500;           // rows a search shows

CharPicker::Mode modeOf(const QLineEdit *field)
{
    return CharPicker::Mode(field->property(kMode).toInt());
}

// What a code point without a name is (the picker lists only named ones; typed U+ input reaches any scalar value).
QString unnamed(char32_t cp)
{
    if (cp < 0x20 || (cp >= 0x7F && cp <= 0x9F))
        return CharPicker::tr("(control)");
    if ((cp >= 0xE000 && cp <= 0xF8FF) || cp >= 0xF0000)
        return CharPicker::tr("(private use)");
    if ((cp & 0xFFFE) == 0xFFFE || (cp >= 0xFDD0 && cp <= 0xFDEF))
        return CharPicker::tr("(noncharacter)");
    return CharPicker::tr("(unassigned)");
}

// Shows and hides a field's picker button with the field (panels hide fields that do not apply).
class FollowVisibility : public QObject
{
public:
    FollowVisibility(QWidget *field, QWidget *button) : QObject(field), m_button(button) {}

    bool eventFilter(QObject *, QEvent *event) override
    {
        if (event->type() == QEvent::ShowToParent || event->type() == QEvent::HideToParent)
            m_button->setVisible(event->type() == QEvent::ShowToParent);
        return false;
    }

private:
    QWidget *m_button;
};

} // namespace

class PickerModel : public QAbstractTableModel
{
public:
    explicit PickerModel(QObject *parent) : QAbstractTableModel(parent) {}

    void set(const QList<char32_t> &cps)
    {
        beginResetModel();
        m_cps = cps;
        endResetModel();
    }
    QList<char32_t> codePoints() const { return m_cps; }
    char32_t at(int row) const { return m_cps.value(row); }
    void setFonts(const QFont &glyph, const QFont &code)
    {
        m_glyph = glyph;
        m_code = code;
    }

    int rowCount(const QModelIndex &parent) const override { return parent.isValid() ? 0 : int(m_cps.size()); }
    int columnCount(const QModelIndex &parent) const override { return parent.isValid() ? 0 : 3; }

    QVariant data(const QModelIndex &index, int role) const override
    {
        if (!index.isValid() || index.row() >= m_cps.size())
            return {};
        const UnicodeNames &names = UnicodeNames::bundled();
        const char32_t cp = m_cps.at(index.row());
        const QString name = names.name(cp);
        const QString label = name.isEmpty() ? unnamed(cp) : name;
        switch (role) {
        case Qt::DisplayRole:
            return index.column() == 0 ? names.glyph(cp)
                 : index.column() == 1 ? UnicodeNames::codePointText(cp)
                                       : label;
        case Qt::AccessibleTextRole: // the glyph alone says nothing to a screen reader (a mark, a space)
            return index.column() == 0 ? QStringLiteral("%1 %2").arg(UnicodeNames::codePointText(cp), label)
                                       : data(index, Qt::DisplayRole);
        case Qt::ToolTipRole:
            return QStringLiteral("%1 %2").arg(UnicodeNames::codePointText(cp), label);
        case Qt::FontRole:
            return index.column() == 0 ? QVariant(m_glyph) : index.column() == 1 ? QVariant(m_code) : QVariant();
        case Qt::TextAlignmentRole:
            return index.column() == 0 ? QVariant(Qt::AlignCenter) : QVariant(Qt::AlignVCenter | Qt::AlignLeft);
        default:
            return {};
        }
    }

    QVariant headerData(int section, Qt::Orientation o, int role) const override
    {
        if (o != Qt::Horizontal || role != Qt::DisplayRole)
            return {};
        return section == 0 ? CharPicker::tr("Character") : section == 1 ? CharPicker::tr("Code point") : CharPicker::tr("Name");
    }

private:
    QList<char32_t> m_cps;
    QFont m_glyph, m_code;
};

CharPicker::CharPicker(AppSettings *settings, QWidget *parent)
    : QWidget(parent, Qt::Tool), m_settings(settings)
{
    setObjectName(QStringLiteral("charPicker"));
    setWindowTitle(tr("Character Picker"));
    setAccessibleName(tr("Character Picker"));

    auto *v = new QVBoxLayout(this);
    m_query = new QLineEdit(this);
    m_query->setObjectName(QStringLiteral("pickerSearch"));
    m_query->setAccessibleName(tr("Search characters"));
    m_query->setPlaceholderText(tr("Name, U+0060, or paste a character"));
    m_query->setClearButtonEnabled(true);
    m_query->installEventFilter(this);
    v->addWidget(m_query);

    m_model = new PickerModel(this);
    QFont glyph = font();
    if (glyph.pointSizeF() > 0) // WinUI3Style sizes fonts in pixels
        glyph.setPointSizeF(glyph.pointSizeF() * 1.6);
    else
        glyph.setPixelSize(qRound(glyph.pixelSize() * 1.6));
    m_model->setFonts(glyph, QFontDatabase::systemFont(QFontDatabase::FixedFont));
    m_list = new QTreeView(this);
    m_list->setObjectName(QStringLiteral("pickerList"));
    m_list->setAccessibleName(tr("Characters"));
    m_list->setModel(m_model);
    m_list->setRootIsDecorated(false);
    m_list->setUniformRowHeights(true);
    m_list->setAllColumnsShowFocus(true);
    m_list->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_list->setSelectionMode(QAbstractItemView::SingleSelection);
    m_list->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_list->installEventFilter(this);
    QHeaderView *header = m_list->header();
    header->setStretchLastSection(true);
    header->setSectionResizeMode(0, QHeaderView::ResizeToContents); // the header text or the glyphs shown
    header->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    connect(m_list, &QTreeView::doubleClicked, this, [this] { insertCurrent(); });
    v->addWidget(m_list, 1);

    m_count = new QLabel(this);
    m_count->setObjectName(QStringLiteral("pickerCount"));
    m_count->setWordWrap(true);
    v->addWidget(m_count);
    auto *bottom = new QHBoxLayout;
    m_into = new QLabel(this);
    m_into->setObjectName(QStringLiteral("pickerInto"));
    m_into->setWordWrap(true);
    bottom->addWidget(m_into, 1);
    m_insert = new QPushButton(tr("Insert"), this);
    m_insert->setObjectName(QStringLiteral("pickerInsert"));
    connect(m_insert, &QPushButton::clicked, this, &CharPicker::insertCurrent);
    bottom->addWidget(m_insert);
    v->addLayout(bottom);

    connect(m_query, &QLineEdit::textChanged, this, &CharPicker::search);
    connect(m_list->selectionModel(), &QItemSelectionModel::currentRowChanged, this, &CharPicker::syncTarget);
    // The last pick field that had the focus in this picker's main window is where picks go.
    connect(qApp, &QApplication::focusChanged, this, [this](QWidget *, QWidget *now) {
        auto *field = qobject_cast<QLineEdit *>(now);
        if (field && field->property(kMode).isValid() && field->window() == parentWidget()->window()) {
            m_target = field;
            syncTarget();
        }
    });
    resize(440, 520);
}

void CharPicker::attach(QLineEdit *field, Mode mode)
{
    field->setProperty(kMode, int(mode));
}

QToolButton *CharPicker::button(QLineEdit *field, Mode mode, QWidget *parent)
{
    attach(field, mode);
    auto *b = new QToolButton(parent);
    b->setObjectName(field->objectName() + QStringLiteral("Picker"));
    b->setIcon(ui::icon(QStringLiteral("symbols_20_regular")));
    b->setToolButtonStyle(Qt::ToolButtonIconOnly);
    b->setAutoRaise(true);
    const QString name = mode == CodePoints ? tr("Pick a character (adds its code point)") : tr("Pick a character");
    b->setAccessibleName(name);
    b->setToolTip(name);
    connect(b, &QToolButton::clicked, field, [field] {
        if (auto *picker = field->window()->findChild<CharPicker *>(QString(), Qt::FindDirectChildrenOnly))
            picker->openFor(field);
    });
    field->installEventFilter(new FollowVisibility(field, b));
    if (field->testAttribute(Qt::WA_WState_ExplicitShowHide) && field->isHidden())
        b->hide();
    return b;
}

QHBoxLayout *CharPicker::row(QLabel *label, QLineEdit *field, Mode mode, QWidget *parent)
{
    auto *h = new QHBoxLayout;
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(4);
    h->addWidget(label);
    h->addWidget(button(field, mode, parent));
    h->addStretch(1);
    return h;
}

QWidget *CharPicker::labelCell(QLabel *label, QLineEdit *field, Mode mode, QWidget *parent)
{
    auto *cell = new QWidget(parent);
    cell->setLayout(row(label, field, mode, cell));
    label->setParent(cell);
    return cell;
}

void CharPicker::openFor(QLineEdit *field)
{
    if (field)
        m_target = field;
    if (!isVisible())
        place();
    if (m_model->rowCount({}) == 0)
        search();
    syncTarget();
    show();
    raise();
    activateWindow();
    m_query->setFocus(Qt::OtherFocusReason);
    m_query->selectAll();
}

void CharPicker::place()
{
    QWidget *main = parentWidget() ? parentWidget()->window() : nullptr;
    winId(); // the frame is known once the native window exists; offscreen it is none
    const QMargins frame = windowHandle() ? windowHandle()->frameMargins() : QMargins();
    const QRect remembered = m_settings->pickerGeometry();
    if (const QScreen *s = remembered.isValid() ? QGuiApplication::screenAt(remembered.center()) : nullptr) {
        setGeometry(SettingsWindow::fit(remembered.size(), remembered, s->availableGeometry(), frame));
        return;
    }
    // The first time: beside the main window, on its right (inside it when the screen has no room there).
    const QScreen *screen = main && main->screen() ? main->screen() : this->screen();
    if (!screen)
        return;
    const QRect avail = screen->availableGeometry();
    const QRect m = main ? main->frameGeometry() : avail;
    QRect r(QPoint(m.right() + 1 + frame.left(), m.top() + 60), size());
    if (r.right() + frame.right() > avail.right())
        r.moveRight(m.right() - 24 - frame.right());
    setGeometry(SettingsWindow::fit(r.size(), r, avail, frame));
}

void CharPicker::setQuery(const QString &query)
{
    m_query->setText(query); // searches
}

QList<char32_t> CharPicker::shown() const
{
    return m_model->codePoints();
}

void CharPicker::search()
{
    const QString q = m_query->text();
    QList<char32_t> recent;
    for (const QString &r : m_settings->pickerRecent())
        if (r.startsWith(QLatin1String("U+")))
            recent.append(char32_t(r.mid(2).toUInt(nullptr, 16)));
    if (q.trimmed().isEmpty()) {
        m_model->set(recent);
        m_count->setText(recent.isEmpty() ? tr("Type a name such as “tilde”, a code point such as U+0060, or paste a character.")
                                          : tr("Recent picks"));
    } else {
        int total = 0;
        QList<char32_t> found = UnicodeNames::bundled().search(q, kLimit, &total);
        // Recent picks first among the results, otherwise in the search's order.
        std::stable_partition(found.begin(), found.end(), [&recent](char32_t c) { return recent.contains(c); });
        m_model->set(found);
        m_count->setText(found.isEmpty() ? tr("No character found")
                         : total > found.size() ? tr("The first %1 of %2 found").arg(found.size()).arg(total)
                                                : tr("%n found", nullptr, int(found.size())));
    }
    if (m_model->rowCount({}) > 0)
        m_list->setCurrentIndex(m_model->index(0, 0));
    syncTarget();
}

void CharPicker::syncTarget()
{
    const QLineEdit *f = m_target;
    const bool usable = f && f->isVisible() && f->isEnabled() && !f->isReadOnly();
    m_into->setText(usable ? tr("Inserts into: %1").arg(f->accessibleName())
                           : tr("Click a Text or Code points field in the editor to insert there."));
    m_insert->setEnabled(usable && m_list->currentIndex().isValid());
}

void CharPicker::insertCurrent()
{
    const QModelIndex i = m_list->currentIndex();
    if (i.isValid())
        insert(m_model->at(i.row()));
}

bool CharPicker::insert(char32_t cp)
{
    syncTarget();
    QLineEdit *f = m_target;
    if (!f || !f->isVisible() || !f->isEnabled() || f->isReadOnly())
        return false;
    const QString code = UnicodeNames::codePointText(cp);
    QString text = f->text();
    if (modeOf(f) == CodePoints)
        text = text.trimmed().isEmpty() ? code : text.trimmed() + QLatin1Char(' ') + code;
    else
        text += QString::fromUcs4(&cp, 1);
    f->setText(text);
    f->setModified(true);
    emit f->editingFinished(); // the field commits as when typing ends: one undo step
    m_settings->addPickerRecent(code);
    if (m_query->text().trimmed().isEmpty())
        search(); // the recent list shows the new pick
    return true;
}

void CharPicker::hideEvent(QHideEvent *event)
{
    m_settings->setPickerGeometry(geometry());
    QWidget::hideEvent(event);
}

void CharPicker::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape) {
        close();
        return;
    }
    QWidget::keyPressEvent(event);
}

bool CharPicker::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() != QEvent::KeyPress)
        return false;
    auto *key = static_cast<QKeyEvent *>(event);
    const bool enter = key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter;
    if (watched == m_query) {
        switch (key->key()) {
        case Qt::Key_Up:
        case Qt::Key_Down:
        case Qt::Key_PageUp:
        case Qt::Key_PageDown: // move in the list while typing
            QCoreApplication::sendEvent(m_list, event);
            return true;
        default:
            break;
        }
    }
    if (enter && (watched == m_query || watched == m_list)) {
        insertCurrent();
        return true;
    }
    return false;
}

} // namespace kbl
