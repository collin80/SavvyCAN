#include <QtTest/QtTest>
#include <QCheckBox>
#include <QComboBox>
#include <QJsonArray>
#include <QPushButton>
#include <QJsonDocument>
#include <QLineEdit>
#include <QTableWidget>
#include <QTemporaryDir>
#include "isotp_handler.h"
#include "obd2_poller.h"
#include "re/obd2window.h"

class TestObd2Window : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void cleanup();

    void testFormatValues();
    void testTableBeforeDiscovery();
    void testPollTickedPids();
    void testValuesInTable();
    void testDiscoveryRebuildsTable();
    void testTicksKeptAcrossDiscovery();
    void testTimeoutsAndRefusals();
    void testNothingTicked();
    void testReadVin();
    void testWarnings();
    void testPollSetRoundTrip();
    void testPollSetFile();
    void testBadPollSets();
    void testCloseStopsPolling();
    void testHelp();
    void testMakeDbc();
    void testMakeDbcAfterDiscovery();
    void testMakeDbcFails();
    void testMakeDbcForEcus();
    void testPolledSignals();
    void testGraphPolledPids();
    void testClockWarning();
    void testPollerInItsOwnThread();
    void testDiscoveryWithTheCarsAnswers();
    void testDtcTab();
    void testUdsEcus();
    void testClearCodes();
    void testLinkState();
    void testReadDtcsForDashboard();
    void testDtcPollingForDashboard();
    void testPollSetForgiving();
    void testPollSetCoversAndMerge();
    void testPollSetForDashboard();
    void testScreenshot();

signals:
    void framesReceived(void*, const QVector<CommFrame>& frames);

private:
    void receive(quint32 id, const char *hex);
    void advance(qint64 ms) { now += ms; window->obd2Poller()->service(); }
    QString cell(quint32 ecu, quint8 pid, int column) const;
    std::unique_ptr<Obd2Window> makeWindow(std::unique_ptr<ISOTP_HANDLER> &handler, int numBuses = 2);

    qint64 now = 0;
    std::vector<CommFrame> sentFrames;
    QVector<CommFrame> dummyFrames;
    std::unique_ptr<ISOTP_HANDLER> isotp;
    std::unique_ptr<Obd2Window> window;
};

std::unique_ptr<Obd2Window> TestObd2Window::makeWindow(std::unique_ptr<ISOTP_HANDLER> &handler, int numBuses)
{
    auto pendingConn = [this](ISOTP_HANDLER* h) -> QMetaObject::Connection {
        return QObject::connect(this, &TestObd2Window::framesReceived, h,
            [h](void*, const QVector<CommFrame>& frames) { h->rapidFrames(frames); });
    };
    handler = std::make_unique<ISOTP_HANDLER>(
        dummyFrames,
        [this](const CommFrame& frame) { sentFrames.push_back(frame); },
        [numBuses]() -> int { return numBuses; },
        pendingConn);
    auto w = std::make_unique<Obd2Window>(new Obd2Poller(handler.get(), [this]() { return now; }), numBuses);
    return w;
}

void TestObd2Window::init()
{
    now = 1000;
    sentFrames.clear();
    window = makeWindow(isotp);
}

void TestObd2Window::cleanup()
{
    window.reset();
    isotp.reset();
}

void TestObd2Window::receive(quint32 id, const char *hex)
{
    CommFrame frame;
    frame.setBus(0);
    frame.setFrameId(id);
    QByteArray data = QByteArray::fromHex(hex);
    while (data.size() < 8) data.append(char(0x55));
    frame.setPayload(data);
    emit framesReceived(nullptr, {frame});
}

QString TestObd2Window::cell(quint32 ecu, quint8 pid, int column) const
{
    int row = window->rowFor(ecu, pid);
    if (row < 0) return "<no row>";
    return window->table()->item(row, column)->text();
}

void TestObd2Window::testFormatValues()
{
    QList<OBD2::Value> values;
    QVERIFY(OBD2::decode(*OBD2::findMode01Pid(0x0C), QByteArray::fromHex("1AF8"), values));
    QCOMPARE(Obd2Window::formatValues(values), QString("1726 rpm"));
    QVERIFY(OBD2::decode(*OBD2::findMode01Pid(0x0C), QByteArray::fromHex("1AF9"), values));
    QCOMPARE(Obd2Window::formatValues(values), QString("1726.25 rpm"));
    QVERIFY(OBD2::decode(*OBD2::findMode01Pid(0x05), QByteArray::fromHex("00"), values));
    QCOMPARE(Obd2Window::formatValues(values), QString("-40 degC"));
    QVERIFY(OBD2::decode(*OBD2::findMode01Pid(0x42), QByteArray::fromHex("3A99"), values));
    QCOMPARE(Obd2Window::formatValues(values), QString("15.001 V"));
    QVERIFY(OBD2::decode(*OBD2::findMode01Pid(0x14), QByteArray::fromHex("B480"), values));
    QCOMPARE(Obd2Window::formatValues(values), QString("O2S1_Voltage 0.9 V, O2S1_ShortTermFuelTrim 0 %"));
    QVERIFY(OBD2::decode(*OBD2::findMode01Pid(0x51), QByteArray::fromHex("08"), values));
    QCOMPARE(Obd2Window::formatValues(values), QString("Electric"));
    QVERIFY(OBD2::decode(*OBD2::findMode01Pid(0x06), QByteArray::fromHex("7F"), values));
    QCOMPARE(Obd2Window::formatValues(values), QString("-0.78 %"));
}

void TestObd2Window::testTableBeforeDiscovery()
{
    int expected = 0;
    for (const OBD2::PidInfo &info : OBD2::mode01Pids())
        if (!OBD2::isSupportBitmapPid(info.pid)) expected++;
    QCOMPARE(window->table()->rowCount(), expected);
    QCOMPARE(cell(0, 0x0C, Obd2Window::COL_ECU), QString("All (0x7DF)"));
    QCOMPARE(cell(0, 0x0C, Obd2Window::COL_NAME), QString("Engine speed"));
    QCOMPARE(cell(0, 0x0C, Obd2Window::COL_PID), QString("0x0C"));
    QCOMPARE(window->rowFor(0, 0x00), -1); //no bitmap rows
}

void TestObd2Window::testPollTickedPids()
{
    QTableWidgetItem *poll = window->table()->item(window->rowFor(0, 0x0D), Obd2Window::COL_POLL);
    poll->setCheckState(Qt::Checked); //as a click does
    window->startPolling();
    QVERIFY(window->obd2Poller()->isRunning());
    QCOMPARE(sentFrames.size(), 1u);
    QCOMPARE(sentFrames[0].frameId(), 0x7DFu);
    QCOMPARE(sentFrames[0].payload(), QByteArray::fromHex("02010DAAAAAAAAAA"));

    window->stopPolling();
    QVERIFY(!window->obd2Poller()->isRunning());
}

void TestObd2Window::testValuesInTable()
{
    window->setPolled(0, 0x0C, true);
    window->startPolling();
    receive(0x7E8, "04410C1AF8");
    QCOMPARE(cell(0, 0x0C, Obd2Window::COL_VALUE), QString("1726 rpm (0x7E8)"));
    QCOMPARE(cell(0, 0x0C, Obd2Window::COL_UPDATES), QString("1"));
    receive(0x7E9, "04410C1AF9");
    QCOMPARE(cell(0, 0x0C, Obd2Window::COL_VALUE), QString("1726.25 rpm (0x7E9)"));
    QCOMPARE(cell(0, 0x0C, Obd2Window::COL_UPDATES), QString("2"));
    QVERIFY(window->statusText().contains("Answers: 2"));
}

