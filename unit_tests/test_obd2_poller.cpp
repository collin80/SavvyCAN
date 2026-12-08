#include <QtTest/QtTest>
#include "isotp_handler.h"
#include "obd2_poller.h"

class TestObd2Poller : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void cleanup();

    void testRequestIds();
    void testOnlyReadOnlyServices();
    void testDiscoveryOneEcu();
    void testDiscoverySeveralEcus();
    void testDiscoveryNoEcu();
    void testDiscovery29Bit();
    void testOneRequestOutstanding();
    void testTimeout();
    void testResponsePending();
    void testNegativeReplyMarksPidUnsupported();
    void testConditionsNotCorrectKeepsPolling();
    void testRateLimit();
    void testIntervals();
    void testPollAllEcus();
    void testLateReply();
    void testReadVin();
    void testIgnoresOtherFrames();
    void testStop();
    void testRepliesLastSecond();
    void testFrameFilterHook();
    void testTargettedFrameBus();
    void testStateSnapshot();
    void testRunsInItsOwnThread();
    void testDiscoveryWithTheCarsAnswers();
    void testLateBitmapAnswer();
    void testDtcPolling();
    void testReadDtcsOnce();
    void testUdsDtcs();
    void testUdsFilterHook();
    void testClearDtcs();

signals:
    void framesReceived(void*, const QVector<CommFrame>& frames);

private:
    void receive(quint32 id, const char *hex, int bus = 0, bool received = true, bool extended = false);
    QByteArray sentPayload(int i) const { return sentFrames[i].payload(); }
    void advance(qint64 ms) { now += ms; poller->service(); }

    qint64 now = 0;
    std::vector<CommFrame> sentFrames;
    QVector<CommFrame> dummyFrames;
    std::unique_ptr<ISOTP_HANDLER> isotp;
    std::unique_ptr<Obd2Poller> poller;
};

void TestObd2Poller::init()
{
    now = 1000;
    sentFrames.clear();

    auto pendingConn = [this](ISOTP_HANDLER* handler) -> QMetaObject::Connection {
        return QObject::connect(this, &TestObd2Poller::framesReceived, handler,
            [handler](void*, const QVector<CommFrame>& frames) { handler->rapidFrames(frames); });
    };
    isotp = std::make_unique<ISOTP_HANDLER>(
        dummyFrames,
        [this](const CommFrame& frame) { sentFrames.push_back(frame); },
        []() -> int { return 2; },
        pendingConn);

    poller = std::make_unique<Obd2Poller>(isotp.get(), [this]() { return now; });
    poller->setMaxRequestRate(1000); //1 ms apart, so most tests only care about replies and timeouts
}

void TestObd2Poller::cleanup()
{
    poller.reset();
    isotp.reset();
}

// A single CAN frame from an ECU; hex is the whole data field, PCI byte included
void TestObd2Poller::receive(quint32 id, const char *hex, int bus, bool received, bool extended)
{
    CommFrame frame;
    frame.setBus(bus);
    frame.setFrameId(id);
    frame.setExtendedFrameFormat(extended || id > 0x7FF);
    frame.setReceived(received);
    QByteArray data = QByteArray::fromHex(hex);
    while (data.size() < 8) data.append(char(0x55)); //padding the ECU might use
    frame.setPayload(data);
    emit framesReceived(nullptr, {frame});
}

void TestObd2Poller::testRequestIds()
{
    QCOMPARE(poller->functionalRequestId(), 0x7DFu);
    QCOMPARE(poller->requestIdFor(0), 0x7DFu);
    QCOMPARE(poller->requestIdFor(0x7E8), 0x7E0u);
    QCOMPARE(poller->requestIdFor(0x7EF), 0x7E7u);
    QVERIFY(poller->isReplyId(0x7E8));
    QVERIFY(poller->isReplyId(0x7EF));
    QVERIFY(!poller->isReplyId(0x7E0));
    QVERIFY(!poller->isReplyId(0x7DF));

    poller->setAddressing(Obd2Poller::Addressing::Extended29Bit);
    QCOMPARE(poller->functionalRequestId(), 0x18DB33F1u);
    QCOMPARE(poller->requestIdFor(0x18DAF110), 0x18DA10F1u);
    QVERIFY(poller->isReplyId(0x18DAF110));
    QVERIFY(!poller->isReplyId(0x18DA10F1));
    QVERIFY(!poller->isReplyId(0x7E8));
}

// The safety list: nothing but Mode 01, 09 and the DTC reads 03, 07, 0A ever goes out; never 04 (clear DTCs)
void TestObd2Poller::testOnlyReadOnlyServices()
{
    QVERIFY(!poller->request(0x7E8, QByteArray::fromHex("04")));     //clear DTCs
    QVERIFY(!poller->request(0, QByteArray::fromHex("04")));
    QVERIFY(!poller->request(0x7E8, QByteArray::fromHex("0801")));   //control on-board devices
    QVERIFY(!poller->request(0x7E8, QByteArray::fromHex("1003")));   //UDS session control
    QVERIFY(!poller->request(0x7E8, QByteArray::fromHex("2EF19000"))); //UDS write by identifier
    QVERIFY(!poller->request(0x7E8, QByteArray::fromHex("3101FF00"))); //UDS routine control
    QVERIFY(!poller->request(0x7E8, QByteArray()));
    QVERIFY(!poller->request(0x123, QByteArray::fromHex("010C")));   //not an ECU reply ID
    QVERIFY(sentFrames.empty());

    for (int s = 0; s < 256; s++)
        QCOMPARE(Obd2Poller::isServiceAllowed(quint8(s)), s == 0x01 || s == 0x03 || s == 0x07 || s == 0x09 || s == 0x0A);

    QVERIFY(poller->request(0x7E8, QByteArray::fromHex("010C")));
    QCOMPARE(sentFrames.size(), 1u);
    QCOMPARE(sentFrames[0].frameId(), 0x7E0u);
    QCOMPARE(sentPayload(0), QByteArray::fromHex("02010CAAAAAAAAAA"));
}

