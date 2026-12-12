#include <QtTest>
#include <QApplication>
#include <QDialog>
#include <QFile>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QTemporaryDir>
#include <QVBoxLayout>

#include "windowfit.h"
#include "ui_newconnectiondialog.h"

// Windows on small laptop screens (collin80/SavvyCAN#1203). The New Connection dialog is built here from its real
// .ui file the way NewConnectionDialog builds it: a Detected devices group and a Manual setup toggle on top, the
// manual fields hidden until the toggle opens them. The test runs on two offscreen screens side by side: a laptop
// with 1366x768 at 125 % (1093x614 logical, 582 px tall without the taskbar) and a 1920x1080 monitor.

namespace
{
    const QRect laptop(0, 0, 1093, 582);
    const QRect monitor(1093, 0, 1920, 1040);
    const QSize frameGuess(16, 40); // what WindowFit allows for the title bar and frame when the platform has none

    class NewConnectionLike : public QDialog
    {
    public:
        Ui::NewConnectionDialog ui;
        QList<QWidget *> manual;

        explicit NewConnectionLike(bool scrollArea)
        {
            ui.setupUi(this);
            manual = { ui.gbType, ui.lblDeviceType, ui.cbDeviceType, ui.lPort, ui.cbPort,
                       ui.lblSerialSpeed, ui.cbSerialSpeed, ui.lblCANSpeed, ui.cbCANSpeed,
                       ui.cbCanFd, ui.lblDataRate, ui.cbDataRate };

            QGroupBox *box = new QGroupBox(QStringLiteral("Detected devices"), this);
            QVBoxLayout *v = new QVBoxLayout(box);
            QLabel *hint = new QLabel(QStringLiteral("Pick a detected device to connect (double-click to connect at "
                                                     "once), or open Manual setup below."), box);
            hint->setWordWrap(true);
            v->addWidget(hint);
            v->addWidget(new QListWidget(box));
            QHBoxLayout *row = new QHBoxLayout();
            row->addWidget(new QPushButton(QStringLiteral("Rescan"), box));
            row->addWidget(new QPushButton(QStringLiteral("Identify selected"), box));
            row->addStretch(1);
            v->addLayout(row);
            ui.verticalLayout->insertWidget(0, box);
            ui.verticalLayout->insertWidget(1, new QPushButton(QStringLiteral("Manual setup"), this));

            for (QWidget *w : manual) w->setVisible(false);
            if (scrollArea) WindowFit::addScrollArea(this);
        }

        // Manual setup opened for LAWICEL, which shows the most fields
        void openManual()
        {
            for (QWidget *w : manual) w->setVisible(w != ui.lblDeviceType && w != ui.cbDeviceType);
            WindowFit::growToContents(this);
        }

        QScrollArea *scrollArea() const { return findChild<QScrollArea *>(); }
    };

    // Shown as SavvyCANApplication::notify does it: WindowFit runs once the Show event has been delivered.
    void showAt(QWidget *w, QPoint pos)
    {
        w->move(pos);
        w->show();
        WindowFit::fitToScreen(w);
        QCoreApplication::processEvents();
    }

    QRect frameOf(QWidget *w)
    {
        QRect r = w->frameGeometry();
        if (r.size() == w->size()) r.setSize(w->size() + frameGuess); // the offscreen platform draws no frame
        return r;
    }

    QRect globalRect(QWidget *w) { return QRect(w->mapToGlobal(QPoint(0, 0)), w->size()); }
}

