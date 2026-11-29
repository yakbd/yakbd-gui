// The hardware keyboard of one layer (KblDocument::keyboardRows): each key shows what it types there. Arrow keys
// move the selection (up and down to the nearest key of the next row), Enter and double-click ask to edit it.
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
    // Reads the rows again (the document changed).
    void refresh();
    int rowCount() const { return int(m_rows.size()); }

protected:
    QString moveFrom(const QString &from, int dr, int dc) const override;

private:
    KblDocument *m_doc;
    int m_layer = 0;
    std::vector<std::vector<int>> m_rows; // key indices per row
};

} // namespace kbl