void TestObd2Poller::testDiscoveryOneEcu()
{
    QList<quint32> found;
    int finished = 0;
    connect(poller.get(), &Obd2Poller::ecuFound, this, [&](quint32 id) { found.append(id); });
    connect(poller.get(), &Obd2Poller::discoveryFinished, this, [&]() { finished++; });

    poller->discover();
    QVERIFY(poller->isDiscovering());
    QCOMPARE(sentFrames.size(), 1u);
    QCOMPARE(sentFrames[0].frameId(), 0x7DFu);
    QCOMPARE(sentPayload(0), QByteArray::fromHex("020100AAAAAAAAAA"));

    receive(0x7E8, "064100BE1FA813"); //PIDs 01-1F, and 0x20 supported
    QCOMPARE(found, QList<quint32>({0x7E8}));
    QCOMPARE(sentFrames.size(), 1u); //a request to all ECUs waits the whole time for the others

    advance(49);
    QCOMPARE(sentFrames.size(), 1u);
    advance(1);
    QCOMPARE(sentFrames.size(), 2u); //then the next bitmap, to that ECU alone
    QCOMPARE(sentFrames[1].frameId(), 0x7E0u);
    QCOMPARE(sentPayload(1), QByteArray::fromHex("020120AAAAAAAAAA"));
    QCOMPARE(finished, 0);

    receive(0x7E8, "06412080000000"); //0x21 only, no next bitmap
    QCOMPARE(finished, 1);
    QVERIFY(!poller->isDiscovering());
    QCOMPARE(poller->ecus().size(), 1);
    QList<quint8> expected = {0x01, 0x03, 0x04, 0x05, 0x06, 0x07, 0x0C, 0x0D, 0x0E, 0x0F, 0x10, 0x11, 0x13, 0x15,
                              0x1C, 0x1F, 0x21};
    QCOMPARE(poller->ecus()[0].supportedPids, expected);
    QCOMPARE(poller->stats().timeouts, 0);
}

void TestObd2Poller::testDiscoverySeveralEcus()
{
    int finished = 0;
    connect(poller.get(), &Obd2Poller::discoveryFinished, this, [&]() { finished++; });

    poller->discover();
    receive(0x7E8, "06410080000001"); //engine: 0x01, and 0x20
    receive(0x7E9, "06410080000000"); //gearbox: 0x01 only
    advance(50);

    QCOMPARE(poller->ecus().size(), 2);
    QCOMPARE(sentFrames.size(), 2u);
    QCOMPARE(sentFrames[1].frameId(), 0x7E0u); //only the engine has more bitmaps
    QCOMPARE(sentPayload(1), QByteArray::fromHex("020120AAAAAAAAAA"));

    receive(0x7E8, "06412020000001"); //0x23, and 0x40 next
    QCOMPARE(sentFrames.size(), 2u); //rate limit: 1 ms apart
    advance(1);
    QCOMPARE(sentFrames.size(), 3u);
    QCOMPARE(sentPayload(2), QByteArray::fromHex("020140AAAAAAAAAA"));
    receive(0x7E8, "06414040000000"); //0x42

    QCOMPARE(finished, 1);
    QCOMPARE(poller->ecus()[0].supportedPids, QList<quint8>({0x01, 0x23, 0x42}));
    QCOMPARE(poller->ecus()[1].supportedPids, QList<quint8>({0x01}));
}

void TestObd2Poller::testDiscoveryNoEcu()
{
    int finished = 0;
    connect(poller.get(), &Obd2Poller::discoveryFinished, this, [&]() { finished++; });

    poller->discover();
    advance(50);
    QCOMPARE(finished, 1);
    QVERIFY(poller->ecus().isEmpty());
    QCOMPARE(poller->stats().timeouts, 1);
    QCOMPARE(sentFrames.size(), 1u);
}

void TestObd2Poller::testDiscovery29Bit()
{
    poller->setAddressing(Obd2Poller::Addressing::Extended29Bit);
    poller->discover();
    QCOMPARE(sentFrames[0].frameId(), 0x18DB33F1u);
    QVERIFY(sentFrames[0].hasExtendedFrameFormat());

    receive(0x7E8, "06410080000001"); //an 11-bit reply isn't one now
    QVERIFY(poller->ecus().isEmpty());

    receive(0x18DAF110, "06410080000001");
    QCOMPARE(poller->ecus().size(), 1);
    advance(50);
    QCOMPARE(sentFrames.size(), 2u);
    QCOMPARE(sentFrames[1].frameId(), 0x18DA10F1u);
    QVERIFY(sentFrames[1].hasExtendedFrameFormat());
}

void TestObd2Poller::testOneRequestOutstanding()
{
    QList<QPair<quint8, double>> updates;
    connect(poller.get(), &Obd2Poller::pidUpdated, this,
            [&](quint32 ecu, quint8 pid, const QByteArray &, const QList<OBD2::Value> &values) {
                QCOMPARE(ecu, 0x7E8u);
                updates.append({pid, values.isEmpty() ? -1.0 : values[0].value});
            });

    poller->setPollList({{0x7E8, 0x0C, 0}, {0x7E8, 0x0D, 0}});
    poller->start();
    QCOMPARE(sentFrames.size(), 1u);
    QCOMPARE(sentPayload(0), QByteArray::fromHex("02010CAAAAAAAAAA"));

    advance(10);
    QCOMPARE(sentFrames.size(), 1u); //still waiting for the reply

    receive(0x7E8, "04410C1AF8");
    QCOMPARE(updates.size(), 1);
    QCOMPARE(updates[0].first, quint8(0x0C));
    QCOMPARE(updates[0].second, 1726.0);
    QCOMPARE(sentFrames.size(), 2u); //next one straight away (10 ms since the last send)
    QCOMPARE(sentPayload(1), QByteArray::fromHex("02010DAAAAAAAAAA"));

    receive(0x7E8, "03410D32");
    QCOMPARE(updates[1].second, 50.0);
    advance(1);
    QCOMPARE(sentFrames.size(), 3u);
    QCOMPARE(sentPayload(2), QByteArray::fromHex("02010CAAAAAAAAAA")); //in turn
    QCOMPARE(poller->stats().replies, 2);
    QCOMPARE(poller->stats().requests, 3);
}

