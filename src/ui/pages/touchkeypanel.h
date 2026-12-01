// The selected touch key (SPEC §9.4): which key stands at the selected place (with buttons that move, add and remove
// keys, the keyboard's way to do what dragging does), the key itself (output, dead key, function, layer switch, hint,
// width, stretch, gap, long press, multi-tap, flicks) and the height of its row. A key's definition is shared by every
// place that names its id; the panel says so. Text fields commit on Enter or when they lose focus; each commit is one
// undo step.
#pragma once

#include <QStringList>
#include <QVariant>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QFormLayout;
class QLabel;
class QLineEdit;
class QPushButton;
class QScrollArea;
class QStackedLayout;
class QVBoxLayout;

namespace kbl {

class KblDocument;
class TouchPage;

class TouchKeyPanel : public QWidget
{
    Q_OBJECT

public:
    // Follows the page: it reads the page's set, layer, place and opened key whenever the page says they changed.
    TouchKeyPanel(KblDocument *doc, TouchPage *page, QWidget *parent = nullptr);

    QString keyId() const { return m_keyId; }
    // Enter on a key: the key id at the place, or the output of a key opened by id.
    void focusFirst();
    // Reads the page and the document again; a pending text edit of the key shown before is committed first.
    void refresh();
    // Wide enough for the fields (ui::scrollAreaMinimumWidth): the page's splitter keeps it so.
    QSize minimumSizeHint() const override;

private:
    // A long-press or multi-tap list: entries (each with its move, edit and remove buttons) and an add row.
    struct List
    {
        QString member;          // longPressKeyIds or multiTapKeyIds
        bool withDefault = false; // long press: one entry may be the default choice
        QStringList ids;
        QVBoxLayout *box = nullptr;
        QLabel *empty = nullptr;
        QWidget *rows = nullptr;
        QPushButton *noDefault = nullptr;
        QLineEdit *add = nullptr;
        QPushButton *addButton = nullptr;
    };
    bool atPlace() const { return m_row >= 0 && m_index >= 0; }
    void commitPending();
    void commitText(QLineEdit *field, const char *member);
    void commitWidth();
    void commitRowHeight();
    void buildList(List &list, const QString &title, const QString &empty, QVBoxLayout *into);
    void addToList(List &list);
    void rebuildList(List &list, const QStringList &ids);
    void rebuildFlicks();
    void addFlick();
    void moveKey(int toRow, int toIndex);
    void fixTabOrder();
    QVBoxLayout *freshRows(QWidget *&rows, QVBoxLayout *into);
    void refocus(QWidget *rows, const QString &had, QWidget *fallback);

    KblDocument *m_doc;
    TouchPage *m_page;
    // What is shown (the page may already have moved on when a pending edit is committed).
    int m_set = 0, m_layer = 0, m_row = -1, m_index = -1;
    QString m_keyId;
    QVariantMap m_key;
    QVariantList m_flicks;
    QString m_refocus; // objectName of the list button to focus after the lists are built again

    QStackedLayout *m_stack;
    QWidget *m_content;
    QScrollArea *m_scroll;
    QLabel *m_title, *m_note;
    QPushButton *m_back;
    QWidget *m_placeBox;
    QLabel *m_placeHeading;
    QComboBox *m_place;
    QPushButton *m_moveLeft, *m_moveRight, *m_moveUp, *m_moveDown, *m_add, *m_remove;
    QLineEdit *m_newKey;
    QLineEdit *m_output, *m_hint, *m_width;
    QComboBox *m_deadKey, *m_function, *m_layerSwitch;
    QCheckBox *m_stretch, *m_gap;
    List m_longPress, m_multiTap;
    QVBoxLayout *m_flickBox;
    QLabel *m_flicksEmpty;
    QWidget *m_flickRows = nullptr;
    QLineEdit *m_flickDirections, *m_flickKey;
    QPushButton *m_flickAdd;
    QWidget *m_rowBox;
    QLabel *m_rowHeading;
    QLineEdit *m_rowHeight;
};

} // namespace kbl
