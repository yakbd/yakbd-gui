// The bar above the window's content that shows what the update check found (updatecheck.h): a newer editor with
// Download (opens the release page in the browser) and Dismiss, or the answer to Help › Check for Updates… ("up to
// date", or why the check failed) with Close. Not modal; hidden while there is nothing to say.
#pragma once

#include <QFrame>

class QLabel;
class QPushButton;

namespace kbl {

class UpdateCheck;

class UpdateBar : public QFrame
{
    Q_OBJECT

public:
    explicit UpdateBar(UpdateCheck *check, QWidget *parent = nullptr);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    void sync();

    UpdateCheck *m_check;
    QWidget *m_iconSlot; // where the info icon is painted (the layout mirrors it right to left)
    QLabel *m_text;
    QPushButton *m_download;
    QPushButton *m_dismiss;
};

} // namespace kbl