void TestObd2Poller::testTimeout()
{
    QList<QByteArray> timedOut;
    connect(poller.get(), &Obd2Poller::requestTimedOut, this,
            [&](quint32 ecu, const QByteArray &req) { QCOMPARE(ecu, 0x7E8u); timedOut.append(req); });

    poller->setPollList({{0x7E8, 0x0C, 0}, {0x7E8, 0x0D, 0}});
    poller->start();
    advance(49);
    QVERIFY(timedOut.isEmpty());
    QCOMPARE(sentFrames.size(), 1u);

    advance(1);
    QCOMPARE(timedOut, QList<QByteArray>({QByteArray::fromHex("010C")}));
    QCOMPARE(poller->stats().timeouts, 1);
    QCOMPARE(sentFrames.size(), 2u); //and the next one goes out
    QCOMPARE(sentPayload(1), QByteArray::fromHex("02010DAAAAAAAAAA"));

    poller->setReplyTimeout(100);
    advance(49);
    QCOMPARE(timedOut.size(), 1); //the request already out keeps its 50 ms
    advance(1);
    QCOMPARE(timedOut.size(), 2);
    QCOMPARE(sentFrames.size(), 3u);
    advance(99);
    QCOMPARE(timedOut.size(), 2); //the new one waits 100 ms
    advance(1);
    QCOMPARE(timedOut.size(), 3);
}

void TestObd2Poller::testResponsePending()
{
    QList<double> values;
    connect(poller.get(), &Obd2Poller::pidUpdated, this,
            [&](quint32, quint8, const QByteArray &, const QList<OBD2::Value> &v) { values.append(v[0].value); });

    poller->setPollList({{0x7E8, 0x05, 0}});
    poller->start();
    receive(0x7E8, "037F0178"); //response pending
    advance(1000);
    QCOMPARE(poller->stats().timeouts, 0);
    QCOMPARE(poller->stats().negativeReplies, 0);
    QCOMPARE(sentFrames.size(), 1u);

    receive(0x7E8, "0341057B");
    QCOMPARE(values, QList<double>({83.0}));
    QCOMPARE(sentFrames.size(), 2u);

    receive(0x7E8, "037F0178");
    advance(4999);
    QCOMPARE(poller->stats().timeouts, 0);
    advance(1);
    QCOMPARE(poller->stats().timeouts, 1); //P2* is up

    //"response pending" for another service doesn't stretch the wait
    receive(0x7E8, "037F0978");
    advance(50);
    QCOMPARE(poller->stats().timeouts, 2);
}

void TestObd2Poller::testNegativeReplyMarksPidUnsupported()
{
    QList<quint8> unsupported;
    connect(poller.get(), &Obd2Poller::pidUnsupported, this, [&](quint32, quint8 pid) { unsupported.append(pid); });

    poller->setPollList({{0x7E8, 0x5C, 0}, {0x7E8, 0x0C, 0}});
    poller->start();
    receive(0x7E8, "037F0112"); //sub function (PID) not supported
    QCOMPARE(unsupported, QList<quint8>({0x5C}));
    QCOMPARE(poller->stats().negativeReplies, 1);
    QVERIFY(poller->ecus()[0].unsupportedPids.contains(0x5C));
    advance(1);
    QCOMPARE(sentPayload(1), QByteArray::fromHex("02010CAAAAAAAAAA"));

    for (int i = 0; i < 3; i++)
    {
        receive(0x7E8, "04410C1AF8");
        advance(1);
    }
    for (size_t i = 1; i < sentFrames.size(); i++)
        QCOMPARE(sentPayload(int(i)), QByteArray::fromHex("02010CAAAAAAAAAA")); //0x5C isn't asked for again
}

void TestObd2Poller::testConditionsNotCorrectKeepsPolling()
{
    poller->setPollList({{0x7E8, 0x0C, 0}});
    poller->start();
    receive(0x7E8, "037F0122"); //conditions not correct
    QCOMPARE(poller->stats().negativeReplies, 1);
    QVERIFY(poller->ecus()[0].unsupportedPids.isEmpty());
    advance(1);
    QCOMPARE(sentFrames.size(), 2u);
    QCOMPARE(sentPayload(1), QByteArray::fromHex("02010CAAAAAAAAAA"));
}

void TestObd2Poller::testRateLimit()
{
    poller->setMaxRequestRate(10); //100 ms apart
    poller->setPollList({{0x7E8, 0x0C, 0}});
    poller->start();
    receive(0x7E8, "04410C1AF8");
    QCOMPARE(sentFrames.size(), 1u);
    advance(99);
    QCOMPARE(sentFrames.size(), 1u);
    advance(1);
    QCOMPARE(sentFrames.size(), 2u);
}

void TestObd2Poller::testIntervals()
{
    poller->setPollList({{0x7E8, 0x0C, 0}, {0x7E8, 0x05, 1000}});
    poller->start();

    int coolant = 0;
    for (int i = 0; i < 20; i++)
    {
        QByteArray last = sentFrames.back().payload();
        if (last[2] == char(0x05))
        {
            coolant++;
            receive(0x7E8, "0341057B");
        }
        else receive(0x7E8, "04410C1AF8");
        advance(10);
    }
    QCOMPARE(coolant, 1); //once in the first 200 ms, then not before 1000 ms

    for (int i = 0; i < 100; i++)
    {
        QByteArray last = sentFrames.back().payload();
        if (last[2] == char(0x05))
        {
            coolant++;
            receive(0x7E8, "0341057B");
        }
        else receive(0x7E8, "04410C1AF8");
        advance(10);
    }
    QCOMPARE(coolant, 2);
}

