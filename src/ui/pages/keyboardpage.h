// The Keyboard page: the hardware layers as tabs (with a menu of all of them), the keyboard of the current layer
// and the selected key's panel on the right. The page outlives documents: it reads the document again whenever it
// is loaded, closed or changed.
#pragma once

#include "ui/page.h"

class QLabel;
class QTabBar;
class QToolButton;
class QMenu;
class QScrollArea;

namespace kbl {

class KblDocument;
class KeyDeckView;
class KeyPanel;

class KeyboardPage : public Page
{
    Q_OBJECT

public:
    explicit KeyboardPage(KblDocument *doc, QWidget *parent = nullptr);

    // /hardware/layers/N[/bindings/Position] and /positions/Position.
    void select(const QString &pointer) override;

    int layerIndex() const { return m_layer; }
    void setLayerIndex(int layer);
    QString selected() const;
    void setSelected(const QString &position);

protected:
    void resizeEvent(QResizeEvent *event) override;

private:
    void syncLayers();
    void reload();
    void revealSelected();

    KblDocument *m_doc;
    QScrollArea *m_scroll;
    int m_layer = 0;
    QTabBar *m_tabs;
    QToolButton *m_allLayers;
    QMenu *m_layerMenu;
    QLabel *m_noLayers;
    KeyDeckView *m_deck;
    QWidget *m_legend;
    QWidget *m_panelBox;
    KeyPanel *m_panel;
};

} // namespace kbl