void TestObd2Window::testDiscoveryRebuildsTable()
{
    window->discover();
    QVERIFY(window->statusText().contains("Discovering"));
    receive(0x7E8, "06410098180001"); //0x01, 0x04, 0x05, 0x0C, 0x0D, 0x20
    advance(50);
    receive(0x7E8, "06412000000001"); //0x40
    advance(50); //the window's rate limit: 20 requests a second
    receive(0x7E8, "06414040000000"); //0x42

    QVERIFY(!window->obd2Poller()->isDiscovering());
    QCOMPARE(window->table()->rowCount(), 6);
    QCOMPARE(cell(0x7E8, 0x0C, Obd2Window::COL_ECU), QString("0x7E8"));
    QVERIFY(window->rowFor(0x7E8, 0x42) >= 0);
    QCOMPARE(window->rowFor(0, 0x0C), -1);
    QVERIFY(window->statusText().contains("0x7E8 (6 PIDs)"));

    QCheckBox *showAll = window->findChild<QCheckBox *>("showAllCheck");
    QVERIFY(showAll);
    showAll->setChecked(true);
    QVERIFY(window->table()->rowCount() > 80);
    showAll->setChecked(false);
    QCOMPARE(window->table()->rowCount(), 6);

    //polling a discovered PID goes to that ECU alone
    window->setPolled(0x7E8, 0x42, true);
    window->startPolling();
    advance(50);
    QCOMPARE(sentFrames.back().frameId(), 0x7E0u);
    QCOMPARE(sentFrames.back().payload(), QByteArray::fromHex("020142AAAAAAAAAA"));
}

void TestObd2Window::testTicksKeptAcrossDiscovery()
{
    window->setPolled(0, 0x0D, true, 500);
    window->discover();
    receive(0x7E8, "06410080000000"); //0x01 only
    advance(50);
    QCOMPARE(window->table()->rowCount(), 2); //0x01 for the ECU, and the ticked row for all ECUs
    QCOMPARE(window->table()->item(window->rowFor(0, 0x0D), Obd2Window::COL_POLL)->checkState(), Qt::Checked);
    QCOMPARE(cell(0, 0x0D, Obd2Window::COL_INTERVAL), QString("500"));
}

void TestObd2Window::testTimeoutsAndRefusals()
{
    window->setPolled(0x7E8, 0x0C, true);
    window->setPolled(0x7E8, 0x5C, true);
    window->startPolling();
    advance(50); //0x0C times out
    QCOMPARE(cell(0x7E8, 0x0C, Obd2Window::COL_TIMEOUTS), QString("1"));
    receive(0x7E8, "037F0112"); //0x5C refused
    QCOMPARE(cell(0x7E8, 0x5C, Obd2Window::COL_VALUE), QString("Not supported by this ECU"));
    QVERIFY(window->statusText().contains("Refused: 1"));
}

void TestObd2Window::testNothingTicked()
{
    window->startPolling();
    QVERIFY(!window->obd2Poller()->isRunning());
    QVERIFY(sentFrames.empty());
    QVERIFY(window->statusText().contains("Tick"));
}

void TestObd2Window::testReadVin()
{
    window->readVin(); //nothing discovered: the engine's usual address
    QCOMPARE(sentFrames.size(), 1u);
    QCOMPARE(sentFrames[0].frameId(), 0x7E0u);
    QCOMPARE(sentFrames[0].payload(), QByteArray::fromHex("020902AAAAAAAAAA"));
    receive(0x7E8, "1014490201314731");
    receive(0x7E8, "214A433534343452");
    receive(0x7E8, "2237323532333637");
    QCOMPARE(window->vinText(), QString("VIN (0x7E8): 1G1JC5444R7252367"));
}

void TestObd2Window::testWarnings()
{
    QVERIFY(window->warningText().isEmpty());
    window->setListenOnlyCheck([](int bus) { return bus == 1; });
    QVERIFY(window->warningText().isEmpty());
    QComboBox *bus = window->findChild<QComboBox *>("busCombo");
    bus->setCurrentIndex(1);
    QVERIFY(window->warningText().contains("listen-only"));
    QCOMPARE(window->obd2Poller()->bus(), 1);
    bus->setCurrentIndex(0);
    QVERIFY(window->warningText().isEmpty());

    std::unique_ptr<ISOTP_HANDLER> otherHandler;
    auto noBus = makeWindow(otherHandler, 0);
    QVERIFY(noBus->warningText().contains("No bus"));
    noBus.reset();
}

void TestObd2Window::testPollSetRoundTrip()
{
    window->setPolled(0, 0x0D, true, 0);
    window->setPolled(0x7E8, 0x05, true, 1000);
    window->setPolled(0, 0x0C, true);
    window->setPolled(0, 0x0C, false); //ticked and unticked again: not saved
    QJsonObject json = window->pollSetToJson();

    QCOMPARE(json["format"].toString(), QString("SavvyCAN OBD-II poll set"));
    QCOMPARE(json["version"].toInt(), 1);
    QCOMPARE(json["addressing"].toString(), QString("11-bit"));
    QCOMPARE(json["maxRequestRate"].toInt(), 20);
    QJsonArray items = json["items"].toArray();
    QCOMPARE(items.size(), 2);

    std::unique_ptr<ISOTP_HANDLER> otherHandler;
    auto other = makeWindow(otherHandler);
    QString error;
    QVERIFY2(other->pollSetFromJson(json, &error), qPrintable(error));
    QCOMPARE(other->table()->item(other->rowFor(0, 0x0D), Obd2Window::COL_POLL)->checkState(), Qt::Checked);
    int row = other->rowFor(0x7E8, 0x05); //an ECU that wasn't discovered there gets its row
    QVERIFY(row >= 0);
    QCOMPARE(other->table()->item(row, Obd2Window::COL_INTERVAL)->text(), QString("1000"));
    QCOMPARE(other->table()->item(other->rowFor(0, 0x0C), Obd2Window::COL_POLL)->checkState(), Qt::Unchecked);
    QCOMPARE(other->pollSetToJson(), json);

    //29-bit and another rate come back too
    json["addressing"] = "29-bit";
    json["maxRequestRate"] = 5;
    json["bus"] = 1;
    QVERIFY(other->pollSetFromJson(json, &error));
    QCOMPARE(other->obd2Poller()->addressing(), Obd2Poller::Addressing::Extended29Bit);
    QCOMPARE(other->obd2Poller()->bus(), 1);
    QCOMPARE(other->pollSetToJson()["maxRequestRate"].toInt(), 5);
    other.reset();
}

void TestObd2Window::testPollSetFile()
{
    QTemporaryDir dir;
    QString path = dir.filePath("engine.obd");
    window->setPolled(0, 0x0C, true, 100);
    QString error;
    QVERIFY(window->savePollSet(path, &error));

    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QVERIFY(QJsonDocument::fromJson(file.readAll()).isObject());
    file.close();

    window->setPolled(0, 0x0C, false);
    QVERIFY(window->loadPollSet(path, &error));
    QCOMPARE(window->table()->item(window->rowFor(0, 0x0C), Obd2Window::COL_POLL)->checkState(), Qt::Checked);
    QCOMPARE(cell(0, 0x0C, Obd2Window::COL_INTERVAL), QString("100"));

    QVERIFY(!window->loadPollSet(dir.filePath("missing.obd"), &error));
    QVERIFY(!error.isEmpty());
}

void TestObd2Window::testBadPollSets()
{
    QString error;
    QVERIFY(!window->pollSetFromJson(QJsonObject{{"format", "something else"}}, &error));
    QVERIFY(error.contains("isn't a SavvyCAN"));

    QJsonObject newer = window->pollSetToJson();
    newer["version"] = 99;
    QVERIFY(!window->pollSetFromJson(newer, &error));
    QVERIFY(error.contains("newer"));

    QJsonObject bad = window->pollSetToJson();
    bad["items"] = QJsonArray{QJsonObject{{"ecu", "all"}, {"pid", "0x1FF"}, {"intervalMs", 0}}};
    window->setPolled(0, 0x0D, true);
    QVERIFY(!window->pollSetFromJson(bad, &error));
    QVERIFY(error.contains("can't be read"));
    //nothing changed by a set that couldn't be read
    QCOMPARE(window->table()->item(window->rowFor(0, 0x0D), Obd2Window::COL_POLL)->checkState(), Qt::Checked);

    QTemporaryDir dir;
    QFile file(dir.filePath("broken.obd"));
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("{ not json");
    file.close();
    QVERIFY(!window->loadPollSet(file.fileName(), &error));
    QVERIFY(error.contains("Not a JSON"));
}

void TestObd2Window::testCloseStopsPolling()
{
    window->setPolled(0, 0x0C, true);
    window->show();
    window->startPolling();
    QVERIFY(window->obd2Poller()->isRunning());
    window->close();
    QVERIFY(!window->obd2Poller()->isRunning());
}