// A poll item for all ECUs waits the whole time and takes every answer
void TestObd2Poller::testPollAllEcus()
{
    QList<quint32> from;
    connect(poller.get(), &Obd2Poller::pidUpdated, this,
            [&](quint32 ecu, quint8, const QByteArray &, const QList<OBD2::Value> &) { from.append(ecu); });

    poller->setPollList({{0, 0x0D, 0}});
    poller->start();
    QCOMPARE(sentFrames[0].frameId(), 0x7DFu);
    receive(0x7E8, "03410D32");
    receive(0x7E9, "03410D33");
    QCOMPARE(sentFrames.size(), 1u);
    advance(50);
    QCOMPARE(sentFrames.size(), 2u);
    QCOMPARE(from, QList<quint32>({0x7E8, 0x7E9}));
    QCOMPARE(poller->stats().timeouts, 0);
}

// A reply after its request timed out is still a value, but doesn't end the request now outstanding
void TestObd2Poller::testLateReply()
{
    QList<quint8> pids;
    connect(poller.get(), &Obd2Poller::pidUpdated, this,
            [&](quint32, quint8 pid, const QByteArray &, const QList<OBD2::Value> &) { pids.append(pid); });

    poller->setPollList({{0x7E8, 0x0C, 0}, {0x7E8, 0x0D, 0}});
    poller->start();
    advance(50);  //0x0C times out, 0x0D goes out
    receive(0x7E8, "04410C1AF8");
    QCOMPARE(pids, QList<quint8>({0x0C}));
    advance(10);
    QCOMPARE(sentFrames.size(), 2u); //still waiting for 0x0D
    receive(0x7E8, "03410D32");
    QCOMPARE(sentFrames.size(), 3u);
}

// VIN: a request to one ECU and a reply over three frames, with flow control
void TestObd2Poller::testReadVin()
{
    QString vin;
    connect(poller.get(), &Obd2Poller::vehicleInfoRead, this, [&](quint32 ecu, quint8 pid, const QString &text) {
        QCOMPARE(ecu, 0x7E8u);
        QCOMPARE(pid, quint8(0x02));
        vin = text;
    });

    QVERIFY(!poller->readVin(0)); //not to all ECUs
    QVERIFY(poller->readVin(0x7E8));
    QCOMPARE(sentFrames.size(), 1u);
    QCOMPARE(sentFrames[0].frameId(), 0x7E0u);
    QCOMPARE(sentPayload(0), QByteArray::fromHex("020902AAAAAAAAAA"));

    receive(0x7E8, "1014490201314731"); //first frame: 20 bytes, "49 02 01 1G1"
    QCOMPARE(sentFrames.size(), 2u);
    QCOMPARE(sentFrames[1].frameId(), 0x7E0u); //flow control to the same ECU
    QCOMPARE(sentPayload(1).left(3), QByteArray::fromHex("300003"));

    receive(0x7E8, "214A433534343452"); //JC5444R
    QVERIFY(vin.isEmpty());
    receive(0x7E8, "2237323532333637"); //7252367
    QCOMPARE(vin, QString("1G1JC5444R7252367"));
    QCOMPARE(poller->stats().replies, 1);
}

void TestObd2Poller::testIgnoresOtherFrames()
{
    int replies = 0;
    connect(poller.get(), &Obd2Poller::replyReceived, this, [&](quint32, const QByteArray &) { replies++; });

    poller->setPollList({{0x7E8, 0x0C, 0}});
    poller->start();
    receive(0x123, "04410C1AF8");                //not an ECU
    receive(0x7E8, "04410C1AF8", 1);             //another bus
    receive(0x7E8, "04410C1AF8", 0, false);      //sent by us (local echo)
    QCOMPARE(replies, 0);
    QVERIFY(poller->ecus().isEmpty());
    QCOMPARE(sentFrames.size(), 1u);

    receive(0x7E8, "04410C1AF8");
    QCOMPARE(replies, 1);
}

void TestObd2Poller::testStop()
{
    poller->setPollList({{0x7E8, 0x0C, 0}});
    poller->start();
    QVERIFY(poller->isRunning());
    poller->stop();
    receive(0x7E8, "04410C1AF8");
    advance(100);
    QCOMPARE(sentFrames.size(), 1u);
    QVERIFY(!poller->isRunning());

    poller->start();
    QCOMPARE(sentFrames.size(), 2u);
}

void TestObd2Poller::testRepliesLastSecond()
{
    poller->setPollList({{0x7E8, 0x0C, 0}});
    poller->start();
    for (int i = 0; i < 10; i++)
    {
        receive(0x7E8, "04410C1AF8");
        advance(100);
    }
    QCOMPARE(poller->stats().repliesLastSecond, 10);
    advance(1000);
    receive(0x7E8, "04410C1AF8");
    QCOMPARE(poller->stats().repliesLastSecond, 1);
}

