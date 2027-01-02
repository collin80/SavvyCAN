#include <QtTest/QtTest>
#include <QAbstractItemModel>
#include <QCoreApplication>
#include <QListWidget>
#include <QSettings>
#include <QTemporaryDir>
#include <QTreeView>

#include "connections/canconmanager.h"
#include "re/sniffer/snifferwindow.h"

class TestSnifferWindow : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void testFrequencyPreservedAfterCloseAndReopen();
    void testClosedWindowDoesNotReceiveFrames();
    void testHideAndReshowDoesNotDuplicateConnection();
    void testOtherListenersUnaffectedOnClose();

private:
    static CommFrame makeFrame(quint32 id, qint64 timeUs, const QByteArray &payload);
    static void emitBatch(QVector<CommFrame> frames);
    static int findRowForId(QAbstractItemModel *model, quint32 id);
    static QString cellText(QAbstractItemModel *model, int row, int col);

    QTemporaryDir settingsDir;
};

void TestSnifferWindow::initTestCase()
{
    QVERIFY(settingsDir.isValid());
    QCoreApplication::setOrganizationName("SavvyCAN-test");
    QCoreApplication::setApplicationName("TestSnifferWindow");
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settingsDir.path());
    QSettings().clear();
}

CommFrame TestSnifferWindow::makeFrame(quint32 id, qint64 timeUs, const QByteArray &payload)
{
    CommFrame frame(id, payload);
    frame.setTimeStamp(CommFrame::TimeStamp::fromMicroSeconds(timeUs));
    return frame;
}

void TestSnifferWindow::emitBatch(QVector<CommFrame> frames)
{
    emit CANConManager::getInstance()->framesReceived(nullptr, frames);
}

int TestSnifferWindow::findRowForId(QAbstractItemModel *model, quint32 id)
{
    const QString expected = "0x" + QString("%1").arg(id, 5, 16, QLatin1Char('0')).toUpper();
    for (int row = 0; row < model->rowCount(); ++row)
    {
        if (model->data(model->index(row, tc::ID), Qt::DisplayRole).toString() == expected)
            return row;
    }
    return -1;
}

QString TestSnifferWindow::cellText(QAbstractItemModel *model, int row, int col)
{
    return model->data(model->index(row, col), Qt::DisplayRole).toString();
}

void TestSnifferWindow::testFrequencyPreservedAfterCloseAndReopen()
{
    SnifferWindow win;
    auto *treeView = win.findChild<QTreeView *>("treeView");
    auto *listWidget = win.findChild<QListWidget *>("listWidget");
    QVERIFY(treeView != nullptr);
    QVERIFY(listWidget != nullptr);
    QAbstractItemModel *model = treeView->model();
    QVERIFY(model != nullptr);

    // First open: 100 Hz frames (10 ms apart) report 0.010000 / 100 hz.
    win.show();
    QCoreApplication::processEvents();

    emitBatch({makeFrame(0x100, 100000, QByteArray::fromHex("0102030405060708"))});
    emitBatch({makeFrame(0x100, 110000, QByteArray::fromHex("0102030405060709"))});

    int row = findRowForId(model, 0x100);
    QVERIFY(row >= 0);
    QCOMPARE(cellText(model, row, tc::DELTA), QString("0.010000"));
    QCOMPARE(cellText(model, row, tc::FREQUENCY), QString("100 hz"));

    // Close clears the model and filter list.
    win.close();
    QCoreApplication::processEvents();
    QCOMPARE(model->rowCount(), 0);
    QCOMPARE(listWidget->count(), 0);

    // Reopen: the same 100 Hz frames must still report 0.010000 / 100 hz, not 0 hz.
    win.show();
    QCoreApplication::processEvents();

    emitBatch({makeFrame(0x100, 200000, QByteArray::fromHex("1112131415161718"))});
    emitBatch({makeFrame(0x100, 210000, QByteArray::fromHex("1112131415161719"))});

    row = findRowForId(model, 0x100);
    QVERIFY(row >= 0);
    QCOMPARE(cellText(model, row, tc::DELTA), QString("0.010000"));
    QCOMPARE(cellText(model, row, tc::FREQUENCY), QString("100 hz"));
    QCOMPARE(cellText(model, row, tc::DATA_7), QString("19"));

    win.close();
}

