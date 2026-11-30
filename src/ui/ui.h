// Shared look helpers for the widgets: text roles scaled from the application font, so no page picks its own sizes.
#pragma once

#include <QApplication>
#include <QFont>
#include <QLabel>
#include <QPainter>
#include <QStatusBar>
#include <QStyle>
#include <QStyleOption>
#include <QTabBar>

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

// A row of tabs that picks what the page below shows (layers, layer sets), sized like WinUI's SelectorBar: a tab is
// its text with 12 px on either side (SelectorBarItemPadding 12,10,12,7) and has no minimum width. A style that gives
// more keeps no more than that (WinUI3Style gives TabView's 100 px minimum); one that gives less keeps its own. The
// text is measured in DemiBold, the selected tab's weight, so selecting a tab never elides it.
class SelectorTabs : public QTabBar
{
public:
    using QTabBar::QTabBar;
    static constexpr int Padding = 12;

protected:
    QSize tabSizeHint(int index) const override
    {
        QSize s = QTabBar::tabSizeHint(index);
        QFont bold = font();
        bold.setWeight(QFont::DemiBold);
        s.setWidth(qMin(s.width(), QFontMetrics(bold).horizontalAdvance(tabText(index)) + 2 * Padding));
        return s;
    }
    QSize minimumTabSizeHint(int index) const override { return tabSizeHint(index); }
};

} // namespace kbl::ui