// The filter that brings the replies straight from a connection's thread follows the bus and addressing
void TestObd2Poller::testFrameFilterHook()
{
    QStringList calls;
    auto hook = [&](int bus, quint32 id, quint32 mask, bool add) {
        calls.append(QString("%1 %2 %3 %4").arg(add ? "add" : "remove").arg(bus).arg(id, 0, 16).arg(mask, 0, 16));
    };
    poller->setFrameFilterHook(hook);
    QCOMPARE(calls, QStringList({"add 0 7e8 7f8"}));

    calls.clear();
    poller->setBus(1);
    QCOMPARE(calls, QStringList({"remove 0 7e8 7f8", "add 1 7e8 7f8"}));

    calls.clear();
    poller->setAddressing(Obd2Poller::Addressing::Extended29Bit);
    QCOMPARE(calls, QStringList({"remove 1 7e8 7f8", "add 1 18daf100 1fffff00"}));

    //again on discovery and start: a connection opened since then wouldn't have it
    calls.clear();
    poller->discover();
    QCOMPARE(calls, QStringList({"remove 1 18daf100 1fffff00", "add 1 18daf100 1fffff00"}));

    calls.clear();
    poller.reset();
    QCOMPARE(calls, QStringList({"remove 1 18daf100 1fffff00"}));
}

// A targetted frame carries the connection's own bus number; the poller only gets its own bus's
void TestObd2Poller::testTargettedFrameBus()
{
    QList<quint8> pids;
    connect(poller.get(), &Obd2Poller::pidUpdated, this,
            [&](quint32, quint8 pid, const QByteArray &, const QList<OBD2::Value> &) { pids.append(pid); });
    poller->setBus(1);
    poller->setPollList({{0x7E8, 0x0C, 0}});
    poller->start();
    QCOMPARE(sentFrames.back().getBus(), quint8(1));

    CommFrame frame;
    frame.setBus(0); //bus 0 of the second connection, say
    frame.setFrameId(0x7E8);
    frame.setPayload(QByteArray::fromHex("04410C1AF8555555"));
    poller->gotTargettedFrame(frame);
    QCOMPARE(pids, QList<quint8>({0x0C}));
}

void TestObd2Poller::testStateSnapshot()
{
    QList<Obd2Poller::State> states;
    connect(poller.get(), &Obd2Poller::stateChanged, this, [&](const Obd2Poller::State &s) { states.append(s); });
    int ecusAtFinish = -1;
    connect(poller.get(), &Obd2Poller::discoveryFinished, this, [&]() { ecusAtFinish = states.last().ecus.size(); });

    poller->discover();
    QVERIFY(!states.isEmpty());
    QVERIFY(states.last().discovering);
    receive(0x7E8, "06410080000000");
    advance(50);
    QCOMPARE(ecusAtFinish, 1); //the state with the ECU came before discoveryFinished
    QVERIFY(!states.last().discovering);

    poller->setPollList({{0x7E8, 0x0D, 0}});
    poller->start();
    QVERIFY(states.last().running);
    QCOMPARE(states.last().stats.requests, 2);
    poller->stop();
    QVERIFY(!states.last().running);
}

// The way SavvyCAN runs it: the poller in a worker thread, replies posted to it by name from another thread
void TestObd2Poller::testRunsInItsOwnThread()
{
    qRegisterMetaType<CommFrame>("CommFrame"); //CANConnection does this in SavvyCAN

    QMutex sentMutex;
    QList<CommFrame> sent;
    auto *handler = new ISOTP_HANDLER(dummyFrames,
        [&](const CommFrame &frame) { QMutexLocker l(&sentMutex); sent.append(frame); },
        []() -> int { return 1; },
        ISOTP_HANDLER::PendingConnection<ISOTP_HANDLER>());
    auto *threaded = new Obd2Poller(handler); //the real clock
    //QTRY_COMPARE below looks again only every 50 ms, so the reply could come after a 50 ms wait had run out
    threaded->setReplyTimeout(500);
    handler->setParent(threaded);

    QThread thread;
    threaded->moveToThread(&thread);
    thread.start();

    QList<Obd2Poller::State> states;
    bool finished = false;
    connect(threaded, &Obd2Poller::stateChanged, this, [&](const Obd2Poller::State &s) {
        QCOMPARE(QThread::currentThread(), this->thread()); //queued to the test's thread
        states.append(s);
    });
    connect(threaded, &Obd2Poller::discoveryFinished, this, [&]() { finished = true; });

    QMetaObject::invokeMethod(threaded, [threaded]() { threaded->discover(); }, Qt::QueuedConnection);
    auto sentCount = [&]() { QMutexLocker l(&sentMutex); return sent.size(); };
    QTRY_COMPARE(sentCount(), 1);
    {
        QMutexLocker l(&sentMutex);
        QCOMPARE(sent[0].frameId(), 0x7DFu);
    }

    CommFrame reply;
    reply.setFrameId(0x7E8);
    reply.setPayload(QByteArray::fromHex("0641008000000055"));
    reply.setReceived(true);
    QVERIFY(QMetaObject::invokeMethod(threaded, "gotTargettedFrame", Qt::QueuedConnection, Q_ARG(CommFrame, reply)));

    QTRY_VERIFY(finished); //after the reply wait, run by the poller's own timer in its thread
    QCOMPARE(states.last().ecus.size(), 1);
    QCOMPARE(states.last().ecus[0].supportedPids, QList<quint8>({0x01}));
    QVERIFY(!states.last().discovering);

    QMetaObject::invokeMethod(threaded, [threaded]() { delete threaded; }, Qt::BlockingQueuedConnection);
    thread.quit();
    QVERIFY(thread.wait(5000));
}

// The Astra J's own answers from the first car test: its 0x20 bitmap says 0x40 is supported too
void TestObd2Poller::testDiscoveryWithTheCarsAnswers()
{
    poller->setBus(0);
    poller->setMaxRequestRate(20);
    poller->discover();
    receive(0x7E8, "064100BE3FB813AA");
    advance(50);
    QCOMPARE(sentFrames.back().payload().left(3), QByteArray::fromHex("020120"));
    receive(0x7E8, "0641208007A011AA");
    for (int i = 0; i < 30 && sentFrames.size() < 3; i++) advance(2);
    QCOMPARE(sentFrames.size(), 3u);
    QCOMPARE(sentFrames.back().payload().left(3), QByteArray::fromHex("020140"));
    QVERIFY(poller->isDiscovering());
}

