// Per-OS look: the widget style the editor asks for, and the Windows window chrome (QWindowKit title bar, Mica).
#pragma once

#include <QString>
#include <QStringList>

class QMainWindow;
class QMenuBar;

namespace kbl::ui {

// The style key the editor asks for on an OS ("windows", "macos", "linux") from the keys QStyleFactory offers:
// Windows "winui3" (the WinUI3Style plugin in plugins/styles), else Qt's "windows11"; none elsewhere (Qt picks
// "macos" itself, the platform theme picks on Linux). Empty = leave the style as Qt chose it. With high contrast on
// Windows: "fusion" (WinUI3Style has no high-contrast drawing; Fusion paints with the system's contrast colours).
QString preferredStyle(const QString &os, const QStringList &available, bool highContrast = false);
// True when the system asks for high contrast (Windows contrast themes; Qt 6.10+).
bool highContrast();

// Sets preferredStyle() for this OS unless the command line (-style) or QT_STYLE_OVERRIDE names a style.
// Call after the QApplication exists; styleGiven = "-style" was among the arguments (Qt removes it).
// Returns true when it changed the style. Call it again when the contrast preference changes.
bool applyPreferredStyle(bool styleGiven);
// Qt's own menu animation (the Windows "fade or slide menus" setting) only where the active style does not animate
// menus itself: WinUI3Style (property "motionEffects") fades and slides a menu in, and two animations writing the
// same window opacity make a menu blink while it opens. applyPreferredStyle() calls it.
void syncMenuEffect();
// True when argv holds -style / -style=... / --style (check before QApplication removes it).
bool styleArgument(int argc, char **argv);

// Windows: replaces the system title bar with the editor's own (TitleBar holding menus), through QWindowKit, and
// asks for Mica. Returns false elsewhere (and on Windows when QWindowKit is not built in): the caller then sets
// menus as the window's ordinary menu bar. After a true return the window property "yakbdMica" says whether DWM
// accepted Mica (it still draws a plain colour without GPU composition or with transparency effects off).
bool installWindowChrome(QMainWindow *window, QMenuBar *menus);

} // namespace kbl::ui
