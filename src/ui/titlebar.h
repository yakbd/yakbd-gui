// The window's own title bar (Windows, where QWindowKit removes the system one): app icon, the menu bar, the
// document title, Minimize / Maximize (Restore) / Close. Plain widgets, built on every OS so tests can check it;
// only Windows installs it (platform_win.cpp hands its parts to QWindowKit as the system buttons).
#pragma once

#include <QAbstractButton>
#include <QWidget>

class QLabel;
class QMenuBar;

namespace kbl::ui {

// A caption button: flat, hover and press backgrounds from the palette; Close turns red on hover as on Windows.
class CaptionButton : public QAbstractButton
{
    Q_OBJECT

public:
    CaptionButton(const QString &iconName, bool close, QWidget *parent);
    void setIconName(const QString &name);
    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent *) override;
    void enterEvent(QEnterEvent *) override;
    void leaveEvent(QEvent *) override;

private:
    QString m_iconName;
    bool m_close;
    bool m_hover = false;
};

class TitleBar : public QWidget
{
    Q_OBJECT

public:
    TitleBar(QWidget *window, QMenuBar *menus);

    QLabel *iconLabel() const { return m_icon; }
    QMenuBar *menus() const { return m_menus; }
    QLabel *titleLabel() const { return m_title; }
    CaptionButton *minimizeButton() const { return m_min; }
    CaptionButton *maximizeButton() const { return m_max; }
    CaptionButton *closeButton() const { return m_close; }

    // The window title as the system shows it: "[*]" becomes "*" when the window is modified, else nothing.
    static QString displayTitle(const QWidget *window);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void sync();

    QWidget *m_window;
    QLabel *m_icon;
    QMenuBar *m_menus;
    QLabel *m_title;
    CaptionButton *m_min;
    CaptionButton *m_max;
    CaptionButton *m_close;
};

} // namespace kbl::ui
