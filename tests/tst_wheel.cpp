// The mouse wheel never changes a value (kbl::ui::installWheelGuard): over a dropdown, spin box, slider or tab bar,
// focused or not, it scrolls the scroll area under the cursor; inside an open dropdown's list it scrolls the list.
#include "ui/wheelguard.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QComboBox>
#include <QLineEdit>
#include <QScrollArea>
#include <QScrollBar>
#include <QSlider>
#include <QSpinBox>
#include <QStyleFactory>
#include <QTabBar>
#include <QTest>
#include <QVBoxLayout>
#include <QWheelEvent>

class TestWheel : public QObject
{
    Q_OBJECT

    QScrollArea *area = nullptr;
    QComboBox *combo = nullptr;
    QComboBox *editable = nullptr;
    QSpinBox *spin = nullptr;
    QSlider *slider = nullptr;
    QTabBar *tabs = nullptr;

    // One notch down over the middle of w; returns how far the scroll area moved.
    int wheelOver(QWidget *w, int notches = -1)
    {
        const int before = area->verticalScrollBar()->value();
        QWidget *top = w->window();
        const QPoint at = w->mapTo(top, w->rect().center());
        QTest::wheelEvent(top->windowHandle(), at, QPoint(0, 120 * notches));
        return area->verticalScrollBar()->value() - before;
    }
    // Scrolls the area so that w sits in the middle of the viewport, away from both ends.
    void centre(QWidget *w)
    {
        area->ensureWidgetVisible(w, 0, area->viewport()->height() / 2 - w->height() / 2);
        QVERIFY(area->verticalScrollBar()->value() > 0);
        QVERIFY(area->verticalScrollBar()->value() < area->verticalScrollBar()->maximum());
    }

private slots:
    void initTestCase()
    {
        // Fusion on every OS: its dropdown takes the wheel (macOS's does not) and opens a scrolling list.
        QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
        area = new QScrollArea;
        area->setWidgetResizable(true);
        auto *content = new QWidget;
        auto *rows = new QVBoxLayout(content);
        rows->addSpacing(900);
        combo = new QComboBox;
        editable = new QComboBox;
        editable->setEditable(true);
        for (int i = 0; i < 40; ++i) {
            combo->addItem(QStringLiteral("Item %1").arg(i));
            editable->addItem(QStringLiteral("Value %1").arg(i));
        }
        combo->setCurrentIndex(5);
        editable->setCurrentIndex(5);
        spin = new QSpinBox;
        spin->setRange(0, 100);
        spin->setValue(50);
        slider = new QSlider(Qt::Horizontal);
        slider->setRange(0, 100);
        slider->setValue(50);
        tabs = new QTabBar;
        for (int i = 0; i < 4; ++i)
            tabs->addTab(QStringLiteral("Tab %1").arg(i));
        tabs->setCurrentIndex(1);
        for (QWidget *w : {static_cast<QWidget *>(combo), static_cast<QWidget *>(editable), static_cast<QWidget *>(spin),
                           static_cast<QWidget *>(slider), static_cast<QWidget *>(tabs)}) {
            rows->addWidget(w);
            rows->addSpacing(300);
        }
        rows->addSpacing(900);
        area->setWidget(content);
        area->resize(400, 300);
        area->show();
        QVERIFY(QTest::qWaitForWindowExposed(area));
        area->activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(area));
    }
    void cleanupTestCase() { delete area; }

    // Without the guard Qt's own behaviour: the wheel picks another item (the test can see the annoyance).
    void withoutTheGuardTheWheelChangesTheDropdown()
    {
        centre(combo);
        combo->setFocus();
        wheelOver(combo);
        QVERIFY(combo->currentIndex() != 5);
        combo->setCurrentIndex(5);
        kbl::ui::installWheelGuard(qApp);
        kbl::ui::installWheelGuard(qApp); // once per application
        QCOMPARE(qApp->findChildren<QObject *>(QStringLiteral("yakbdWheelGuard")).size(), 1);
    }

    void dropdownUnfocused()
    {
        centre(combo);
        area->setFocus();
        QVERIFY(!combo->hasFocus());
        QVERIFY(wheelOver(combo) > 0);
        QCOMPARE(combo->currentIndex(), 5);
        QVERIFY(wheelOver(combo, 1) < 0);
        QCOMPARE(combo->currentIndex(), 5);
        QVERIFY(!combo->hasFocus()); // the wheel does not take the focus either
    }

    void dropdownFocused()
    {
        centre(combo);
        combo->setFocus();
        QVERIFY(combo->hasFocus());
        QVERIFY(wheelOver(combo) > 0);
        QCOMPARE(combo->currentIndex(), 5);
    }

    void editableDropdown()
    {
        centre(editable);
        editable->lineEdit()->setFocus();
        QVERIFY(wheelOver(editable->lineEdit()) > 0);
        QCOMPARE(editable->currentIndex(), 5);
        QCOMPARE(editable->currentText(), QStringLiteral("Value 5"));
        area->setFocus();
        QVERIFY(wheelOver(editable) > 0);
        QCOMPARE(editable->currentIndex(), 5);
    }

    void spinBox()
    {
        for (bool focused : {false, true}) {
            centre(spin);
            if (focused)
                spin->setFocus();
            else
                area->setFocus();
            QVERIFY(wheelOver(spin) > 0);
            QCOMPARE(spin->value(), 50);
        }
    }

    void sliderAndTabBar()
    {
        centre(slider);
        slider->setFocus();
        QVERIFY(wheelOver(slider) > 0);
        QCOMPARE(slider->value(), 50);
        centre(tabs);
        QVERIFY(wheelOver(tabs) > 0);
        QCOMPARE(tabs->currentIndex(), 1);
    }

    // The scroll area's own scroll bar still takes the wheel.
    void scrollBarScrolls()
    {
        centre(combo);
        QVERIFY(wheelOver(area->verticalScrollBar()) > 0);
    }

    // An open dropdown's list scrolls with the wheel; the choice is still made by a click or Enter.
    void openListScrolls()
    {
        centre(combo);
        combo->showPopup();
        QAbstractItemView *list = combo->view();
        QTRY_VERIFY(list->isVisible());
        QScrollBar *bar = list->verticalScrollBar();
        QVERIFY(bar->maximum() > 0);
        const int before = bar->value();
        // Sent to the list itself, through the application's event filters like any wheel event: on Windows the
        // offscreen platform places the popup so that a wheel at window coordinates misses the list.
        const QPoint at = list->viewport()->rect().center();
        QWheelEvent wheel(at, list->viewport()->mapToGlobal(at), QPoint(), QPoint(0, -120 * 3), Qt::NoButton,
                          Qt::NoModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(list->viewport(), &wheel);
        QTRY_VERIFY(bar->value() != before);
        combo->hidePopup();
        QCOMPARE(combo->currentIndex(), 5);
    }
};

QTEST_MAIN(TestWheel)
#include "tst_wheel.moc"