void TestObd2Window::testHelp()
{
    int shown = 0;
    window->setHelpCallback([&]() { shown++; });
    QTest::keyClick(window.get(), Qt::Key_F1);
    QCOMPARE(shown, 1);
    for (QPushButton *button : window->findChildren<QPushButton *>())
    {
        if (button->text() == "Help") button->click();
    }
    QCOMPARE(shown, 2);
}

void TestObd2Window::testMakeDbc()
{
    QString loadedPath;
    int loadedBus = -1;
    QList<quint32> loadedEcus;
    window->setDbcLoader([&](const QString &path, int bus, const QList<quint32> &ecus, QString *) {
        loadedPath = path;
        loadedBus = bus;
        loadedEcus = ecus;
        return true;
    });

    QTemporaryDir dir;
    QString path = dir.filePath("obd2.dbc");
    QString error;
    QVERIFY2(window->makeDbc(path, &error), qPrintable(error));
    QCOMPARE(loadedPath, path);
    QCOMPARE(loadedBus, 0);
    QCOMPARE(loadedEcus.size(), 8); //nothing discovered: 0x7E8-0x7EF
    QCOMPARE(loadedEcus.first(), 0x7E8u);
    QCOMPARE(loadedEcus.last(), 0x7EFu);
    QVERIFY(window->statusText().contains("attached to bus 0"));

    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QString text = QString::fromUtf8(file.readAll());
    QVERIFY(text.startsWith("VERSION"));
    QVERIFY(text.contains("BO_ 2024 OBD2_ECU_7E8: 8"));
    QVERIFY(text.contains("BO_ 2031 OBD2_ECU_7EF: 8"));
    QVERIFY(text.contains("SG_MUL_VAL_ 2024 PID_0C_EngineSpeed PID 12-12;"));

    //29-bit: the usual source addresses 0x10-0x17
    QComboBox *addressing = window->findChild<QComboBox *>("addressingCombo");
    QVERIFY(addressing);
    addressing->setCurrentIndex(1);
    QCOMPARE(window->dbcEcus().first(), 0x18DAF110u);
    QCOMPARE(window->dbcEcus().size(), 8);
}

void TestObd2Window::testMakeDbcAfterDiscovery()
{
    window->discover();
    receive(0x7E9, "06410080000000");
    receive(0x7E8, "06410080000000");
    advance(50);
    QCOMPARE(window->dbcEcus(), QList<quint32>({0x7E8, 0x7E9})); //only those found, in order
}

void TestObd2Window::testMakeDbcFails()
{
    window->setDbcLoader([](const QString &, int, const QList<quint32> &, QString *error) {
        *error = "already loaded";
        return false;
    });
    QTemporaryDir dir;
    QString error;
    QVERIFY(!window->makeDbc(dir.filePath("obd2.dbc"), &error));
    QCOMPARE(error, QString("already loaded"));

    QVERIFY(!window->makeDbc(dir.filePath("no/such/folder/obd2.dbc"), &error));
    QVERIFY(!error.isEmpty());
}

