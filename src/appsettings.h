// User preferences: recent files, appearance, the CLI's location, the update check.
#pragma once

#include <QDateTime>
#include <QObject>
#include <QPalette>
#include <QPointer>
#include <QRect>
#include <QStringList>
#include <QUrl>
#include <QVariantMap>

namespace kbl {

class AppSettings : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QStringList recentFiles READ recentFiles NOTIFY recentFilesChanged)
    Q_PROPERTY(QString appearance READ appearance WRITE setAppearance NOTIFY appearanceChanged)
    Q_PROPERTY(bool dark READ dark NOTIFY appearanceChanged)
    Q_PROPERTY(QString cliPath READ cliPath WRITE setCliPath NOTIFY cliPathChanged)
    Q_PROPERTY(QString lastFolder READ lastFolder WRITE setLastFolder NOTIFY lastFolderChanged)
    // The target the editor validates and builds for (a yakbd -target name).
    Q_PROPERTY(QString target READ target WRITE setTarget NOTIFY targetChanged)
    // Preferences › "Check for updates automatically" (default on; a packager or administrator sets another default
    // in the platform settings: it is written to the user's settings only when the person changes it).
    Q_PROPERTY(bool checkUpdates READ checkUpdates WRITE setCheckUpdates NOTIFY checkUpdatesChanged)
    // The Keyboard page shows every key of a full-size keyboard, also those the layout does not use yet.
    Q_PROPERTY(bool showAllKeys READ showAllKeys WRITE setShowAllKeys NOTIFY showAllKeysChanged)
    Q_PROPERTY(QString platform READ platform CONSTANT)
    Q_PROPERTY(QString style READ style)
    Q_PROPERTY(QString version READ version CONSTANT)
    Q_PROPERTY(QString qtVersion READ qtVersion CONSTANT)

public:
    explicit AppSettings(QObject *parent = nullptr);

    QStringList recentFiles() const { return m_recent; }
    Q_INVOKABLE void addRecent(const QString &path);
    Q_INVOKABLE void removeRecent(const QString &path);
    Q_INVOKABLE void clearRecent();

    QString appearance() const { return m_appearance; }
    void setAppearance(const QString &a); // "system", "light", "dark"
    bool dark() const;
    // Applies the appearance to the application (colour scheme, or a palette where the platform has none).
    void apply();

    QString cliPath() const { return m_cliPath; }
    void setCliPath(const QString &p);
    QString lastFolder() const { return m_lastFolder; }
    void setLastFolder(const QString &f);
    // Where a file dialog starts. dialog: "open" (Open, the folder of the last file opened or saved), or an output
    // dialog ("saveAs", "build", "installer"), each with its own last folder. Without one, or when it is gone or
    // inside the application's folder (the working directory of a shortcut), the Downloads folder.
    // preferred (the open document's folder for Save As) goes before the remembered one.
    QString startFolder(const QString &dialog, const QString &preferred = {}) const;
    // Remembers the folder an output dialog wrote into.
    void setOutputFolder(const QString &dialog, const QString &folder);
    // startFolder's rule, testable: remembered if it exists and is not appDir or below it, else downloads, else home.
    static QString chooseFolder(const QString &remembered, const QString &appDir, const QString &downloads);
    QString target() const { return m_target; }
    void setTarget(const QString &t);

    bool checkUpdates() const { return m_checkUpdates; }
    void setCheckUpdates(bool on);
    bool showAllKeys() const { return m_showAllKeys; }
    void setShowAllKeys(bool on);
    // The character picker: recent picks ("U+0060", newest first, at most 24) and its window geometry (no frame).
    QStringList pickerRecent() const { return m_pickerRecent; }
    void addPickerRecent(const QString &codePoint);
    QRect pickerGeometry() const { return m_pickerGeometry; }
    void setPickerGeometry(const QRect &r);
    // The height the person dragged the Problems panel to (pixels, 0: the panel's own default).
    int problemsHeight() const { return m_problemsHeight; }
    void setProblemsHeight(int h);
    // The update check's memory (updatecheck.h): the time of the last check, what it found ({current, latest,
    // newer}) and the newer version the person dismissed.
    QDateTime updateCheckedAt() const { return m_updateCheckedAt; }
    void setUpdateCheckedAt(const QDateTime &t);
    QVariantMap updateFound() const { return m_updateFound; }
    void setUpdateFound(const QVariantMap &found);
    QString updateDismissed() const { return m_updateDismissed; }
    void setUpdateDismissed(const QString &v);

    QString platform() const;
    // The active widget style: its name (QStyle::name(), lower case: "fusion") and the style object. main.cpp hands
    // them over before apply(), which gives Fusion our own palette where the platform cannot switch the colour
    // scheme, and tells a style with a light/dark switch of its own (an enum property "themeMode" with the keys
    // System, Light, Dark, as WinUI3Style has) the appearance: such a style does not follow the colour scheme.
    QString style() const { return m_styleName; }
    void setStyleName(const QString &name, QObject *style = nullptr);
    QString version() const;
    QString qtVersion() const { return QString::fromLatin1(qVersion()); }

    Q_INVOKABLE QString toLocalFile(const QUrl &url) const;
    Q_INVOKABLE QUrl fromLocalFile(const QString &path) const;
    Q_INVOKABLE QString folderOf(const QString &path) const;
    Q_INVOKABLE QString fileName(const QString &path) const;
    Q_INVOKABLE QString nativePath(const QString &path) const;

    static void setPersistent(bool p); // tests turn persistence off

signals:
    void recentFilesChanged();
    void appearanceChanged();
    void cliPathChanged();
    void lastFolderChanged();
    void targetChanged();
    void checkUpdatesChanged();
    void showAllKeysChanged();

private:
    void store();
    QStringList m_recent;
    QString m_appearance = QStringLiteral("system");
    QString m_cliPath;
    QString m_lastFolder;
    QVariantMap m_outputFolders; // dialog -> folder
    QString m_target = QStringLiteral("windows");
    bool m_checkUpdates = true;
    bool m_showAllKeys = false;
    QStringList m_pickerRecent;
    QRect m_pickerGeometry;
    int m_problemsHeight = 0;
    QDateTime m_updateCheckedAt;
    QVariantMap m_updateFound;
    QString m_updateDismissed;
    QString m_styleName;
    QPointer<QObject> m_style;
    QPalette m_platformPalette;
    bool m_ownPalette = false;
};

} // namespace kbl
