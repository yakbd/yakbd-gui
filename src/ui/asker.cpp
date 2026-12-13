#include "asker.h"

#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QGuiApplication>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QVBoxLayout>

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

void DialogAsker::choose(QWidget *parent, const QString &title, const QString &text, const QList<Choice> &items,
                         const QString &acceptText, std::function<void(const QString &key)> done)
{
    // A list of the items, each its name over its line, with acceptText and Cancel; a double click accepts.
    auto *d = new QDialog(parent);
    d->setObjectName(QStringLiteral("chooseDialog"));
    d->setWindowTitle(title);
    d->setAttribute(Qt::WA_DeleteOnClose);
    auto *v = new QVBoxLayout(d);
    auto *label = new QLabel(text, d);
    label->setWordWrap(true);
    v->addWidget(label);
    auto *list = new QListWidget(d);
    list->setObjectName(QStringLiteral("chooseList"));
    list->setAccessibleName(title);
    list->setWordWrap(true);
    list->setTextElideMode(Qt::ElideNone);
    list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    for (const Choice &c : items) {
        auto *item = new QListWidgetItem(c.detail.isEmpty() ? c.label : c.label + QLatin1Char('\n') + c.detail, list);
        item->setData(Qt::UserRole, c.key);
        item->setData(Qt::AccessibleTextRole, c.label);
        item->setData(Qt::AccessibleDescriptionRole, c.detail);
    }
    list->setCurrentRow(0);
    label->setBuddy(list);
    v->addWidget(list, 1);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, d);
    QPushButton *ok = buttons->addButton(acceptText, QDialogButtonBox::AcceptRole);
    ok->setDefault(true);
    ok->setEnabled(!items.isEmpty());
    QObject::connect(buttons, &QDialogButtonBox::accepted, d, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, d, &QDialog::reject);
    QObject::connect(list, &QListWidget::itemActivated, d, &QDialog::accept);
    v->addWidget(buttons);
    d->resize(qMax(d->sizeHint().width(), 460), 420);
    QObject::connect(d, &QDialog::finished, d, [list, done](int result) {
        QListWidgetItem *item = list->currentItem();
        done(result == QDialog::Accepted && item ? item->data(Qt::UserRole).toString() : QString());
    });
    d->open();
}

void DialogAsker::confirm(QWidget *parent, const QString &title, const QString &text, const QString &acceptText,
                          std::function<void(bool)> done)
{
    auto *box = new QMessageBox(QMessageBox::Question, title, text, QMessageBox::Cancel, parent);
    box->setObjectName(QStringLiteral("confirmBox"));
    QPushButton *yes = box->addButton(acceptText, QMessageBox::AcceptRole);
    box->setDefaultButton(QMessageBox::Cancel);
    box->setAttribute(Qt::WA_DeleteOnClose);
    QObject::connect(box, &QMessageBox::finished, box, [box, yes, done](int) { done(box->clickedButton() == yes); });
    box->open();
}

} // namespace kbl
