#include "appsettings.h"

#include <QAccessibilityHints>
#include <QCoreApplication>

#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QMetaProperty>
#include <QSettings>
#include <QStandardPaths>
#include <QStyleHints>
#include <QUrl>

namespace kbl {

static bool g_persistent = true;

void AppSettings::setPersistent(bool p)
{
    g_persistent = p;
}

AppSettings::AppSettings(QObject *parent) : QObject(parent)
{
    m_platformPalette = QGuiApplication::palette();
    if (g_persistent) {
        QSettings s;
        m_recent = s.value(QStringLiteral("recentFiles")).toStringList();
        m_appearance = s.value(QStringLiteral("appearance"), QStringLiteral("system")).toString();
        m_cliPath = s.value(QStringLiteral("cliPath")).toString();
        m_lastFolder = s.value(QStringLiteral("lastFolder")).toString();
        s.beginGroup(QStringLiteral("outputFolders"));
        for (const QString &k : s.childKeys())
            m_outputFolders.insert(k, s.value(k).toString());
        s.endGroup();
        m_target = s.value(QStringLiteral("target"), m_target).toString();
        m_checkUpdates = s.value(QStringLiteral("checkForUpdates"), true).toBool();
        m_showAllKeys = s.value(QStringLiteral("keyboard/showAllKeys"), false).toBool();
        m_pickerRecent = s.value(QStringLiteral("picker/recent")).toStringList();
        m_pickerGeometry = s.value(QStringLiteral("picker/geometry")).toRect();
        m_problemsHeight = s.value(QStringLiteral("problems/height"), 0).toInt();
        m_updateCheckedAt = s.value(QStringLiteral("updateCheck/checkedAt")).toDateTime();
        m_updateFound = s.value(QStringLiteral("updateCheck/found")).toMap();
        m_updateDismissed = s.value(QStringLiteral("updateCheck/dismissed")).toString();
    }
}

void AppSettings::store()
{
    if (!g_persistent)
        return;
    QSettings s;
    s.setValue(QStringLiteral("recentFiles"), m_recent);
    s.setValue(QStringLiteral("appearance"), m_appearance);
    s.setValue(QStringLiteral("cliPath"), m_cliPath);
    s.setValue(QStringLiteral("lastFolder"), m_lastFolder);
    for (auto it = m_outputFolders.cbegin(); it != m_outputFolders.cend(); ++it)
        s.setValue(QStringLiteral("outputFolders/") + it.key(), it.value());
    s.setValue(QStringLiteral("target"), m_target);
}

void AppSettings::addRecent(const QString &path)
{
    const QString p = QFileInfo(path).absoluteFilePath();
    m_recent.removeAll(p);
    m_recent.prepend(p);
    while (m_recent.size() > 10)
        m_recent.removeLast();
    store();
    emit recentFilesChanged();
}

void AppSettings::removeRecent(const QString &path)
{
    if (m_recent.removeAll(path)) {
        store();
        emit recentFilesChanged();
    }
}

void AppSettings::clearRecent()
{
    m_recent.clear();
    store();
    emit recentFilesChanged();
}

void AppSettings::setAppearance(const QString &a)
{
    const QString v = (a == QLatin1String("light") || a == QLatin1String("dark")) ? a : QStringLiteral("system");
    if (v == m_appearance)
        return;
    m_appearance = v;
    store();
    apply();
}

static QPalette fusionPalette(bool dark)
{
    QPalette p;
    if (dark) {
        const QColor window(0x2b, 0x2b, 0x2e), base(0x1e, 0x1e, 0x20), text(0xe8, 0xe8, 0xea);
        p.setColor(QPalette::Window, window);
        p.setColor(QPalette::WindowText, text);
        p.setColor(QPalette::Base, base);
        p.setColor(QPalette::AlternateBase, QColor(0x26, 0x26, 0x29));
        p.setColor(QPalette::ToolTipBase, base);
        p.setColor(QPalette::ToolTipText, text);
        p.setColor(QPalette::PlaceholderText, QColor(0x8c, 0x8c, 0x92));
        p.setColor(QPalette::Text, text);
        p.setColor(QPalette::Button, QColor(0x35, 0x35, 0x39));
        p.setColor(QPalette::ButtonText, text);
        p.setColor(QPalette::BrightText, Qt::white);
        p.setColor(QPalette::Light, QColor(0x45, 0x45, 0x4a));
        p.setColor(QPalette::Midlight, QColor(0x3a, 0x3a, 0x3e));
        p.setColor(QPalette::Mid, QColor(0x25, 0x25, 0x28));
        p.setColor(QPalette::Dark, QColor(0x18, 0x18, 0x1a));
        p.setColor(QPalette::Shadow, Qt::black);
        p.setColor(QPalette::Highlight, QColor(0x3d, 0x7e, 0xd6));
        p.setColor(QPalette::HighlightedText, Qt::white);
        p.setColor(QPalette::Link, QColor(0x6c, 0xa8, 0xf0));
        p.setColor(QPalette::Disabled, QPalette::Text, QColor(0x70, 0x70, 0x76));
        p.setColor(QPalette::Disabled, QPalette::WindowText, QColor(0x70, 0x70, 0x76));
        p.setColor(QPalette::Disabled, QPalette::ButtonText, QColor(0x70, 0x70, 0x76));
    } else {
        const QColor window(0xef, 0xef, 0xf1), text(0x1c, 0x1c, 0x1e);
        p.setColor(QPalette::Window, window);
        p.setColor(QPalette::WindowText, text);
        p.setColor(QPalette::Base, Qt::white);
        p.setColor(QPalette::AlternateBase, QColor(0xf6, 0xf6, 0xf8));
        p.setColor(QPalette::Text, text);
        p.setColor(QPalette::Button, QColor(0xf4, 0xf4, 0xf6));
        p.setColor(QPalette::ButtonText, text);
        p.setColor(QPalette::PlaceholderText, QColor(0x7a, 0x7a, 0x80));
        p.setColor(QPalette::Highlight, QColor(0x2f, 0x6f, 0xd0));
        p.setColor(QPalette::HighlightedText, Qt::white);
        p.setColor(QPalette::Light, Qt::white);
        p.setColor(QPalette::Midlight, QColor(0xe3, 0xe3, 0xe6));
        p.setColor(QPalette::Mid, QColor(0xb8, 0xb8, 0xbe));
        p.setColor(QPalette::Dark, QColor(0x9c, 0x9c, 0xa2));
        p.setColor(QPalette::Link, QColor(0x1f, 0x5f, 0xc0));
    }
    return p;
}

void AppSettings::apply()
{
    QStyleHints *hints = QGuiApplication::styleHints();
    Qt::ColorScheme want = Qt::ColorScheme::Unknown;
    if (m_appearance == QLatin1String("light"))
        want = Qt::ColorScheme::Light;
    else if (m_appearance == QLatin1String("dark"))
        want = Qt::ColorScheme::Dark;
    // A style with its own theme switch (WinUI3Style reads the Windows app setting itself, whatever the colour
    // scheme says) gets the appearance first, so that it already paints in it when the scheme change arrives.
    if (m_style) {
        const QMetaObject *mo = m_style->metaObject();
        const QMetaProperty mode = mo->property(mo->indexOfProperty("themeMode"));
        const char *key = want == Qt::ColorScheme::Light ? "Light" : want == Qt::ColorScheme::Dark ? "Dark" : "System";
        const int value = mode.isEnumType() ? mode.enumerator().keyToValue(key) : -1;
        if (value >= 0)
            mode.write(m_style, value);
    }
    if (want == Qt::ColorScheme::Unknown)
        hints->unsetColorScheme();
    else
        hints->setColorScheme(want);
    // Where the platform cannot switch (no platform theme, as in a bare X session), Fusion gets our palette.
    // With "system" and an unknown scheme the app stays light (Fusion's default).
    const bool followed = want == Qt::ColorScheme::Unknown || hints->colorScheme() == want;
    // Never over a high-contrast palette: the system's contrast colours win over the appearance setting.
    const bool contrast = hints->accessibility()->contrastPreference() == Qt::ContrastPreference::HighContrast;
    if (!followed && !contrast && m_styleName.compare(QLatin1String("fusion"), Qt::CaseInsensitive) == 0) {
        QGuiApplication::setPalette(fusionPalette(want == Qt::ColorScheme::Dark));
        m_ownPalette = true;
    } else if (m_ownPalette) {
        QGuiApplication::setPalette(m_platformPalette);
        m_ownPalette = false;
    }
    emit appearanceChanged();
}

bool AppSettings::dark() const
{
    const Qt::ColorScheme s = QGuiApplication::styleHints()->colorScheme();
    if (m_ownPalette)
        return m_appearance == QLatin1String("dark");
    if (s != Qt::ColorScheme::Unknown)
        return s == Qt::ColorScheme::Dark;
    return QGuiApplication::palette().color(QPalette::Window).lightness() < 128;
}

void AppSettings::setCliPath(const QString &p)
{
    if (p == m_cliPath)
        return;
    m_cliPath = p;
    store();
    emit cliPathChanged();
}

void AppSettings::setLastFolder(const QString &f)
{
    if (f == m_lastFolder)
        return;
    m_lastFolder = f;
    store();
    emit lastFolderChanged();
}

QString AppSettings::chooseFolder(const QString &remembered, const QString &appDir, const QString &downloads)
{
    auto inside = [](const QString &folder, const QString &root) {
        if (root.isEmpty())
            return false;
        const QString f = QDir::cleanPath(QFileInfo(folder).absoluteFilePath());
        const QString r = QDir::cleanPath(QFileInfo(root).absoluteFilePath());
#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
        const Qt::CaseSensitivity cs = Qt::CaseInsensitive;
#else
        const Qt::CaseSensitivity cs = Qt::CaseSensitive;
#endif
        return f.compare(r, cs) == 0 || f.startsWith(r.endsWith(u'/') ? r : r + u'/', cs);
    };
    if (!remembered.isEmpty() && QFileInfo(remembered).isDir() && !inside(remembered, appDir))
        return QDir::cleanPath(QFileInfo(remembered).absoluteFilePath());
    if (!downloads.isEmpty() && QFileInfo(downloads).isDir())
        return downloads;
    return QDir::homePath();
}

QString AppSettings::startFolder(const QString &dialog, const QString &preferred) const
{
    const QString remembered = !preferred.isEmpty() ? preferred
        : dialog == QLatin1String("open") ? m_lastFolder : m_outputFolders.value(dialog).toString();
    return chooseFolder(remembered, QCoreApplication::applicationDirPath(),
                        QStandardPaths::writableLocation(QStandardPaths::DownloadLocation));
}

void AppSettings::setOutputFolder(const QString &dialog, const QString &folder)
{
    if (m_outputFolders.value(dialog).toString() == folder)
        return;
    m_outputFolders.insert(dialog, folder);
    store();
}

QString AppSettings::platform() const
{
#if defined(Q_OS_MACOS)
    return QStringLiteral("macos");
#elif defined(Q_OS_WIN)
    return QStringLiteral("windows");
#else
    return QStringLiteral("linux");
#endif
}

void AppSettings::setStyleName(const QString &name, QObject *style)
{
    m_styleName = name;
    m_style = style;
}

QString AppSettings::version() const
{
    return QStringLiteral(YAKBD_GUI_VERSION);
}

QString AppSettings::toLocalFile(const QUrl &url) const
{
    return url.isLocalFile() ? url.toLocalFile() : url.toString();
}

QUrl AppSettings::fromLocalFile(const QString &path) const
{
    return QUrl::fromLocalFile(path);
}

QString AppSettings::folderOf(const QString &path) const
{
    return QFileInfo(path).absolutePath();
}

QString AppSettings::fileName(const QString &path) const
{
    return QFileInfo(path).fileName();
}

QString AppSettings::nativePath(const QString &path) const
{
    return QDir::toNativeSeparators(path);
}

} // namespace kbl

