// The selected hardware key: what it does in the current layer (text with its code points, a dead key, a key from
// the keys list, explicitly nothing, no binding), its position data (scan code, name, Num Lock) and every layer at a
// glance. Text fields commit on Enter or when they lose focus; each commit is one undo step.
#pragma once

#include <QWidget>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QScrollArea;
class QStackedLayout;
class QTreeWidget;

namespace kbl {

class KblDocument;

class KeyPanel : public QWidget
{
    Q_OBJECT

public:
    explicit KeyPanel(KblDocument *doc, QWidget *parent = nullptr);

    // The key to show; commits a pending edit of the previous one first.
    void setTarget(int layer, const QString &position);
    int layer() const { return m_layer; }
    QString position() const { return m_position; }
    // Reads the document again.
    void refresh();
    // Enter on a key: the text field when the binding is text, else the kind.
    void focusBinding();
    // "U+00E6 U+0301" (or 0x.., spaces or commas) to text; false for anything else.
    static bool fromCodePoints(const QString &codes, QString *text);
    // Wide enough for the fields: the content's minimum width (ui::scrollAreaMinimumWidth).
    QSize minimumSizeHint() const override;

signals:
    void selectLayer(int index);

private:
    QString kindChoice() const;
    void syncVisibility();
    void kindActivated();
    void commitText();
    void commitCodePoints();
    void commitScanCode();
    void commitName();
    void commitRef(const QString &id);
    void commitPending();
    QString currentText() const; // the binding's text (text or action kinds)
    void setCodePointsBad(bool bad);

    KblDocument *m_doc;
    int m_layer = 0;
    QString m_position;
    QVariantMap m_binding;
    QVariantMap m_pos;

    QStackedLayout *m_stack;
    QScrollArea *m_scroll;
    bool m_modifierOnly = false; // a modifier position without bindings: no binding editor (SPEC §19)
    QLabel *m_kindLabel, *m_modifierNote;
    QLabel *m_title, *m_notDeclared, *m_layerHeading, *m_jsonNote, *m_textLabel, *m_cpLabel, *m_refLabel, *m_refNote;
    QComboBox *m_kind, *m_ref, *m_finger;
    QLabel *m_fingerLabel;
    QLabel *m_nameLabel; // the Windows key name: shown while the file adds the Windows output
    QPushButton *m_showJson, *m_openDeadKey;
    QLineEdit *m_text, *m_cp, *m_scan, *m_name;
    QAction *m_cpWarning;
    QCheckBox *m_numLock;
    QTreeWidget *m_all;
};

} // namespace kbl
