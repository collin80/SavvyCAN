#include <QtTest/QtTest>
#include <QJsonArray>
#include <QJsonDocument>
#include <QStandardPaths>
#include <QTemporaryDir>
#include "dbc/dbchandler.h"
#include "dashboard/dashboardcanvas.h"
#include "dashboard/dashboardwindow.h"
#include "dashboard/dashlayout.h"
#include "dashboard/dashgauges.h"
#include "dashboard/dashwidget.h"
#include "dashboard/dashwidgetdialog.h"
#include "dashboard/signalhub.h"
#include "dashboard/signalpickerdialog.h"

static const char *testDbc = R"(VERSION ""

BU_: ECU

BO_ 256 ENGINE: 8 ECU
 SG_ RPM : 0|16@1+ (0.25,0) [0|16000] "rpm" Vector__XXX
 SG_ Gear : 16|8@1+ (1,0) [0|5] "" Vector__XXX
 SG_ Coolant : 24|8@1+ (1,-40) [-40|215] "degC" Vector__XXX
 SG_ Torque : 32|16@1- (0.1,0) [0|0] "Nm" Vector__XXX

BO_ 512 MUXED: 8 ECU
 SG_ Mux M : 0|8@1+ (1,0) [0|255] "" Vector__XXX
 SG_ SigA m1 : 8|8@1+ (1,0) [0|255] "" Vector__XXX
 SG_ SigB m2 : 8|8@1+ (0.5,0) [0|127] "V" Vector__XXX

CM_ SG_ 256 RPM "Engine speed";
VAL_ 256 Gear 0 "Park" 1 "Reverse" 2 "Neutral" 3 "Drive" ;
)";

class TestDashboard : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void cleanup();

    void testLayoutRoundTrip();
    void testUnknownFieldsKept();
    void testBadFiles();
    void testClampOnLoad();
    void testGridPlacement();
    void testAutoDecimals();
    void testValueText();

    void testHubDecodes();
    void testHubValueTable();
    void testHubMultiplexed();
    void testHubBus();
    void testHubDbcBus();
    void testHubReloadTakesNewest();
    void testHubClear();
    void testHubCountsUsers();
    void testHubDbcRemovedAndReloaded();
    void testHubStaleAgainstNewestFrame();
    void testHubStaleLiveOnly();
    void testHubShortFrame();

    void testValueWidgetText();
    void testPickerSearch();
    void testPropertiesDialog();
    void testPropertiesRejectsOverlap();

    void testWindowPlacesValues();
    void testWindowSaveAndOpen();
    void testWindowKeepsOtherPages();
    void testWindowShowsLoadedLog();
    void testWindowLiveFrames();
    void testWindowHiddenCatchesUp();
    void testWindowPause();
    void testWindowStatus();
    void testWindowRemoveFromContextMenu();
    void testWindowHelp();
    void testWindowReopensLastFile();
    void testScreenshot();

    void testZoneColour();
    void testZonesRoundTrip();
    void testRange();
    void testBitsRange();
    void testFractionAndAngle();
    void testNiceTicks();
    void testAnimatedValue();
    void testGaugeEases();
    void testBarFillSpan();
    void testIndicator();
    void testWidgetsPaint();
    void testDialogRowsByType();
    void testDialogGaugeSettings();
    void testZoneEditor();
    void testWindowAddEachType();
    void testWindowDuplicate();
    void testWindowChangeType();
    void testWindowAnimation();
    void testScreenshotWidgets();

private:
    void loadTestDbc(int bus = -1);
    SignalRef ref(const QString &message, const QString &signal, int bus = -1) const;
    static CommFrame frame(quint32 id, const QByteArray &hex, qint64 us = 0, int bus = 0);
    static CommFrame engine(quint16 rawRpm, quint8 gear, qint64 us, int bus = 0);

    QTemporaryDir dir;
    DBCHandler *dbc = nullptr;
    QString dbcName;
    QVector<CommFrame> frames;
    qint64 clockMs = 0;
};

void TestDashboard::initTestCase()
{
    QStandardPaths::setTestModeEnabled(true);
    QCoreApplication::setOrganizationName("SavvyCAN-tests");
    QCoreApplication::setApplicationName("TestDashboard");
    QSettings().clear();
    dbc = DBCHandler::getReference();
}

void TestDashboard::init()
{
    QSettings().clear();
    frames.clear();
    clockMs = 0;
    loadTestDbc();
}

void TestDashboard::cleanup()
{
    dbc->removeAllFiles();
}

void TestDashboard::loadTestDbc(int bus)
{
    QString path = dir.filePath("dash_test.dbc");
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(testDbc);
    file.close();
    DBCFile *loaded = dbc->loadDBCFile(path);
    QVERIFY(loaded);
    loaded->setAssocBus(bus);
    dbcName = loaded->getFilename();
}

SignalRef TestDashboard::ref(const QString &message, const QString &signal, int bus) const
{
    SignalRef r;
    r.file = dbcName;
    r.message = message;
    r.signal = signal;
    r.bus = bus;
    return r;
}

CommFrame TestDashboard::frame(quint32 id, const QByteArray &hex, qint64 us, int bus)
{
    CommFrame f;
    f.setFrameId(id);
    f.setPayload(QByteArray::fromHex(hex));
    f.setBus(bus);
    f.setTimeStamp(CommFrame::TimeStamp::fromMicroSeconds(us));
    return f;
}

CommFrame TestDashboard::engine(quint16 rawRpm, quint8 gear, qint64 us, int bus)
{
    QByteArray data(8, 0);
    data[0] = char(rawRpm & 0xFF);
    data[1] = char(rawRpm >> 8);
    data[2] = char(gear);
    data[3] = char(130); //90 degC
    CommFrame f;
    f.setFrameId(256);
    f.setPayload(data);
    f.setBus(bus);
    f.setTimeStamp(CommFrame::TimeStamp::fromMicroSeconds(us));
    return f;
}

// ---------- layout file ----------

void TestDashboard::testLayoutRoundTrip()
{
    DashLayout layout;
    DashPage page;
    page.name = "Engine";
    page.columns = 10;
    DashWidgetConfig w;
    w.x = 2; w.y = 1; w.w = 4; w.h = 3;
    w.title = "Speed";
    w.signalRefs.append(ref("ENGINE", "RPM", 1));
    w.staleMs = 500;
    w.setDecimals(1);
    w.setShowUnit(false);
    w.setUnitOverride("U/min");
    page.widgets.append(w);
    layout.pages.append(page);
    DashPage second;
    second.name = "Other";
    layout.pages.append(second);
    layout.dbcFiles = layout.usedDbcFiles();

    DashLayout loaded;
    QString error;
    QVERIFY2(loaded.fromJson(layout.toJson(), &error), qPrintable(error));
    QCOMPARE(loaded.toJson(), layout.toJson());
    QCOMPARE(loaded.pages.count(), 2);
    const DashWidgetConfig &lw = loaded.pages[0].widgets[0];
    QCOMPARE(lw.rect(), QRect(2, 1, 4, 3));
    QCOMPARE(lw.title, QString("Speed"));
    QCOMPARE(lw.signalRefs.first(), ref("ENGINE", "RPM", 1));
    QCOMPARE(lw.staleMs, 500);
    QCOMPARE(lw.decimals(), 1);
    QCOMPARE(lw.showUnit(), false);
    QCOMPARE(lw.unitOverride(), QString("U/min"));
    QCOMPARE(loaded.dbcFiles, QStringList{dbcName});

    QString path = dir.filePath("round.sdash");
    QVERIFY(layout.save(path, &error));
    DashLayout fromFile;
    QVERIFY(fromFile.load(path, &error));
    QCOMPARE(fromFile.toJson(), layout.toJson());
}

