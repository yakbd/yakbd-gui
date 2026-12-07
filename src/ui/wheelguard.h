// The mouse wheel never changes a value: over a dropdown, spin box, slider or tab bar it scrolls what is under it.
#pragma once

class QCoreApplication;
class QObject;

namespace kbl::ui {

// True for the widgets whose value the wheel would change: QComboBox (editable too), QAbstractSpinBox, QAbstractSlider
// except scroll bars, QTabBar. Their popups (a dropdown's open list) are other widgets and scroll as usual.
bool wheelChangesValue(const QObject *object);

// Installs one application event filter (once per application) that hands a wheel event aimed at such a widget on
// to its parent, as if the widget were not there, so the page or scroll area under the cursor scrolls. main.cpp
// calls it; widget tests call it themselves.
void installWheelGuard(QCoreApplication *app);

} // namespace kbl::ui
