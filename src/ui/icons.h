// Icons: Fluent System Icons (MIT, resources/icons/fluent/) drawn in the palette's text colour at paint time, so
// they follow light and dark appearance and high contrast. On Linux and macOS a standard action takes the desktop's
// theme icon when the desktop has one.
#pragma once

#include <QColor>
#include <QIcon>
#include <QPixmap>
#include <QString>

class QWidget;

namespace kbl::ui {

// The icon named by its Fluent file name without ".svg" ("keyboard_20_regular").
QIcon icon(const QString &name);
// The SVG drawn in one colour at size x dpr device pixels (the pixmap's device pixel ratio is dpr).
QPixmap tintedPixmap(const QString &name, const QSize &size, const QColor &color, qreal dpr);
// The icon of a navigation page, by page key; empty for an unknown key.
QString pageIconName(const QString &pageKey);
// Gives the window's actions their icons, found by objectName (newAction, openAction, ...).
void setActionIcons(QWidget *window);

} // namespace kbl::ui