// A bitmap answer after the wait for it ran out (the poller saw it late) still continues discovery
void TestObd2Poller::testLateBitmapAnswer()
{
    int finished = 0;
    connect(poller.get(), &Obd2Poller::discoveryFinished, this, [&]() { finished++; });

    poller->discover();
    receive(0x7E8, "064100BE3FB813AA");
    advance(50);
    QCOMPARE(sentPayload(1).left(3), QByteArray::fromHex("020120"));
    advance(50); //the wait for the 0x20 answer runs out
    QCOMPARE(finished, 1);
    QVERIFY(!poller->isDiscovering());

    receive(0x7E8, "0641208007A011AA"); //it arrives late: 0x40 is supported
    QVERIFY(poller->isDiscovering());
    advance(1);
    QCOMPARE(sentFrames.size(), 3u);
    QCOMPARE(sentPayload(2).left(3), QByteArray::fromHex("020140"));
    receive(0x7E8, "06414040000000AA");
    QCOMPARE(finished, 2);
    QVERIFY(poller->ecus()[0].supportedPids.contains(0x42));
    QVERIFY(poller->ecus()[0].supportedPids.contains(0x21));

    //the same bitmap answer again asks nothing more
    receive(0x7E8, "0641208007A011AA");
    advance(10);
    QCOMPARE(sentFrames.size(), 3u);
    QVERIFY(!poller->isDiscovering());
}


// DTC reading while polling: Mode 03, 07 and 0A to each ECU found, before the PIDs, again every interval; a mode an
// ECU refuses isn't asked again
void TestObd2Poller::testDtcPolling()
{
    QList<QPair<quint32, QByteArray>> read;
    connect(poller.get(), &Obd2Poller::dtcsRead, this,
            [&](quint32 ecu, const QByteArray &payload) { read.append({ecu, payload}); });
    poller->discover();
    receive(0x7E8, "06410080000000"); //engine: PID 0x01 only
    receive(0x7E9, "06410080000000"); //gearbox
    advance(50);
    QCOMPARE(poller->ecus().size(), 2);
    const size_t start = sentFrames.size();

    poller->setPollList({{0x7E8, 0x0C, 0}});
    poller->setDtcInterval(5000);
    QCOMPARE(poller->dtcInterval(), 5000);
    poller->start();
    advance(1);
    QCOMPARE(sentFrames.size(), start + 1);
    QCOMPARE(sentFrames[start].frameId(), 0x7E0u); //to the engine alone
    QCOMPARE(sentPayload(int(start)), QByteArray::fromHex("0103AAAAAAAAAAAA"));

    receive(0x7E8, "0443010301"); //stored: P0301
    QCOMPARE(read.size(), 1);
    QCOMPARE(read[0].first, 0x7E8u);
    QCOMPARE(read[0].second, QByteArray::fromHex("43010301"));
    advance(1);
    QCOMPARE(sentPayload(int(start + 1)), QByteArray::fromHex("0107AAAAAAAAAAAA"));
    receive(0x7E8, "024700");
    advance(1);
    QCOMPARE(sentPayload(int(start + 2)), QByteArray::fromHex("010AAAAAAAAAAAAA"));
    receive(0x7E8, "037F0A11"); //permanent codes: service not supported
    QVERIFY(poller->ecus()[0].unsupportedServices.contains(0x0A));
    advance(1);
    QCOMPARE(sentFrames[start + 3].frameId(), 0x7E1u); //then the gearbox
    QCOMPARE(sentPayload(int(start + 3)), QByteArray::fromHex("0103AAAAAAAAAAAA"));

    //four codes: two frames, with the flow control the poller's handler sends
    receive(0x7E9, "100A430403010171");
    const size_t afterFirst = sentFrames.size();
    QVERIFY(afterFirst > start + 4);
    QCOMPARE(quint8(sentFrames[afterFirst - 1].payload()[0]) & 0xF0, 0x30); //flow control
    receive(0x7E9, "2104200133");
    QCOMPARE(read.size(), 3);
    QCOMPARE(read.last().first, 0x7E9u);
    QCOMPARE(read.last().second, QByteArray::fromHex("43040301017104200133"));
    advance(1);
    receive(0x7E9, "024700");
    advance(1);
    receive(0x7E9, "024A00");
    advance(1);
    //then the PIDs
    QCOMPARE(sentFrames.back().frameId(), 0x7E0u);
    QCOMPARE(sentFrames.back().payload(), QByteArray::fromHex("02010CAAAAAAAAAA"));

    //the next round: the engine isn't asked for 0A again
    receive(0x7E8, "03410C1AF8");
    QByteArrayList asked;
    for (int i = 0; i < 5100 && asked.size() < 5; i++)
    {
        const size_t before = sentFrames.size();
        advance(1);
        if (sentFrames.size() == before) continue;
        const CommFrame &f = sentFrames.back();
        const QByteArray p = f.payload();
        if (p.size() >= 2 && p[1] != char(0x01)) //not a PID poll
        {
            asked << QByteArray::number(f.frameId(), 16) + ":" + p.mid(1, 1).toHex();
            receive(f.frameId() + 8, QByteArray("02" + QByteArray::number(quint8(p[1]) + 0x40, 16) + "00").constData());
        }
        else receive(0x7E8, "03410C1AF8");
    }
    QCOMPARE(asked, QByteArrayList({"7e0:03", "7e0:07", "7e1:03", "7e1:07", "7e1:0a"}));

    //off: no more rounds
    poller->setDtcInterval(0);
    const int roundsBefore = int(read.size());
    for (int i = 0; i < 6000; i += 50) advance(50);
    QCOMPARE(int(read.size()), roundsBefore);
}