void TestDashboard::testUnknownFieldsKept()
{
    QByteArray json = R"({
        "format": "savvycan-dashboard", "version": 1, "theme": "dark",
        "pages": [ { "name": "P", "columns": 12, "background": "#000",
            "widgets": [ { "type": "gauge", "x": 0, "y": 0, "w": 3, "h": 3, "needle": "red", "zones": [1, 2],
                           "signals": [ { "file": "a.dbc", "message": "M", "signal": "S" } ] } ] } ]
    })";
    DashLayout layout;
    QString error;
    QVERIFY2(layout.fromJson(json, &error), qPrintable(error));
    QJsonObject out = QJsonDocument::fromJson(layout.toJson()).object();
    QCOMPARE(out.value("theme").toString(), QString("dark"));
    QJsonObject page = out.value("pages").toArray().at(0).toObject();
    QCOMPARE(page.value("background").toString(), QString("#000"));
    QJsonObject widget = page.value("widgets").toArray().at(0).toObject();
    QCOMPARE(widget.value("type").toString(), QString("gauge"));
    QCOMPARE(widget.value("needle").toString(), QString("red"));
    QCOMPARE(widget.value("zones").toArray().count(), 2);
    QCOMPARE(layout.pages[0].widgets[0].signalRefs.first().bus, -1);
}

void TestDashboard::testBadFiles()
{
    DashLayout layout;
    QString error;
    QVERIFY(!layout.fromJson("not json", &error));
    QVERIFY(!error.isEmpty());
    QVERIFY(!layout.fromJson(R"({"format": "something-else", "version": 1})", &error));
    QVERIFY(!layout.fromJson(R"({"format": "savvycan-dashboard"})", &error));
    QVERIFY(!layout.fromJson(R"({"format": "savvycan-dashboard", "version": 2})", &error));
    QVERIFY(error.contains("newer"));
    QVERIFY(!layout.load(dir.filePath("does-not-exist.sdash"), &error));

    //no pages at all still gives one empty page
    QVERIFY(layout.fromJson(R"({"format": "savvycan-dashboard", "version": 1})", &error));
    QCOMPARE(layout.pages.count(), 1);
    QVERIFY(layout.pages[0].widgets.isEmpty());
}

void TestDashboard::testClampOnLoad()
{
    QByteArray json = R"({"format": "savvycan-dashboard", "version": 1, "pages": [ { "columns": 6, "widgets": [
        { "x": 5, "y": -3, "w": 4, "h": 0, "signals": [ { "file": "a.dbc", "message": "M" } ] } ] } ] })";
    DashLayout layout;
    QString error;
    QVERIFY(layout.fromJson(json, &error));
    const DashWidgetConfig &w = layout.pages[0].widgets[0];
    QCOMPARE(w.rect(), QRect(2, 0, 4, 1)); //moved back onto the page
    QVERIFY(w.signalRefs.isEmpty());       //no signal name: dropped
}

void TestDashboard::testGridPlacement()
{
    QList<DashWidgetConfig> widgets;
    QCOMPARE(DashGrid::findFreeSpot(widgets, 3, 2, 12), QPoint(0, 0));
    DashWidgetConfig a;
    a.setRect(QRect(0, 0, 3, 2));
    widgets.append(a);
    QCOMPARE(DashGrid::findFreeSpot(widgets, 3, 2, 12), QPoint(3, 0));
    DashWidgetConfig b;
    b.setRect(QRect(3, 0, 9, 1));
    widgets.append(b);
    QCOMPARE(DashGrid::findFreeSpot(widgets, 3, 2, 12), QPoint(3, 1));
    QCOMPARE(DashGrid::findFreeSpot(widgets, 12, 1, 12), QPoint(0, 2));
    QVERIFY(DashGrid::overlapsAny(widgets, QRect(2, 1, 2, 1)));
    QVERIFY(!DashGrid::overlapsAny(widgets, QRect(0, 0, 3, 2), 0));
    QCOMPARE(DashGrid::rowsUsed(widgets), 2);
    QCOMPARE(DashGrid::clampToColumns(QRect(10, 0, 5, 1), 12), QRect(7, 0, 5, 1));
    QCOMPARE(DashGrid::clampToColumns(QRect(0, 0, 20, 1), 12), QRect(0, 0, 12, 1));
}

void TestDashboard::testAutoDecimals()
{
    SignalInfo info;
    info.factor = 1;
    QCOMPARE(DashFormat::autoDecimals(info), 0);
    info.factor = 0.1;
    QCOMPARE(DashFormat::autoDecimals(info), 1);
    info.factor = 0.25;
    QCOMPARE(DashFormat::autoDecimals(info), 2);
    info.factor = 0.03125;
    QCOMPARE(DashFormat::autoDecimals(info), 5);
    info.factor = 1.0 / 3.0;
    QCOMPARE(DashFormat::autoDecimals(info), 6);
    info.factor = 1;
    info.bias = -0.5;
    QCOMPARE(DashFormat::autoDecimals(info), 1);
    info.bias = -40;
    QCOMPARE(DashFormat::autoDecimals(info), 0);
    info.isFloat = true;
    QCOMPARE(DashFormat::autoDecimals(info), 3);
}

void TestDashboard::testValueText()
{
    SignalValue v;
    QCOMPARE(DashFormat::valueText(v), QString("—")); //not found
    v.found = true;
    QCOMPARE(DashFormat::valueText(v), QString("—")); //no value yet
    v.hasValue = true;
    v.value = 12.5;
    v.info.factor = 0.5;
    v.info.unit = "km/h";
    QCOMPARE(DashFormat::valueText(v), QString("12.5 km/h"));
    QCOMPARE(DashFormat::valueText(v, 3), QString("12.500 km/h"));
    QCOMPARE(DashFormat::valueText(v, 0, false), QString("13"));
    QCOMPARE(DashFormat::valueText(v, -1, true, "mph"), QString("12.5 mph"));
    v.text = "Drive";
    QCOMPARE(DashFormat::valueText(v), QString("Drive")); //value-table names have no unit
}

// ---------- signal hub ----------

void TestDashboard::testHubDecodes()
{
    SignalHub hub(dbc);
    QSignalSpy changed(&hub, &SignalHub::valuesChanged);
    hub.addSignal(ref("ENGINE", "RPM"));
    hub.addSignal(ref("engine", "Coolant")); //message names match without regard to case
    frames << engine(4000, 3, 1000);
    hub.framesUpdated(frames, 1);
    SignalValue rpm = hub.value(ref("ENGINE", "RPM"));
    QVERIFY(rpm.found);
    QVERIFY(rpm.hasValue);
    QCOMPARE(rpm.value, 1000.0);
    QCOMPARE(rpm.info.unit, QString("rpm"));
    QCOMPARE(rpm.info.comment, QString("Engine speed"));
    QCOMPARE(rpm.info.messageId, quint32(256));
    QCOMPARE(rpm.frameTimeUs, qint64(1000));
    QCOMPARE(rpm.updates, quint64(1));
    QCOMPARE(hub.value(ref("ENGINE", "Coolant")).value, 90.0);
    QVERIFY(changed.count() >= 1);

    frames << frame(0x300, "0102030405060708", 2000) << engine(4004, 3, 3000);
    hub.framesUpdated(frames, 2);
    rpm = hub.value(ref("ENGINE", "RPM"));
    QCOMPARE(rpm.value, 1001.0);
    QCOMPARE(rpm.updates, quint64(2));
}

void TestDashboard::testHubValueTable()
{
    SignalHub hub(dbc);
    hub.addSignal(ref("ENGINE", "Gear"));
    frames << engine(0, 3, 0);
    hub.framesUpdated(frames, 1);
    QCOMPARE(hub.value(ref("ENGINE", "Gear")).text, QString("Drive"));
    QVERIFY(hub.value(ref("ENGINE", "Gear")).info.hasValueTable);
    frames << engine(0, 9, 10); //not in the table: just the number
    hub.framesUpdated(frames, 1);
    QCOMPARE(hub.value(ref("ENGINE", "Gear")).text, QString());
    QCOMPARE(hub.value(ref("ENGINE", "Gear")).value, 9.0);
}

