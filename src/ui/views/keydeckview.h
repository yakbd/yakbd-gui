// The hardware keyboard of one layer (KblDocument::keyboardRows): each key shows what it types there. Arrow keys
// move the selection (up and down to the key below or above, else the nearest of the next row), Enter and
// double-click ask to edit it.
#pragma once

#include "keydeck.h"

namespace kbl {

class KblDocument;

class KeyDeckView : public KeyDeck
{
    Q_OBJECT

public:
    explicit KeyDeckView(KblDocument *doc, QWidget *parent = nullptr);

    int layer() const { return m_layer; }
    void setLayer(int layer);
    // Also the keys of a full-size keyboard the layout does not use yet (Show All Keys).
    bool allKeys() const { return m_allKeys; }
    void setAllKeys(bool on);
    // Reads the rows again (the document changed).
    void refresh();
    int rowCount() const { return int(m_rows.size()); }

protected:
    QString moveFrom(const QString &from, int dr, int dc) const override;

private:
    KblDocument *m_doc;
    int m_layer = 0;
    bool m_allKeys = false;
    std::vector<std::vector<int>> m_rows; // key indices per row
    int m_startRow = 0;                   // where the arrow keys start without a selection: the digit row
};

} // namespace kbl
