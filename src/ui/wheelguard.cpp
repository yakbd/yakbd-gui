#include "wheelguard.h"

#include <QAbstractSlider>
#include <QAbstractSpinBox>
#include <QApplication>
#include <QComboBox>
#include <QEvent>
#include <QScrollBar>
#include <QTabBar>

namespace kbl::ui {

bool wheelChangesValue(const QObject *object)
{
    return qobject_cast<const QComboBox *>(object) || qobject_cast<const QAbstractSpinBox *>(object)
        || qobject_cast<const QTabBar *>(object)
        || (qobject_cast<const QAbstractSlider *>(object) && !qobject_cast<const QScrollBar *>(object));
}

namespace {

// Qt gives the focus to a Qt::WheelFocus widget the wheel turns over (QComboBox's default), before any event filter
// sees the event: such a widget keeps only the click and Tab focus, so scrolling a form never moves the focus (and
// never commits the field being typed in).
void dropWheelFocus(QWidget *w)
{
    if (wheelChangesValue(w) && (w->focusPolicy() & Qt::WheelFocus) == Qt::WheelFocus)
        w->setFocusPolicy(Qt::StrongFocus);
}

class WheelGuard : public QObject
{
public:
    using QObject::QObject;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() == QEvent::Polish && watched->isWidgetType())
            dropWheelFocus(static_cast<QWidget *>(watched));
        if (event->type() != QEvent::Wheel || !wheelChangesValue(watched))
            return QObject::eventFilter(watched, event);
        // Consumed here but left ignored: QApplication then offers the event to the widget's parent, and on up
        // to the scroll area, exactly as for a widget that does not take the wheel.
        event->ignore();
        return true;
    }
};

} // namespace

void installWheelGuard(QCoreApplication *app)
{
    static const QString name = QStringLiteral("yakbdWheelGuard");
    if (!app || app->findChild<QObject *>(name, Qt::FindDirectChildrenOnly))
        return;
    auto *guard = new WheelGuard(app);
    guard->setObjectName(name);
    app->installEventFilter(guard);
    for (QWidget *w : QApplication::allWidgets()) // widgets polished before the guard
        dropWheelFocus(w);
}

} // namespace kbl::ui