void TestDashboard::testHubMultiplexed()
{
    SignalHub hub(dbc);
    hub.addSignal(ref("MUXED", "SigA"));
    hub.addSignal(ref("MUXED", "SigB"));
    frames << frame(512, "0114000000000000", 10); //mux 1: SigA = 20
    hub.framesUpdated(frames, 1);
    QCOMPARE(hub.value(ref("MUXED", "SigA")).value, 20.0);
    QVERIFY(!hub.value(ref("MUXED", "SigB")).hasValue);
    frames << frame(512, "0228000000000000", 20); //mux 2: SigB = 40 * 0.5
    hub.framesUpdated(frames, 1);
    QCOMPARE(hub.value(ref("MUXED", "SigB")).value, 20.0);
    QCOMPARE(hub.value(ref("MUXED", "SigA")).value, 20.0); //untouched by the other mux value
    QCOMPARE(hub.value(ref("MUXED", "SigA")).updates, quint64(1));
}

void TestDashboard::testHubBus()
{
    SignalHub hub(dbc);
    hub.addSignal(ref("ENGINE", "RPM", 1));
    hub.addSignal(ref("ENGINE", "RPM"));
    frames << engine(400, 0, 10, 0) << engine(800, 0, 20, 1);
    hub.framesUpdated(frames, 2);
    QCOMPARE(hub.value(ref("ENGINE", "RPM", 1)).value, 200.0);
    QCOMPARE(hub.value(ref("ENGINE", "RPM", 1)).updates, quint64(1));
    QCOMPARE(hub.value(ref("ENGINE", "RPM")).value, 200.0); //the DBC is on all buses: both frames
    QCOMPARE(hub.value(ref("ENGINE", "RPM")).updates, quint64(2));
}

void TestDashboard::testHubDbcBus()
{
    dbc->removeAllFiles();
    loadTestDbc(1);
    SignalHub hub(dbc);
    hub.addSignal(ref("ENGINE", "RPM"));    //follows the file: bus 1
    hub.addSignal(ref("ENGINE", "RPM", 0)); //a bus picked for the signal wins over the file's
    frames << engine(400, 0, 10, 0) << engine(800, 0, 20, 1);
    hub.framesUpdated(frames, 2);
    QCOMPARE(hub.value(ref("ENGINE", "RPM")).value, 200.0);
    QCOMPARE(hub.value(ref("ENGINE", "RPM")).updates, quint64(1));
    QCOMPARE(hub.value(ref("ENGINE", "RPM", 0)).value, 100.0);
    QCOMPARE(hub.value(ref("ENGINE", "RPM")).info.fileBus, 1);
}

void TestDashboard::testHubReloadTakesNewest()
{
    SignalHub hub(dbc);
    hub.addSignal(ref("ENGINE", "RPM"));
    hub.addSignal(ref("MUXED", "SigA"));
    frames << frame(512, "0105000000000000", 5) << engine(4, 0, 10) << engine(8, 0, 20)
           << frame(512, "0228000000000000", 25) << engine(12, 0, 30);
    hub.framesUpdated(frames, -2);
    SignalValue rpm = hub.value(ref("ENGINE", "RPM"));
    QCOMPARE(rpm.value, 3.0); //the newest frame, not the first
    QCOMPARE(rpm.frameTimeUs, qint64(30));
    QCOMPARE(rpm.updates, quint64(1));
    QCOMPARE(hub.value(ref("MUXED", "SigA")).value, 5.0); //walked back past the mux 2 frame
    QVERIFY(!hub.isStale(ref("ENGINE", "RPM"), 2000));

    //more frames than the list holds: treated as a new list
    hub.framesUpdated(frames, 1000);
    QCOMPARE(hub.value(ref("ENGINE", "RPM")).value, 3.0);
}

void TestDashboard::testHubClear()
{
    SignalHub hub(dbc);
    hub.addSignal(ref("ENGINE", "RPM"));
    frames << engine(4, 0, 10);
    hub.framesUpdated(frames, 1);
    QVERIFY(hub.value(ref("ENGINE", "RPM")).hasValue);
    frames.clear();
    hub.framesUpdated(frames, -1);
    QVERIFY(!hub.value(ref("ENGINE", "RPM")).hasValue);
    QVERIFY(hub.value(ref("ENGINE", "RPM")).found);
    QCOMPARE(hub.value(ref("ENGINE", "RPM")).updates, quint64(0));
}

void TestDashboard::testHubCountsUsers()
{
    SignalHub hub(dbc);
    hub.addSignal(ref("ENGINE", "RPM"));
    hub.addSignal(ref("ENGINE", "RPM"));
    QCOMPARE(hub.signalRefs().count(), 1);
    hub.removeSignal(ref("ENGINE", "RPM"));
    QCOMPARE(hub.signalRefs().count(), 1);
    hub.removeSignal(ref("ENGINE", "RPM"));
    QCOMPARE(hub.signalRefs().count(), 0);
    hub.removeSignal(ref("ENGINE", "RPM")); //not there: no harm
    hub.addSignal(SignalRef()); //no names: ignored
    QCOMPARE(hub.signalRefs().count(), 0);
}

void TestDashboard::testHubDbcRemovedAndReloaded()
{
    SignalHub hub(dbc);
    QSignalSpy resolved(&hub, &SignalHub::signalsResolved);
    hub.addSignal(ref("ENGINE", "RPM"));
    hub.addSignal(ref("ENGINE", "NoSuchSignal"));
    QCOMPARE(hub.missingSignals().count(), 1);
    QCOMPARE(hub.missingSignals().first().signal, QString("NoSuchSignal"));

    //the DBC goes away: decoding must not touch the old signal objects
    dbc->removeAllFiles();
    frames << engine(4000, 0, 10);
    hub.framesUpdated(frames, 1);
    QVERIFY(!hub.value(ref("ENGINE", "RPM")).found);
    QCOMPARE(hub.missingSignals().count(), 2);
    QVERIFY(resolved.count() >= 1);

    //back again (new objects at new addresses): found on the next batch
    loadTestDbc();
    frames << engine(8000, 0, 20);
    hub.framesUpdated(frames, 1);
    QVERIFY(hub.value(ref("ENGINE", "RPM")).found);
    QCOMPARE(hub.value(ref("ENGINE", "RPM")).value, 2000.0);
    QCOMPARE(hub.missingSignals().count(), 1);

    //the message renamed in the DBC editor: missing after the next look-up, and found again when renamed back
    DBC_MESSAGE *msg = dbc->getFileByIdx(0)->messageHandler->findMsgByName("ENGINE");
    QVERIFY(msg);
    msg->name = "ENGINE_2";
    hub.resolve();
    QVERIFY(!hub.value(ref("ENGINE", "RPM")).found);
    frames << engine(100, 0, 30);
    hub.framesUpdated(frames, 1); //nothing decoded
    QCOMPARE(hub.value(ref("ENGINE", "RPM")).value, 2000.0);
    msg->name = "ENGINE";
    frames << engine(200, 0, 40);
    hub.framesUpdated(frames, 1);
    QCOMPARE(hub.value(ref("ENGINE", "RPM")).value, 50.0);
}

void TestDashboard::testHubStaleAgainstNewestFrame()
{
    SignalHub hub(dbc);
    hub.setClock([this]() { return clockMs; });
    hub.addSignal(ref("ENGINE", "RPM"));
    frames << engine(4, 0, 1000000);
    hub.framesUpdated(frames, 1);
    QVERIFY(!hub.isStale(ref("ENGINE", "RPM"), 2000));
    //other traffic carries on for 3 s without the engine message
    frames << frame(0x300, "00", 2500000) << frame(0x300, "00", 4000000);
    hub.framesUpdated(frames, 2);
    QVERIFY(hub.isStale(ref("ENGINE", "RPM"), 2000));
    QVERIFY(!hub.isStale(ref("ENGINE", "RPM"), 5000));
    QVERIFY(!hub.isStale(ref("ENGINE", "RPM"), 0)); //never

    //the same in a loaded log
    hub.framesUpdated(frames, -2);
    QVERIFY(hub.isStale(ref("ENGINE", "RPM"), 2000));
}

