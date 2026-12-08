#include <QtTest/QtTest>
#include "connections/gvretclock.h"

/*
 * Unit test for GvretClock: how the GVRET driver turns a device's 32-bit microsecond timestamps into host time (the
 * clock frames this computer sends are stamped by). No hardware: frames are made up with the device's counter and
 * the host time each one comes in at.
 */
class TestGvretClock : public QObject
{
    Q_OBJECT

private slots:
    void testSteady();
    void testPoweredLongBeforeConnecting();
    void testCounterWraps();
    void testGarbledTimestamps();
    void testClockJumpsAhead();
    void testDeviceStartsAgain();
    void testBacklogKeepsDeviceTime();
    void testClockFallsBehind();
    void testFastClockNeverAhead();
    void testFirstFrameSeeds();
    void testSyncReplyAskedFor();
    void testSyncReplyNotAskedFor();
    void testSyncReplyTooLate();

private:
    static quint32 counter(qint64 deviceUs) { return quint32(quint64(deviceUs) & 0xFFFFFFFFull); }

    //frames every stepUs of device time from deviceUs, each coming in latencyUs after; returns their stamps
    static QVector<qint64> run(GvretClock &clock, qint64 &deviceUs, qint64 &hostUs, int count, qint64 stepUs = 10000,
                               qint64 latencyUs = 2000)
    {
        QVector<qint64> stamps;
        for (int i = 0; i < count; i++)
        {
            stamps.append(clock.stamp(counter(deviceUs), hostUs + latencyUs));
            deviceUs += stepUs;
            hostUs += stepUs;
        }
        return stamps;
    }

    static bool evenlySpaced(const QVector<qint64> &stamps, qint64 stepUs, qint64 slackUs = 0)
    {
        for (int i = 1; i < stamps.count(); i++)
            if (std::llabs(stamps[i] - stamps[i - 1] - stepUs) > slackUs) return false;
        return true;
    }
};

void TestGvretClock::testSteady()
{
    GvretClock clock;
    qint64 deviceUs = 1000000, hostUs = 50000000;
    clock.seed(counter(deviceUs), hostUs + 1500); //the time sync reply came in 1.5 ms after the device sent it
    const QVector<qint64> stamps = run(clock, deviceUs, hostUs, 500);
    QVERIFY(evenlySpaced(stamps, 10000)); //the device's own spacing, to the microsecond
    QCOMPARE(stamps.first(), qint64(50001500));
    QCOMPARE(clock.resyncCount(), 0);
}

void TestGvretClock::testPoweredLongBeforeConnecting()
{
    //on for an hour before SavvyCAN connected: the old 32-bit time basis overflowed here
    GvretClock clock;
    qint64 deviceUs = 3600000000LL, hostUs = 5000000;
    clock.seed(counter(deviceUs), hostUs);
    const QVector<qint64> stamps = run(clock, deviceUs, hostUs, 100);
    QVERIFY(evenlySpaced(stamps, 10000));
    QVERIFY(std::llabs(stamps.first() - 5000000) < 10000);
}

void TestGvretClock::testCounterWraps()
{
    GvretClock clock;
    qint64 deviceUs = 0xFFFFFFFFLL - 500000, hostUs = 10000000; //half a second before the counter wraps
    clock.seed(counter(deviceUs), hostUs);
    const QVector<qint64> stamps = run(clock, deviceUs, hostUs, 200); //two seconds: through the wrap
    QVERIFY(evenlySpaced(stamps, 10000));
    QVERIFY(stamps.last() > 11900000);
    //and again 71.6 minutes later
    deviceUs += GvretClock::WrapUs - 2000000;
    hostUs += GvretClock::WrapUs - 2000000;
    const QVector<qint64> later = run(clock, deviceUs, hostUs, 200, 10000, 2000);
    QVERIFY(evenlySpaced(later, 10000));
    QVERIFY(std::llabs(later.first() - (stamps.last() + GvretClock::WrapUs - 1990000)) < 1000);
    QCOMPARE(clock.resyncCount(), 0);
}