class TestWindowFit : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QCOMPARE(QGuiApplication::screens().size(), 2);
        QCOMPARE(QGuiApplication::screens().at(0)->availableGeometry(), laptop);
        QCOMPARE(QGuiApplication::screens().at(1)->availableGeometry(), monitor);
    }

    // The bug: without a scroll area the dialog needs more height than the laptop has, so its Create button is
    // pushed off the bottom of the screen.
    void withoutScrollAreaManualSetupIsTooTall()
    {
        NewConnectionLike dlg(false);
        showAt(&dlg, laptop.topLeft() + QPoint(100, 20));
        for (QWidget *w : dlg.manual) w->setVisible(w != dlg.ui.lblDeviceType && w != dlg.ui.cbDeviceType);
        QCoreApplication::processEvents();
        qInfo("without a scroll area, Manual setup needs %d px; the laptop has %d", dlg.minimumSizeHint().height(),
              laptop.height() - frameGuess.height());
        QVERIFY(dlg.minimumSizeHint().height() + frameGuess.height() > laptop.height());
    }

    void laptopKeepsCreateButtonOnScreen()
    {
        NewConnectionLike dlg(true);
        showAt(&dlg, laptop.topLeft() + QPoint(100, 20));
        QVERIFY(laptop.contains(frameOf(&dlg)));

        dlg.openManual();
        QCoreApplication::processEvents();

        QVERIFY2(laptop.contains(frameOf(&dlg)), qPrintable(QStringLiteral("dialog %1x%2 at %3,%4")
                 .arg(dlg.width()).arg(dlg.height()).arg(dlg.x()).arg(dlg.y())));
        qInfo("laptop: %dx%d at %d,%d", dlg.width(), dlg.height(), dlg.x(), dlg.y());
        QVERIFY(dlg.ui.btnOK->isVisible());
        QVERIFY(dlg.rect().contains(QRect(dlg.ui.btnOK->mapTo(&dlg, QPoint(0, 0)), dlg.ui.btnOK->size())));
        QVERIFY(laptop.contains(globalRect(dlg.ui.btnOK)));

        // the fields that don't fit scroll up and down, never sideways, and scrolling reaches every one of them
        QScrollArea *area = dlg.scrollArea();
        QVERIFY(area);
        QVERIFY(area->verticalScrollBar()->maximum() > 0);
        QCOMPARE(area->horizontalScrollBar()->maximum(), 0);
        const QSize viewport = area->viewport()->size();
        const int scrollRange = area->verticalScrollBar()->maximum();
        for (QWidget *w : dlg.manual)
        {
            if (!w->isVisible()) continue;
            const QRect r(w->mapTo(area->widget(), QPoint(0, 0)), w->size()); // where it sits in the scrolled contents
            QVERIFY2(r.left() >= 0 && r.right() < viewport.width() && r.top() >= 0
                     && r.bottom() < scrollRange + viewport.height(),
                     qPrintable(QStringLiteral("%1 at %2,%3 %4x%5; viewport %6x%7; scroll range %8").arg(w->objectName())
                     .arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height())
                     .arg(viewport.width()).arg(viewport.height()).arg(scrollRange)));
        }
    }

    // On a big monitor nothing changes: the dialog grows to show every field without scrolling, downwards from
    // where it is, as it did before it had a scroll area.
    void monitorGrowsWithoutScrolling()
    {
        NewConnectionLike dlg(true);
        showAt(&dlg, monitor.topLeft() + QPoint(300, 20));
        const QPoint before = dlg.pos();
        QCOMPARE(dlg.scrollArea()->verticalScrollBar()->maximum(), 0);
        const QSize closed = dlg.size();

        dlg.openManual();
        QCoreApplication::processEvents();
        qInfo("monitor: %dx%d, %dx%d with Manual setup open", closed.width(), closed.height(), dlg.width(), dlg.height());

        QVERIFY(dlg.height() > closed.height());
        QCOMPARE(dlg.pos(), before);
        QVERIFY(monitor.contains(frameOf(&dlg)));
        QCOMPARE(dlg.scrollArea()->verticalScrollBar()->maximum(), 0);
        QCOMPARE(dlg.scrollArea()->horizontalScrollBar()->maximum(), 0);
        QVERIFY(monitor.contains(globalRect(dlg.ui.btnOK)));
    }

    // Growing near the bottom of the screen moves the dialog up rather than off screen.
    void growNearBottomStaysOnScreen()
    {
        NewConnectionLike dlg(true);
        showAt(&dlg, monitor.topLeft() + QPoint(300, 700));
        dlg.openManual();
        QCoreApplication::processEvents();
        QVERIFY(monitor.contains(frameOf(&dlg)));
        QCOMPARE(dlg.scrollArea()->verticalScrollBar()->maximum(), 0);
    }

    // Closing Manual setup again doesn't shrink the dialog, as before.
    void neverShrinks()
    {
        NewConnectionLike dlg(true);
        showAt(&dlg, monitor.topLeft() + QPoint(300, 100));
        dlg.openManual();
        QCoreApplication::processEvents();
        const QSize grown = dlg.size();
        QCOMPARE(dlg.scrollArea()->verticalScrollBar()->maximum(), 0);
        for (QWidget *w : dlg.manual) w->setVisible(false);
        WindowFit::growToContents(&dlg);
        QCoreApplication::processEvents();
        QCOMPARE(dlg.size(), grown);
    }

    // Before the dialog is shown, growToContents only marks it: the first show sizes it.
    void growBeforeShowWaitsForShow()
    {
        NewConnectionLike dlg(true);
        dlg.openManual();
        QVERIFY(!dlg.isVisible());
        showAt(&dlg, monitor.topLeft() + QPoint(300, 100));
        QVERIFY(monitor.contains(frameOf(&dlg)));
        QCOMPARE(dlg.scrollArea()->verticalScrollBar()->maximum(), 0);
    }
};

int main(int argc, char *argv[])
{
    // two offscreen screens: the laptop and the monitor
    QTemporaryDir dir;
    const QString config = dir.filePath(QStringLiteral("screens.json"));
    QFile f(config);
    if (!f.open(QIODevice::WriteOnly)) return 1;
    f.write(QStringLiteral(R"({"screens": [
        {"name": "laptop", "x": %1, "y": %2, "width": %3, "height": %4, "logicalDpi": 96, "logicalBaseDpi": 96, "dpr": 1},
        {"name": "monitor", "x": %5, "y": %6, "width": %7, "height": %8, "logicalDpi": 96, "logicalBaseDpi": 96, "dpr": 1}
    ]})").arg(laptop.x()).arg(laptop.y()).arg(laptop.width()).arg(laptop.height())
         .arg(monitor.x()).arg(monitor.y()).arg(monitor.width()).arg(monitor.height()).toUtf8());
    f.close();
    qputenv("QT_QPA_PLATFORM", QByteArray("offscreen:configfile=") + config.toUtf8());

    QApplication app(argc, argv);
    TestWindowFit test;
    return QTest::qExec(&test, argc, argv);
}

#include "test_window_fit.moc"