void TestDashboard::testHubStaleLiveOnly()
{
    SignalHub hub(dbc);
    hub.setClock([this]() { return clockMs; });
    hub.addSignal(ref("ENGINE", "RPM"));
    frames << engine(4, 0, 1000);

    //a loaded log doesn't go stale as time passes
    hub.framesUpdated(frames, -2);
    clockMs += 10000;
    QVERIFY(!hub.isStale(ref("ENGINE", "RPM"), 2000));

    //live, the bus going quiet does
    frames << engine(8, 0, 2000);
    hub.framesUpdated(frames, 1);
    clockMs += 1000;
    QVERIFY(!hub.isStale(ref("ENGINE", "RPM"), 2000));
    clockMs += 1500;
    QVERIFY(hub.isStale(ref("ENGINE", "RPM"), 2000));
}

void TestDashboard::testHubShortFrame()
{
    SignalHub hub(dbc);
    hub.addSignal(ref("ENGINE", "Coolant"));
    frames << frame(256, "0102", 10); //too short for byte 3
    hub.framesUpdated(frames, 1);
    QVERIFY(!hub.value(ref("ENGINE", "Coolant")).hasValue);
}

// ---------- widgets and dialogs ----------

void TestDashboard::testValueWidgetText()
{
    SignalHub hub(dbc);
    DashWidgetConfig cfg;
    cfg.signalRefs.append(ref("ENGINE", "RPM"));
    ValueWidget rpm(cfg, &hub);
    QCOMPARE(rpm.titleText(), QString("RPM"));
    QCOMPARE(rpm.displayText(), QString("—"));
    QVERIFY(!rpm.isMissing());

    cfg.signalRefs[0] = ref("ENGINE", "Gear");
    cfg.title = "Selector";
    ValueWidget gear(cfg, &hub);
    QCOMPARE(gear.titleText(), QString("Selector"));

    frames << engine(4001, 1, 10);
    hub.framesUpdated(frames, 1);
    QCOMPARE(rpm.displayText(), QString("1000.25 rpm"));
    QCOMPARE(gear.displayText(), QString("Reverse"));

    DashWidgetConfig changed = rpm.config();
    changed.setDecimals(0);
    changed.setUnitOverride("U/min");
    rpm.setConfig(changed);
    QCOMPARE(rpm.displayText(), QString("1000 U/min"));
    QCOMPARE(hub.signalRefs().count(), 2);

    DashWidgetConfig missing;
    missing.signalRefs.append(ref("ENGINE", "Nope"));
    ValueWidget gone(missing, &hub);
    QVERIFY(gone.isMissing());
    QCOMPARE(gone.displayText(), QString("—"));
}

void TestDashboard::testPickerSearch()
{
    SignalPickerDialog picker(dbc);
    QCOMPARE(picker.visibleSignalCount(), 7);
    picker.setFilterText("rp");
    QCOMPARE(picker.visibleSignalCount(), 1);
    picker.setFilterText("engine speed"); //the comment
    QCOMPARE(picker.visibleSignalCount(), 1);
    picker.setFilterText("muxed"); //a message name shows all its signals
    QCOMPARE(picker.visibleSignalCount(), 3);
    picker.setFilterText("zzz");
    QCOMPARE(picker.visibleSignalCount(), 0);
    picker.setFilterText("");
    QCOMPARE(picker.visibleSignalCount(), 7);

    picker.setCurrent(ref("MUXED", "SigB"));
    QCOMPARE(picker.selected(), ref("MUXED", "SigB"));
}

void TestDashboard::testPropertiesDialog()
{
    SignalHub hub(dbc);
    hub.addSignal(ref("ENGINE", "RPM"));
    DashWidgetConfig cfg;
    cfg.setRect(QRect(1, 2, 3, 2));
    cfg.signalRefs.append(ref("ENGINE", "RPM"));
    cfg.extra["future"] = 7;
    DashWidgetDialog dialog(cfg, dbc, &hub, 2, 12);
    DashWidgetConfig out = dialog.config();
    QCOMPARE(out.rect(), QRect(1, 2, 3, 2));
    QCOMPARE(out.signalRefs.first(), ref("ENGINE", "RPM"));
    QCOMPARE(out.decimals(), -1);
    QCOMPARE(out.showUnit(), true);
    QCOMPARE(out.unitOverride(), QString());
    QCOMPARE(out.staleMs, 2000);
    QCOMPARE(out.extra.value("future").toInt(), 7);

    dialog.setSignal(ref("ENGINE", "Coolant"));
    QCOMPARE(dialog.config().signalRefs.first(), ref("ENGINE", "Coolant"));
}

void TestDashboard::testPropertiesRejectsOverlap()
{
    DashWidgetConfig cfg;
    cfg.setRect(QRect(0, 0, 3, 2));
    cfg.signalRefs.append(ref("ENGINE", "RPM"));
    DashWidgetDialog dialog(cfg, dbc, nullptr, 1, 12);
    QVERIFY(dialog.errorText().isEmpty());
    dialog.setOccupied({QRect(2, 1, 3, 2)});
    QVERIFY(!dialog.errorText().isEmpty());
    dialog.accept();
    QCOMPARE(dialog.result(), int(QDialog::Rejected)); //still open
    dialog.setOccupied({QRect(3, 0, 3, 2)});
    QVERIFY(dialog.errorText().isEmpty());
}

// ---------- window ----------

void TestDashboard::testWindowPlacesValues()
{
    DashboardWindow window(&frames, dbc, 2);
    QVERIFY(!window.isDirty());
    QVERIFY(window.windowTitle().contains("untitled"));
    DashWidget *a = window.addValueForSignal(ref("ENGINE", "RPM"));
    DashWidget *b = window.addValueForSignal(ref("ENGINE", "Gear"));
    QCOMPARE(a->config().rect(), QRect(0, 0, 3, 2));
    QCOMPARE(b->config().rect(), QRect(3, 0, 3, 2));
    QVERIFY(window.isDirty());
    QVERIFY(window.windowTitle().endsWith("*"));

    //placed over another: moved to free space
    DashWidgetConfig cfg;
    cfg.setRect(QRect(1, 0, 3, 2));
    cfg.signalRefs.append(ref("ENGINE", "Coolant"));
    DashWidget *c = window.addWidget(cfg);
    QCOMPARE(c->config().rect(), QRect(6, 0, 3, 2));
    QCOMPARE(window.canvas()->dashWidgets().count(), 3);
    QCOMPARE(window.signalHub()->signalRefs().count(), 3);
}

void TestDashboard::testWindowSaveAndOpen()
{
    QString path = dir.filePath("window.sdash");
    {
        DashboardWindow window(&frames, dbc, 2);
        window.addValueForSignal(ref("ENGINE", "RPM"));
        window.addValueForSignal(ref("MUXED", "SigB", 1));
        QString error;
        QVERIFY2(window.saveFile(path, &error), qPrintable(error));
        QVERIFY(!window.isDirty());
        QVERIFY(window.windowTitle().contains("window.sdash"));
    }
    DashboardWindow reopened(&frames, dbc, 2); //reopens the last file by itself
    QCOMPARE(reopened.fileName(), path);
    QList<DashWidgetConfig> configs = reopened.canvas()->configs();
    QCOMPARE(configs.count(), 2);
    QCOMPARE(configs[0].signalRefs.first(), ref("ENGINE", "RPM"));
    QCOMPARE(configs[1].signalRefs.first(), ref("MUXED", "SigB", 1));
    QCOMPARE(configs[1].rect(), QRect(3, 0, 3, 2));
    QCOMPARE(reopened.currentLayout().dbcFiles, QStringList{dbcName});

    QString error;
    QVERIFY(!reopened.openFile(dir.filePath("missing.sdash"), &error));
    QCOMPARE(reopened.canvas()->dashWidgets().count(), 2); //a failed open leaves the dashboard as it was
}

