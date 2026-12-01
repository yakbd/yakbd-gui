// The Keyboard page: the hardware layers as tabs (with a menu of all of them), the keyboard of the current layer
// and the selected key's panel on the right. The page outlives documents: it reads the document again whenever it
// is loaded, closed or changed.
#pragma once

#include "ui/page.h"

class QCheckBox;
class QLabel;
class QTabBar;
class QToolButton;
class QMenu;
class QScrollArea;

namespace kbl {

class AppSettings;
class KblDocument;
class KeyDeckView;
class KeyPanel;

class KeyboardPage : public Page
{
    Q_OBJECT

public:
    // settings: where Show All Keys is remembered (none: not remembered).
    explicit KeyboardPage(KblDocument *doc, AppSettings *settings = nullptr, QWidget *parent = nullptr);

    // /hardware/layers/N[/bindings/Position] and /positions/Position.
    void select(const QString &pointer) override;

    int layerIndex() const { return m_layer; }
    void setLayerIndex(int layer);
    QString selected() const;
    void setSelected(const QString &position);

protected:
    void resizeEvent(QResizeEvent *event) override;
    void changeEvent(QEvent *event) override;

private:
    void fitPanel();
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
    QCheckBox *m_showAll;
    QWidget *m_panelBox;
    KeyPanel *m_panel;
};

} // namespace kbl