void TestObd2Window::testMakeDbcForEcus()
{
    //a dashboard's missing OBD DBC: the ECUs and bus it names, not the poller's
    QString loadedPath;
    int loadedBus = -1;
    QList<quint32> loadedEcus;
    window->setDbcLoader([&](const QString &path, int bus, const QList<quint32> &ecus, QString *) {
        loadedPath = path;
        loadedBus = bus;
        loadedEcus = ecus;
        return true;
    });
    QTemporaryDir dir;
    const QString path = dir.filePath("OBD2_bus2.dbc");
    QString error;
    QVERIFY2(window->makeDbc(path, 2, {0x7E9}, &error), qPrintable(error));
    QCOMPARE(loadedPath, path);
    QCOMPARE(loadedBus, 2);
    QCOMPARE(loadedEcus, QList<quint32>{0x7E9});
    QVERIFY(window->statusText().contains("attached to bus 2"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QString text = QString::fromUtf8(file.readAll());
    QVERIFY(text.contains("BO_ 2025 OBD2_ECU_7E9: 8"));
    QVERIFY(!text.contains("OBD2_ECU_7E8"));

    QVERIFY(!window->makeDbc(dir.filePath("none.dbc"), 0, {}, &error));
    QCOMPARE(error, QString("No ECUs to write the DBC for."));
    QVERIFY(!QFile::exists(dir.filePath("none.dbc")));
}

void TestObd2Window::testPolledSignals()
{
    QVERIFY(window->polledSignals().isEmpty());
    window->setPolled(0, 0x0C, true);        //all ECUs: one signal for each of the 8
    window->setPolled(0x7E8, 0x14, true);    //an oxygen sensor: two values
    QList<Obd2Window::GraphSignal> sigs = window->polledSignals();
    QCOMPARE(sigs.size(), 10);
    QVERIFY(sigs.contains({0x7E8, "PID_0C_EngineSpeed"}));
    QVERIFY(sigs.contains({0x7EF, "PID_0C_EngineSpeed"}));
    QVERIFY(sigs.contains({0x7E8, "PID_14_O2S1_Voltage"}));
    QVERIFY(sigs.contains({0x7E8, "PID_14_O2S1_ShortTermFuelTrim"}));
}

void TestObd2Window::testGraphPolledPids()
{
    window->graphPolledPids();
    QVERIFY(window->statusText().contains("Tick"));

    int calls = 0;
    QList<Obd2Window::GraphSignal> got;
    window->setGraphOpener([&](int bus, const QList<Obd2Window::GraphSignal> &sigs, QString *error) {
        calls++;
        got = sigs;
        if (bus != 0) return false;
        *error = "No DBC file on bus 0";
        return false;
    });
    window->setPolled(0x7E8, 0x0D, true);
    window->graphPolledPids();
    QCOMPARE(calls, 1);
    QCOMPARE(got, QList<Obd2Window::GraphSignal>({{0x7E8, "PID_0D_VehicleSpeed"}}));
    QVERIFY(window->statusText().contains("No DBC file"));

    for (QPushButton *button : window->findChildren<QPushButton *>())
    {
        if (button->text() == "Graph Polled PIDs") button->click();
    }
    QCOMPARE(calls, 2);
}

void TestObd2Window::testClockWarning()
{
    bool separateClocks = true;
    window->setClockCheck([&]() { return separateClocks; });
    QVERIFY(window->warningText().contains("Use system clock"));

    window->setListenOnlyCheck([](int) { return true; });
    QVERIFY(window->warningText().contains("listen-only")); //both at once
    QVERIFY(window->warningText().contains("Use system clock"));

    window->setListenOnlyCheck([](int) { return false; });
    separateClocks = false;
    window->show(); //checked again when the window opens
    QVERIFY(window->warningText().isEmpty());
}

// As SavvyCAN runs it: the poller in a worker thread, answers posted from another thread
void TestObd2Window::testPollerInItsOwnThread()
{
    qRegisterMetaType<CommFrame>("CommFrame");
    QMutex sentMutex;
    QList<CommFrame> sent;
    auto *handler = new ISOTP_HANDLER(dummyFrames,
        [&](const CommFrame &frame) { QMutexLocker l(&sentMutex); sent.append(frame); },
        []() -> int { return 2; },
        ISOTP_HANDLER::PendingConnection<ISOTP_HANDLER>());
    auto *poller = new Obd2Poller(handler);
    handler->setParent(poller);
    auto threaded = std::make_unique<Obd2Window>(poller, 2);
    threaded->runPollerInThread();
    QVERIFY(threaded->pollerInThread());
    QVERIFY(poller->thread() != QThread::currentThread());

    threaded->setPolled(0x7E8, 0x0C, true);
    threaded->startPolling();
    QTRY_VERIFY(threaded->pollerState().running);
    auto lastSent = [&]() { QMutexLocker l(&sentMutex); return sent.isEmpty() ? QByteArray() : sent.last().payload(); };
    QTRY_COMPARE(lastSent(), QByteArray::fromHex("02010CAAAAAAAAAA"));

    CommFrame reply;
    reply.setFrameId(0x7E8);
    reply.setPayload(QByteArray::fromHex("04410C1AF8555555"));
    QVERIFY(QMetaObject::invokeMethod(poller, "gotTargettedFrame", Qt::QueuedConnection, Q_ARG(CommFrame, reply)));
    int row = threaded->rowFor(0x7E8, 0x0C);
    QTRY_COMPARE(threaded->table()->item(row, Obd2Window::COL_VALUE)->text(), QString("1726 rpm"));
    QTRY_VERIFY(threaded->pollerState().stats.replies >= 1);
    QTRY_VERIFY(threaded->statusText().contains("Answers: "));

    threaded->stopPolling();
    QTRY_VERIFY(!threaded->pollerState().running);
    threaded.reset(); //deletes the poller in its thread and joins the thread
}

// The Astra J's answers through the window: after 0x20, discovery has to go on to 0x40
void TestObd2Window::testDiscoveryWithTheCarsAnswers()
{
    window->discover();
    receive(0x7E8, "064100BE3FB813AA");
    advance(50);
    QCOMPARE(sentFrames.back().payload().left(3), QByteArray::fromHex("020120"));
    receive(0x7E8, "0641208007A011AA");
    for (int i = 0; i < 30 && sentFrames.size() < 3; i++) advance(2);
    QCOMPARE(sentFrames.back().payload().left(3), QByteArray::fromHex("020140"));
}

//with SAVVYCAN_SCREENSHOTS set to a folder, the window is saved there as a picture
void TestObd2Window::testScreenshot()
{
    window->discover();
    receive(0x7E8, "064100BE3FA813");
    advance(50);
    receive(0x7E8, "06412080000001");
    advance(50);
    receive(0x7E8, "06414040000000");
    QVERIFY(!window->obd2Poller()->isDiscovering());
    window->setPolled(0x7E8, 0x0C, true);
    window->setPolled(0x7E8, 0x0D, true);
    window->setPolled(0x7E8, 0x05, true, 1000);
    window->setPolled(0x7E8, 0x42, true, 500);
    advance(50);
    window->startPolling();
    QHash<char, const char *> replies = {{0x0C, "04410C1AF8"}, {0x0D, "03410D32"}, {0x05, "0341057B"},
                                         {0x42, "0441423A98"}};
    for (int i = 0; i < 8; i++)
    {
        receive(0x7E8, replies.value(sentFrames.back().payload()[2]));
        advance(50);
    }
    window->readVin(); //goes out once the poll request outstanding is answered
    receive(0x7E8, replies.value(sentFrames.back().payload()[2]));
    advance(50);
    QCOMPARE(sentFrames.back().payload().left(3), QByteArray::fromHex("020902"));
    receive(0x7E8, "1014490201314731");
    receive(0x7E8, "214A433534343452");
    receive(0x7E8, "2237323532333637");
    QCOMPARE(cell(0x7E8, 0x0D, Obd2Window::COL_VALUE), QString("50 km/h"));

    const QString dir = qEnvironmentVariable("SAVVYCAN_SCREENSHOTS");
    if (!dir.isEmpty())
    {
        window->show();
        window->grab().save(dir + "/obd2-window.png");
    }
}


// The DTCs tab: read once, codes listed (present first), a second read clearing one, refused modes named,
// polling them with the PIDs, poll sets keeping the setting
void TestObd2Window::testDtcTab()
{
    QCOMPARE(window->tabWidget()->count(), 2);
    window->readDtcs();
    QVERIFY(window->dtcStatusText().contains("Discover"));

    window->discover();
    receive(0x7E8, "06410080000000");
    advance(50);
    QCOMPARE(window->pollerState().ecus.size(), 1);

    const size_t start = sentFrames.size();
    window->readDtcs();
    QCOMPARE(sentFrames.size(), start + 1);
    QCOMPARE(sentFrames.back().payload(), QByteArray::fromHex("0103AAAAAAAAAAAA"));
    receive(0x7E8, "06430203010171"); //stored: P0301, P0171
    advance(50); //the window's rate limit: 20 requests a second
    receive(0x7E8, "024700");
    advance(50); //the window's rate limit: 20 requests a second
    receive(0x7E8, "037F0A11"); //no permanent codes from this ECU
    QTableWidget *t = window->dtcTable();
    QCOMPARE(t->rowCount(), 2);
    QCOMPARE(t->item(0, Obd2Window::DTC_COL_CODE)->text(), QString("P0171"));
    QCOMPARE(t->item(1, Obd2Window::DTC_COL_CODE)->text(), QString("P0301"));
    QCOMPARE(t->item(0, Obd2Window::DTC_COL_KIND)->text(), QString("stored"));
    QCOMPARE(t->item(0, Obd2Window::DTC_COL_PRESENT)->text(), QString("yes"));
    QVERIFY(window->dtcStatusText().contains("2 DTCs present"));
    QVERIFY(window->dtcStatusText().contains("permanent (0A)"));

    //read again: P0171 has gone
    window->readDtcs();
    receive(0x7E8, "0443010301");
    QCOMPARE(t->rowCount(), 2);
    QCOMPARE(t->item(0, Obd2Window::DTC_COL_CODE)->text(), QString("P0301"));
    QCOMPARE(t->item(0, Obd2Window::DTC_COL_TIMES)->text(), QString("2"));
    QCOMPARE(t->item(1, Obd2Window::DTC_COL_CODE)->text(), QString("P0171"));
    QCOMPARE(t->item(1, Obd2Window::DTC_COL_PRESENT)->text(), QString("cleared"));
    QVERIFY(window->dtcStatusText().contains("1 DTC present"));

    //while polling, with no PIDs ticked: DTCs alone are enough to start
    window->setDtcPolling(true, 2);
    QVERIFY(window->isDtcPolling());
    QCOMPARE(window->obd2Poller()->dtcInterval(), 2000);
    window->startPolling();
    QVERIFY(window->obd2Poller()->isRunning());
    window->stopPolling();

    //poll sets keep it
    QJsonObject json = window->pollSetToJson();
    QCOMPARE(json["dtcIntervalMs"].toInt(), 2000);
    window->setDtcPolling(false);
    QCOMPARE(window->obd2Poller()->dtcInterval(), 0);
    QVERIFY(window->pollSetFromJson(json));
    QVERIFY(window->isDtcPolling());
    QCOMPARE(window->obd2Poller()->dtcInterval(), 2000);
    json.remove("dtcIntervalMs"); //an older poll set: off
    QVERIFY(window->pollSetFromJson(json));
    QVERIFY(!window->isDtcPolling());

    //the list empties on request, and with another bus
    window->clearDtcList();
    QCOMPARE(t->rowCount(), 0);
    window->readDtcs();
    receive(0x7E8, "0443010301");
    QCOMPARE(t->rowCount(), 1);
    window->findChild<QComboBox *>("busCombo")->setCurrentIndex(1);
    QCOMPARE(t->rowCount(), 0);
}


// UDS ECUs in the DTCs tab: listed by request and reply ID, read with 19 02, named in the list, kept in poll sets
void TestObd2Window::testUdsEcus()
{
    window->setUdsEcus({{0x7A0, 0x7A8, "Gateway"}});
    QCOMPARE(window->obd2Poller()->udsEcus().size(), 1);
    QVERIFY(window->udsEcuError().isEmpty());

    window->readDtcs(); //no discovery needed for a UDS ECU
    QCOMPARE(sentFrames.back().frameId(), 0x7A0u);
    QCOMPARE(sentFrames.back().payload(), QByteArray::fromHex("031902FFAAAAAAAA"));
    receive(0x7A8, "075902FF03011C2F"); //P0301-1C: failing now, pending, confirmed
    QTableWidget *t = window->dtcTable();
    QCOMPARE(t->rowCount(), 1);
    QCOMPARE(t->item(0, Obd2Window::DTC_COL_ECU)->text(), QString("Gateway (0x7A8)"));
    QCOMPARE(t->item(0, Obd2Window::DTC_COL_CODE)->text(), QString("P0301-1C"));
    QVERIFY(t->item(0, Obd2Window::DTC_COL_KIND)->text().startsWith("UDS: failing now"));
    QCOMPARE(t->item(0, Obd2Window::DTC_COL_PRESENT)->text(), QString("yes"));

    //the code no longer failing or confirmed: listed, but not present
    advance(50);
    window->readDtcs();
    receive(0x7A8, "075902FF03011C20");
    QCOMPARE(t->item(0, Obd2Window::DTC_COL_PRESENT)->text(), QString("cleared"));

    //an ECU that refuses is named
    advance(50);
    window->readDtcs();
    receive(0x7A8, "037F1911");
    QVERIFY(window->dtcStatusText().contains("Gateway (0x7A8) doesn't support 19 02"));

    //rows that can't be used are named, and left out
    QTableWidget *u = window->udsTable();
    u->setRowCount(2);
    u->setItem(1, 0, new QTableWidgetItem("Typo"));
    u->setItem(1, 1, new QTableWidgetItem("zz"));
    u->setItem(1, 2, new QTableWidgetItem("7B8"));
    QVERIFY(window->udsEcuError().contains("Typo"));
    QCOMPARE(window->udsEcus().size(), 1);
    u->item(1, 1)->setText("7B8");
    QVERIFY(window->udsEcuError().contains("differ"));
    u->item(1, 1)->setText("0x7B0");
    QVERIFY(window->udsEcuError().isEmpty());
    QCOMPARE(window->obd2Poller()->udsEcus().size(), 2);

    //poll sets keep them, and the status mask
    window->findChild<QLineEdit *>("udsMaskEdit")->setText("09");
    window->setUdsEcus(window->udsEcus()); //what editing the mask then leaving it does
    QJsonObject json = window->pollSetToJson();
    QCOMPARE(json["udsEcus"].toArray().size(), 2);
    QCOMPARE(json["udsStatusMask"].toString(), QString("0x09"));
    window->setUdsEcus({});
    QCOMPARE(window->obd2Poller()->udsEcus().size(), 0);
    QVERIFY(window->pollSetFromJson(json));
    QCOMPARE(window->udsEcus().size(), 2);
    QCOMPARE(window->udsEcus().first().name, QString("Gateway"));
    QCOMPARE(window->obd2Poller()->udsStatusMask(), quint8(0x09));
    json.remove("udsEcus");
    json.remove("udsStatusMask");
    QVERIFY(window->pollSetFromJson(json)); //an older poll set: none
    QVERIFY(window->udsEcus().isEmpty());
    QCOMPARE(window->obd2Poller()->udsStatusMask(), quint8(0xFF));
}

// Clear Codes in ECU...: which ECU, what it does, nothing sent until confirmed, and how the ECU answered
void TestObd2Window::testLinkState()
{
    //what the dashboard sees before anything is set
    PollerStatus s = window->linkState();
    QVERIFY(s.exists);
    QVERIFY(!s.running);
    QCOMPARE(s.bus, 0);
    QVERIFY(!s.addressing29);
    QVERIFY(s.items.isEmpty());
    QCOMPARE(s.dtcIntervalMs, 0);
    QVERIFY(s.udsEcus.isEmpty());
    QVERIFY(s.startedBy.isEmpty());
    QVERIFY(s.problem.isEmpty());
    QVERIFY(!s.readsObdDtcs());
    QVERIFY(!s.readsUdsDtcs());

    QSignalSpy changed(window.get(), &Obd2Window::linkStateChanged);
    QCoreApplication::processEvents();
    changed.clear();

    //a whole poll set loaded tells the dashboard once
    QJsonObject json;
    json["format"] = "SavvyCAN OBD-II poll set";
    json["version"] = 1;
    json["bus"] = 1;
    json["items"] = QJsonArray{QJsonObject{{"ecu", "all"}, {"pid", "0x0C"}, {"intervalMs", 0}},
                               QJsonObject{{"ecu", "all"}, {"pid", "0x05"}, {"intervalMs", 1000}}};
    json["dtcIntervalMs"] = 5000;
    json["udsEcus"] = QJsonArray{QJsonObject{{"name", "BCM"}, {"request", "0x7E2"}, {"reply", "0x7EA"}}};
    json["udsStatusMask"] = "0x2F";
    QVERIFY(window->pollSetFromJson(json));
    QCOMPARE(changed.count(), 0); //not until the event loop runs
    QCoreApplication::processEvents();
    QCOMPARE(changed.count(), 1);
    s = window->linkState();
    QCOMPARE(s.bus, 1);
    QCOMPARE(s.items.size(), 2);
    QCOMPARE(s.items[0].pid, quint8(0x05)); //table order
    QCOMPARE(s.items[0].intervalMs, 1000);
    QCOMPARE(s.items[0].ecuReplyId, 0u);
    QCOMPARE(s.items[1].pid, quint8(0x0C));
    QCOMPARE(s.dtcIntervalMs, 5000);
    QCOMPARE(s.udsEcus.size(), 1);
    QCOMPARE(s.udsEcus[0].name, QString("BCM"));
    QCOMPARE(s.udsEcus[0].requestId, 0x7E2u);
    QCOMPARE(s.udsEcus[0].replyId, 0x7EAu);
    QCOMPARE(s.udsStatusMask, quint8(0x2F));
    QVERIFY(s.readsObdDtcs());
    QVERIFY(s.readsUdsDtcs());

    //started for a dashboard: named until the user changes the poll
    changed.clear();
    QVERIFY(window->startPollingFor("/cars/astra.sdash"));
    QCoreApplication::processEvents();
    QCOMPARE(changed.count(), 1);
    s = window->linkState();
    QVERIFY(s.running);
    QCOMPARE(s.startedBy, QString("/cars/astra.sdash"));
    QCOMPARE(window->startedBy(), QString("/cars/astra.sdash"));

    //timeouts and replies change the stats, not what the dashboard shows: no signal for them
    changed.clear();
    const size_t before = sentFrames.size();
    advance(100); //the first request times out, the next goes
    QVERIFY(sentFrames.size() > before);
    QVERIFY(window->pollerState().stats.timeouts > 0);
    QCoreApplication::processEvents();
    QCOMPARE(changed.count(), 0);

    //each change the user makes takes the poll over
    window->setPolled(0, 0x0D, true);
    QVERIFY(window->startedBy().isEmpty());
    QVERIFY(window->startPollingFor("/cars/astra.sdash")); //already running: still the dashboard's again
    QCOMPARE(window->startedBy(), QString("/cars/astra.sdash"));
    window->setDtcPolling(true, 10);
    QVERIFY(window->startedBy().isEmpty());
    window->startPollingFor("/cars/astra.sdash");
    window->setUdsEcus({});
    QVERIFY(window->startedBy().isEmpty());
    window->startPollingFor("/cars/astra.sdash");
    QTableWidgetItem *poll = window->table()->item(window->rowFor(0, 0x0D), Obd2Window::COL_POLL);
    poll->setCheckState(Qt::Unchecked); //as a click does
    QVERIFY(window->startedBy().isEmpty());
    window->startPollingFor("/cars/astra.sdash");
    window->startPolling(); //Start Polling here: the user's
    QVERIFY(window->startedBy().isEmpty());
    window->startPollingFor("/cars/astra.sdash");
    changed.clear();
    window->stopPolling();
    QVERIFY(window->startedBy().isEmpty());
    QCoreApplication::processEvents();
    QVERIFY(changed.count() >= 1);
    QVERIFY(!window->linkState().running);

    //nothing to poll: not started, and not the dashboard's
    window->setPolled(0, 0x0C, false);
    window->setPolled(0, 0x05, false);
    window->setDtcPolling(false);
    QVERIFY(!window->startPollingFor("/cars/astra.sdash"));
    QVERIFY(window->startedBy().isEmpty());
    QVERIFY(!window->linkState().running);

    //another bus or addressing is a change too, and the ECUs found go with it
    changed.clear();
    window->findChild<QComboBox *>("busCombo")->setCurrentIndex(0);
    QCoreApplication::processEvents();
    QVERIFY(changed.count() >= 1);
    QCOMPARE(window->linkState().bus, 0);

    //why nothing can be sent
    window->setListenOnlyCheck([](int) { return true; });
    QVERIFY(window->linkState().problem.contains("listen-only"));
}

void TestObd2Window::testReadDtcsForDashboard()
{
    //nothing found and no UDS ECU: the ECUs are found first, and none answers
    QString said = window->readDtcsForDashboard();
    QCOMPARE(said, QString("Finding the ECUs on bus 0 first..."));
    QCOMPARE(sentFrames.back().frameId(), 0x7DFu);
    QCOMPARE(sentFrames.back().payload(), QByteArray::fromHex("020100AAAAAAAAAA"));
    size_t sent = sentFrames.size();
    advance(60);
    QVERIFY(window->pollerState().ecus.isEmpty());
    QCOMPARE(window->dtcStatusText(), QString("No ECU answered on bus 0."));
    QCOMPARE(sentFrames.size(), sent); //no DTC request
    QCoreApplication::processEvents();
    QCOMPARE(window->linkState().dtcStatus, QString("No ECU answered on bus 0."));

    //again, and the engine ECU answers: the codes are read once it's found
    said = window->readDtcsForDashboard();
    QVERIFY(said.startsWith("Finding the ECUs"));
    receive(0x7E8, "06410080000000");
    advance(50);
    QCOMPARE(window->pollerState().ecus.size(), 1);
    QCOMPARE(sentFrames.back().frameId(), 0x7E0u);
    QCOMPARE(sentFrames.back().payload(), QByteArray::fromHex("0103AAAAAAAAAAAA"));
    receive(0x7E8, "06430203010171");
    QCOMPARE(window->dtcTable()->rowCount(), 2);

    //ECUs found: read at once, as Read DTCs Now does
    advance(50);
    receive(0x7E8, "024700");
    advance(50);
    receive(0x7E8, "024A00");
    advance(50);
    sent = sentFrames.size();
    said = window->readDtcsForDashboard();
    QVERIFY(!said.isEmpty()); //"Reading DTCs...", or already the last read's summary
    QCOMPARE(sentFrames.size(), sent + 1);
    QCOMPARE(sentFrames.back().payload(), QByteArray::fromHex("0103AAAAAAAAAAAA"));

    //a listen-only bus: nothing goes out, and the reason is given
    advance(200);
    window->setListenOnlyCheck([](int) { return true; });
    sent = sentFrames.size();
    said = window->readDtcsForDashboard();
    QVERIFY(said.contains("listen-only"));
    QCOMPARE(window->dtcStatusText(), said);
    QCOMPARE(sentFrames.size(), sent);

    //a UDS ECU listed and nothing found: read at once, without finding the OBD-II ECUs
    window.reset();
    isotp.reset();
    sentFrames.clear();
    window = makeWindow(isotp);
    window->setUdsEcus({{0x7A0, 0x7A8, "Gateway"}});
    said = window->readDtcsForDashboard();
    QCOMPARE(said, QString("Reading DTCs..."));
    QCOMPARE(sentFrames.back().frameId(), 0x7A0u);
    QCOMPARE(sentFrames.back().payload(), QByteArray::fromHex("031902FFAAAAAAAA"));
}

void TestObd2Window::testDtcPollingForDashboard()
{
    //on, with nothing found: the ECUs are found, then the poll starts, the dashboard's
    QString said = window->setDtcPollingForDashboard(true, 5, "/cars/astra.sdash");
    QCOMPARE(said, QString("Finding the ECUs on bus 0 first..."));
    QVERIFY(window->isDtcPolling());
    QVERIFY(!window->obd2Poller()->isRunning());
    receive(0x7E8, "06410080000000");
    advance(50);
    QVERIFY(window->obd2Poller()->isRunning());
    QCOMPARE(window->obd2Poller()->dtcInterval(), 5000);
    QCOMPARE(window->startedBy(), QString("/cars/astra.sdash"));
    QCOMPARE(window->dtcStatusText(), QString("Reading DTCs every 5 s."));

    //off, with no PIDs ticked: nothing left to ask, so the poll stops
    said = window->setDtcPollingForDashboard(false, 5, "/cars/astra.sdash");
    QCOMPARE(said, QString("DTCs are no longer read while polling."));
    QVERIFY(!window->isDtcPolling());
    QVERIFY(!window->obd2Poller()->isRunning());
    QVERIFY(window->startedBy().isEmpty());

    //ECUs found and a PID ticked: starts at once; off keeps the PID polling
    window->setPolled(0, 0x0C, true);
    said = window->setDtcPollingForDashboard(true, 10, "/cars/astra.sdash");
    QCOMPARE(said, QString("Reading DTCs every 10 s."));
    QVERIFY(window->obd2Poller()->isRunning());
    QCOMPARE(window->obd2Poller()->dtcInterval(), 10000);
    QCOMPARE(window->startedBy(), QString("/cars/astra.sdash"));
    window->setDtcPollingForDashboard(false, 10, "/cars/astra.sdash");
    QVERIFY(window->obd2Poller()->isRunning());
    QCOMPARE(window->obd2Poller()->dtcInterval(), 0);

    //already running (the user's): turned on, and still running
    window->startPolling();
    QVERIFY(window->startedBy().isEmpty());
    said = window->setDtcPollingForDashboard(true, 5, "/cars/astra.sdash");
    QCOMPARE(said, QString("Reading DTCs every 5 s."));
    QVERIFY(window->isDtcPolling());
    window->stopPolling();

    //a listen-only bus: refused, and the box isn't ticked
    window->setDtcPolling(false);
    window->setListenOnlyCheck([](int) { return true; });
    said = window->setDtcPollingForDashboard(true, 5, "/cars/astra.sdash");
    QVERIFY(said.contains("listen-only"));
    QVERIFY(!window->isDtcPolling());
    QVERIFY(!window->obd2Poller()->isRunning());
}

void TestObd2Window::testPollSetForgiving()
{
    using OBD2PollSet::PollSet;
    //written by hand or by an AI: no format, numbers or hex with or without 0x, "ecu" left out, the mask as a number
    QJsonObject json = QJsonDocument::fromJson(R"({"bus": "1", "addressing": "29-bit",
        "items": [{"pid": 12}, {"ecu": "7e8", "pid": "0D", "intervalMs": 1000}, {"ecu": 2024, "pid": "0x05"}],
        "dtcIntervalMs": 5000, "udsEcus": [{"name": "BCM", "request": "7E2", "reply": 2026}],
        "udsStatusMask": 9})").object();
    PollSet set;
    QString error;
    QVERIFY2(PollSet::fromJson(json, &set, &error), qPrintable(error));
    QCOMPARE(set.bus, 1);
    QVERIFY(set.addressing29);
    QCOMPARE(set.items.size(), 3);
    QCOMPARE(set.items[0].ecu, 0u); //all ECUs
    QCOMPARE(set.items[0].pid, quint8(0x0C));
    QCOMPARE(set.items[1].ecu, 0x7E8u);
    QCOMPARE(set.items[1].pid, quint8(0x0D));
    QCOMPARE(set.items[1].intervalMs, 1000);
    QCOMPARE(set.items[2].ecu, 2024u); //0x7E8 again
    QCOMPARE(set.udsEcus.size(), 1);
    QCOMPARE(set.udsEcus[0].request, 0x7E2u);
    QCOMPARE(set.udsEcus[0].reply, 0x7EAu);
    QCOMPARE(set.udsStatusMask, 9);
    QCOMPARE(set.describe(), QString("3 PIDs from 2 ECUs, DTCs every 5 s and UDS codes from BCM on bus 1 (29-bit)"));

    //the mask as SavvyCAN writes it, and without 0x
    json["udsStatusMask"] = "0x2F";
    QVERIFY(PollSet::fromJson(json, &set));
    QCOMPARE(set.udsStatusMask, 0x2F);
    json["udsStatusMask"] = "2f";
    QVERIFY(PollSet::fromJson(json, &set));
    QCOMPARE(set.udsStatusMask, 0x2F);

    //round trip through what SavvyCAN writes
    PollSet again;
    QVERIFY(PollSet::fromJson(set.toJson(), &again));
    QVERIFY(again == set);
    QCOMPARE(set.toJson()["items"].toArray()[0].toObject()["ecu"].toString(), QString("all"));

    //what can't be read: nothing comes back changed
    PollSet untouched = set;
    for (const char *bad : {R"({"items": [{"pid": "0x1FF"}]})", R"({"items": [{"pid": "zz"}]})",
                            R"({"items": [{"ecu": "0x7E8"}]})", R"({"items": [{"pid": -1}]})",
                            R"({"udsEcus": [{"name": "BCM", "request": "0x7E2"}]})", R"({"udsStatusMask": "0x100"})"})
    {
        QVERIFY2(!PollSet::fromJson(QJsonDocument::fromJson(bad).object(), &untouched, &error), bad);
        QVERIFY(!error.isEmpty());
        QVERIFY(untouched == set);
    }

    //descriptions
    PollSet one;
    one.bus = 0;
    one.items = {{0x7E8, 0x0C, 0}};
    QCOMPARE(one.describe(), QString("1 PID from 0x7E8 on bus 0"));
    one.items = {{0, 0x0C, 0}, {0, 0x0D, 0}};
    one.dtcIntervalMs = 2500;
    QCOMPARE(one.describe(), QString("2 PIDs from all ECUs and DTCs every 2.5 s on bus 0"));
    QCOMPARE(PollSet().describe(), QString("nothing on bus 0"));
    QVERIFY(PollSet().isEmpty());
}

void TestObd2Window::testPollSetCoversAndMerge()
{
    using namespace OBD2PollSet;
    PollSet running;
    running.bus = 1;
    running.items = {{0x7E8, 0x0C, 0}, {0, 0x05, 1000}};
    running.dtcIntervalMs = 5000;
    running.udsEcus = {{"BCM", 0x7E2, 0x7EA}};

    auto want = [](std::initializer_list<Item> items, int dtcMs = 0, QList<UdsEcu> uds = {}) {
        PollSet s;
        s.bus = 1;
        s.items = items;
        s.dtcIntervalMs = dtcMs;
        s.udsEcus = uds;
        return s;
    };
    QVERIFY(covers(running, want({})));
    QVERIFY(covers(running, want({{0x7E8, 0x0C, 0}})));
    QVERIFY(covers(running, want({{0x7E8, 0x0C, 500}})));   //asked as often as possible covers any interval
    QVERIFY(covers(running, want({{0x7E8, 0x05, 2000}})));  //all ECUs covers one; 1 s covers 2 s
    QVERIFY(!covers(running, want({{0x7E8, 0x05, 500}})));  //not as often
    QVERIFY(!covers(running, want({{0x7E8, 0x05, 0}})));    //"as often as possible" needs 0
    QVERIFY(!covers(running, want({{0, 0x0C, 0}})));        //one ECU doesn't cover all
    QVERIFY(!covers(running, want({{0x7E8, 0x0D, 0}})));    //another PID
    QVERIFY(covers(running, want({}, 10000)));
    QVERIFY(!covers(running, want({}, 2000)));               //DTCs not as often
    QVERIFY(covers(running, want({}, 0, {{"Body", 0x7E2, 0x7EA}}))); //by reply ID
    QVERIFY(!covers(running, want({}, 0, {{"ABS", 0x7E3, 0x7EB}})));
    PollSet otherBus = want({});
    otherBus.bus = 0;
    QVERIFY(!covers(running, otherBus));
    PollSet otherAddressing = want({});
    otherAddressing.addressing29 = true;
    QVERIFY(!covers(running, otherAddressing));
    QVERIFY(!sameBus(running, otherAddressing));

    //merged: the union, the shorter interval wins, the shorter DTC interval, UDS ECUs joined by reply ID
    const PollSet added = want({{0, 0x05, 200}, {0x7E8, 0x0D, 0}}, 2000, {{"BCM2", 0x7E2, 0x7EA}, {"ABS", 0x7E3, 0x7EB}});
    PollSet both = merged(running, added);
    QCOMPARE(both.bus, 1);
    QCOMPARE(both.items.size(), 3);
    QCOMPARE(both.items[0], (Item{0x7E8, 0x0C, 0}));
    QCOMPARE(both.items[1], (Item{0, 0x05, 200}));
    QCOMPARE(both.items[2], (Item{0x7E8, 0x0D, 0}));
    QCOMPARE(both.dtcIntervalMs, 2000);
    QCOMPARE(both.udsEcus.size(), 2);
    QCOMPARE(both.udsEcus[0].name, QString("BCM")); //the running one's stays
    QVERIFY(covers(both, running));
    QVERIFY(covers(both, added));
    PollSet noDtcs = running;
    noDtcs.dtcIntervalMs = 0;
    QCOMPARE(merged(noDtcs, added).dtcIntervalMs, 2000);
    QCOMPARE(merged(running, want({})).dtcIntervalMs, 5000);
}

void TestObd2Window::testPollSetForDashboard()
{
    const QJsonObject obd2 = QJsonDocument::fromJson(R"({"bus": 1, "items": [{"ecu": "0x7E8", "pid": "0x0C"},
        {"ecu": "0x7E8", "pid": "0x05", "intervalMs": 1000}], "udsStatusMask": "0x08"})").object();

    //Load: set, not started, not the dashboard's
    QString said = window->usePollSetForDashboard(obd2, PollerLink::Use::Load, "/cars/astra.sdash");
    QCOMPARE(said, QString("Loaded 2 PIDs from 0x7E8 on bus 1; not started."));
    QVERIFY(!window->obd2Poller()->isRunning());
    QCOMPARE(window->currentPollSet().bus, 1);
    QCOMPARE(window->currentPollSet().items.size(), 2);
    QCOMPARE(window->findChild<QLineEdit *>("udsMaskEdit")->text(), QString("08"));
    QVERIFY(window->startedBy().isEmpty());

    //Start: running, the dashboard's
    said = window->usePollSetForDashboard(obd2, PollerLink::Use::Start, "/cars/astra.sdash");
    QCOMPARE(said, QString("Polling 2 PIDs from 0x7E8 on bus 1."));
    QVERIFY(window->obd2Poller()->isRunning());
    QCOMPARE(window->startedBy(), QString("/cars/astra.sdash"));
    QCOMPARE(window->linkState().startedBy, QString("/cars/astra.sdash"));

    //another file can't stop it; its own can
    QVERIFY(window->stopPollingForDashboard("/cars/other.sdash").isEmpty());
    QVERIFY(window->obd2Poller()->isRunning());
    window->renamePollOwner("/cars/astra.sdash", "/cars/astra2.sdash");
    QCOMPARE(window->startedBy(), QString("/cars/astra2.sdash"));
    QCOMPARE(window->stopPollingForDashboard("/cars/astra2.sdash"), QString("Polling stopped."));
    QVERIFY(!window->obd2Poller()->isRunning());
    QVERIFY(window->startedBy().isEmpty());

    //taken over by the user (a change in the poller window): the dashboard no longer stops it
    window->usePollSetForDashboard(obd2, PollerLink::Use::Start, "/cars/astra.sdash");
    window->setPolled(0x7E8, 0x0D, true);
    QVERIFY(window->startedBy().isEmpty());
    QVERIFY(window->stopPollingForDashboard("/cars/astra.sdash").isEmpty());
    QVERIFY(window->obd2Poller()->isRunning());

    //Add: joined to what runs, which the dashboard then owns
    const QJsonObject more = QJsonDocument::fromJson(R"({"bus": 1, "items": [{"ecu": "0x7E8", "pid": "0x05",
        "intervalMs": 200}, {"ecu": "0x7E8", "pid": "0x0F"}], "dtcIntervalMs": 5000})").object();
    said = window->usePollSetForDashboard(more, PollerLink::Use::Add, "/cars/more.sdash");
    QCOMPARE(said, QString("Added to the poll: now 4 PIDs from 0x7E8 and DTCs every 5 s on bus 1."));
    QVERIFY(window->obd2Poller()->isRunning());
    QCOMPARE(window->startedBy(), QString("/cars/more.sdash"));
    OBD2PollSet::PollSet joined = window->currentPollSet();
    QCOMPARE(joined.items.size(), 4);
    for (const OBD2PollSet::Item &item : joined.items)
        if (item.pid == 0x05) QCOMPARE(item.intervalMs, 200);
    QCOMPARE(window->obd2Poller()->dtcInterval(), 5000);

    //Add on another bus: refused; Replace: stops, loads, starts
    QJsonObject bus0 = obd2;
    bus0["bus"] = 0;
    said = window->usePollSetForDashboard(bus0, PollerLink::Use::Add, "/cars/zero.sdash");
    QVERIFY(said.contains("another bus"));
    QCOMPARE(window->currentPollSet().bus, 1);
    said = window->usePollSetForDashboard(bus0, PollerLink::Use::Replace, "/cars/zero.sdash");
    QCOMPARE(said, QString("Polling 2 PIDs from 0x7E8 on bus 0."));
    QVERIFY(window->obd2Poller()->isRunning());
    QCOMPARE(window->currentPollSet().items.size(), 2);
    QCOMPARE(window->currentPollSet().dtcIntervalMs, 0);
    QCOMPARE(window->startedBy(), QString("/cars/zero.sdash"));

    //the dashboard's Stop: any poll
    window->startPolling();
    QVERIFY(window->startedBy().isEmpty());
    QCOMPARE(window->stopPollingForDashboard(QString()), QString("Polling stopped."));
    QVERIFY(!window->obd2Poller()->isRunning());

    //DTCs alone, nothing found yet: the ECUs are found first, then it starts for the dashboard
    now += 2000; //past the rate limit of the requests above
    const QJsonObject dtcsOnly = QJsonDocument::fromJson(R"({"bus": 0, "dtcIntervalMs": 5000})").object();
    said = window->usePollSetForDashboard(dtcsOnly, PollerLink::Use::Start, "/cars/dtc.sdash");
    QCOMPARE(said, QString("Finding the ECUs on bus 0 first..."));
    QVERIFY(!window->obd2Poller()->isRunning());
    receive(0x7E8, "06410080000000");
    advance(50);
    QVERIFY(window->obd2Poller()->isRunning());
    QCOMPARE(window->startedBy(), QString("/cars/dtc.sdash"));
    window->stopPolling();

    //a bus that isn't open: said, and the current one kept; a set that can't be read: nothing changes
    QJsonObject bus5 = obd2;
    bus5["bus"] = 5;
    said = window->usePollSetForDashboard(bus5, PollerLink::Use::Load, "/cars/astra.sdash");
    QVERIFY2(said.startsWith("Bus 5 isn't open; using bus 0."), qPrintable(said));
    const OBD2PollSet::PollSet before = window->currentPollSet();
    said = window->usePollSetForDashboard(QJsonDocument::fromJson(R"({"items": [{"pid": "0x1FF"}]})").object(),
                                          PollerLink::Use::Start, "/cars/bad.sdash");
    QVERIFY(said.contains("can't be read"));
    QVERIFY(window->currentPollSet() == before);
    QVERIFY(!window->obd2Poller()->isRunning());

    //listen-only: loaded but not started
    window->setListenOnlyCheck([](int) { return true; });
    said = window->usePollSetForDashboard(obd2, PollerLink::Use::Start, "/cars/astra.sdash");
    QVERIFY(said.contains("listen-only"));
    QVERIFY(!window->obd2Poller()->isRunning());
}