void TestGvretClock::testGarbledTimestamps()
{
    //frames with random timestamps, as a misread serial stream gives: stamped when they came, the clock unmoved
    GvretClock clock;
    qint64 deviceUs = 1000000, hostUs = 1000000;
    clock.seed(counter(deviceUs), hostUs);
    run(clock, deviceUs, hostUs, 50);
    const quint32 garbage[] = {4204719000u, 1020017000u, 364657000u, 3000000000u, 2998156000u};
    for (quint32 g : garbage)
    {
        QCOMPARE(clock.stamp(g, hostUs + 2000), hostUs + 2000);
        const QVector<qint64> after = run(clock, deviceUs, hostUs, 20);
        QVERIFY(evenlySpaced(after, 10000));
        QCOMPARE(after.first(), deviceUs - 200000); //the device's time again
    }
    QCOMPARE(clock.resyncCount(), 0);
}

void TestGvretClock::testClockJumpsAhead()
{
    //the device's clock jumps 1754 s ahead mid-capture, as on the car test: frames carry on in host time
    GvretClock clock;
    qint64 deviceUs = 213000000, hostUs = 700000000;
    clock.seed(counter(deviceUs), hostUs);
    QVector<qint64> stamps = run(clock, deviceUs, hostUs, 100);
    deviceUs += 1754000000LL;
    stamps += run(clock, deviceUs, hostUs, 200);
    QCOMPARE(clock.resyncCount(), 1);
    QVERIFY(evenlySpaced(stamps, 10000, 2000)); //no jump: at most the latency, while host time stood in
    QVERIFY(std::llabs(stamps.last() - (hostUs - 10000)) < 5000);
    const QVector<qint64> after = run(clock, deviceUs, hostUs, 50);
    QVERIFY(evenlySpaced(after, 10000)); //the device's precision again
}

void TestGvretClock::testDeviceStartsAgain()
{
    //the device restarts and its counter begins again from 0
    GvretClock clock;
    qint64 deviceUs = 900000000, hostUs = 50000000;
    clock.seed(counter(deviceUs), hostUs);
    QVector<qint64> stamps = run(clock, deviceUs, hostUs, 100);
    deviceUs = 0;
    hostUs += 1000000; //a second to start again
    stamps += run(clock, deviceUs, hostUs, 100);
    QCOMPARE(clock.resyncCount(), 1);
    for (int i = 1; i < stamps.count(); i++) QVERIFY(stamps[i] > stamps[i - 1]);
    QVERIFY(std::llabs(stamps.last() - (hostUs - 10000)) < 5000);
}

void TestGvretClock::testBacklogKeepsDeviceTime()
{
    //this computer stalls for 3 s, then reads the waiting frames all at once: they keep the device's times
    GvretClock clock;
    qint64 deviceUs = 1000000, hostUs = 1000000;
    clock.seed(counter(deviceUs), hostUs);
    QVector<qint64> stamps = run(clock, deviceUs, hostUs, 100);
    const qint64 readAt = hostUs + 3000000;
    for (int i = 0; i < 300; i++)
    {
        stamps.append(clock.stamp(counter(deviceUs), readAt + i * 10)); //read 10 us apart
        deviceUs += 10000;
    }
    QVERIFY(evenlySpaced(stamps, 10000));
    QCOMPARE(clock.resyncCount(), 0);
}

void TestGvretClock::testClockFallsBehind()
{
    //the device's clock jumps 3 s back and stays there: kept a while (it could be a backlog), then put right
    GvretClock clock;
    qint64 deviceUs = 50000000, hostUs = 50000000;
    clock.seed(counter(deviceUs), hostUs);
    run(clock, deviceUs, hostUs, 100);
    deviceUs -= 3000000;
    const QVector<qint64> behind = run(clock, deviceUs, hostUs, 400); //4 s
    QCOMPARE(clock.resyncCount(), 0);
    QVERIFY(evenlySpaced(behind, 10000));
    run(clock, deviceUs, hostUs, 200); //2 s more
    QCOMPARE(clock.resyncCount(), 1);
    const QVector<qint64> after = run(clock, deviceUs, hostUs, 50);
    QVERIFY(evenlySpaced(after, 10000));
    QVERIFY(std::llabs(after.last() - (hostUs - 10000)) < 5000);
}

