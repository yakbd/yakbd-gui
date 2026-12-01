#include "asker.h"

#include <QFileDialog>
#include <QFileInfo>
#include <QGuiApplication>
#include <QMessageBox>
#include <QPushButton>

namespace kbl {

namespace {

// Opens a file dialog and calls done once with the chosen path, or an empty one when it was cancelled.
void runFileDialog(QFileDialog *d, Asker::PathDone done)
{
    d->setAttribute(Qt::WA_DeleteOnClose);
    QObject::connect(d, &QDialog::finished, d, [d, done](int result) {
        const QStringList chosen = d->selectedFiles();
        done(result == QDialog::Accepted && !chosen.isEmpty() ? chosen.first() : QString());
    });
    d->open();
}

} // namespace

void DialogAsker::unsaved(QWidget *parent, const QString &name, std::function<void(Unsaved)> done)
{
    auto *box = new QMessageBox(QMessageBox::Warning, QGuiApplication::applicationDisplayName(),
                                QObject::tr("Do you want to save the changes to “%1”?").arg(name),
                                QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, parent);
    box->setObjectName(QStringLiteral("unsavedBox"));
    box->setInformativeText(QObject::tr("Your changes are lost if you don’t save them."));
    box->setDefaultButton(QMessageBox::Save);
    box->setAttribute(Qt::WA_DeleteOnClose);
    QObject::connect(box, &QMessageBox::finished, box, [box, done](int) {
        const auto b = box->standardButton(box->clickedButton());
        done(b == QMessageBox::Save ? Unsaved::Save : b == QMessageBox::Discard ? Unsaved::Discard : Unsaved::Cancel);
    });
    box->open();
}

void DialogAsker::openFile(QWidget *parent, const QString &title, const QString &folder, const QStringList &filters,
                           PathDone done)
{
    auto *d = new QFileDialog(parent, title, folder);
    d->setObjectName(QStringLiteral("openDialog"));
    d->setFileMode(QFileDialog::ExistingFile);
    d->setAcceptMode(QFileDialog::AcceptOpen);
    d->setNameFilters(filters);
    runFileDialog(d, std::move(done));
}

void DialogAsker::saveFile(QWidget *parent, const QString &title, const QString &suggested, const QStringList &filters,
                           const QString &defaultSuffix, PathDone done)
{
    // The folder goes to the dialog itself: the native Windows dialog keeps only the file name of a selected path and
    // otherwise starts in the working directory (the application's folder when started from its shortcut).
    const QFileInfo info(suggested);
    auto *d = new QFileDialog(parent, title, info.isAbsolute() ? info.absolutePath() : QString());
    d->setFileMode(QFileDialog::AnyFile);
    d->setAcceptMode(QFileDialog::AcceptSave);
    d->setNameFilters(filters);
    d->setDefaultSuffix(defaultSuffix);
    if (!suggested.isEmpty())
        d->selectFile(info.isAbsolute() ? info.fileName() : suggested);
    runFileDialog(d, std::move(done));
}

void DialogAsker::folder(QWidget *parent, const QString &title, const QString &start, PathDone done)
{
    auto *d = new QFileDialog(parent, title, start);
    d->setFileMode(QFileDialog::Directory);
    d->setOption(QFileDialog::ShowDirsOnly);
    runFileDialog(d, std::move(done));
}

void DialogAsker::error(QWidget *parent, const QString &text)
{
    auto *box = new QMessageBox(QMessageBox::Warning, QGuiApplication::applicationDisplayName(), text,
                                QMessageBox::Ok, parent);
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->open();
}

} // namespace kbl
