// Every question the window asks a person (file and folder choices, unsaved changes, errors, picks from a list,
// confirmations) goes through one Asker. The real one opens the platform's dialogs without blocking (open(), never
// exec()), so an unattended run never hangs; tests install one with canned answers, since QTest cannot drive native
// dialogs.
#pragma once

#include <QList>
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

    // One item of choose(): its key (what done gets), its name, and one line under it.
    struct Choice {
        QString key;
        QString label;
        QString detail;
    };
    // Picks one of items (acceptText on the button); done gets its key, or "" when cancelled. Not overridden: cancels.
    virtual void choose(QWidget *parent, const QString &title, const QString &text, const QList<Choice> &items,
                        const QString &acceptText, std::function<void(const QString &key)> done)
    {
        Q_UNUSED(parent) Q_UNUSED(title) Q_UNUSED(text) Q_UNUSED(items) Q_UNUSED(acceptText)
        done({});
    }
    // Asks before an action (acceptText on its button; Cancel the default); done(true) to go on. Not overridden: no.
    virtual void confirm(QWidget *parent, const QString &title, const QString &text, const QString &acceptText,
                         std::function<void(bool)> done)
    {
        Q_UNUSED(parent) Q_UNUSED(title) Q_UNUSED(text) Q_UNUSED(acceptText)
        done(false);
    }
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
    void choose(QWidget *parent, const QString &title, const QString &text, const QList<Choice> &items,
                const QString &acceptText, std::function<void(const QString &key)> done) override;
    void confirm(QWidget *parent, const QString &title, const QString &text, const QString &acceptText,
                 std::function<void(bool)> done) override;
};

} // namespace kbl
