// A painted deck of keys: key rectangles in key units, one selected key, hover, the style's focus ring, hit-testing
// and an accessible list with one item per key. Colours come from the palette only. Subclasses supply the keys
// (hardware rows, touch rows) and the arrow-key moves; geometry is physical and never mirrored right to left.
#pragma once

#include <QWidget>

#include <vector>

class QAccessibleInterface;

namespace kbl {

class KeyDeck : public QWidget
{
    Q_OBJECT
    Q_PROPERTY(QString selected READ selected WRITE setSelected NOTIFY selectedChanged)

public:
    struct Key {
        QString id;          // the position or key id (what the deck selects by)
        QRectF rect;         // in key units
        QRectF rect2;        // a second part of the cap (a two-row Enter), overlapping rect; empty for most keys
        QString label;       // what it shows
        QString corner;      // small text top left (the position name)
        QString cornerShort; // what the corner shows when corner does not fit ("Num 7" for Numpad7); empty: none
        QString mark;        // small text top right ("none", "key", ...)
        bool dead = false;   // a dead key: link colour and an outline
        bool modifier = false;
        bool name = false;     // the label is the key's printed name (Esc, F1): small, like a modifier's
        bool absent = false; // not in the file: drawn faded
        bool fallback = false; // the label comes from another layer: italic, placeholder colour
        QString tip;
    };

    explicit KeyDeck(QWidget *parent = nullptr);
    ~KeyDeck() override;

    const std::vector<Key> &keys() const { return m_keys; }
    int indexOf(const QString &id) const;
    QString selected() const { return m_selected; }
    void setSelected(const QString &id);
    // The key's bounding rectangle in widget pixels (both parts of a two-row Enter).
    QRect keyRect(int index) const;
    int keyAt(const QPoint &pos) const;
    // The accessible name of a key: "KeyQ, q" (position, then what it types).
    virtual QString accessibleKeyName(int index) const;

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;
    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int w) const override;

    // Draws one key cap; the legend uses it too. r2: the cap's second part in pixels (a two-row Enter), or empty.
    static void paintCap(QPainter &p, const QRectF &r, const Key &k, qreal unit, bool selected, const QPalette &pal,
                         const QRectF &r2 = {});

signals:
    void selectedChanged(const QString &id);
    void editRequested();

protected:
    void setKeys(std::vector<Key> keys);
    // Arrow keys: the id to select from the current one (dr rows, dc keys); empty = stay.
    virtual QString moveFrom(const QString &from, int dr, int dc) const = 0;

    void paintEvent(QPaintEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;
    bool event(QEvent *event) override;
    void focusInEvent(QFocusEvent *event) override;
    void focusOutEvent(QFocusEvent *event) override;

private:
    friend class KeyDeckAccessible;
    qreal unit() const;
    QSizeF extent() const; // the keys' bounding size in units
    QRectF toPixels(const QRectF &units) const;
    bool hits(int index, const QPoint &pos) const;
    QAccessibleInterface *childInterface(int index);
    void dropChildInterfaces();
    void notifySelection();

    std::vector<Key> m_keys;
    QString m_selected;
    int m_hover = -1;
    std::vector<unsigned> m_childIds; // registered accessible children, by key index
};

} // namespace kbl