void TestGvretClock::testFastClockNeverAhead()
{
    //a device clock 100 ppm fast over an hour: frames are never stamped later than they came in
    GvretClock clock;
    qint64 deviceUs = 0, hostUs = 0;
    clock.seed(0, 0);
    for (int i = 0; i < 360000; i++) //every 10 ms for an hour
    {
        const qint64 cameUs = hostUs + 2000;
        QVERIFY(clock.stamp(counter(deviceUs + deviceUs / 10000), cameUs) <= cameUs);
        deviceUs += 10000;
        hostUs += 10000;
    }
    QCOMPARE(clock.resyncCount(), 0);
}

void TestGvretClock::testFirstFrameSeeds()
{
    //no time sync reply (older firmware): the first frame sets the clock
    GvretClock clock;
    QVERIFY(!clock.isSeeded());
    QCOMPARE(clock.stamp(123456789u, 7000000), qint64(7000000));
    QVERIFY(clock.isSeeded());
    QCOMPARE(clock.stamp(123466789u, 7012000), qint64(7010000));
}

void TestGvretClock::testSyncReplyAskedFor()
{
    //asked for on connecting: the reply sets the device's time, once
    GvretClock clock;
    clock.askForSync(5000000);
    QVERIFY(clock.awaitingSync(5003000));
    QVERIFY(clock.syncReply(1000000u, 5003000));
    QVERIFY(clock.isSeeded());
    QVERIFY(!clock.awaitingSync(5004000));
    QCOMPARE(clock.stamp(1010000u, 5015000), qint64(5013000)); //the device's time, from the reply
    QVERIFY(!clock.syncReply(4000000000u, 5020000)); //a second one wasn't asked for
    QCOMPARE(clock.stamp(1020000u, 5025000), qint64(5023000));
}

void TestGvretClock::testSyncReplyNotAskedFor()
{
    //mid-capture, F1 01 misread inside frame data, as on the car test: ignored, frames keep the device's time
    GvretClock clock;
    qint64 deviceUs = 213000000, hostUs = 700000000;
    clock.askForSync(hostUs);
    QVERIFY(clock.syncReply(counter(deviceUs), hostUs + 1500));
    QVector<qint64> stamps = run(clock, deviceUs, hostUs, 100);
    QVERIFY(!clock.awaitingSync(hostUs));
    QVERIFY(!clock.syncReply(1754000000u, hostUs));
    stamps += run(clock, deviceUs, hostUs, 100);
    QVERIFY(evenlySpaced(stamps, 10000)); //no jump, not even for half a second
    QCOMPARE(clock.resyncCount(), 0);

    //and never asked for at all
    GvretClock unasked;
    QVERIFY(!unasked.awaitingSync(0));
    QVERIFY(!unasked.syncReply(1000u, 0));
    QVERIFY(!unasked.isSeeded());
}

void TestGvretClock::testSyncReplyTooLate()
{
    //older firmware doesn't answer: a reply-shaped misread later on isn't taken for the answer
    GvretClock clock;
    clock.askForSync(1000000);
    QVERIFY(clock.awaitingSync(1000000 + GvretClock::SyncReplyUs));
    QVERIFY(!clock.awaitingSync(1000001 + GvretClock::SyncReplyUs));
    QVERIFY(!clock.syncReply(123u, 60000000));
    QVERIFY(!clock.isSeeded());
    QCOMPARE(clock.stamp(500000000u, 60000000), qint64(60000000)); //the first frame sets it instead

    //reset() (connecting again) forgets the request
    GvretClock again;
    again.askForSync(0);
    again.reset();
    QVERIFY(!again.awaitingSync(0));
}

QTEST_MAIN(TestGvretClock)
#include "test_gvret_clock.moc"
