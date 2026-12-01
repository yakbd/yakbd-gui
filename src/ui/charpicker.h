// The character picker: a small window of its own, not modal, that finds characters by Unicode name words, by code
// point (U+0060, 0x60, 60) or by the pasted character, and inserts the chosen one into the field it was opened for
// or the pick field that had the focus last (the selected key's Text or Code points, a touch key's Output, a dead
// key's characters). Code points fields get " U+XXXX" appended, text fields the character; the field then commits
// as after typing, so each insert is one undo step. Recent picks come first; size and place are remembered.
#pragma once

#include <QLineEdit>
#include <QPointer>
#include <QWidget>

class QAbstractItemModel;
class QHBoxLayout;
class QLabel;
class QPushButton;
class QToolButton;
class QTreeView;

namespace kbl {

class AppSettings;
class PickerModel;

class CharPicker : public QWidget
{
    Q_OBJECT

public:
    enum Mode { Text, CodePoints };

    // One per main window (its child); MainWindow creates it, buttons find it with findChild.
    explicit CharPicker(AppSettings *settings, QWidget *parent);

    // Marks field as one the picker inserts into (it becomes the target when it gets the focus).
    static void attach(QLineEdit *field, Mode mode);
    // attach() and a button beside the field ("<field objectName>Picker") that opens the picker for it.
    static QToolButton *button(QLineEdit *field, Mode mode, QWidget *parent);
    // The field's label with the button right after it (a row for a layout): narrow panels clip a field's right
    // end, never the label's line.
    static QHBoxLayout *row(QLabel *label, QLineEdit *field, Mode mode, QWidget *parent);
    // The same in a widget, for a form layout's label column.
    static QWidget *labelCell(QLabel *label, QLineEdit *field, Mode mode, QWidget *parent);

    // Shows the window (beside the main window the first time, then where it was left), raises it, focuses the
    // search; field (when given) becomes the target.
    void openFor(QLineEdit *field);
    QLineEdit *target() const { return m_target; }
    void setQuery(const QString &query);
    // The code points the list shows, in order.
    QList<char32_t> shown() const;
    // Inserts cp into the target and remembers it as a recent pick; false (and a note) without a usable target.
    bool insert(char32_t cp);

protected:
    void hideEvent(QHideEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void search();
    void insertCurrent();
    void syncTarget();
    void place();

    AppSettings *m_settings;
    QPointer<QLineEdit> m_target;
    QLineEdit *m_query;
    QTreeView *m_list;
    PickerModel *m_model;
    QLabel *m_count, *m_into;
    QPushButton *m_insert;
    bool m_placed = false;
};

} // namespace kbl