void TestDashboard::testWindowKeepsOtherPages()
{
    DashLayout layout = DashLayout::blank();
    DashPage second;
    second.name = "Later";
    DashWidgetConfig w;
    w.signalRefs.append(ref("ENGINE", "Gear"));
    second.widgets.append(w);
    layout.pages.append(second);
    DashboardWindow window(&frames, dbc, 1);
    window.setDashLayout(layout);
    window.addValueForSignal(ref("ENGINE", "RPM"));
    DashLayout out = window.currentLayout();
    QCOMPARE(out.pages.count(), 2);
    QCOMPARE(out.pages[0].widgets.count(), 1);
    QCOMPARE(out.pages[1].name, QString("Later"));
    QCOMPARE(out.pages[1].widgets.count(), 1);
    QCOMPARE(out.dbcFiles, QStringList{dbcName});
}

void TestDashboard::testWindowShowsLoadedLog()
{
    frames << engine(400, 3, 10) << engine(800, 2, 20);
    DashboardWindow window(&frames, dbc, 1);
    auto *rpm = qobject_cast<ValueWidget *>(window.addValueForSignal(ref("ENGINE", "RPM")));
    QVERIFY(rpm);
    QCOMPARE(rpm->displayText(), QString("200.00 rpm")); //filled in from the frames already there
}

void TestDashboard::testWindowLiveFrames()
{
    DashboardWindow window(&frames, dbc, 1);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *rpm = qobject_cast<ValueWidget *>(window.addValueForSignal(ref("ENGINE", "RPM")));
    QCOMPARE(rpm->displayText(), QString("—"));
    frames << engine(40, 0, 10);
    window.updatedFrames(1);
    QCOMPARE(rpm->displayText(), QString("10.00 rpm"));
    frames << engine(80, 0, 20);
    window.updatedFrames(1);
    QCOMPARE(rpm->displayText(), QString("20.00 rpm"));
    QCOMPARE(window.signalHub()->value(ref("ENGINE", "RPM")).updates, quint64(2));
    frames.clear();
    window.updatedFrames(-1);
    QCOMPARE(rpm->displayText(), QString("—"));
}

void TestDashboard::testWindowHiddenCatchesUp()
{
    DashboardWindow window(&frames, dbc, 1);
    auto *rpm = qobject_cast<ValueWidget *>(window.addValueForSignal(ref("ENGINE", "RPM")));
    frames << engine(40, 0, 10);
    window.updatedFrames(1); //hidden: not decoded now
    QCOMPARE(rpm->displayText(), QString("—"));
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QCOMPARE(rpm->displayText(), QString("10.00 rpm"));
}

void TestDashboard::testWindowPause()
{
    DashboardWindow window(&frames, dbc, 1);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *rpm = qobject_cast<ValueWidget *>(window.addValueForSignal(ref("ENGINE", "RPM")));
    frames << engine(40, 0, 10);
    window.updatedFrames(1);
    window.setPaused(true);
    QVERIFY(window.isPaused());
    QVERIFY(window.statusText().contains("Paused"));
    frames << engine(80, 0, 20);
    window.updatedFrames(1);
    QCOMPARE(rpm->displayText(), QString("10.00 rpm"));
    window.setPaused(false);
    QCOMPARE(rpm->displayText(), QString("20.00 rpm"));
    QVERIFY(!window.statusText().contains("Paused"));
}

void TestDashboard::testWindowStatus()
{
    DashboardWindow window(&frames, dbc, 1);
    QVERIFY(window.statusText().isEmpty());
    window.addValueForSignal(ref("ENGINE", "Missing"));
    QVERIFY(window.statusText().contains("Missing"));
    SignalRef other = ref("ENGINE", "RPM");
    other.file = "other.dbc";
    window.addValueForSignal(other);
    QVERIFY(window.statusText().contains("Not loaded: other.dbc"));
    QVERIFY(!window.statusText().contains("RPM")); //its whole file is missing: named once, as the file
}

void TestDashboard::testWindowRemoveFromContextMenu()
{
    DashboardWindow window(&frames, dbc, 1);
    DashWidget *a = window.addValueForSignal(ref("ENGINE", "RPM"));
    window.addValueForSignal(ref("ENGINE", "Gear"));
    QPointer<DashWidget> guard(a);
    emit a->deleteRequested(a);
    QCOMPARE(window.canvas()->dashWidgets().count(), 1);
    QCOMPARE(window.signalHub()->signalRefs().count(), 1);
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QVERIFY(guard.isNull());
    QCOMPARE(window.canvas()->configs().first().signalRefs.first(), ref("ENGINE", "Gear"));
}

void TestDashboard::testWindowHelp()
{
    DashboardWindow window(&frames, dbc, 1);
    int shown = 0;
    window.setHelpCallback([&]() { shown++; });
    QTest::keyClick(&window, Qt::Key_F1);
    QCOMPARE(shown, 1);
}

void TestDashboard::testWindowReopensLastFile()
{
    QSettings().setValue("Dashboard/LastFile", dir.filePath("gone.sdash"));
    DashboardWindow window(&frames, dbc, 1); //a missing last file: empty dashboard, no error
    QVERIFY(window.fileName().isEmpty());
    QVERIFY(window.statusText().isEmpty());

    QString bad = dir.filePath("bad.sdash");
    QFile file(bad);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("{}");
    file.close();
    QSettings().setValue("Dashboard/LastFile", bad);
    DashboardWindow window2(&frames, dbc, 1);
    QVERIFY(window2.statusText().contains("Couldn't reopen bad.sdash"));
}

void TestDashboard::testScreenshot()
{
    frames << engine(12000, 3, 10) << frame(512, "0228000000000000", 20);
    DashboardWindow window(&frames, dbc, 1);
    window.resize(960, 520);
    window.addValueForSignal(ref("ENGINE", "RPM"));
    window.addValueForSignal(ref("ENGINE", "Gear"));
    DashWidgetConfig big;
    big.setRect(QRect(6, 0, 6, 4));
    big.title = "Coolant temperature";
    big.signalRefs.append(ref("ENGINE", "Coolant"));
    window.addWidget(big);
    window.addValueForSignal(ref("MUXED", "SigB"));
    window.addValueForSignal(ref("ENGINE", "Missing"));
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    const QString shots = qEnvironmentVariable("SAVVYCAN_SCREENSHOTS");
    if (!shots.isEmpty()) window.grab().save(shots + "/dashboard-window.png");
}

// ---------- phase 2: zones, ranges, gauges, bars, indicators ----------

static QList<DashZone> testZones()
{
    return {{0, 50, QColor("#2eb84b")}, {50, 80, QColor("#e8a220")}, {80, 100, QColor("#d04040")},
            {90, 95, QColor("#2050d0")}};
}

void TestDashboard::testZoneColour()
{
    const QList<DashZone> zones = testZones();
    QColor c;
    QVERIFY(DashFormat::zoneColour(zones, 10, &c));
    QCOMPARE(c, QColor("#2eb84b"));
    QVERIFY(DashFormat::zoneColour(zones, 50, &c)); //shared end: the later zone wins
    QCOMPARE(c, QColor("#e8a220"));
    QVERIFY(DashFormat::zoneColour(zones, 80, &c));
    QCOMPARE(c, QColor("#d04040"));
    QVERIFY(DashFormat::zoneColour(zones, 92, &c)); //inside a later, narrower zone
    QCOMPARE(c, QColor("#2050d0"));
    QVERIFY(DashFormat::zoneColour(zones, 100, &c));
    QCOMPARE(c, QColor("#d04040"));
    QVERIFY(!DashFormat::zoneColour(zones, 100.5, &c));
    QVERIFY(!DashFormat::zoneColour(zones, -1, &c));
    QVERIFY(!DashFormat::zoneColour({}, 10, &c));
}

