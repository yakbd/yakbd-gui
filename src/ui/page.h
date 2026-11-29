// A page of the main window (Keyboard, Dead Keys, a target's form, JSON, ...): created when first shown, told by
// MainWindow::navigate() which part of the document to show.
#pragma once

#include <QWidget>

class QLabel;

namespace kbl {

class Page : public QWidget
{
    Q_OBJECT

public:
    using QWidget::QWidget;
    // Shows the part of the document at a JSON pointer (from the Problems panel, --select or a link).
    virtual void select(const QString &pointer) { Q_UNUSED(pointer) }
};

// Stands in for a page whose widgets are not written yet: its heading and the last pointer it was asked for.
class PlaceholderPage : public Page
{
    Q_OBJECT

public:
    explicit PlaceholderPage(const QString &title, QWidget *parent = nullptr);
    void select(const QString &pointer) override;
    QString selected() const { return m_selected; }

private:
    QLabel *m_pointer;
    QString m_selected;
};

} // namespace kbl