namespace kbl {

void AppSettings::setTarget(const QString &t)
{
    if (t.isEmpty() || t == m_target)
        return;
    m_target = t;
    store();
    emit targetChanged();
}

} // namespace kbl

namespace kbl {

// Each of these is written on its own, not by store(): checkForUpdates must stay unset in the user's settings until
// the person changes it, so that a default in the platform's system settings (QSettings' fallback) applies.
static void storeOne(const QString &key, const QVariant &value)
{
    if (g_persistent)
        QSettings().setValue(key, value);
}

void AppSettings::setCheckUpdates(bool on)
{
    if (on == m_checkUpdates)
        return;
    m_checkUpdates = on;
    storeOne(QStringLiteral("checkForUpdates"), on);
    emit checkUpdatesChanged();
}

void AppSettings::setShowAllKeys(bool on)
{
    if (on == m_showAllKeys)
        return;
    m_showAllKeys = on;
    storeOne(QStringLiteral("keyboard/showAllKeys"), on);
    emit showAllKeysChanged();
}

void AppSettings::addPickerRecent(const QString &codePoint)
{
    m_pickerRecent.removeAll(codePoint);
    m_pickerRecent.prepend(codePoint);
    while (m_pickerRecent.size() > 24)
        m_pickerRecent.removeLast();
    storeOne(QStringLiteral("picker/recent"), m_pickerRecent);
}

void AppSettings::setPickerGeometry(const QRect &r)
{
    if (r == m_pickerGeometry)
        return;
    m_pickerGeometry = r;
    storeOne(QStringLiteral("picker/geometry"), r);
}

void AppSettings::setProblemsHeight(int h)
{
    if (h == m_problemsHeight)
        return;
    m_problemsHeight = h;
    storeOne(QStringLiteral("problems/height"), h);
}

void AppSettings::setUpdateCheckedAt(const QDateTime &t)
{
    m_updateCheckedAt = t;
    storeOne(QStringLiteral("updateCheck/checkedAt"), t);
}

void AppSettings::setUpdateFound(const QVariantMap &found)
{
    m_updateFound = found;
    storeOne(QStringLiteral("updateCheck/found"), found);
}

void AppSettings::setUpdateDismissed(const QString &v)
{
    m_updateDismissed = v;
    storeOne(QStringLiteral("updateCheck/dismissed"), v);
}

} // namespace kbl