void TestObd2Poller::testReadDtcsOnce()
{
    QVERIFY(!poller->readDtcs()); //no ECU found yet
    QVERIFY(sentFrames.empty());
    poller->discover();
    receive(0x7E8, "06410080000000");
    advance(50);
    const size_t start = sentFrames.size();
    QVERIFY(poller->readDtcs()); //works without polling
    QVERIFY(!poller->isRunning());
    QCOMPARE(sentPayload(int(start)), QByteArray::fromHex("0103AAAAAAAAAAAA"));
    receive(0x7E8, "024300");
    advance(1);
    receive(0x7E8, "024700");
    advance(1);
    receive(0x7E8, "024A00");
    advance(1);
    QCOMPARE(sentFrames.size(), start + 3); //once only
    QVERIFY(!Obd2Poller::isServiceAllowed(0x04));
    QVERIFY(!poller->request(0x7E8, QByteArray::fromHex("04"))); //and clearing them is still refused
}


// UDS DTCs: 19 02 <mask> to the UDS ECUs listed, at their own request IDs; nothing else UDS ever goes out
void TestObd2Poller::testUdsDtcs()
{
    QVERIFY(Obd2Poller::isUdsDtcRequest(QByteArray::fromHex("1902FF")));
    QVERIFY(!Obd2Poller::isUdsDtcRequest(QByteArray::fromHex("190AFF"))); //supported DTCs: not this
    QVERIFY(!Obd2Poller::isUdsDtcRequest(QByteArray::fromHex("1902")));
    QVERIFY(!Obd2Poller::isUdsDtcRequest(QByteArray::fromHex("1902FF00")));
    QVERIFY(!Obd2Poller::isUdsDtcRequest(QByteArray::fromHex("14FFFFFF"))); //clear diagnostic information
    QVERIFY(!poller->readDtcs()); //no ECU of any kind yet

    //bad entries are left out: same IDs, a reply ID taken twice
    poller->setUdsEcus({{0x7A0, 0x7A8, "Gateway"}, {0x7B0, 0x7B0, "Same"}, {0x7C0, 0x7A8, "Twice"}, {0, 0x7D8, "None"}});
    QCOMPARE(poller->udsEcus().size(), 1);
    QVERIFY(poller->isUdsReplyId(0x7A8));
    QVERIFY(!poller->isReplyId(0x7A8)); //not an OBD-II reply ID
    QVERIFY(!poller->request(0x7A8, QByteArray::fromHex("1902FF"))); //one-off requests stay OBD-II only
    QVERIFY(!poller->request(0x7E8, QByteArray::fromHex("14FFFFFF")));

    QList<QPair<quint32, QByteArray>> read;
    connect(poller.get(), &Obd2Poller::dtcsRead, this,
            [&](quint32 ecu, const QByteArray &payload) { read.append({ecu, payload}); });
    QVERIFY(poller->readDtcs());
    QCOMPARE(sentFrames.size(), 1u);
    QCOMPARE(sentFrames[0].frameId(), 0x7A0u);
    QCOMPARE(sentPayload(0), QByteArray::fromHex("031902FFAAAAAAAA"));
    //two codes, so two frames: flow control goes to the UDS ECU's request ID
    receive(0x7A8, "100B5902FF03011C");
    QCOMPARE(sentFrames.back().frameId(), 0x7A0u);
    QCOMPARE(quint8(sentFrames.back().payload()[0]) & 0xF0, 0x30);
    receive(0x7A8, "212FC1234508");
    QCOMPARE(read.size(), 1);
    QCOMPARE(read[0].first, 0x7A8u);
    QCOMPARE(read[0].second, QByteArray::fromHex("5902FF03011C2FC1234508"));
    QVERIFY(poller->ecus().isEmpty()); //a UDS ECU isn't an OBD-II ECU to poll PIDs from

    //another status mask; then an ECU that refuses isn't asked again
    poller->setUdsStatusMask(0x09);
    advance(1);
    QVERIFY(poller->readDtcs());
    QCOMPARE(sentFrames.back().payload(), QByteArray::fromHex("03190209AAAAAAAA"));
    receive(0x7A8, "037F1911");
    QVERIFY(poller->state().udsRefused.contains(0x7A8));
    const size_t sent = sentFrames.size();
    advance(1);
    QVERIFY(poller->readDtcs());
    advance(100);
    QCOMPARE(sentFrames.size(), sent);

    //with OBD-II ECUs while polling: their modes first, then the UDS ECUs
    poller->setUdsEcus({{0x7A0, 0x7A8, "Gateway"}}); //listing again forgets the refusal
    poller->discover();
    receive(0x7E8, "06410080000000");
    advance(50);
    const size_t start = sentFrames.size();
    poller->setDtcInterval(5000);
    poller->start(); //the first request goes out here
    QStringList asked;
    size_t seen = start;
    for (int i = 0; i < 400 && asked.size() < 4; i++)
    {
        while (seen < sentFrames.size())
        {
            const CommFrame f = sentFrames[seen++]; //a copy: answering sends more
            asked << QString("%1:%2").arg(f.frameId(), 0, 16).arg(QString(f.payload().mid(1, 1).toHex()));
            if (f.frameId() == 0x7A0) receive(0x7A8, "035902FF");
            else receive(0x7E8, QByteArray("02" + QByteArray::number(quint8(f.payload()[1]) + 0x40, 16) + "00").constData());
        }
        advance(1);
    }
    QCOMPARE(asked, QStringList({"7e0:03", "7e0:07", "7e0:0a", "7a0:19"}));
    QVERIFY(sentFrames.size() > start);
}

