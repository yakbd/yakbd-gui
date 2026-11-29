// Shared look helpers for the widgets: text roles scaled from the application font, so no page picks its own sizes.
#pragma once

#include <QApplication>
#include <QFont>
#include <QLabel>
#include <QPainter>
#include <QStatusBar>
#include <QStyle>
#include <QStyleOption>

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

// A one-line label that ends in "…" when it is narrower than its text (QLabel clips). The text, the accessible name
// and the size hint stay whole.
class ElidedLabel : public QLabel
{
public:
    using QLabel::QLabel;
    QSize minimumSizeHint() const override
    {
        QSize s = QLabel::minimumSizeHint();
        s.setWidth(fontMetrics().horizontalAdvance(QStringLiteral("M\u2026")) + contentsMargins().left()
                   + contentsMargins().right());
        return s;
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        const QRect r = contentsRect();
        const QString shown = fontMetrics().elidedText(text(), Qt::ElideRight, r.width());
        style()->drawItemText(&p, r, int(QStyle::visualAlignment(layoutDirection(), alignment())), palette(), isEnabled(),
                              shown, foregroundRole());
    }
};

// A status bar without the frames styles draw around each item (WinUI status text stands on the window as is).
class PlainStatusBar : public QStatusBar
{
public:
    using QStatusBar::QStatusBar;

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        QStyleOption opt;
        opt.initFrom(this);
        style()->drawPrimitive(QStyle::PE_PanelStatusBar, &opt, &p, this);
    }
};

} // namespace kbl::ui