void TestDashboard::testZonesRoundTrip()
{
    DashWidgetConfig cfg;
    cfg.type = "gauge";
    QList<DashZone> zones = testZones();
    zones.append({20, 10, QColor("#000000")}); //backwards: stored low to high
    cfg.setZones(zones);
    cfg.setRange(0, 8000);
    cfg.setSweep(270);
    cfg.setSmooth(false);
    cfg.setLitColour(QColor("#123456"));
    cfg.setShowValue(false);

    DashWidgetConfig back = DashWidgetConfig::fromJson(cfg.toJson());
    QCOMPARE(back.zones().count(), 5);
    QCOMPARE(back.zones()[0], testZones()[0]);
    QCOMPARE(back.zones()[4].from, 10.0);
    QCOMPARE(back.zones()[4].to, 20.0);
    QVERIFY(back.hasRange());
    QCOMPARE(back.rangeMax(), 8000.0);
    QCOMPARE(back.sweep(), 270);
    QCOMPARE(back.smooth(), false);
    QCOMPARE(back.litColour(), QColor("#123456"));
    QCOMPARE(back.showValue(), false);

    back.setZones({});
    QVERIFY(!back.extra.contains("zones"));
    back.clearRange();
    QVERIFY(!back.hasRange());
    back.setSweep(1000);
    QCOMPARE(back.sweep(), 330);

    //a zone with a colour that isn't one is dropped
    QJsonObject obj = cfg.toJson();
    QJsonArray list = obj["zones"].toArray();
    QJsonObject bad;
    bad["from"] = 1;
    bad["to"] = 2;
    bad["colour"] = "not a colour";
    list.append(bad);
    obj["zones"] = list;
    QCOMPARE(DashWidgetConfig::fromJson(obj).zones().count(), 5);
}

void TestDashboard::testRange()
{
    DashWidgetConfig cfg;
    SignalInfo info;
    double lo, hi;
    DashFormat::range(cfg, info, &lo, &hi);
    QCOMPARE(lo, 0.0);
    QCOMPARE(hi, 100.0);
    info.bitsMin = 0;
    info.bitsMax = 255;
    DashFormat::range(cfg, info, &lo, &hi);
    QCOMPARE(hi, 255.0); //the DBC says [0|0]: what the bits hold
    info.min = -40;
    info.max = 215;
    DashFormat::range(cfg, info, &lo, &hi);
    QCOMPARE(lo, -40.0);
    QCOMPARE(hi, 215.0);
    cfg.setRange(10, 20);
    DashFormat::range(cfg, info, &lo, &hi);
    QCOMPARE(lo, 10.0);
    QCOMPARE(hi, 20.0);
    cfg.setRange(5, 5);
    DashFormat::range(cfg, info, &lo, &hi);
    QCOMPARE(lo, 5.0);
    QCOMPARE(hi, 6.0);
    cfg.setRange(9, 3);
    DashFormat::range(cfg, info, &lo, &hi);
    QCOMPARE(lo, 3.0);
    QCOMPARE(hi, 9.0);
}

void TestDashboard::testBitsRange()
{
    SignalHub hub(dbc);
    hub.addSignal(ref("ENGINE", "Torque"));
    hub.addSignal(ref("ENGINE", "RPM"));
    SignalInfo torque = hub.value(ref("ENGINE", "Torque")).info;
    QCOMPARE(torque.bitsMin, -3276.8);
    QCOMPARE(torque.bitsMax, 3276.7);
    double lo, hi;
    DashFormat::range(DashWidgetConfig(), torque, &lo, &hi);
    QCOMPARE(lo, -3276.8);
    SignalInfo rpm = hub.value(ref("ENGINE", "RPM")).info;
    QCOMPARE(rpm.bitsMax, 65535 * 0.25);
    DashFormat::range(DashWidgetConfig(), rpm, &lo, &hi);
    QCOMPARE(hi, 16000.0); //the DBC's own range wins
}

void TestDashboard::testFractionAndAngle()
{
    QCOMPARE(DashFormat::fraction(5, 0, 10), 0.5);
    QCOMPARE(DashFormat::fraction(-5, 0, 10), 0.0);
    QCOMPARE(DashFormat::fraction(15, 0, 10), 1.0);
    QCOMPARE(DashFormat::fraction(3, 2, 2), 0.0);
    QCOMPARE(DashFormat::fraction(qQNaN(), 0, 10), 0.0);
    QCOMPARE(DashFormat::gaugeAngle(0.0, 240), 210.0);
    QCOMPARE(DashFormat::gaugeAngle(0.5, 240), 90.0);
    QCOMPARE(DashFormat::gaugeAngle(1.0, 240), -30.0);
    QCOMPARE(DashFormat::gaugeAngle(2.0, 240), -30.0);
    QCOMPARE(DashFormat::gaugeAngle(0.0, 180), 180.0);
    QCOMPARE(DashFormat::gaugeAngle(1.0, 180), 0.0);
}

void TestDashboard::testNiceTicks()
{
    QCOMPARE(DashFormat::niceTicks(0, 100, 5), (QList<double>{0, 20, 40, 60, 80, 100}));
    QCOMPARE(DashFormat::niceTicks(0, 16000, 6), (QList<double>{0, 5000, 10000, 15000}));
    QCOMPARE(DashFormat::niceTicks(-40, 215, 5), (QList<double>{0, 100, 200}));
    QCOMPARE(DashFormat::niceTicks(0, 1, 4), (QList<double>{0, 0.25, 0.5, 0.75, 1}));
    QVERIFY(DashFormat::niceTicks(5, 5, 4).isEmpty());
    QVERIFY(DashFormat::niceTicks(0, 1e9, 10).count() <= 22);
    QCOMPARE(DashFormat::tickLabel(15000, 5000), QString("15k"));
    QCOMPARE(DashFormat::tickLabel(5000, 5000), QString("5000"));
    QCOMPARE(DashFormat::tickLabel(0.5, 0.25), QString("0.50"));
    QCOMPARE(DashFormat::tickLabel(-40, 20), QString("-40"));
}

void TestDashboard::testAnimatedValue()
{
    AnimatedValue a;
    QVERIFY(!a.isValid());
    QVERIFY(!a.step(33, 100));
    a.setTarget(10, true);
    QCOMPARE(a.value(), 10.0); //the first value is taken at once
    a.setTarget(20, true);
    QCOMPARE(a.value(), 10.0);
    QVERIFY(a.step(33, 100));
    QVERIFY(a.value() > 10.0 && a.value() < 20.0);
    double last = a.value();
    int steps = 0;
    while (a.step(33, 100) && steps < 200) steps++;
    QVERIFY(steps < 60); //well under two seconds
    QCOMPARE(a.value(), 20.0);
    QVERIFY(a.value() >= last);
    QVERIFY(!a.step(33, 100));
    a.setTarget(30, false);
    QCOMPARE(a.value(), 30.0);
    a.setTarget(0, true);
    QVERIFY(a.step(5000, 100)); //a long gap: straight there
    QCOMPARE(a.value(), 0.0);
    a.reset();
    QVERIFY(!a.isValid());
}

void TestDashboard::testGaugeEases()
{
    SignalHub hub(dbc);
    DashWidgetConfig cfg;
    cfg.type = "gauge";
    cfg.signalRefs.append(ref("ENGINE", "RPM"));
    GaugeWidget gauge(cfg, &hub);
    QVERIFY(!gauge.hasNeedle());
    frames << engine(4000, 0, 10);
    hub.framesUpdated(frames, 1);
    QVERIFY(gauge.hasNeedle());
    QCOMPARE(gauge.needleValue(), 1000.0);
    frames << engine(8000, 0, 20);
    hub.framesUpdated(frames, 1);
    QCOMPARE(gauge.needleValue(), 1000.0);
    QVERIFY(gauge.advanceAnimation(33));
    QVERIFY(gauge.needleValue() > 1000.0 && gauge.needleValue() < 2000.0);
    for (int i = 0; i < 100 && gauge.advanceAnimation(33); i++) {}
    QCOMPARE(gauge.needleValue(), 2000.0);
    QVERIFY(!gauge.advanceAnimation(33));

    DashWidgetConfig sharp = gauge.config();
    sharp.setSmooth(false);
    gauge.setConfig(sharp);
    frames << engine(400, 0, 30);
    hub.framesUpdated(frames, 1);
    QCOMPARE(gauge.needleValue(), 100.0);

    frames.clear();
    hub.framesUpdated(frames, -1);
    QVERIFY(!gauge.hasNeedle());
}