// The frame filter hook gets each UDS ECU's reply ID too, after the OBD-II replies
void TestObd2Poller::testUdsFilterHook()
{
    QStringList calls;
    poller->setFrameFilterHook([&](int bus, quint32 id, quint32 mask, bool add) {
        calls.append(QString("%1 %2 %3 %4").arg(add ? "add" : "remove").arg(bus).arg(id, 0, 16).arg(mask, 0, 16));
    });
    calls.clear();
    poller->setUdsEcus({{0x7A0, 0x7A8, "Gateway"}, {0x18DA40F1, 0x18DAF140, "Body"}});
    QCOMPARE(calls, QStringList({"remove 0 7e8 7f8", "add 0 7e8 7f8", "add 0 7a8 7ff", "add 0 18daf140 1fffffff"}));
    calls.clear();
    poller->setUdsEcus({});
    QCOMPARE(calls, QStringList({"remove 0 7e8 7f8", "remove 0 7a8 7ff", "remove 0 18daf140 1fffffff", "add 0 7e8 7f8"}));
    poller.reset(); //its hook uses calls, which ends with this test
}

// Clearing DTCs: only through clearDtcs() and clearUdsDtcs(), one request each; request() still refuses Mode 04
void TestObd2Poller::testClearDtcs()
{
    QVERIFY(Obd2Poller::isUdsClearRequest(QByteArray::fromHex("14FFFFFF")));
    QVERIFY(!Obd2Poller::isUdsClearRequest(QByteArray::fromHex("14FFFF")));
    QVERIFY(!Obd2Poller::isUdsClearRequest(QByteArray::fromHex("1902FFFF")));
    QVERIFY(!Obd2Poller::isServiceAllowed(0x04));
    QVERIFY(!poller->request(0x7E8, QByteArray::fromHex("04")));
    QVERIFY(!poller->clearDtcs(0x7A8));    //not an OBD-II reply ID
    QVERIFY(!poller->clearUdsDtcs(0x7A8)); //not a listed UDS ECU
    QVERIFY(sentFrames.empty());

    QList<std::tuple<quint32, bool, quint8>> answers;
    connect(poller.get(), &Obd2Poller::dtcsCleared, this,
            [&](quint32 ecu, bool cleared, quint8 code) { answers.append({ecu, cleared, code}); });

    //one ECU: Mode 04 at its request ID, answered with 44
    QVERIFY(poller->clearDtcs(0x7E8));
    QCOMPARE(sentFrames.size(), 1u);
    QCOMPARE(sentFrames[0].frameId(), 0x7E0u);
    QCOMPARE(sentPayload(0), QByteArray::fromHex("0104AAAAAAAAAAAA"));
    receive(0x7E8, "0144");
    QCOMPARE(answers.size(), 1);
    QCOMPARE(answers[0], std::make_tuple(0x7E8u, true, quint8(0)));

    //"response pending" waits longer; then refused with the engine running
    advance(1);
    QVERIFY(poller->clearDtcs(0x7E8));
    receive(0x7E8, "037F0478");
    advance(200);
    QCOMPARE(answers.size(), 1);
    receive(0x7E8, "037F0422");
    QCOMPARE(answers.size(), 2);
    QCOMPARE(answers[1], std::make_tuple(0x7E8u, false, quint8(0x22)));

    //all ECUs at once: every answer counts, and nobody answering is a timeout
    advance(1);
    QSignalSpy timedOut(poller.get(), &Obd2Poller::requestTimedOut);
    QVERIFY(poller->clearDtcs(0));
    QCOMPARE(sentFrames.back().frameId(), 0x7DFu);
    QCOMPARE(sentFrames.back().payload(), QByteArray::fromHex("0104AAAAAAAAAAAA"));
    receive(0x7E8, "0144");
    receive(0x7E9, "037F0422");
    advance(100);
    QCOMPARE(answers.size(), 4);
    QCOMPARE(answers[2], std::make_tuple(0x7E8u, true, quint8(0)));
    QCOMPARE(answers[3], std::make_tuple(0x7E9u, false, quint8(0x22)));
    QCOMPARE(timedOut.count(), 0);
    QVERIFY(poller->clearDtcs(0));
    advance(100);
    QCOMPARE(timedOut.count(), 1);
    QCOMPARE(timedOut.first().at(1).toByteArray(), QByteArray::fromHex("04"));

    //another tester's clear isn't ours to report
    receive(0x7E8, "0144");
    QCOMPARE(answers.size(), 4);

    //UDS: 14 and the group, at the listed ECU's own request ID, answered with 54
    poller->setUdsEcus({{0x7A0, 0x7A8, "Gateway"}});
    QVERIFY(!poller->clearUdsDtcs(0x7A8, 0x1000000)); //over 24 bits
    advance(1);
    QVERIFY(poller->clearUdsDtcs(0x7A8));
    QCOMPARE(sentFrames.back().frameId(), 0x7A0u);
    QCOMPARE(sentFrames.back().payload(), QByteArray::fromHex("0414FFFFFFAAAAAA"));
    receive(0x7A8, "0154");
    QCOMPARE(answers.size(), 5);
    QCOMPARE(answers[4], std::make_tuple(0x7A8u, true, quint8(0)));
    advance(1);
    QVERIFY(poller->clearUdsDtcs(0x7A8, 0x000123)); //one group
    QCOMPARE(sentFrames.back().payload(), QByteArray::fromHex("0414000123AAAAAA"));
    receive(0x7A8, "037F1433");
    QCOMPARE(answers.size(), 6);
    QCOMPARE(answers[5], std::make_tuple(0x7A8u, false, quint8(0x33)));

    //reading DTCs and polling never clear anything
    const size_t start = sentFrames.size();
    poller->setDtcInterval(100);
    poller->start();
    for (int i = 0; i < 50; i++) advance(20);
    poller->stop();
    for (size_t i = start; i < sentFrames.size(); i++)
    {
        const quint8 service = quint8(sentFrames[i].payload()[1]);
        QVERIFY(service != 0x04 && service != 0x14);
    }
    QVERIFY(sentFrames.size() > start);
}

QTEST_MAIN(TestObd2Poller)
#include "test_obd2_poller.moc"
