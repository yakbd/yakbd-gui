// The bar above the window's content that shows what the update check found (updatecheck.h): a newer editor with
// Download and install and Dismiss; while it downloads, its progress with Cancel; then Install now (or Start the new
// version) and Show in folder, or why it failed with Open release page; or the answer to Help › Check for Updates…
// ("up to date", or why the check failed) with Close. Not modal; hidden while there is nothing to say.
#pragma once

#include <QFrame>

class QLabel;
class QProgressBar;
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
    void syncProgress();

    UpdateCheck *m_check;
    QWidget *m_iconSlot; // where the info icon is painted (the layout mirrors it right to left)
    QLabel *m_text;
    QProgressBar *m_progress;
    QPushButton *m_download; // Download and install (Download where the editor does not download)
    QPushButton *m_install;  // Install now / Start the new version
    QPushButton *m_folder;   // Show in folder
    QPushButton *m_page;     // Open release page
    QPushButton *m_cancel;   // Cancel the download
    QPushButton *m_dismiss;  // Dismiss / Close
};

} // namespace kbl
