// One touch layer (KblDocument::touchLayout) drawn as SPEC §9.4 lays it out: the widest row fills the width, rows
// share the height by their row heights. A deck key is a place (row and index), not a key id: one key id may stand in
// several places. Arrow keys move the selection, Enter and double-click ask to edit it, and dragging a key to another
// place asks to move it there (the page makes the edit).
#pragma once

#include "keydeck.h"

namespace kbl {

class KblDocument;

class TouchDeckView : public KeyDeck
{
    Q_OBJECT

public:
    explicit TouchDeckView(KblDocument *doc, QWidget *parent = nullptr);

    void setLayer(int set, int layer);
    // Width-to-height of one key unit: portrait phones have tall keys, landscape and tablets flatter ones.
    void setKeyAspect(qreal aspect);
    // Reads the rows again (the document changed).
    void refresh();

    int rowCount() const { return int(m_rows.size()); }
    int rowLength(int row) const { return row >= 0 && row < rowCount() ? int(m_rows[size_t(row)].size()) : 0; }
    // The selected place; -1, -1 for none.
    int selectedRow() const;
    int selectedIndex() const;
    void selectPlace(int row, int index);
    static QString placeName(int row, int index);
    // What the key types first, then its place: "a, Row 2 key 1" (screen readers say the useful part first).
    QString accessibleKeyName(int index) const override;
    // Where a drop at pos would put the dragged key: the row and the place in it before the move (0..length).
    bool dropAt(const QPoint &pos, int *row, int *slot) const;

signals:
    // A key dragged from one place to another: toIndex counts the row after the key left its place.
    void moveRequested(int row, int index, int toRow, int toIndex);

protected:
    QString moveFrom(const QString &from, int dr, int dc) const override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    bool placeOf(const QString &id, int *row, int *index) const;
    void endDrag();

    KblDocument *m_doc;
    int m_set = 0;
    int m_layer = 0;
    qreal m_aspect = 1.35;
    std::vector<std::vector<int>> m_rows; // deck key indices per row (rows may be empty)
    int m_pressIndex = -1;
    QPoint m_pressPos;
    bool m_dragging = false;
    int m_dropRow = -1;
    int m_dropSlot = -1;
};

} // namespace kbl
