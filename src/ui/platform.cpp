#include "platform.h"

#include <QAccessibilityHints>
#include <QApplication>
#include <QStyle>
#include <QStyleFactory>
#include <QStyleHints>

namespace kbl::ui {

QString preferredStyle(const QString &os, const QStringList &available, bool highContrast)
{
    if (os != QLatin1String("windows"))
        return {};
    if (highContrast)
        return QStringLiteral("fusion");
    for (const QString &key : {QStringLiteral("winui3"), QStringLiteral("windows11")})
        if (available.contains(key, Qt::CaseInsensitive))
            return key;
    return {};
}

bool styleArgument(int argc, char **argv)
{
    for (int i = 1; i < argc; ++i)
        if (qstrcmp(argv[i], "-style") == 0 || qstrcmp(argv[i], "--style") == 0 || qstrncmp(argv[i], "-style=", 7) == 0
            || qstrncmp(argv[i], "--style=", 8) == 0)
            return true;
    return false;
}

bool highContrast()
{
    return QGuiApplication::styleHints()->accessibility()->contrastPreference() == Qt::ContrastPreference::HighContrast;
}

void syncMenuEffect()
{
    static const bool systemEffect = QApplication::isEffectEnabled(Qt::UI_AnimateMenu);
    QApplication::setEffectEnabled(Qt::UI_AnimateMenu,
                                   systemEffect && !QApplication::style()->property("motionEffects").toBool());
}

static bool setPreferredStyle(bool styleGiven)
{
    if (styleGiven || qEnvironmentVariableIsSet("QT_STYLE_OVERRIDE"))
        return false;
#ifdef Q_OS_WIN
    const QString os = QStringLiteral("windows");
#else
    const QString os = QString();
#endif
    const QString key = preferredStyle(os, QStyleFactory::keys(), highContrast());
    if (key.isEmpty() || key.compare(QApplication::style()->name(), Qt::CaseInsensitive) == 0)
        return false;
    QApplication::setStyle(key);
    return true;
}

bool applyPreferredStyle(bool styleGiven)
{
    const bool changed = setPreferredStyle(styleGiven);
    syncMenuEffect();
    return changed;
}

#ifndef YAKBD_QWINDOWKIT
bool installWindowChrome(QMainWindow *, QMenuBar *)
{
    return false;
}
#endif

} // namespace kbl::ui