void TestSnifferWindow::testClosedWindowDoesNotReceiveFrames()
{
    SnifferWindow win;
    auto *treeView = win.findChild<QTreeView *>("treeView");
    auto *listWidget = win.findChild<QListWidget *>("listWidget");
    QVERIFY(treeView && listWidget);
    QAbstractItemModel *model = treeView->model();

    win.show();
    QCoreApplication::processEvents();

    emitBatch({makeFrame(0x200, 100000, QByteArray::fromHex("AA"))});
    QCOMPARE(model->rowCount(), 1);
    QCOMPARE(listWidget->count(), 1);

    win.close();
    QCoreApplication::processEvents();
    QCOMPARE(model->rowCount(), 0);
    QCOMPARE(listWidget->count(), 0);

    // Frames arriving while the window is closed must not populate the model or filter list.
    emitBatch({makeFrame(0x201, 200000, QByteArray::fromHex("BB")),
               makeFrame(0x202, 210000, QByteArray::fromHex("CC"))});
    QCOMPARE(model->rowCount(), 0);
    QCOMPARE(listWidget->count(), 0);

    // Reopening starts clean and only tracks frames received after reopen.
    win.show();
    QCoreApplication::processEvents();
    QCOMPARE(model->rowCount(), 0);
    QCOMPARE(listWidget->count(), 0);

    emitBatch({makeFrame(0x203, 300000, QByteArray::fromHex("01"))});
    emitBatch({makeFrame(0x203, 320000, QByteArray::fromHex("02"))});
    QCOMPARE(model->rowCount(), 1);
    const int row = findRowForId(model, 0x203);
    QVERIFY(row >= 0);
    QCOMPARE(cellText(model, row, tc::DELTA), QString("0.020000"));
    QCOMPARE(cellText(model, row, tc::FREQUENCY), QString("50 hz"));

    win.close();
}

void TestSnifferWindow::testHideAndReshowDoesNotDuplicateConnection()
{
    SnifferWindow win;
    auto *treeView = win.findChild<QTreeView *>("treeView");
    QVERIFY(treeView != nullptr);
    QAbstractItemModel *model = treeView->model();

    win.show();
    QCoreApplication::processEvents();

    // Hiding (e.g. via QDialog::reject() / Escape or minimize/restore) triggers a second
    // showEvent() without an intervening closeEvent().
    win.reject();
    QCoreApplication::processEvents();

    win.show();
    QCoreApplication::processEvents();

    emitBatch({makeFrame(0x400, 500000, QByteArray::fromHex("0102"))});
    emitBatch({makeFrame(0x400, 510000, QByteArray::fromHex("0103"))});

    const int row = findRowForId(model, 0x400);
    QVERIFY(row >= 0);
    QCOMPARE(cellText(model, row, tc::DELTA), QString("0.010000"));
    QCOMPARE(cellText(model, row, tc::FREQUENCY), QString("100 hz"));

    win.close();
}

void TestSnifferWindow::testOtherListenersUnaffectedOnClose()
{
    int otherBatchCount = 0;
    QMetaObject::Connection otherConn = connect(
        CANConManager::getInstance(), &CANConManager::framesReceived, this,
        [&otherBatchCount](CANConnection *, QVector<CommFrame> &) { ++otherBatchCount; });

    SnifferWindow win1;
    SnifferWindow win2;
    auto *model1 = win1.findChild<QTreeView *>("treeView")->model();
    auto *model2 = win2.findChild<QTreeView *>("treeView")->model();

    win1.show();
    win2.show();
    QCoreApplication::processEvents();

    // Closing win1 must disconnect only win1's model, leaving win2 and other listeners intact.
    win1.close();
    QCoreApplication::processEvents();

    emitBatch({makeFrame(0x600, 100000, QByteArray::fromHex("01"))});
    emitBatch({makeFrame(0x600, 110000, QByteArray::fromHex("02"))});

    QCOMPARE(model1->rowCount(), 0);
    QCOMPARE(otherBatchCount, 2);

    const int row2 = findRowForId(model2, 0x600);
    QVERIFY(row2 >= 0);
    QCOMPARE(cellText(model2, row2, tc::DELTA), QString("0.010000"));
    QCOMPARE(cellText(model2, row2, tc::FREQUENCY), QString("100 hz"));

    win2.close();
    disconnect(otherConn);
}

QTEST_MAIN(TestSnifferWindow)
#include "test_sniffer_window.moc"
