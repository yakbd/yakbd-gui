// The Touch Layout page (SPEC §9.4): the layer sets (one per device class, orientation and minimum width) with their
// own choices, the set's layers, tools for the selected row, and the selected layer drawn as rows of keys; the key
// panel sits on the right (below the keys when the page is narrow). Without a touch layout it offers to derive one
// from the hardware layers or to start one. The page outlives documents: it reads the document again whenever it is
// loaded, closed or changed.
#pragma once

#include "ui/page.h"

class QBoxLayout;
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QMenu;
class QPushButton;
class QTabBar;
class QToolButton;

namespace kbl {

class Cli;
class KblDocument;
class TouchDeckView;
class TouchKeyPanel;

class TouchPage : public Page
{
    Q_OBJECT

public:
    TouchPage(KblDocument *doc, Cli *cli, QWidget *parent = nullptr);

    // /touch/S[/layers/L[/rows/R[/I]]], /keys/Id, /flicks/Id.
    void select(const QString &pointer) override;

    int setIndex() const { return m_set; }
    int layerIndex() const { return m_layer; }
    void showSet(int set);
    void showLayer(int layer);
    // The selected place in the current layer (-1, -1 for none) and the key id standing there.
    int selectedRow() const;
    int selectedIndex() const;
    void selectPlace(int row, int index);
    QString placeId() const;
    // A key opened by id (from a pointer, or by the key panel from a long-press or multi-tap list) rather than at the
    // selected place; empty when the panel shows the selected place.
    QString openedKey() const { return m_openedKey; }
    void openKey(const QString &id);

signals:
    // The set, layer, place or opened key changed: the key panel shows another key.
    void placeChanged();

protected:
    void resizeEvent(QResizeEvent *event) override;
    void changeEvent(QEvent *event) override;

private:
    void fitPanel();
    QWidget *createPanel();
    void reload();
    void syncDerive();
    void syncSet(const QVariantMap &set);
    void syncLayers(const QVariantList &layers);
    void syncRowTools();
    void focusPanel();
    void showAddLayer(bool show);
    void addLayer();
    QString setPointer() const;
    QString layerPointer() const;
    void setMember(const QString &member, const QVariant &value, const QString &label);

    KblDocument *m_doc;
    Cli *m_cli;
    int m_set = 0;
    int m_layer = 0;
    QString m_openedKey;
    bool m_previewLandscape = false;

    QWidget *m_empty;
    QPushButton *m_derive;
    QWidget *m_content;
    QBoxLayout *m_split;
    QTabBar *m_sets;
    QMenu *m_setMenu;
    QComboBox *m_deviceClass;
    QComboBox *m_orientation;
    QLineEdit *m_minWidth;
    QCheckBox *m_systemRow;
    QCheckBox *m_preview;
    QTabBar *m_layers;
    QAction *m_removeLayer;
    QComboBox *m_returnLayer;
    QWidget *m_addLayerRow;
    QLineEdit *m_newLayerId;
    QLabel *m_newLayerProblem;
    QToolButton *m_addRowAbove;
    QToolButton *m_addRowBelow;
    QToolButton *m_moveRowUp;
    QToolButton *m_moveRowDown;
    QToolButton *m_removeRow;
    TouchDeckView *m_deck;
    QLabel *m_systemRowMark;
    QWidget *m_panelBox;
    TouchKeyPanel *m_panel;
};

} // namespace kbl
