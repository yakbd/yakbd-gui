#include "icons.h"

#include <QAction>
#include <QFile>
#include <QGuiApplication>
#include <QHash>
#include <QIconEngine>
#include <QImage>
#include <QPainter>
#include <QPalette>
#include <QPixmapCache>
#include <QSvgRenderer>
#include <QWidget>

namespace kbl::ui {

namespace {

QString pathOf(const QString &name)
{
    return QStringLiteral(":/yakbd/icons/fluent/") + name + QStringLiteral(".svg");
}

// Draws the SVG, then fills its covered pixels with one colour: the shapes keep their antialiasing, any colour of
// the source file is ignored. Stateless: the colour comes from the application palette at each call.
class TintedSvgEngine : public QIconEngine
{
public:
    explicit TintedSvgEngine(const QString &name) : m_name(name) {}

    static QColor colorFor(QIcon::Mode mode)
    {
        const QPalette pal = QGuiApplication::palette();
        if (mode == QIcon::Disabled)
            return pal.color(QPalette::Disabled, QPalette::WindowText);
        if (mode == QIcon::Selected)
            return pal.color(QPalette::Active, QPalette::HighlightedText);
        return pal.color(QPalette::Active, QPalette::WindowText);
    }

    void paint(QPainter *painter, const QRect &rect, QIcon::Mode mode, QIcon::State state) override
    {
        const qreal dpr = painter->device() ? painter->device()->devicePixelRatioF() : 1.0;
        painter->drawPixmap(rect, scaledPixmap(rect.size(), mode, state, dpr));
    }
    QPixmap pixmap(const QSize &size, QIcon::Mode mode, QIcon::State state) override
    {
        return scaledPixmap(size, mode, state, 1.0);
    }
    QPixmap scaledPixmap(const QSize &size, QIcon::Mode mode, QIcon::State, qreal scale) override
    {
        return tintedPixmap(m_name, size, colorFor(mode), scale);
    }
    QSize actualSize(const QSize &size, QIcon::Mode, QIcon::State) override { return size; }
    QIconEngine *clone() const override { return new TintedSvgEngine(m_name); }
    QString key() const override { return QStringLiteral("yakbd-tinted-svg"); }
    bool isNull() override { return !QFile::exists(pathOf(m_name)); }
    QString iconName() override { return m_name; }

private:
    QString m_name;
};

} // namespace

QPixmap tintedPixmap(const QString &name, const QSize &size, const QColor &color, qreal dpr)
{
    const QSize px = (QSizeF(size) * dpr).toSize();
    if (px.isEmpty())
        return {};
    const QString key = QStringLiteral("yakbd-icon:%1:%2x%3:%4").arg(name).arg(px.width()).arg(px.height()).arg(color.rgba(), 8, 16);
    QPixmap cached;
    if (QPixmapCache::find(key, &cached)) {
        cached.setDevicePixelRatio(dpr);
        return cached;
    }
    QImage img(px, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QSvgRenderer svg(pathOf(name));
    if (svg.isValid()) {
        QPainter p(&img);
        p.setRenderHint(QPainter::Antialiasing);
        // Square icons; keep the aspect if the box is not square.
        const QSizeF s = QSizeF(svg.defaultSize()).scaled(QSizeF(px), Qt::KeepAspectRatio);
        svg.render(&p, QRectF(QPointF((px.width() - s.width()) / 2, (px.height() - s.height()) / 2), s));
        p.setCompositionMode(QPainter::CompositionMode_SourceIn);
        p.fillRect(img.rect(), color);
    }
    QPixmap out = QPixmap::fromImage(img);
    QPixmapCache::insert(key, out);
    out.setDevicePixelRatio(dpr);
    return out;
}

QIcon icon(const QString &name)
{
    return QIcon(new TintedSvgEngine(name));
}

QString pageIconName(const QString &pageKey)
{
    static const QHash<QString, QString> names = {
        {QStringLiteral("keyboard"), QStringLiteral("keyboard_20_regular")},
        {QStringLiteral("touch"), QStringLiteral("tap_single_20_regular")},
        {QStringLiteral("deadkeys"), QStringLiteral("text_asterisk_20_regular")},
        {QStringLiteral("metadata"), QStringLiteral("info_20_regular")},
        {QStringLiteral("settings"), QStringLiteral("options_20_regular")},
        {QStringLiteral("hostLayout"), QStringLiteral("keyboard_20_regular")},
        {QStringLiteral("windows"), QStringLiteral("window_20_regular")},
        {QStringLiteral("klc"), QStringLiteral("window_20_regular")},
        {QStringLiteral("cldr"), QStringLiteral("globe_20_regular")},
        {QStringLiteral("macos"), QStringLiteral("desktop_mac_20_regular")},
        {QStringLiteral("xkb"), QStringLiteral("desktop_20_regular")},
        {QStringLiteral("android"), QStringLiteral("phone_20_regular")},
        {QStringLiteral("androidime"), QStringLiteral("phone_20_regular")},
        {QStringLiteral("ios"), QStringLiteral("tablet_20_regular")},
        {QStringLiteral("chromeos"), QStringLiteral("globe_20_regular")},
        {QStringLiteral("keyman"), QStringLiteral("globe_20_regular")},
        {QStringLiteral("qmk"), QStringLiteral("usb_stick_20_regular")},
        {QStringLiteral("via"), QStringLiteral("usb_stick_20_regular")},
        {QStringLiteral("vial"), QStringLiteral("usb_stick_20_regular")},
        {QStringLiteral("kanata"), QStringLiteral("usb_stick_20_regular")},
        {QStringLiteral("dof"), QStringLiteral("apps_20_regular")},
        {QStringLiteral("akl"), QStringLiteral("apps_20_regular")},
        {QStringLiteral("kbdgen"), QStringLiteral("apps_20_regular")},
        {QStringLiteral("keyd"), QStringLiteral("desktop_20_regular")},
        {QStringLiteral("json"), QStringLiteral("code_20_regular")},
    };
    return names.value(pageKey);
}

void setActionIcons(QWidget *window)
{
    struct Entry {
        const char *action;
        const char *fluent;
        QIcon::ThemeIcon theme; // Linux: the desktop's icon for it, when the theme has one
    };
    static const Entry entries[] = {
        {"newAction", "document_add_20_regular", QIcon::ThemeIcon::DocumentNew},
        {"openAction", "folder_open_20_regular", QIcon::ThemeIcon::DocumentOpen},
        {"saveAction", "save_20_regular", QIcon::ThemeIcon::DocumentSave},
        {"saveAsAction", "save_edit_20_regular", QIcon::ThemeIcon::DocumentSaveAs},
        {"undoAction", "arrow_undo_20_regular", QIcon::ThemeIcon::EditUndo},
        {"redoAction", "arrow_redo_20_regular", QIcon::ThemeIcon::EditRedo},
        {"cutAction", "cut_20_regular", QIcon::ThemeIcon::EditCut},
        {"copyAction", "copy_20_regular", QIcon::ThemeIcon::EditCopy},
        {"pasteAction", "clipboard_paste_20_regular", QIcon::ThemeIcon::EditPaste},
        {"selectAllAction", "select_all_on_20_regular", QIcon::ThemeIcon::EditSelectAll},
        {"preferencesAction", "settings_20_regular", QIcon::ThemeIcon::NThemeIcons},
        {"validateAction", "checkmark_circle_20_regular", QIcon::ThemeIcon::NThemeIcons},
        {"addTargetAction", "add_16_regular", QIcon::ThemeIcon::ListAdd},
        {"problemsAction", "panel_bottom_20_regular", QIcon::ThemeIcon::NThemeIcons},
        {"specAction", "open_20_regular", QIcon::ThemeIcon::NThemeIcons},
        {"cliHelpAction", "open_20_regular", QIcon::ThemeIcon::NThemeIcons},
        {"aboutAction", "info_20_regular", QIcon::ThemeIcon::HelpAbout},
    };
    for (const Entry &e : entries) {
        auto *a = window->findChild<QAction *>(QLatin1String(e.action), Qt::FindDirectChildrenOnly);
        if (!a)
            continue;
#if defined(Q_OS_UNIX) && !defined(Q_OS_MACOS)
        if (e.theme != QIcon::ThemeIcon::NThemeIcons && QIcon::hasThemeIcon(e.theme)) {
            a->setIcon(QIcon::fromTheme(e.theme));
            continue;
        }
#endif
        a->setIcon(icon(QLatin1String(e.fluent)));
    }
}

} // namespace kbl::ui