void TestObd2Window::testClearCodes()
{
    QList<Obd2Window::ClearTarget> targets = window->clearTargets();
    QCOMPARE(targets.size(), 1); //before discovery: all OBD-II ECUs at once
    QCOMPARE(window->clearTargetName(targets[0]), QString("All OBD-II ECUs (0x7DF)"));

    window->discover();
    receive(0x7E8, "06410080000000");
    advance(50);
    window->setUdsEcus({{0x7A0, 0x7A8, "Gateway"}});
    targets = window->clearTargets();
    QCOMPARE(targets.size(), 3);
    QCOMPARE(window->clearTargetName(targets[0]), QString("OBD-II ECU 0x7E8"));
    QCOMPARE(window->clearTargetName(targets[1]), QString("All OBD-II ECUs (0x7DF)"));
    QCOMPARE(window->clearTargetName(targets[2]), QString("UDS ECU Gateway (0x7A0 to 0x7A8)"));
    QVERIFY(window->clearWarning(targets[0]).contains("Mode 04"));
    QVERIFY(window->clearWarning(targets[0]).contains("readiness monitors"));
    QVERIFY(window->clearWarning(targets[0]).contains("can't be undone"));
    QVERIFY(window->clearWarning(targets[1]).contains("every OBD-II ECU"));
    QVERIFY(window->clearWarning(targets[2]).contains("14 FF FF FF"));
    QCOMPARE(Obd2Window::nrcText(0x22), QString("conditions not correct (is the engine running?)"));
    QCOMPARE(Obd2Window::nrcText(0x99), QString("negative response 0x99"));

    //the dialog sends nothing until Clear Codes is pressed; Cancel is the default button
    const size_t start = sentFrames.size();
    window->clearCodesDialog();
    Obd2ClearDialog *d = window->clearDialog();
    QVERIFY(d);
    QVERIFY(d->target() == targets[0]); //the one ECU found
    QVERIFY(d->warningText().contains("0x7E8"));
    QVERIFY(!d->clearButton()->isDefault());
    d->ecuBox()->setCurrentIndex(2);
    QVERIFY(d->warningText().contains("Gateway"));
    QVERIFY(d->target() == targets[2]);
    d->reject();
    QCOMPARE(sentFrames.size(), start);
    QTRY_VERIFY(!window->clearDialog());

    //confirmed: Mode 04 to that ECU, the answer shown, and its codes read again
    window->clearCodesDialog();
    d = window->clearDialog();
    const QString shots = qEnvironmentVariable("SAVVYCAN_SCREENSHOTS");
    if (!shots.isEmpty()) d->grab().save(shots + "/obd2-clear-codes.png");
    d->clearButton()->click();
    QCOMPARE(sentFrames.size(), start + 1);
    QCOMPARE(sentFrames.back().frameId(), 0x7E0u);
    QCOMPARE(sentFrames.back().payload(), QByteArray::fromHex("0104AAAAAAAAAAAA"));
    QVERIFY(window->dtcStatusText().contains("Clearing the codes in OBD-II ECU 0x7E8"));
    receive(0x7E8, "0144");
    QVERIFY(window->dtcStatusText().contains("0x7E8 cleared its codes"));
    advance(50);
    QCOMPARE(sentFrames.back().payload(), QByteArray::fromHex("0103AAAAAAAAAAAA")); //read again
    receive(0x7E8, "024300");
    QVERIFY(window->dtcStatusText().contains("No DTCs present"));
    QVERIFY(window->dtcStatusText().contains("0x7E8 cleared its codes"));
    for (int i = 0; i < 4; i++) advance(60); //07, 0A and 19 02 go unanswered

    //a UDS ECU that refuses
    QVERIFY(window->clearCodes({true, 0x7A8}));
    QCOMPARE(sentFrames.back().frameId(), 0x7A0u);
    QCOMPARE(sentFrames.back().payload(), QByteArray::fromHex("0414FFFFFFAAAAAA"));
    receive(0x7A8, "037F1422");
    QVERIFY(window->dtcStatusText().contains("Gateway (0x7A8) refused: conditions not correct"));

    //nobody answering
    advance(60);
    QVERIFY(window->clearCodes({false, 0}));
    QCOMPARE(sentFrames.back().frameId(), 0x7DFu);
    advance(60);
    QVERIFY(window->dtcStatusText().contains("no ECU answered"));
    QVERIFY(!window->clearCodes({true, 0x7B8})); //not listed
    QVERIFY(!window->clearCodes({false, 0x123}));

    //from the dashboard: the dialog with that ECU chosen, or why it can't be
    window->tabWidget()->setCurrentIndex(0);
    window->askToClear(1, 0x7E8, false);
    QCOMPARE(window->tabWidget()->currentIndex(), 1);
    QVERIFY(!window->clearDialog());
    QVERIFY(window->dtcStatusText().contains("bus 1"));
    window->askToClear(0, 0x7B8, true);
    QVERIFY(!window->clearDialog());
    QVERIFY(window->dtcStatusText().contains("List 0x7B8 under UDS ECUs"));
    window->askToClear(0, 0x123, false);
    QVERIFY(!window->clearDialog());
    QVERIFY(window->dtcStatusText().contains("isn't an OBD-II reply ID"));
    window->askToClear(0, 0x7E9, false); //not found by discovery, but it can still be asked
    d = window->clearDialog();
    QVERIFY(d);
    QVERIFY(d->target() == (Obd2Window::ClearTarget{false, 0x7E9}));
    QCOMPARE(d->ecuBox()->count(), 4);
    d->reject();
    QTRY_VERIFY(!window->clearDialog());
    window->askToClear(0, 0x7A8, true);
    d = window->clearDialog();
    QVERIFY(d);
    QVERIFY(d->target() == (Obd2Window::ClearTarget{true, 0x7A8}));
    d->reject();
    QTRY_VERIFY(!window->clearDialog());

    //a listen-only bus: nothing goes out
    window->setListenOnlyCheck([](int) { return true; });
    const size_t before = sentFrames.size();
    advance(60);
    QVERIFY(!window->clearCodes({false, 0x7E8}));
    QVERIFY(window->dtcStatusText().contains("listen-only"));
    advance(60);
    QCOMPARE(sentFrames.size(), before);
}

QTEST_MAIN(TestObd2Window)
#include "test_obd2_window.moc"
