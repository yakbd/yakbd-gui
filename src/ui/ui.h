// Shared look helpers for the widgets: text roles scaled from the application font, so no page picks its own sizes.
#pragma once

#include <QApplication>
#include <QFont>

namespace kbl::ui {

enum TextRole { Title, Subtitle, Body, Caption };

inline QFont font(TextRole role)
{
    QFont f = QApplication::font();
    const qreal base = f.pointSizeF() > 0 ? f.pointSizeF() : 10;
    switch (role) {
    case Title:
        f.setPointSizeF(base * 1.6);
        f.setWeight(QFont::DemiBold);
        break;
    case Subtitle:
        f.setWeight(QFont::DemiBold);
        break;
    case Body:
        break;
    case Caption:
        f.setPointSizeF(base * 0.9);
        break;
    }
    return f;
}

} // namespace kbl::ui
