// Dead keys (SPEC §10): the list on the left, the selected one's settings and composition table on the right.
#pragma once

#include "ui/page.h"

#include <QVariant>

class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QTableWidget;
class QTableWidgetItem;

namespace kbl {

class KblDocument;

class DeadKeysPage : public Page
{
    Q_OBJECT

public:
    explicit DeadKeysPage(KblDocument *doc, QWidget *parent = nullptr);
    // /deadKeys/<id>, /deadKeys/<id>/entries/<n>: selects the dead key and the entry.
    void select(const QString &pointer) override;
    QString current() const { return m_current; }
    int focusEntry() const { return m_focusEntry; }

private:
    void setCurrent(const QString &id);
    void sync();
    void syncList();
    void syncDetail();
    void entryEdited(QTableWidgetItem *item);
    void addDeadKey();
    void addEntry();
    void removeEntry();

    KblDocument *m_doc;
    QString m_current;
    int m_focusEntry = -1;
    QVariantList m_entries;
    bool m_syncing = false;

    QListWidget *m_list;
    QLabel *m_empty;
    QLineEdit *m_newId, *m_newSpacing;
    QPushButton *m_addKey;
    QLabel *m_addError;
    QWidget *m_detail;
    QLabel *m_display, *m_title;
    QLineEdit *m_spacing, *m_name;
    QComboBox *m_noMatch;
    QLabel *m_entriesHeading;
    QTableWidget *m_table;
    QPushButton *m_removeEntry;
    QLineEdit *m_newBase, *m_newResult;
    QPushButton *m_addEntry;
};

} // namespace kbl