void TestDashboard::testBarFillSpan()
{
    SignalHub hub(dbc);
    DashWidgetConfig cfg;
    cfg.type = "bar";
    cfg.signalRefs.append(ref("ENGINE", "Coolant")); //-40 to 215: fills from 0
    BarWidget bar(cfg, &hub);
    double from, to;
    const double zero = 40.0 / 255.0;
    bar.fillSpan(&from, &to);
    QCOMPARE(from, zero);
    QCOMPARE(to, zero);
    frames << engine(0, 0, 10); //coolant raw 130 = 90 degC
    hub.framesUpdated(frames, 1);
    bar.fillSpan(&from, &to);
    QCOMPARE(from, zero);
    QCOMPARE(to, 130.0 / 255.0);
    QCOMPARE(bar.fillValue(), 90.0);

    frames << frame(256, "0000001400000000", 20); //raw 20 = -20 degC: below zero
    hub.framesUpdated(frames, 1);
    for (int i = 0; i < 100 && bar.advanceAnimation(33); i++) {}
    bar.fillSpan(&from, &to);
    QCOMPARE(from, 20.0 / 255.0);
    QCOMPARE(to, zero);

    DashWidgetConfig fixed = bar.config();
    fixed.setRange(0, 100); //no zero inside: fills from the min end, clamped at it
    fixed.setSmooth(false);
    bar.setConfig(fixed);
    bar.fillSpan(&from, &to);
    QCOMPARE(from, 0.0);
    QCOMPARE(to, 0.0);
    frames << frame(256, "000000FF00000000", 30); //215: past the max
    hub.framesUpdated(frames, 1);
    bar.fillSpan(&from, &to);
    QCOMPARE(to, 1.0);
}

void TestDashboard::testIndicator()
{
    SignalHub hub(dbc);
    DashWidgetConfig cfg;
    cfg.type = "indicator";
    cfg.signalRefs.append(ref("ENGINE", "Gear"));
    IndicatorWidget lamp(cfg, &hub);
    QVERIFY(!lamp.isLit()); //no value yet
    frames << engine(0, 0, 10);
    hub.framesUpdated(frames, 1);
    QVERIFY(!lamp.isLit()); //0: off
    frames << engine(0, 3, 20);
    hub.framesUpdated(frames, 1);
    QVERIFY(lamp.isLit());
    QCOMPARE(lamp.lampColour(), cfg.litColour());

    DashWidgetConfig zoned = cfg;
    zoned.setZones({{3, 3, QColor("#00ff00")}, {1, 1, QColor("#ff0000")}});
    lamp.setConfig(zoned);
    QCOMPARE(lamp.lampColour(), QColor("#00ff00"));
    frames << engine(0, 1, 30);
    hub.framesUpdated(frames, 1);
    QCOMPARE(lamp.lampColour(), QColor("#ff0000"));
    frames << engine(0, 2, 40);
    hub.framesUpdated(frames, 1);
    QVERIFY(!lamp.isLit()); //outside every zone

    DashWidgetConfig missing = cfg;
    missing.signalRefs[0] = ref("ENGINE", "Nope");
    IndicatorWidget gone(missing, &hub);
    QVERIFY(!gone.isLit());
}

void TestDashboard::testWidgetsPaint()
{
    SignalHub hub(dbc);
    hub.setClock([this]() { return clockMs; });
    frames << engine(12000, 3, 1000) << frame(0x300, "00", 5000000); //the engine frame is stale by the end
    QList<SignalRef> refs = {ref("ENGINE", "RPM"), ref("ENGINE", "Nope"), ref("ENGINE", "Torque")};
    for (const QString &type : DashWidget::types())
    {
        for (const SignalRef &r : refs)
        {
            for (bool vertical : {false, true})
            {
                DashWidgetConfig cfg;
                cfg.type = type;
                cfg.signalRefs.append(r);
                cfg.setZones(testZones());
                cfg.setVertical(vertical);
                std::unique_ptr<DashWidget> w(DashWidget::create(cfg, &hub));
                QCOMPARE(w->config().type, type);
                for (QSize size : {QSize(300, 200), QSize(120, 300), QSize(30, 30), QSize(1, 1)})
                {
                    w->resize(size);
                    hub.framesUpdated(frames, -2);
                    QVERIFY(!w->grab().isNull());
                    hub.clearValues();
                    QVERIFY(!w->grab().isNull());
                }
            }
        }
    }
}

void TestDashboard::testDialogRowsByType()
{
    DashWidgetConfig cfg;
    cfg.signalRefs.append(ref("ENGINE", "RPM"));
    DashWidgetDialog dialog(cfg, dbc, nullptr, 1, 12);
    QVERIFY(dialog.isRowShown("decimals"));
    QVERIFY(dialog.isRowShown("zones"));
    QVERIFY(!dialog.isRowShown("range"));
    QVERIFY(!dialog.isRowShown("sweep"));
    QVERIFY(!dialog.isRowShown("lit"));
    dialog.setType("gauge");
    QVERIFY(dialog.isRowShown("range"));
    QVERIFY(dialog.isRowShown("sweep"));
    QVERIFY(dialog.isRowShown("smooth"));
    QVERIFY(!dialog.isRowShown("orientation"));
    dialog.setType("bar");
    QVERIFY(dialog.isRowShown("orientation"));
    QVERIFY(!dialog.isRowShown("sweep"));
    dialog.setType("indicator");
    QVERIFY(dialog.isRowShown("lit"));
    QVERIFY(dialog.isRowShown("showValue"));
    QVERIFY(!dialog.isRowShown("range"));
    QCOMPARE(dialog.config().type, QString("indicator"));
}

void TestDashboard::testDialogGaugeSettings()
{
    SignalHub hub(dbc);
    hub.addSignal(ref("ENGINE", "RPM"));
    DashWidgetConfig cfg;
    cfg.type = "gauge";
    cfg.signalRefs.append(ref("ENGINE", "RPM"));
    cfg.setRange(0, 8000);
    cfg.setSweep(270);
    cfg.setSmooth(false);
    cfg.setZones(testZones());
    DashWidgetDialog dialog(cfg, dbc, &hub, 1, 12);
    DashWidgetConfig out = dialog.config();
    QVERIFY(out.hasRange());
    QCOMPARE(out.rangeMin(), 0.0);
    QCOMPARE(out.rangeMax(), 8000.0);
    QCOMPARE(out.sweep(), 270);
    QCOMPARE(out.smooth(), false);
    QCOMPARE(out.zones(), testZones());
    QVERIFY(dialog.errorText().isEmpty());

    cfg.clearRange();
    DashWidgetDialog autoRange(cfg, dbc, &hub, 1, 12);
    QVERIFY(!autoRange.config().hasRange());

    cfg.setRange(10, 5);
    DashWidgetDialog backwards(cfg, dbc, &hub, 1, 12);
    QVERIFY(backwards.errorText().contains("Max"));

    //a value turned into a bar keeps its zones and gets a bar's settings
    DashWidgetConfig value;
    value.signalRefs.append(ref("ENGINE", "RPM"));
    value.setZones(testZones());
    DashWidgetDialog convert(value, dbc, &hub, 1, 12);
    convert.setType("bar");
    DashWidgetConfig bar = convert.config();
    QCOMPARE(bar.type, QString("bar"));
    QCOMPARE(bar.zones().count(), 4);
    QVERIFY(!bar.hasRange());
    QVERIFY(!bar.vertical());
}

void TestDashboard::testZoneEditor()
{
    DashZoneEditor editor;
    editor.setRangeHint(0, 100);
    editor.addZone();
    editor.addZone();
    editor.addZone();
    QList<DashZone> zones = editor.zones();
    QCOMPARE(zones.count(), 3);
    QCOMPARE(zones[0].from, 80.0);
    QCOMPARE(zones[0].to, 100.0);
    QCOMPARE(zones[1].from, 60.0);
    QCOMPARE(zones[1].to, 80.0);
    QCOMPARE(zones[2].from, 0.0);
    QCOMPARE(zones[2].to, 60.0);
    QVERIFY(zones[0].colour != zones[1].colour);
    editor.setZones(testZones());
    QCOMPARE(editor.zones(), testZones());
    editor.setZones({});
    QCOMPARE(editor.count(), 0);
}

