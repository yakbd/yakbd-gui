// Every question the window asks a person (file and folder choices, unsaved changes, errors) goes through one
// Asker. The real one opens the platform's dialogs without blocking (open(), never exec()), so an unattended run
// never hangs; tests install one with canned answers, since QTest cannot drive native dialogs.
#pragma once

#include <QString>
#include <QStringList>
#include <functional>

class QWidget;

namespace kbl {

class Asker
{
public:
    enum class Unsaved { Save, Discard, Cancel };
    using PathDone = std::function<void(const QString &path)>; // an empty path: cancelled

    virtual ~Asker() = default;
    // "Do you want to save the changes to NAME?"
    virtual void unsaved(QWidget *parent, const QString &name, std::function<void(Unsaved)> done) = 0;
    virtual void openFile(QWidget *parent, const QString &title, const QString &folder, const QStringList &filters,
                          PathDone done) = 0;
    // suggested: the full path the dialog starts with (its folder and file name); defaultSuffix without the dot.
    virtual void saveFile(QWidget *parent, const QString &title, const QString &suggested, const QStringList &filters,
                          const QString &defaultSuffix, PathDone done) = 0;
    virtual void folder(QWidget *parent, const QString &title, const QString &start, PathDone done) = 0;
    virtual void error(QWidget *parent, const QString &text) = 0;
};

// The platform's dialogs (QFileDialog, QMessageBox), window-modal and non-blocking.
class DialogAsker : public Asker
{
public:
    void unsaved(QWidget *parent, const QString &name, std::function<void(Unsaved)> done) override;
    void openFile(QWidget *parent, const QString &title, const QString &folder, const QStringList &filters,
                  PathDone done) override;
    void saveFile(QWidget *parent, const QString &title, const QString &suggested, const QStringList &filters,
                  const QString &defaultSuffix, PathDone done) override;
    void folder(QWidget *parent, const QString &title, const QString &start, PathDone done) override;
    void error(QWidget *parent, const QString &text) override;
};

} // namespace kbl
