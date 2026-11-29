// User preferences: recent files, appearance, the CLI's location.
#pragma once

#include <QObject>
#include <QPalette>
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
    // The runtime each target that builds on a prebuilt YAKBD runtime uses (`yakbd compile -runtime`), by target name.
    Q_PROPERTY(QVariantMap runtimes READ runtimes NOTIFY runtimesChanged)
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
    QString target() const { return m_target; }
    void setTarget(const QString &t);
    QVariantMap runtimes() const { return m_runtimes; }
    Q_INVOKABLE QString runtimeFor(const QString &target) const { return m_runtimes.value(target).toString(); }
    Q_INVOKABLE void setRuntime(const QString &target, const QString &path);

    QString platform() const;
    // The active widget style's name (QStyle::name(), lower case: "fusion"); main.cpp hands it over before apply(),
    // which gives Fusion our own palette where the platform cannot switch the colour scheme.
    QString style() const { return m_styleName; }
    void setStyleName(const QString &name);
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
    void runtimesChanged();

private:
    void store();
    QStringList m_recent;
    QString m_appearance = QStringLiteral("system");
    QString m_cliPath;
    QString m_lastFolder;
    QString m_target = QStringLiteral("windows");
    QVariantMap m_runtimes;
    QString m_styleName;
    QPalette m_platformPalette;
    bool m_ownPalette = false;
};

} // namespace kbl
