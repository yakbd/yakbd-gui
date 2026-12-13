// Shared look helpers for the widgets: text roles scaled from the application font, so no page picks its own sizes.
#pragma once

#include <QApplication>
#include <QFont>
#include <QLabel>
#include <QPainter>
#include <QScrollArea>
#include <QScrollBar>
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
// its text with 12 px on either side (SelectorBarItemPadding 12,10,12,7) and has no minimum width. The text is
// measured in the font the tab is drawn with: the bar's own font, set on the bar (WinUI3Style draws labels of a bar
// without an explicit font smaller than the font it reports, which left the longer tabs wider than their text), in
// DemiBold for the selected tab where the style draws it so (WinUI3Style); Qt lays the bar out again when the
// selected tab's size changes. The last tab ends at the scroll buttons: on a resize QTabBar scrolls a tab that
// starts under the left tear indicator (WinUI3Style draws one) to just after it, which left a gap between the last
// tab and the buttons when the window grew; a second pass lines it up with the buttons (tst_keyboard).
class SelectorTabs : public QTabBar
{
public:
    explicit SelectorTabs(QWidget *parent = nullptr) : QTabBar(parent)
    {
        QFont f = font();
        f.setWeight(f.weight()); // marks the font as the bar's own
        setFont(f);
    }
    static constexpr int Padding = 12;

    // The font tab index is drawn with.
    QFont labelFont(int index) const
    {
        QFont f = font();
        static const bool boldSelected = QApplication::style()->name().compare(QLatin1String("winui3"), Qt::CaseInsensitive) == 0;
        if (boldSelected && index == currentIndex())
            f.setWeight(QFont::DemiBold);
        return f;
    }

protected:
    QSize tabSizeHint(int index) const override
    {
        QSize s = QTabBar::tabSizeHint(index);
        s.setWidth(QFontMetrics(labelFont(index)).horizontalAdvance(tabText(index)) + 2 * Padding);
        return s;
    }
    QSize minimumTabSizeHint(int index) const override { return tabSizeHint(index); }
    void resizeEvent(QResizeEvent *event) override
    {
        QTabBar::resizeEvent(event);
        QTabBar::resizeEvent(event);
    }
};

// The width a side panel's scroll area (vertical only, Qt::ScrollBarAlwaysOff across) needs so that nothing in it is
// cut off at the right: its widget's minimum width, the vertical scroll bar and the frame. A panel returns it from
// minimumSizeHint(), and whatever sizes the panel (a splitter, KeyboardPage) keeps it at least that wide.
inline int scrollAreaMinimumWidth(const QScrollArea *area)
{
    const QWidget *w = area->widget();
    return (w ? w->minimumSizeHint().width() : 0) + area->verticalScrollBar()->sizeHint().width()
         + 2 * area->frameWidth();
}

} // namespace kbl::ui
