#include <QtTest/QtTest>
#include <QJsonArray>
#include <QJsonDocument>
#include <QStandardPaths>
#include <QTemporaryDir>
#include "dbc/dbchandler.h"
#include "dashboard/dashboardcanvas.h"
#include "dashboard/dashboardwindow.h"
#include "dashboard/dashlayout.h"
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
    QCOMPARE(picker.visibleSignalCount(), 6);
    picker.setFilterText("rp");
    QCOMPARE(picker.visibleSignalCount(), 1);
    picker.setFilterText("engine speed"); //the comment
    QCOMPARE(picker.visibleSignalCount(), 1);
    picker.setFilterText("muxed"); //a message name shows all its signals
    QCOMPARE(picker.visibleSignalCount(), 3);
    picker.setFilterText("zzz");
    QCOMPARE(picker.visibleSignalCount(), 0);
    picker.setFilterText("");
    QCOMPARE(picker.visibleSignalCount(), 6);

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

QTEST_MAIN(TestDashboard)
#include "test_dashboard.moc"
