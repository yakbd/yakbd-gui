#include "platform.h"

#include <QApplication>
#include <QStyleFactory>

namespace kbl::ui {

QString preferredStyle(const QString &os, const QStringList &available)
{
    if (os != QLatin1String("windows"))
        return {};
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

void applyPreferredStyle(bool styleGiven)
{
    if (styleGiven || qEnvironmentVariableIsSet("QT_STYLE_OVERRIDE"))
        return;
#ifdef Q_OS_WIN
    const QString os = QStringLiteral("windows");
#else
    const QString os = QString();
#endif
    const QString key = preferredStyle(os, QStyleFactory::keys());
    if (!key.isEmpty())
        QApplication::setStyle(key);
}

#ifndef YAKBD_QWINDOWKIT
bool installWindowChrome(QMainWindow *, QMenuBar *)
{
    return false;
}
#endif

} // namespace kbl::ui
