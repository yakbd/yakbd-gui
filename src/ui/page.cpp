#include "page.h"

#include "ui.h"

#include <QLabel>
#include <QVBoxLayout>

namespace kbl {

PlaceholderPage::PlaceholderPage(const QString &title, QWidget *parent) : Page(parent)
{
    auto *layout = new QVBoxLayout(this);
    auto *heading = new QLabel(title, this);
    heading->setFont(ui::font(ui::Title));
    layout->addWidget(heading);
    auto *note = new QLabel(tr("This page is not available in this build yet."), this);
    note->setWordWrap(true);
    layout->addWidget(note);
    m_pointer = new QLabel(this);
    m_pointer->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(m_pointer);
    layout->addStretch(1);
}

void PlaceholderPage::select(const QString &pointer)
{
    m_selected = pointer;
    m_pointer->setText(pointer);
}

} // namespace kbl