void TestDashboard::testWindowAddEachType()
{
    DashboardWindow window(&frames, dbc, 1);
    QVERIFY(qobject_cast<ValueWidget *>(window.addWidgetForSignal("value", ref("ENGINE", "RPM"))));
    DashWidget *gauge = window.addWidgetForSignal("gauge", ref("ENGINE", "RPM"));
    QVERIFY(qobject_cast<GaugeWidget *>(gauge));
    QCOMPARE(gauge->config().rect(), QRect(3, 0, 3, 3));
    DashWidget *bar = window.addWidgetForSignal("bar", ref("ENGINE", "Coolant"));
    QVERIFY(qobject_cast<BarWidget *>(bar));
    QCOMPARE(bar->config().rect(), QRect(6, 0, 4, 2));
    DashWidget *lamp = window.addWidgetForSignal("indicator", ref("ENGINE", "Gear"));
    QVERIFY(qobject_cast<IndicatorWidget *>(lamp));
    QCOMPARE(lamp->config().rect(), QRect(10, 0, 2, 2));
    QCOMPARE(window.signalHub()->signalRefs().count(), 3);

    //saved and reopened, each comes back as its own type
    QString path = dir.filePath("types.sdash");
    QString error;
    QVERIFY(window.saveFile(path, &error));
    DashboardWindow reopened(&frames, dbc, 1);
    QCOMPARE(reopened.canvas()->dashWidgets().count(), 4);
    QVERIFY(qobject_cast<GaugeWidget *>(reopened.canvas()->dashWidgets()[1]));
    QVERIFY(qobject_cast<BarWidget *>(reopened.canvas()->dashWidgets()[2]));
    QVERIFY(qobject_cast<IndicatorWidget *>(reopened.canvas()->dashWidgets()[3]));
}

void TestDashboard::testWindowDuplicate()
{
    DashboardWindow window(&frames, dbc, 1);
    DashWidgetConfig cfg;
    cfg.type = "gauge";
    cfg.setRect(QRect(0, 0, 3, 3));
    cfg.signalRefs.append(ref("ENGINE", "RPM"));
    cfg.setZones(testZones());
    cfg.title = "Engine";
    DashWidget *a = window.addWidget(cfg);
    DashWidget *b = window.duplicateWidget(a);
    QVERIFY(b && b != a);
    QVERIFY(qobject_cast<GaugeWidget *>(b));
    QCOMPARE(b->config().rect(), QRect(3, 0, 3, 3));
    QCOMPARE(b->config().title, QString("Engine"));
    QCOMPARE(b->config().zones(), testZones());
    QCOMPARE(window.signalHub()->signalRefs().count(), 1); //shared
    emit a->duplicateRequested(a); //from the context menu
    QCOMPARE(window.canvas()->dashWidgets().count(), 3);
}

void TestDashboard::testWindowChangeType()
{
    frames << engine(4000, 0, 10);
    DashboardWindow window(&frames, dbc, 1);
    window.addValueForSignal(ref("ENGINE", "Gear"));
    DashWidget *value = window.addValueForSignal(ref("ENGINE", "RPM"));
    QPointer<DashWidget> old(value);
    DashWidgetConfig cfg = value->config();
    cfg.type = "gauge";
    cfg.setRect(QRect(3, 0, 3, 3));
    DashWidget *gauge = window.applyConfig(value, cfg);
    QVERIFY(qobject_cast<GaugeWidget *>(gauge));
    QCOMPARE(window.canvas()->dashWidgets().indexOf(gauge), 1); //same place in the list
    QCOMPARE(window.canvas()->dashWidgets().count(), 2);
    QCOMPARE(window.signalHub()->signalRefs().count(), 2);
    QCOMPARE(static_cast<GaugeWidget *>(gauge)->needleValue(), 1000.0);
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QVERIFY(old.isNull());
    QVERIFY(window.isDirty());

    //same type: changed in place
    DashWidgetConfig titled = gauge->config();
    titled.title = "Speed";
    QCOMPARE(window.applyConfig(gauge, titled), gauge);
    QCOMPARE(gauge->titleText(), QString("Speed"));
}

void TestDashboard::testWindowAnimation()
{
    DashboardWindow window(&frames, dbc, 1);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *gauge = qobject_cast<GaugeWidget *>(window.addWidgetForSignal("gauge", ref("ENGINE", "RPM")));
    frames << engine(4000, 0, 10);
    window.updatedFrames(1);
    QCOMPARE(gauge->needleValue(), 1000.0);
    frames << engine(40000, 0, 20);
    window.updatedFrames(1);
    window.stepAnimations(33);
    QVERIFY(gauge->needleValue() > 1000.0 && gauge->needleValue() < 10000.0);
    QTRY_COMPARE_WITH_TIMEOUT(gauge->needleValue(), 10000.0, 3000); //the window's own timer finishes it
}

void TestDashboard::testScreenshotWidgets()
{
    frames << frame(256, "B82E0302E8030000", 10); //3000 rpm, Neutral, -38 degC... then a warm engine
    frames << frame(256, "20A303A7C4090000", 20); //10440 rpm, Drive, 127 degC, 250.0 Nm
    DashboardWindow window(&frames, dbc, 1);
    window.resize(1000, 560);

    DashWidgetConfig rpm;
    rpm.type = "gauge";
    rpm.setRect(QRect(0, 0, 4, 4));
    rpm.title = "Engine speed";
    rpm.signalRefs.append(ref("ENGINE", "RPM"));
    rpm.setRange(0, 12000);
    rpm.setDecimals(0);
    rpm.setZones({{9000, 10500, QColor("#e8a220")}, {10500, 12000, QColor("#d04040")}});
    window.addWidget(rpm);

    DashWidgetConfig coolant;
    coolant.type = "gauge";
    coolant.setRect(QRect(4, 0, 3, 3));
    coolant.signalRefs.append(ref("ENGINE", "Coolant"));
    coolant.setRange(40, 140);
    coolant.setSweep(180);
    coolant.setZones({{40, 70, QColor("#2050d0")}, {110, 140, QColor("#d04040")}});
    window.addWidget(coolant);

    DashWidgetConfig torque;
    torque.type = "bar";
    torque.setRect(QRect(7, 0, 5, 2));
    torque.signalRefs.append(ref("ENGINE", "Torque"));
    torque.setRange(-100, 400);
    window.addWidget(torque);

    DashWidgetConfig vbar;
    vbar.type = "bar";
    vbar.setRect(QRect(7, 2, 2, 3));
    vbar.title = "Coolant";
    vbar.signalRefs.append(ref("ENGINE", "Coolant"));
    vbar.setVertical(true);
    vbar.setZones({{110, 215, QColor("#d04040")}});
    window.addWidget(vbar);

    DashWidgetConfig drive;
    drive.type = "indicator";
    drive.setRect(QRect(9, 2, 2, 2));
    drive.title = "Gear";
    drive.signalRefs.append(ref("ENGINE", "Gear"));
    drive.setZones({{3, 3, QColor("#2eb84b")}, {1, 1, QColor("#e8a220")}});
    window.addWidget(drive);

    DashWidgetConfig park = drive;
    park.setRect(QRect(11, 2, 1, 2));
    park.title = "Park";
    park.setZones({{0, 0, QColor("#d04040")}});
    window.addWidget(park);

    DashWidgetConfig gear;
    gear.setRect(QRect(4, 3, 3, 2));
    gear.signalRefs.append(ref("ENGINE", "Gear"));
    window.addWidget(gear);

    DashWidgetConfig hot;
    hot.setRect(QRect(0, 4, 4, 1));
    hot.title = "Coolant";
    hot.signalRefs.append(ref("ENGINE", "Coolant"));
    hot.setZones({{110, 215, QColor("#d04040")}});
    window.addWidget(hot);

    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    const QString shots = qEnvironmentVariable("SAVVYCAN_SCREENSHOTS");
    if (!shots.isEmpty()) window.grab().save(shots + "/dashboard-widgets.png");
}

QTEST_MAIN(TestDashboard)
#include "test_dashboard.moc"
