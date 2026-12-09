#include <QtTest/QtTest>
#include <QMenu>
#include <QJsonArray>
#include <QJsonDocument>
#include <QStandardPaths>
#include <QTemporaryDir>
#include "dbc/dbchandler.h"
#include "dashboard/dashboardcanvas.h"
#include "dashboard/dashboardwindow.h"
#include "dashboard/dashlayout.h"
#include "dashboard/dashgauges.h"
#include "dashboard/dashgraph.h"
#include "dashboard/dashexpr.h"
#include "qcustomplot.h"
#include "dashboard/dashpanels.h"
#include "dashboard/deriveddialog.h"
#include "dashboard/dashdtc.h"
#include "dashboard/dashevents.h"
#include "dashboard/dashtriggerdialog.h"
#include "dashboard/dashre.h"
#include "dashboard/dashanalysis.h"
#include "dashboard/dashextras.h"
#include "dashboard/dashcontrols.h"
#include "dashboard/dashsender.h"
#include "dashboard/messagepickerdialog.h"
#include "bus_protocols/dtc_decode.h"
#include <QSignalSpy>
#include <QMimeData>
#include <QTreeWidgetItemIterator>
#include <cmath>
#include "dashboard/dashwidget.h"
#include "dashboard/dashwidgetdialog.h"
#include "dashboard/signalhub.h"
#include "dashboard/signalpickerdialog.h"
#include "dashboard/dashimport.h"
#include "dashboard/pastelayoutdialog.h"
#include "dashboard/pollsetdialog.h"
#include "dashboard/dashpollset.h"
#include <QLabel>
#include <QCheckBox>
#include <QPushButton>
#include <QTableWidget>
#include <QClipboard>
#include <QMessageBox>
#include <QSet>
#include <QTimer>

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
    void testHubReloadWithSignalsThatNeverCome();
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

    void testHubHistory();
    void testHubHistoryReload();
    void testHubHistoryTrim();
    void testGraphWidget();
    void testGraphReleasesHistory();
    void testWindowPages();
    void testEditModeDrag();
    void testDragTarget();
    void testDropSignals();
    void testSignalsPanel();
    void testDialogGraph();
    void testWindowGraphLive();
    void testFullScreen();
    void testScreenshotPages();

    void testHubTimeGoesBack();
    void testFrameClock();
    void testHubIgnoresStrayTimestamps();
    void testHubAdapterClockJump();
    void testHubRealGapIsKept();
    void testPlaybackIntoLoadedLog();
    void testReloadAfterTimeWentBack();

    void testExpressions();
    void testHubDerived();
    void testHubDerivedHistory();
    void testHubReview();
    void testWindowReview();
    void testWindowFastUpdates();
    void testWindowKeepsUpWhileHidden();
    void testWindowCaptureLogAndConnections();
    void testStatsWidget();
    void testTableWidget();
    void testDerivedDialog();
    void testWindowDerived();
    void testScreenshotPhase4();

    void testDtcDecode();
    void testIsoTpListener();
    void testDtcSettings();
    void testDtcDescriptions();
    void testDtcTracker();
    void testDtcListWidget();
    void testScreenshotDtc();

    void testTriggerRoundTrip();
    void testHubTriggers();
    void testDtcEventsAndTriggers();
    void testWindowTriggerActions();
    void testFindInLogAndDialog();
    void testEventLogWidget();
    void testScreenshotTriggers();

    //phase 6a: reverse-engineering widgets
    void testMessageRefAndSettings();
    void testHubRawMessage();
    void testHubMessageRate();
    void testHubMessageReloadAndReview();
    void testHubMessageLayout();
    void testHubMissingTrigger();
    void testRawMessageWidget();
    void testMessageRateWidget();
    void testBitFlagsWidget();
    void testDialogsForMessages();
    void testWindowMessageWidgets();
    void testScreenshotRe();

    //phase 6b: analysis widgets
    void testMatchSignals();
    void testCellGridWidget();
    void testXYPlotWidget();
    void testTimelineWidget();
    void testHistogramWidget();
    void testDialogAnalysis();
    void testAnalysisSettings();
    void testWindowAnalysisWidgets();
    void testScreenshotAnalysis();

    //phase 6c: label, sparkline, several needles, compass
    void testLabelWidget();
    void testCompassWidget();
    void testGaugeNeedles();
    void testValueSparkline();
    void testPolishSettings();
    void testScreenshotPolish();
    void testJ1939Decode();
    void testJ1939Transport();
    void testDtcJ1939Tracker();
    void testDtcJ1939List();
    void testDtcBroadcast();
    void testDbcTextEncodings();
    void testDtcClearCodes();
    void testDtcPollerLink();
    void testDtcPollerHints();
    void testDtcReadFromDashboard();
    //phase 9c: the poll set in the file, offered on open
    void testPollSetInFile();
    void testPollOffer();
    void testPollAlwaysStart();
    void testPollStopsWithDashboard();
    void testPollSetDialog();
    //phase 9d: hints, and the poll set from the layout
    void testDashPollSetFromLayout();
    void testPollHints();
    void testDtcCodesHint();
    void testPollSetDialogFromLayout();

    //phase 7b: controls that send frames
    void testControlSettings();
    void testSenderBuildsFrames();
    void testSenderRefuses();
    void testSenderRateLimits();
    void testSenderEventLog();
    void testButtonWidget();
    void testToggleWidget();
    void testControlArming();
    void testControlDialog();
    void testScreenshotControls();
    void testValueControlSettings();
    void testSenderSeveralSignals();
    void testSliderWidget();
    void testNumberBoxWidget();
    void testKeepAliveWidget();
    void testValueControlDialog();
    void testScreenshotValueControls();
    void testKeepAliveCounter();

    //layouts written by AI
    void testSdashExamples();
    void testSdashSchema();
    void testSignalListText();
    //phase 9e: poll sets written by an AI
    void testAiPollSetSignalList();
    void testAiPollSetImport();
    void testAiPollSetJoin();
    //phase 9f: Make DBC from the dashboard
    void testMakeObdDbc();
    void testImportShapes();
    void testImportSignals();
    void testImportRepairs();
    void testImportControlsAndFormulas();
    void testWindowPasteLayout();

private:
    void loadTestDbc(int bus = -1);
    SignalRef ref(const QString &message, const QString &signal, int bus = -1) const;
    static CommFrame frame(quint32 id, const QByteArray &hex, qint64 us = 0, int bus = 0);
    static CommFrame engine(quint16 rawRpm, quint8 gear, qint64 us, int bus = 0);
    static CommFrame engineTorque(double rpm, double torque, qint64 us);
    static DerivedSignal powerSignal(const SignalRef &rpm, const SignalRef &torque);
    static QVector<CommFrame> dtcFrames();
    static QVector<CommFrame> j1939Frames();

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

void TestDashboard::testHubReloadWithSignalsThatNeverCome()
{
    //a signal on a bus that isn't connected is wanted right back to the first frame; the others still get their
    //latest values, however far back those are, and the one that never came has none
    SignalHub hub(dbc);
    hub.addSignal(ref("ENGINE", "RPM", 0));
    hub.addSignal(ref("ENGINE", "RPM", 1));
    hub.addSignal(ref("ENGINE", "RPM", 7));  //never comes
    hub.addSignal(ref("ENGINE", "Gear"));    //any bus
    hub.addSignal(ref("MUXED", "SigA"));     //multiplexed: only in some of its message's frames
    hub.addSignal(ref("MUXED", "SigA", 7));  //never comes
    frames << engine(40, 2, 10, 1)                       //bus 1's only frame, at the very start
           << frame(512, "0105000000000000", 20);         //mux 1: SigA = 5
    for (int i = 0; i < 20000; i++) frames << frame(512, "0228000000000000", 100 + i * 10, i % 2); //mux 2
    for (int i = 0; i < 20000; i++) frames << frame(0x300, "0102030405060708", 300000 + i * 10, i % 3);
    frames << engine(80, 3, 600000, 0) << engine(120, 4, 600010, 2);
    hub.reloadFromFrames(frames);
    QCOMPARE(hub.value(ref("ENGINE", "RPM", 0)).value, 20.0);
    QCOMPARE(hub.value(ref("ENGINE", "RPM", 0)).frameTimeUs, qint64(600000));
    QCOMPARE(hub.value(ref("ENGINE", "RPM", 1)).value, 10.0); //from the first frame of the list
    QCOMPARE(hub.value(ref("ENGINE", "RPM", 1)).frameTimeUs, qint64(10));
    QVERIFY(!hub.value(ref("ENGINE", "RPM", 7)).hasValue);
    QCOMPARE(hub.value(ref("ENGINE", "Gear")).value, 4.0);    //the newest, whichever bus
    QCOMPARE(hub.value(ref("MUXED", "SigA")).value, 5.0);     //past 20000 frames of the other mux value
    QVERIFY(!hub.value(ref("MUXED", "SigA", 7)).hasValue);

    //and frames that come next are taken as before
    frames << engine(160, 1, 600020, 7);
    hub.framesUpdated(frames, 1);
    QCOMPARE(hub.value(ref("ENGINE", "RPM", 7)).value, 40.0);
    QCOMPARE(hub.value(ref("ENGINE", "RPM", 0)).value, 20.0);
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

// ---------- phase 3: history, graphs, pages, edit mode, signals panel ----------

void TestDashboard::testHubHistory()
{
    SignalHub hub(dbc);
    hub.addSignal(ref("ENGINE", "RPM"));
    hub.requestHistory(ref("ENGINE", "RPM"), 2000);
    QCOMPARE(hub.historyMs(ref("ENGINE", "RPM")), 2000);
    for (int i = 0; i <= 10; i++)
    {
        frames << engine(quint16(i * 4), 0, i * 500000); //every half second, i rpm
        hub.framesUpdated(frames, 1);
    }
    QVector<QPointF> points = hub.history(ref("ENGINE", "RPM"));
    QCOMPARE(points.count(), 5); //3.0 to 5.0 s: the last two seconds
    QCOMPARE(points.first(), QPointF(3.0, 6.0));
    QCOMPARE(points.last(), QPointF(5.0, 10.0));

    //the longest request wins, and the history goes when the last one is released
    hub.requestHistory(ref("ENGINE", "RPM"), 4000);
    QCOMPARE(hub.historyMs(ref("ENGINE", "RPM")), 4000);
    hub.releaseHistory(ref("ENGINE", "RPM"), 4000);
    QCOMPARE(hub.historyMs(ref("ENGINE", "RPM")), 2000);
    hub.releaseHistory(ref("ENGINE", "RPM"), 2000);
    QCOMPARE(hub.historyMs(ref("ENGINE", "RPM")), 0);
    QVERIFY(hub.history(ref("ENGINE", "RPM")).isEmpty());

    //no history for signals nobody asked for, or that aren't in the hub
    hub.addSignal(ref("ENGINE", "Gear"));
    frames << engine(0, 3, 6000000);
    hub.framesUpdated(frames, 1);
    QVERIFY(hub.history(ref("ENGINE", "Gear")).isEmpty());
    hub.requestHistory(ref("ENGINE", "Nope"), 1000);
    QCOMPARE(hub.historyMs(ref("ENGINE", "Nope")), 0);
}

void TestDashboard::testHubHistoryReload()
{
    SignalHub hub(dbc);
    hub.addSignal(ref("ENGINE", "RPM"));
    hub.addSignal(ref("ENGINE", "Gear"));
    hub.requestHistory(ref("ENGINE", "RPM"), 1500);
    for (int i = 0; i <= 10; i++) frames << engine(quint16(i * 4), quint8(i % 4), i * 500000);
    frames << frame(0x300, "00", 5200000);
    hub.framesUpdated(frames, -2);
    QVector<QPointF> points = hub.history(ref("ENGINE", "RPM"));
    QCOMPARE(points.count(), 3); //3.7 s onwards: 4.0, 4.5, 5.0
    QCOMPARE(points.first(), QPointF(4.0, 8.0));
    QCOMPARE(points.last(), QPointF(5.0, 10.0));
    QCOMPARE(hub.value(ref("ENGINE", "RPM")).value, 10.0);
    QCOMPARE(hub.value(ref("ENGINE", "Gear")).value, 2.0); //10 % 4
    QCOMPARE(hub.newestFrameTimeUs(), qint64(5200000));

    //the window slides as frames keep coming
    frames << engine(44, 0, 6000000);
    hub.framesUpdated(frames, 1);
    points = hub.history(ref("ENGINE", "RPM"));
    QCOMPARE(points.first().x(), 4.5); //6.0 - 1.5
    QCOMPARE(points.last(), QPointF(6.0, 11.0));

    frames.clear();
    hub.framesUpdated(frames, -1);
    QVERIFY(hub.history(ref("ENGINE", "RPM")).isEmpty());
}

void TestDashboard::testHubHistoryTrim()
{
    SignalHub hub(dbc);
    hub.addSignal(ref("ENGINE", "RPM"));
    hub.requestHistory(ref("ENGINE", "RPM"), 1000);
    for (int i = 0; i < 20000; i++)
    {
        frames << engine(quint16(i), 0, qint64(i) * 1000); //1 kHz for 20 s
        if (i % 50 == 49) hub.framesUpdated(frames, 50);
    }
    QVector<QPointF> points = hub.history(ref("ENGINE", "RPM"));
    QVERIFY(points.count() >= 1000 && points.count() <= 1001);
    QVERIFY(points.first().x() >= 18.999 - 1e-9);
}

void TestDashboard::testGraphWidget()
{
    SignalHub hub(dbc);
    DashWidgetConfig cfg;
    cfg.type = "graph";
    cfg.signalRefs = {ref("ENGINE", "RPM"), ref("ENGINE", "Coolant"), ref("ENGINE", "Nope")};
    cfg.setWindowSeconds(10);
    GraphWidget graph(cfg, &hub);
    graph.resize(500, 300);
    QCOMPARE(graph.lineCount(), 3);
    QCOMPARE(hub.historyMs(ref("ENGINE", "RPM")), 10000);
    QCOMPARE(graph.titleText(), QString("RPM, Coolant, Nope"));

    for (int i = 0; i < 30; i++) frames << engine(quint16(i * 400), 0, i * 1000000); //0..29 s
    hub.framesUpdated(frames, -2);
    graph.refreshValues();
    QVector<QPointF> line = graph.lineData(0);
    QCOMPARE(line.count(), 11); //19 to 29 s
    QCOMPARE(line.first(), QPointF(-10.0, 1900.0));
    QCOMPARE(line.last(), QPointF(0.0, 2900.0));
    QCOMPARE(graph.lineData(1).count(), 11);
    QVERIFY(graph.lineData(2).isEmpty());
    QVERIFY(graph.legendText(0).startsWith("RPM: 2900"));
    QVERIFY(graph.legendText(1).contains("90"));
    QVERIFY(graph.legendText(2).contains("not found"));

    double lo, hi;
    graph.yRange(&lo, &hi);
    QVERIFY(lo <= 90.0 && hi >= 2900.0); //fits both lines

    DashWidgetConfig fixed = graph.config();
    fixed.setRange(0, 5000);
    fixed.setWindowSeconds(5);
    fixed.signalRefs.removeLast();
    graph.setConfig(fixed);
    hub.framesUpdated(frames, -2); //what the window does after a change: history for the new window
    graph.refreshValues();
    QCOMPARE(graph.lineCount(), 2);
    QCOMPARE(hub.historyMs(ref("ENGINE", "RPM")), 5000);
    QCOMPARE(graph.lineData(0).count(), 6);
    graph.yRange(&lo, &hi);
    QCOMPARE(lo, 0.0);
    QCOMPARE(hi, 5000.0);
    QVERIFY(!graph.grab().isNull());
}

void TestDashboard::testGraphReleasesHistory()
{
    SignalHub hub(dbc);
    DashWidgetConfig cfg;
    cfg.type = "graph";
    cfg.signalRefs = {ref("ENGINE", "RPM")};
    DashWidgetConfig value;
    value.signalRefs = {ref("ENGINE", "RPM")};
    ValueWidget keeps(value, &hub); //keeps the signal in the hub after the graph goes
    {
        GraphWidget graph(cfg, &hub);
        QCOMPARE(hub.historyMs(ref("ENGINE", "RPM")), 30000);
    }
    QCOMPARE(hub.historyMs(ref("ENGINE", "RPM")), 0);
    auto *graph = new GraphWidget(cfg, &hub);
    QCOMPARE(hub.historyMs(ref("ENGINE", "RPM")), 30000);
    graph->detachFromHub();
    QCOMPARE(hub.historyMs(ref("ENGINE", "RPM")), 0);
    delete graph;
    QCOMPARE(hub.signalRefs().count(), 1);
}

void TestDashboard::testWindowPages()
{
    DashboardWindow window(&frames, dbc, 1);
    QCOMPARE(window.pageCount(), 1);
    window.addValueForSignal(ref("ENGINE", "RPM"));
    DashboardCanvas *second = window.addPage("Temps & more");
    QCOMPARE(window.pageCount(), 2);
    QCOMPARE(window.currentPage(), 1);
    QCOMPARE(window.canvas(), second);
    DashWidget *coolant = window.addValueForSignal(ref("ENGINE", "Coolant")); //onto the current page
    QCOMPARE(second->dashWidgets().count(), 1);
    QCOMPARE(coolant->config().rect().topLeft(), QPoint(0, 0));
    window.addPage();
    QCOMPARE(window.canvas()->pageName, QString("Page 3"));
    window.renamePage(2, "Third");

    DashLayout out = window.currentLayout();
    QCOMPARE(out.pages.count(), 3);
    QCOMPARE(out.pages[0].widgets.count(), 1);
    QCOMPARE(out.pages[1].name, QString("Temps & more"));
    QCOMPARE(out.pages[1].widgets.first().signalRefs.first(), ref("ENGINE", "Coolant"));
    QCOMPARE(out.pages[2].name, QString("Third"));

    window.movePage(2, 0);
    QCOMPARE(window.currentLayout().pages[0].name, QString("Third"));

    //widgets on a page that isn't on show
    window.setCurrentPage(0);
    DashWidget *copy = window.duplicateWidget(coolant);
    QCOMPARE(second->dashWidgets().count(), 2);
    QCOMPARE(copy->config().rect().topLeft(), QPoint(3, 0));
    window.removeWidget(copy);
    QCOMPARE(second->dashWidgets().count(), 1);

    QVERIFY(window.removePage(0)); //"Third", empty
    QCOMPARE(window.pageCount(), 2);
    QVERIFY(window.removePage(1)); //the coolant page: its signal leaves the hub
    QCOMPARE(window.signalHub()->signalRefs().count(), 1);
    QVERIFY(!window.removePage(0)); //never the last page
    QVERIFY(window.isDirty());

    //pages survive a save and reopen, in order
    window.addPage("B");
    window.addValueForSignal(ref("ENGINE", "Gear"));
    QString path = dir.filePath("pages.sdash");
    QString error;
    QVERIFY(window.saveFile(path, &error));
    DashboardWindow reopened(&frames, dbc, 1);
    QCOMPARE(reopened.pageCount(), 2);
    QCOMPARE(reopened.canvasAt(1)->pageName, QString("B"));
    QCOMPARE(reopened.canvasAt(1)->dashWidgets().count(), 1);
    QCOMPARE(reopened.currentPage(), 0);
}

void TestDashboard::testEditModeDrag()
{
    DashboardWindow window(&frames, dbc, 1);
    window.resize(1000, 600);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    DashWidget *a = window.addValueForSignal(ref("ENGINE", "RPM"));     //0,0 3x2
    DashWidget *b = window.addValueForSignal(ref("ENGINE", "Coolant")); //3,0 3x2
    DashboardCanvas *page = window.canvas();
    const int cell = page->cellSize();
    QVERIFY(cell >= DashboardCanvas::MinCellSize);

    //not in edit mode: dragging does nothing
    QTest::mousePress(a, Qt::LeftButton, {}, QPoint(20, 20));
    QTest::mouseMove(a, QPoint(20 + cell, 20 + 2 * cell));
    QTest::mouseRelease(a, Qt::LeftButton, {}, QPoint(20 + cell, 20 + 2 * cell));
    QCOMPARE(a->config().rect(), QRect(0, 0, 3, 2));

    window.setEditMode(true);
    QVERIFY(window.isEditMode());
    QVERIFY(a->editMode());
    QVERIFY(window.statusText().contains("Editing"));
    QTest::mousePress(a, Qt::LeftButton, {}, QPoint(20, 20));
    QTest::mouseMove(a, QPoint(20 + cell, 20 + 2 * cell));
    QTest::mouseRelease(a, Qt::LeftButton, {}, QPoint(20, 20));
    QCOMPARE(a->config().rect(), QRect(1, 2, 3, 2));
    QCOMPARE(a->geometry(), page->cellRect(QRect(1, 2, 3, 2)));

    //resize from the corner grip
    QPoint grip(a->width() - 4, a->height() - 4);
    QTest::mousePress(a, Qt::LeftButton, {}, grip);
    QTest::mouseMove(a, grip + QPoint(2 * cell, cell));
    QTest::mouseRelease(a, Qt::LeftButton, {}, grip);
    QCOMPARE(a->config().rect(), QRect(1, 2, 5, 3));

    //onto another widget: refused, it stays where it last fitted
    QTest::mousePress(a, Qt::LeftButton, {}, QPoint(20, 20));
    QTest::mouseMove(a, QPoint(20 + 2 * cell, 20 - 2 * cell));
    QTest::mouseRelease(a, Qt::LeftButton, {}, QPoint(20, 20));
    QCOMPARE(a->config().rect(), QRect(1, 2, 5, 3));
    QCOMPARE(b->config().rect(), QRect(3, 0, 3, 2));

    //saved where it was dragged to
    QCOMPARE(window.currentLayout().pages[0].widgets[0].rect(), QRect(1, 2, 5, 3));
    QVERIFY(window.isDirty());

    window.setEditMode(false);
    QVERIFY(!a->editMode());
}

void TestDashboard::testDragTarget()
{
    SignalHub hub(dbc); //made first so it outlives the page's widgets
    DashboardCanvas page;
    page.resize(12 * 50 + DashboardCanvas::Gap, 600);
    DashWidgetConfig cfg;
    cfg.signalRefs.append(ref("ENGINE", "RPM"));
    cfg.setRect(QRect(0, 0, 3, 2));
    auto *a = new ValueWidget(cfg, &hub);
    cfg.setRect(QRect(6, 0, 3, 2));
    auto *b = new ValueWidget(cfg, &hub);
    page.addDashWidget(a);
    page.addDashWidget(b);
    const int cell = page.cellSize();
    QCOMPARE(cell, 50);
    QCOMPARE(page.dragTarget(a, QRect(0, 0, 3, 2), QPoint(cell + 20, 0), false), QRect(1, 0, 3, 2));
    QCOMPARE(page.dragTarget(a, QRect(0, 0, 3, 2), QPoint(cell / 2 - 1, 0), false), QRect(0, 0, 3, 2)); //rounds
    QCOMPARE(page.dragTarget(a, QRect(0, 0, 3, 2), QPoint(-5 * cell, -5 * cell), false), QRect(0, 0, 3, 2)); //clamped
    QCOMPARE(page.dragTarget(a, QRect(0, 0, 3, 2), QPoint(20 * cell, 0), false), QRect(9, 0, 3, 2)); //clamped past b
    QCOMPARE(page.dragTarget(a, QRect(0, 0, 3, 2), QPoint(5 * cell, 0), false), QRect()); //onto b
    QCOMPARE(page.dragTarget(a, QRect(0, 0, 3, 2), QPoint(20 * cell, 3 * cell), false), QRect(9, 3, 3, 2));
    QCOMPARE(page.dragTarget(a, QRect(0, 0, 3, 2), QPoint(4 * cell, 0), true), QRect()); //resized into b
    QCOMPARE(page.dragTarget(a, QRect(0, 0, 3, 2), QPoint(2 * cell, 0), true), QRect(0, 0, 5, 2));
    QCOMPARE(page.dragTarget(a, QRect(0, 0, 3, 2), QPoint(-9 * cell, -9 * cell), true), QRect(0, 0, 1, 1));

    QSignalSpy edited(&page, &DashboardCanvas::layoutEdited);
    QVERIFY(page.placeWidget(a, QRect(0, 4, 2, 2)));
    QCOMPARE(edited.count(), 1);
    QVERIFY(!page.placeWidget(a, QRect(5, 0, 3, 2))); //overlaps b
    QVERIFY(!page.placeWidget(a, QRect(11, 0, 3, 2))); //off the page
    QCOMPARE(a->config().rect(), QRect(0, 4, 2, 2));
    QCOMPARE(page.cellAt(QPoint(cell * 3 + 10, cell + 10)), QPoint(3, 1));
    QCOMPARE(page.widgetAt(page.cellRect(QRect(6, 0, 1, 1)).center()), b);
}

void TestDashboard::testDropSignals()
{
    DashboardWindow window(&frames, dbc, 1);
    window.resize(1000, 600);
    DashboardCanvas *page = window.canvas();
    page->resize(12 * 50 + DashboardCanvas::Gap, 600);
    const int cell = page->cellSize();

    std::unique_ptr<QMimeData> mime(DashboardCanvas::signalMime({ref("ENGINE", "RPM"), ref("ENGINE", "Gear")}));
    QCOMPARE(DashboardCanvas::signalsFromMime(mime.get()).count(), 2);
    QVERIFY(page->handleDrop(QPoint(cell * 2 + 10, cell * 3 + 10), mime.get()));
    QCOMPARE(page->dashWidgets().count(), 2);
    QCOMPARE(page->dashWidgets()[0]->config().rect(), QRect(2, 3, 3, 2));
    QCOMPARE(page->dashWidgets()[1]->config().rect(), QRect(5, 3, 3, 2)); //beside the first
    QVERIFY(window.isDirty());

    //onto a graph: added as lines (once)
    DashWidgetConfig graphCfg;
    graphCfg.type = "graph";
    graphCfg.setRect(QRect(0, 0, 6, 3));
    graphCfg.signalRefs = {ref("ENGINE", "RPM")};
    DashWidget *graph = window.addWidget(graphCfg);
    std::unique_ptr<QMimeData> more(DashboardCanvas::signalMime({ref("ENGINE", "Coolant"), ref("ENGINE", "RPM")}));
    QVERIFY(page->handleDrop(page->cellRect(QRect(1, 1, 1, 1)).center(), more.get()));
    DashWidget *now = page->dashWidgets()[2];
    QVERIFY(qobject_cast<GraphWidget *>(now));
    QCOMPARE(now->config().signalRefs, (QList<SignalRef>{ref("ENGINE", "RPM"), ref("ENGINE", "Coolant")}));
    QCOMPARE(qobject_cast<GraphWidget *>(now)->lineCount(), 2);
    Q_UNUSED(graph);

    //onto a value: a new value in free space
    std::unique_ptr<QMimeData> one(DashboardCanvas::signalMime({ref("ENGINE", "Torque")}));
    QVERIFY(page->handleDrop(page->cellRect(QRect(2, 3, 1, 1)).center(), one.get()));
    QCOMPARE(page->dashWidgets().count(), 4);
    QVERIFY(!DashGrid::overlapsAny(page->configs().mid(0, 3), page->dashWidgets()[3]->config().rect()));

    //anything else isn't a drop
    QMimeData text;
    text.setText("RPM");
    QVERIFY(!page->handleDrop(QPoint(5, 5), &text));
    QCOMPARE(page->dashWidgets().count(), 4);
}

void TestDashboard::testSignalsPanel()
{
    DashboardWindow window(&frames, dbc, 1);
    QVERIFY(!window.isSignalsPanelVisible());
    window.setSignalsPanelVisible(true);
    QVERIFY(window.isSignalsPanelVisible());
    SignalTree *tree = window.signalsPanel();
    QCOMPARE(tree->visibleSignalCount(), 7);

    //dragging selected signals out of it carries their names
    tree->setFilterText("o"); //Torque, Coolant
    tree->view()->expandAll();
    for (QTreeWidgetItemIterator it(tree->view()); *it; ++it)
    {
        SignalRef r = SignalTreeView::refFromItem(*it);
        if (r.isValid() && !(*it)->isHidden() && (r.signal == "Torque" || r.signal == "Coolant")) (*it)->setSelected(true);
    }
    QCOMPARE(tree->selectedSignals().count(), 2);
    std::unique_ptr<QMimeData> mime(tree->view()->model()->mimeData(tree->view()->selectionModel()->selectedIndexes()));
    QVERIFY(mime);
    QList<SignalRef> dragged = DashboardCanvas::signalsFromMime(mime.get());
    QCOMPARE(dragged.count(), 2);
    QVERIFY(dragged.contains(ref("ENGINE", "Torque")));

    //a DBC loaded while it's open shows up on the next refresh
    QString path = dir.filePath("second.dbc");
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("VERSION \"\"\n\nBU_: X\n\nBO_ 768 OTHER: 8 X\n SG_ Speed : 0|8@1+ (1,0) [0|255] \"km/h\" Vector__XXX\n");
    file.close();
    QVERIFY(dbc->loadDBCFile(path));
    tree->setFilterText("");
    QCOMPARE(tree->visibleSignalCount(), 7);
    tree->populateIfChanged();
    QCOMPARE(tree->visibleSignalCount(), 8);

    //double-click adds a value
    for (QTreeWidgetItemIterator it(tree->view()); *it; ++it)
    {
        if (SignalTreeView::refFromItem(*it).signal == "Speed")
        {
            emit tree->view()->itemDoubleClicked(*it, 0);
            break;
        }
    }
    QCOMPARE(window.canvas()->dashWidgets().count(), 1);
    QCOMPARE(window.canvas()->dashWidgets()[0]->primarySignal().signal, QString("Speed"));
}

void TestDashboard::testDialogGraph()
{
    SignalHub hub(dbc);
    DashWidgetConfig cfg;
    cfg.type = "graph";
    cfg.signalRefs = {ref("ENGINE", "RPM", 1), ref("ENGINE", "Coolant", 1)};
    cfg.setWindowSeconds(45);
    DashWidgetDialog dialog(cfg, dbc, &hub, 2, 12);
    QVERIFY(dialog.isRowShown("signals"));
    QVERIFY(!dialog.isRowShown("signal"));
    QVERIFY(dialog.isRowShown("seconds"));
    QVERIFY(dialog.isRowShown("range"));
    QVERIFY(!dialog.isRowShown("zones"));
    QCOMPARE(dialog.graphSignalList().count(), 2);
    DashWidgetConfig out = dialog.config();
    QCOMPARE(out.signalRefs, cfg.signalRefs); //bus 1 kept for both
    QCOMPARE(out.windowSeconds(), 45);
    QVERIFY(!out.hasRange());

    //graph to value: the first signal; value to graph: its signal
    dialog.setType("value");
    QVERIFY(dialog.isRowShown("signal"));
    QCOMPARE(dialog.config().signalRefs, (QList<SignalRef>{ref("ENGINE", "RPM", 1)}));

    DashWidgetConfig value;
    value.signalRefs = {ref("ENGINE", "Gear")};
    DashWidgetDialog toGraph(value, dbc, &hub, 1, 12);
    toGraph.setType("graph");
    QCOMPARE(toGraph.config().signalRefs, (QList<SignalRef>{ref("ENGINE", "Gear")}));
    QCOMPARE(toGraph.config().type, QString("graph"));
}

void TestDashboard::testWindowGraphLive()
{
    for (int i = 0; i < 5; i++) frames << engine(quint16(i * 40), 0, i * 100000);
    DashboardWindow window(&frames, dbc, 1);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *graph = qobject_cast<GraphWidget *>(window.addWidgetForSignal("graph", ref("ENGINE", "RPM")));
    QVERIFY(graph);
    QCOMPARE(graph->config().rect(), QRect(0, 0, 6, 3));
    QCOMPARE(graph->lineData(0).count(), 5); //filled from the frames already there
    frames << engine(400, 0, 600000) << engine(440, 0, 700000);
    window.updatedFrames(2);
    QCOMPARE(graph->lineData(0).count(), 7);
    QCOMPARE(graph->lineData(0).last(), QPointF(0.0, 110.0));

    //turned into a value and back: history asked for again
    DashWidgetConfig cfg = graph->config();
    cfg.type = "value";
    DashWidget *value = window.applyConfig(graph, cfg);
    QCOMPARE(window.signalHub()->historyMs(ref("ENGINE", "RPM")), 0);
    cfg.type = "graph";
    auto *again = qobject_cast<GraphWidget *>(window.applyConfig(value, cfg));
    QVERIFY(again);
    QCOMPARE(again->lineData(0).count(), 7);
}

void TestDashboard::testFullScreen()
{
    DashboardWindow window(&frames, dbc, 1);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    window.toggleFullScreen();
    QTRY_VERIFY(window.isFullScreen());
    QTest::keyClick(&window, Qt::Key_Escape); //leaves full screen, doesn't close
    QTRY_VERIFY(!window.isFullScreen());
    QVERIFY(window.isVisible());
}

void TestDashboard::testScreenshotPages()
{
    for (int i = 0; i <= 60; i++)
    {
        double t = i * 0.5;
        quint16 raw = quint16((3000 + 2500 * std::sin(t / 3.0) + 400 * std::sin(t * 1.7)) * 4);
        QByteArray data(8, 0);
        data[0] = char(raw & 0xFF);
        data[1] = char(raw >> 8);
        data[2] = char(3);
        data[3] = char(int(70 + t * 1.2 + 40));
        qint16 torque = qint16((120 + 90 * std::cos(t / 2.0)) * 10);
        data[4] = char(torque & 0xFF);
        data[5] = char((torque >> 8) & 0xFF);
        CommFrame f;
        f.setFrameId(256);
        f.setPayload(data);
        f.setTimeStamp(CommFrame::TimeStamp::fromMicroSeconds(qint64(t * 1e6)));
        frames << f;
    }
    DashboardWindow window(&frames, dbc, 1);
    window.resize(1200, 640);
    window.setSignalsPanelVisible(true);
    window.renamePage(0, "Engine");

    DashWidgetConfig graph;
    graph.type = "graph";
    graph.setRect(QRect(0, 0, 8, 4));
    graph.title = "Engine speed and torque";
    graph.signalRefs = {ref("ENGINE", "RPM"), ref("ENGINE", "Torque")};
    window.addWidget(graph);
    DashWidgetConfig rpm;
    rpm.type = "gauge";
    rpm.setRect(QRect(8, 0, 4, 4));
    rpm.signalRefs = {ref("ENGINE", "RPM")};
    rpm.setRange(0, 7000);
    rpm.setDecimals(0);
    rpm.setZones({{5500, 7000, QColor("#d04040")}});
    window.addWidget(rpm);
    DashWidgetConfig temp;
    temp.setRect(QRect(0, 4, 4, 2));
    temp.signalRefs = {ref("ENGINE", "Coolant")};
    window.addWidget(temp);
    window.addPage("Chassis");
    window.setCurrentPage(0);
    window.setEditMode(true);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QTest::qWait(50); //the queued graph replot
    const QString shots = qEnvironmentVariable("SAVVYCAN_SCREENSHOTS");
    if (!shots.isEmpty()) window.grab().save(shots + "/dashboard-pages.png");
}

// ---------- time going backwards: playback restarting, or played into a loaded log ----------

void TestDashboard::testHubTimeGoesBack()
{
    SignalHub hub(dbc);
    hub.addSignal(ref("ENGINE", "RPM"));
    hub.requestHistory(ref("ENGINE", "RPM"), 5000);
    for (int i = 0; i <= 10; i++)
    {
        frames << engine(quint16(i * 4), 0, i * 1000000); //0..10 s
        hub.framesUpdated(frames, 1);
    }
    QCOMPARE(hub.history(ref("ENGINE", "RPM")).count(), 6); //5..10 s

    //the log plays again from the start: the graph starts again too
    frames << engine(400, 0, 0) << engine(404, 0, 500000);
    hub.framesUpdated(frames, 2);
    QCOMPARE(hub.newestFrameTimeUs(), qint64(500000));
    QVector<QPointF> points = hub.history(ref("ENGINE", "RPM"));
    QCOMPARE(points.count(), 2);
    QCOMPARE(points.first(), QPointF(0.0, 100.0));
    QCOMPARE(points.last(), QPointF(0.5, 101.0));
    QVERIFY(!hub.isStale(ref("ENGINE", "RPM"), 2000));

    //a little out of order (another bus stamping a bit behind) is not a restart
    frames << engine(408, 0, 300000);
    hub.framesUpdated(frames, 1);
    QCOMPARE(hub.newestFrameTimeUs(), qint64(500000));
    QCOMPARE(hub.history(ref("ENGINE", "RPM")).count(), 3);
}

void TestDashboard::testFrameClock()
{
    FrameClock c;
    QCOMPARE(c.step(10000000, true), FrameClock::Normal);
    QCOMPARE(c.now(), qint64(10000000));
    QCOMPARE(c.step(10500000, true), FrameClock::Normal);
    QCOMPARE(c.step(10200000, true), FrameClock::Normal); //a little behind: stays put
    QCOMPARE(c.now(), qint64(10500000));
    QCOMPARE(c.step(14000000, true), FrameClock::Normal); //3.5 s on: a quiet bus
    QCOMPARE(c.now(), qint64(14000000));

    //one garbled frame far ahead, then far behind: strays, the clock stays
    QCOMPARE(c.step(4404000000LL, true), FrameClock::Stray);
    QCOMPARE(c.step(14010000, true), FrameClock::Normal);
    QCOMPARE(c.step(364000000, true), FrameClock::Stray);
    QCOMPARE(c.step(2000000, true), FrameClock::Stray); //far off, but nowhere near the one before
    QCOMPARE(c.step(14020000, true), FrameClock::Normal);
    QCOMPARE(c.now(), qint64(14020000));

    //sent frames stamped by a clock that no longer matches never move it, however many there are
    for (int i = 0; i < 5; i++) QCOMPARE(c.step(1000000 + i * 1000, false), FrameClock::Stray);
    QCOMPARE(c.now(), qint64(14020000));
    //and don't break up received frames agreeing on a jump
    QCOMPARE(c.step(1768000000LL, true), FrameClock::Stray);
    QCOMPARE(c.pendingFrames(), 1);
    QCOMPARE(c.step(14030000, false), FrameClock::Normal);
    QCOMPARE(c.step(1768012500LL, true), FrameClock::JumpedAhead);
    QCOMPARE(c.now(), qint64(1768012500LL));

    //a playback starting again from 0
    QCOMPARE(c.step(0, true), FrameClock::Stray);
    QCOMPARE(c.step(12500, true), FrameClock::JumpedBack);
    QCOMPARE(c.now(), qint64(12500));
}

void TestDashboard::testHubIgnoresStrayTimestamps()
{
    //a garbled frame on another bus with a timestamp far ahead, then one far behind, as a misread serial stream gives
    SignalHub hub(dbc);
    hub.addSignal(ref("ENGINE", "RPM"));
    hub.requestHistory(ref("ENGINE", "RPM"), 5000);
    const MessageRef engineMsg = MessageRef::of(256);
    hub.addMessage(engineMsg, 2000);
    DashTrigger t;
    t.name = "Engine gone";
    t.onMissing = true;
    t.missingMessage = engineMsg;
    t.missingPeriods = 3;
    hub.setTriggers({t});

    qint64 us = 100000000; //100 s
    auto run = [&](int count) {
        for (int i = 0; i < count; i++)
        {
            frames << engine(quint16(3200 + i), 0, us);
            us += 100000;
        }
        hub.framesUpdated(frames, count);
    };
    run(30);
    frames << frame(0, "", 4404719000LL, 1);
    run(5);
    frames << frame(0x400003, "", 1020017000LL, 1) << frame(0, "", 364657000LL, 1);
    run(5);
    QCOMPARE(hub.newestFrameTimeUs(), us - 100000); //the engine frames' time, not the garbage's
    QVERIFY(hub.triggerHits().isEmpty());           //no "missing" from a clock that never moved
    QCOMPARE(hub.history(ref("ENGINE", "RPM")).count(), 40); //the graph never started again
    QCOMPARE(hub.message(engineMsg).periodUs, 100000.0);
}

void TestDashboard::testHubAdapterClockJump()
{
    //the adapter's clock jumps 1754 s ahead in the middle of a capture, while this computer keeps stamping the frames
    //it sends by the old one: graphs, rates and "missing" carry on as if nothing happened
    SignalHub hub(dbc);
    qint64 wallMs = 0;
    hub.setClock([&]() { return wallMs; });
    hub.addSignal(ref("ENGINE", "RPM"));
    hub.requestHistory(ref("ENGINE", "RPM"), 5000);
    const MessageRef engineMsg = MessageRef::of(256);
    hub.addMessage(engineMsg, 2000);
    DashTrigger t;
    t.name = "Engine gone";
    t.onMissing = true;
    t.missingMessage = engineMsg;
    hub.setTriggers({t});

    qint64 rxUs = 700000000, txUs = 700005000; //the adapter's clock, and this computer's
    auto run = [&](int count) {
        for (int i = 0; i < count; i++)
        {
            frames << engine(quint16(3200 + i), 0, rxUs);
            CommFrame request = frame(0x7E0, "02010C", txUs);
            request.setReceived(false);
            frames << request;
            rxUs += 100000;
            txUs += 100000;
            wallMs += 100;
            hub.framesUpdated(frames, 2); //a batch every 100 ms, as a capture brings them
        }
    };
    run(30);
    rxUs += 1754000000LL; //the jump
    run(30);
    QVERIFY(hub.triggerHits().isEmpty());
    const QVector<QPointF> points = hub.history(ref("ENGINE", "RPM"));
    QVERIFY2(points.count() >= 50 && points.count() <= 52, qPrintable(QString::number(points.count()))); //the last 5 s
    for (int i = 1; i < points.count(); i++)
        QVERIFY2(points[i].x() - points[i - 1].x() < 0.15 && points[i].x() >= points[i - 1].x(),
                 qPrintable(QString("%1 -> %2").arg(points[i - 1].x(), 0, 'f', 3).arg(points[i].x(), 0, 'f', 3)));
    QVERIFY(std::abs(hub.message(engineMsg).periodUs - 100000.0) < 2000.0);
    //hub times map back to the frames' own
    QCOMPARE(hub.realTimeUs(hub.newestFrameTimeUs()), rxUs - 100000);
    QCOMPARE(hub.realTimeUs(702000000), qint64(702000000)); //before the jump: as they were
}

void TestDashboard::testHubRealGapIsKept()
{
    //a log with a real 60 s gap (logging paused), played back in real time: the gap stays a gap
    SignalHub hub(dbc);
    qint64 wallMs = 0;
    hub.setClock([&]() { return wallMs; });
    hub.addSignal(ref("ENGINE", "RPM"));
    for (int i = 0; i < 10; i++)
    {
        frames << engine(4000, 0, qint64(i) * 100000);
        wallMs += 100;
        hub.framesUpdated(frames, 1);
    }
    wallMs += 60000;
    for (int i = 0; i < 3; i++)
    {
        frames << engine(4000, 0, 60900000 + qint64(i) * 100000);
        wallMs += 100;
        hub.framesUpdated(frames, 1);
    }
    QCOMPARE(hub.newestFrameTimeUs(), qint64(61100000));
    QCOMPARE(hub.realTimeUs(61100000), qint64(61100000));
}

void TestDashboard::testPlaybackIntoLoadedLog()
{
    //a 300 s log is loaded, then played back with no connection open: the frames come in again with their own
    //timestamps, starting from 0
    for (int i = 0; i <= 300; i++) frames << engine(quint16(4000), 0, qint64(i) * 1000000);
    DashboardWindow window(&frames, dbc, 1);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *graph = qobject_cast<GraphWidget *>(window.addWidgetForSignal("graph", ref("ENGINE", "RPM")));
    auto *value = qobject_cast<ValueWidget *>(window.addValueForSignal(ref("ENGINE", "RPM")));
    QCOMPARE(graph->lineData(0).count(), 31); //the loaded log's last 30 s

    for (int i = 0; i < 20; i++)
    {
        frames << engine(quint16(400 + i * 4), 0, qint64(i) * 100000); //0..1.9 s, 100 + i rpm
        window.updatedFrames(1);
    }
    QVector<QPointF> line = graph->lineData(0);
    QCOMPARE(line.count(), 20); //only the playback's points
    QCOMPARE(line.last(), QPointF(0.0, 119.0));
    QCOMPARE(line.first().x(), -1.9);
    QVERIFY(!value->isStale());
    QCOMPARE(value->displayText(), QString("119.00 rpm"));
}

void TestDashboard::testReloadAfterTimeWentBack()
{
    //the frame list itself holds the log and, after it, a playback that started again from 0
    for (int i = 0; i <= 100; i++) frames << engine(4000, 0, qint64(i) * 1000000);
    for (int i = 0; i < 10; i++) frames << engine(quint16(400 + i * 4), 0, qint64(i) * 200000);
    SignalHub hub(dbc);
    hub.addSignal(ref("ENGINE", "RPM"));
    hub.requestHistory(ref("ENGINE", "RPM"), 30000);
    hub.framesUpdated(frames, -2);
    QCOMPARE(hub.newestFrameTimeUs(), qint64(1800000)); //the last frame's time, not the largest
    QVector<QPointF> points = hub.history(ref("ENGINE", "RPM"));
    QCOMPARE(points.count(), 10); //nothing from the log before the jump back
    QCOMPARE(points.last(), QPointF(1.8, 109.0));
    QCOMPARE(hub.value(ref("ENGINE", "RPM")).value, 109.0);
    QVERIFY(!hub.isStale(ref("ENGINE", "RPM"), 2000));
}

// ---------- phase 4: formulas, log review, fast updates, statistic and table ----------

CommFrame TestDashboard::engineTorque(double rpm, double torque, qint64 us)
{
    QByteArray data(8, 0);
    const quint16 raw = quint16(std::lround(rpm * 4));
    data[0] = char(raw & 0xFF);
    data[1] = char(raw >> 8);
    data[3] = char(130);
    const qint16 t = qint16(std::lround(torque * 10));
    data[4] = char(t & 0xFF);
    data[5] = char((t >> 8) & 0xFF);
    CommFrame f;
    f.setFrameId(256);
    f.setPayload(data);
    f.setTimeStamp(CommFrame::TimeStamp::fromMicroSeconds(us));
    return f;
}

DerivedSignal TestDashboard::powerSignal(const SignalRef &rpm, const SignalRef &torque)
{
    DerivedSignal power;
    power.name = "Power";
    power.unit = "kW";
    power.expression = "RPM * Torque / 9549";
    power.inputs = {{"RPM", rpm}, {"Torque", torque}};
    return power;
}

static double evalExpr(const QString &text, const QVector<double> &values = {})
{
    DashExpression e;
    if (!e.parse(text)) return -12345.0;
    return e.evaluate(values);
}

void TestDashboard::testExpressions()
{
    QCOMPARE(evalExpr("1 + 2 * 3"), 7.0);
    QCOMPARE(evalExpr("(1 + 2) * 3"), 9.0);
    QCOMPARE(evalExpr("-2 ^ 2"), -4.0);
    QCOMPARE(evalExpr("2 ^ 3 ^ 2"), 512.0);
    QCOMPARE(evalExpr("10 % 4"), 2.0);
    QCOMPARE(evalExpr("1e3 / 4"), 250.0);
    QCOMPARE(evalExpr(".5 + 0x1F"), 31.5);
    QCOMPARE(evalExpr("3 > 2 && 2 >= 2"), 1.0);
    QCOMPARE(evalExpr("!(1 == 1) || 0"), 0.0);
    QCOMPARE(evalExpr("5 != 4 ? 10 : 20"), 10.0);
    QCOMPARE(evalExpr("1 ? 0 ? 5 : 6 : 7"), 6.0);
    QCOMPARE(evalExpr("0x0F & 0x3C"), 12.0);
    QCOMPARE(evalExpr("1 | 4"), 5.0);
    QCOMPARE(evalExpr("1 << 4 >> 2"), 4.0);
    QCOMPARE(evalExpr("1 < 2 < 3"), 1.0);
    QCOMPARE(evalExpr("max(1, 7, 3) + min(4, 2)"), 9.0);
    QCOMPARE(evalExpr("abs(-3) + sqrt(16) + round(2.5) + floor(1.9) + ceil(1.1)"), 13.0);
    QCOMPARE(evalExpr("clamp(150, 0, 100) + pow(2, 3)"), 108.0);
    QCOMPARE(evalExpr("if(0, 1, 2) + sign(-5)"), 1.0);
    QVERIFY(qFuzzyCompare(evalExpr("sin(pi / 2) + log(e) + log10(100) + exp(0) + atan2(0, 1)"), 5.0));
    QVERIFY(std::isnan(evalExpr("0 / 0")));
    QVERIFY(std::isinf(evalExpr("1 / 0")));

    DashExpression e;
    QVERIFY(e.parse("Pack_V * Pack_I / 1000 + ENGINE.RPM * 0 + [Odd name (x)] * 0 + Pack_V * 0"));
    QCOMPARE(e.variables(), QStringList({"Pack_V", "Pack_I", "ENGINE.RPM", "Odd name (x)"}));
    QCOMPARE(e.evaluate({400, 250, 1, 1}), 100.0);
    QVERIFY(std::isnan(e.evaluate({1}))); //too few values

    QString error;
    for (const QString &bad : {QString("1 +"), QString("foo(1)"), QString("max()"), QString("clamp(1, 2)"),
                               QString("(1 + 2"), QString("a = 1"), QString(""), QString("1 ? 2"),
                               QString("[unclosed"), QString("[]"), QString("1.2.3"), QString("2 $ 3")})
    {
        error.clear();
        QVERIFY2(!e.parse(bad, &error), qPrintable(bad));
        QVERIFY2(!error.isEmpty(), qPrintable(bad));
        QVERIFY(!e.isValid());
    }
    QVERIFY(!e.parse("foo(1)", &error));
    QVERIFY(error.contains("foo"));
    QVERIFY(!e.parse("clamp(1, 2)", &error));
    QVERIFY(error.contains("clamp"));
    //deep nesting is turned down, not a crash
    QVERIFY(!e.parse(QString(300, '(') + "1" + QString(300, ')'), &error));
    QVERIFY(e.parse(QString(50, '(') + "1" + QString(50, ')')));

    QCOMPARE(DashExpression::quoteName("RPM"), QString("RPM"));
    QCOMPARE(DashExpression::quoteName("ENGINE.RPM"), QString("ENGINE.RPM"));
    QCOMPARE(DashExpression::quoteName("Odd name"), QString("[Odd name]"));
    QCOMPARE(DashExpression::quoteName("2fast"), QString("[2fast]"));
    QCOMPARE(DashExpression::quoteName("pi"), QString("[pi]"));
    QCOMPARE(DashExpression::quoteName("Trailing."), QString("[Trailing.]"));
    QVERIFY(e.parse(DashExpression::quoteName("Odd name") + " * 2"));
    QCOMPARE(e.variables(), QStringList({"Odd name"}));
}

void TestDashboard::testHubDerived()
{
    SignalHub hub(dbc);
    hub.setDerivedSignals({powerSignal(ref("ENGINE", "RPM"), ref("ENGINE", "Torque"))});
    const SignalRef power = SignalRef::derivedSignal("Power");
    hub.addSignal(power);
    QCOMPARE(hub.signalRefs(), QList<SignalRef>({power})); //its inputs are decoded, but no widget shows them
    QVERIFY(hub.value(power).found);
    QCOMPARE(hub.value(power).info.unit, QString("kW"));
    QCOMPARE(hub.value(power).info.messageId, 256u);
    QCOMPARE(hub.value(power).info.formula, QString("RPM * Torque / 9549"));
    QVERIFY(hub.problem(power).isEmpty());
    QVERIFY(hub.missingSignals().isEmpty());

    frames << engineTorque(3000, 200, 1000);
    hub.framesUpdated(frames, 1);
    SignalValue v = hub.value(power);
    QVERIFY(v.hasValue);
    QVERIFY(qFuzzyCompare(v.value, 3000.0 * 200.0 / 9549.0));
    QCOMPARE(v.updates, quint64(1)); //both inputs came in one frame: one new value, not two
    QCOMPARE(v.frameTimeUs, qint64(1000));
    QCOMPARE(DashFormat::valueText(v), QString("62.83 kW"));

    //a widget showing an input as well: counted once, and it stays when the derived signal goes
    hub.addSignal(ref("ENGINE", "RPM"));
    QCOMPARE(hub.signalRefs().count(), 2);
    hub.removeSignal(power);
    QCOMPARE(hub.signalRefs().count(), 1);
    frames << engineTorque(1000, 10, 2000);
    hub.framesUpdated(frames, 1);
    QCOMPARE(hub.value(ref("ENGINE", "RPM")).value, 1000.0);
    hub.removeSignal(ref("ENGINE", "RPM"));
    QVERIFY(hub.signalRefs().isEmpty());

    //what can be wrong with one
    DerivedSignal bad = powerSignal(ref("ENGINE", "RPM"), ref("ENGINE", "Torque"));
    bad.name = "Bad";
    bad.expression = "RPM *";
    DerivedSignal unbound = bad;
    unbound.name = "Unbound";
    unbound.expression = "RPM * Speed";
    DerivedSignal gone = bad;
    gone.name = "Gone";
    gone.expression = "Missing * 2";
    gone.inputs = {{"Missing", ref("ENGINE", "NoSuch")}};
    hub.setDerivedSignals({bad, unbound, gone});
    for (const QString &name : {"Bad", "Unbound", "Gone", "Nope"}) hub.addSignal(SignalRef::derivedSignal(name));
    QCOMPARE(hub.missingSignals().count(), 4);
    QVERIFY(!hub.problem(SignalRef::derivedSignal("Bad")).isEmpty());
    QVERIFY(hub.problem(SignalRef::derivedSignal("Unbound")).contains("Speed"));
    QVERIFY(hub.problem(SignalRef::derivedSignal("Gone")).contains("Missing"));
    QVERIFY(hub.problem(SignalRef::derivedSignal("Nope")).contains("Nope"));
    hub.clearSignals();

    //dividing by 0 keeps the last value instead of showing infinity
    DerivedSignal ratio;
    ratio.name = "Ratio";
    ratio.expression = "RPM / Gear";
    ratio.inputs = {{"RPM", ref("ENGINE", "RPM")}, {"Gear", ref("ENGINE", "Gear")}};
    hub.setDerivedSignals({ratio});
    hub.addSignal(ratio.ref());
    frames << engine(4000, 2, 3000);
    hub.framesUpdated(frames, 1);
    QCOMPARE(hub.value(ratio.ref()).value, 500.0);
    frames << engine(8000, 0, 4000);
    hub.framesUpdated(frames, 1);
    QCOMPARE(hub.value(ratio.ref()).value, 500.0);
    QCOMPARE(hub.value(ratio.ref()).frameTimeUs, qint64(3000));
}

void TestDashboard::testHubDerivedHistory()
{
    SignalHub hub(dbc);
    DerivedSignal doubled;
    doubled.name = "Doubled";
    doubled.expression = "RPM * 2";
    doubled.inputs = {{"RPM", ref("ENGINE", "RPM")}};
    hub.setDerivedSignals({doubled});
    hub.addSignal(doubled.ref());
    hub.requestHistory(doubled.ref(), 5000);
    QCOMPARE(hub.historyMs(ref("ENGINE", "RPM")), 5000); //its input keeps as much
    for (int i = 0; i <= 10; i++)
    {
        frames << engine(quint16(i * 4), 0, i * 1000000);
        hub.framesUpdated(frames, 1);
    }
    QVector<QPointF> points = hub.history(doubled.ref());
    QCOMPARE(points.count(), 6); //5..10 s
    QCOMPARE(points.last(), QPointF(10.0, 20.0));

    //a reload works it out again from the inputs' history
    hub.framesUpdated(frames, -2);
    points = hub.history(doubled.ref());
    QCOMPARE(points.count(), 6);
    QCOMPARE(points.first(), QPointF(5.0, 10.0));
    QCOMPARE(points.last(), QPointF(10.0, 20.0));
    QCOMPARE(hub.value(doubled.ref()).value, 20.0);

    hub.releaseHistory(doubled.ref(), 5000);
    QCOMPARE(hub.historyMs(ref("ENGINE", "RPM")), 0);
}

void TestDashboard::testHubReview()
{
    for (int i = 0; i <= 100; i++) frames << engine(quint16(i * 4), quint8(i % 4), qint64(i) * 100000); //0..10 s
    SignalHub hub(dbc);
    const SignalRef rpm = ref("ENGINE", "RPM");
    hub.addSignal(rpm);
    hub.requestHistory(rpm, 2000);

    hub.reviewFrames(frames, 5050000);
    QVERIFY(hub.isReviewing());
    QCOMPARE(hub.newestFrameTimeUs(), qint64(5050000));
    QCOMPARE(hub.value(rpm).value, 50.0); //the frame at 5.0 s, the last one before 5.05
    QCOMPARE(hub.value(rpm).frameTimeUs, qint64(5000000));
    QVERIFY(!hub.isStale(rpm, 2000));
    //the 2 s around the moment: 4.05 to 6.05
    QVector<QPointF> points = hub.history(rpm);
    QCOMPARE(points.count(), 20);
    QCOMPARE(points.first(), QPointF(4.1, 41.0));
    QCOMPARE(points.last(), QPointF(6.0, 60.0));

    //before the log starts: nothing yet
    hub.reviewFrames(frames, -1000000);
    QVERIFY(!hub.value(rpm).hasValue);

    //new frames end the review
    hub.reviewFrames(frames, 5050000);
    frames << engine(404, 0, 10100000);
    hub.framesUpdated(frames, 1);
    QVERIFY(!hub.isReviewing());
    QCOMPARE(hub.value(rpm).value, 101.0);
    hub.reviewFrames(frames, 2000000);
    hub.framesUpdated(frames, -2);
    QVERIFY(!hub.isReviewing());
    QCOMPARE(hub.newestFrameTimeUs(), qint64(10100000));
}

void TestDashboard::testWindowReview()
{
    for (int i = 0; i <= 100; i++) frames << engine(quint16(i * 4), 0, qint64(i) * 100000); //0..10 s
    DashboardWindow window(&frames, dbc, 1);
    window.resize(900, 600);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *value = qobject_cast<ValueWidget *>(window.addValueForSignal(ref("ENGINE", "RPM")));
    auto *graph = qobject_cast<GraphWidget *>(window.addWidgetForSignal("graph", ref("ENGINE", "RPM")));
    QVERIFY(value && graph);
    QVERIFY(window.isFollowingCursor());
    QCOMPARE(value->displayText(), QString("100.00 rpm"));
    QVERIFY(!graph->cursorShown());

    //the frame list's double-click (or a graph window) picks a moment
    window.gotCenterTimeID(256, 2.5);
    QVERIFY(window.isReviewing());
    QCOMPARE(window.reviewTime(), 2.5);
    QVERIFY(window.reviewText().contains("2.500"));
    QCOMPARE(value->displayText(), QString("25.00 rpm"));
    QVERIFY(graph->cursorShown());
    double lo, hi;
    graph->xRange(&lo, &hi);
    QCOMPARE(lo, -15.0);
    QCOMPARE(hi, 15.0);
    QVector<QPointF> line = graph->lineData(0);
    QCOMPARE(line.count(), 101); //the whole log is within 15 s of 2.5
    QCOMPARE(line.first(), QPointF(-2.5, 0.0));
    QCOMPARE(line.last(), QPointF(7.5, 100.0));

    //a click on the graph picks another moment, and the frame list hears of it
    QSignalSpy sent(&window, &DashboardWindow::sendCenterTimeID);
    QTest::qWait(150); //the graph lays its axes out when it replots
    QCustomPlot *plot = graph->plot();
    QPoint inPlot(int(plot->xAxis->coordToPixel(-1.0)), plot->axisRect()->center().y());
    QPoint at = plot->mapTo(graph, inPlot);
    double picked = 0.0;
    QVERIFY(graph->timeAt(at, &picked));
    QVERIFY(std::fabs(picked - 1.5) < 0.2);
    QTest::mouseClick(graph, Qt::LeftButton, {}, at);
    QVERIFY(window.isReviewing());
    QVERIFY(std::fabs(window.reviewTime() - 1.5) < 0.2);
    QCOMPARE(sent.count(), 1);
    QCOMPARE(sent.first().at(0).toUInt(), 256u);
    QCOMPARE(value->displayText(), QString("%1.00 rpm").arg(int(std::floor(window.reviewTime() * 10 + 1e-9))));
    QVERIFY(!graph->timeAt(QPoint(2, 2), &picked)); //the title, not the plot

    //in edit mode a click moves the widget instead
    window.setEditMode(true);
    QTest::mouseClick(graph, Qt::LeftButton, {}, at);
    QCOMPARE(sent.count(), 1);
    window.setEditMode(false);

    //new frames go back to live values
    frames << engine(404, 0, 10100000);
    window.updatedFrames(1);
    QVERIFY(!window.isReviewing());
    QCOMPARE(value->displayText(), QString("101.00 rpm"));
    QVERIFY(!graph->cursorShown());

    //so does Live
    window.gotCenterTimeID(256, 2.5);
    QVERIFY(window.isReviewing());
    window.endReview();
    QVERIFY(!window.isReviewing());
    QCOMPARE(value->displayText(), QString("101.00 rpm"));

    //paused, the review stays until unpaused
    window.setPaused(true);
    window.gotCenterTimeID(256, 2.5);
    frames << engine(408, 0, 10200000);
    window.updatedFrames(1);
    QVERIFY(window.isReviewing());
    window.setPaused(false);
    QVERIFY(!window.isReviewing());
    QCOMPARE(value->displayText(), QString("102.00 rpm"));

    //not following the cursor: other windows' cursors are ignored, but a click on a graph still works
    window.setFollowCursor(false);
    QVERIFY(!QSettings().value("Dashboard/FollowCursor", true).toBool());
    window.gotCenterTimeID(256, 2.5);
    QVERIFY(!window.isReviewing());
    window.setFollowCursor(true);
}

void TestDashboard::testWindowKeepsUpWhileHidden()
{
    DashboardWindow window(&frames, dbc, 1);
    QVERIFY(window.keepsUpWhileHidden()); //on unless turned off
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *value = qobject_cast<ValueWidget *>(window.addValueForSignal(ref("ENGINE", "RPM")));
    SignalHub *hub = window.signalHub();
    frames << engine(400, 0, 1000000);
    window.updatedFrames(1);
    QCOMPARE(hub->value(ref("ENGINE", "RPM")).value, 100.0);

    //hidden: frames are still decoded as they come, and showing the window doesn't read the list again
    window.hide();
    frames << engine(800, 0, 2000000);
    window.updatedFrames(1);
    frames << engine(1200, 0, 3000000);
    window.updatedFrames(1);
    SignalValue v = hub->value(ref("ENGINE", "RPM"));
    QCOMPARE(v.value, 300.0);
    QCOMPARE(v.updates, quint64(3));
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QCOMPARE(hub->value(ref("ENGINE", "RPM")).updates, quint64(3)); //a reload would have started again at 1
    QCOMPARE(value->displayText(), QString("300.00 rpm"));

    //fast updates while hidden: taken as they arrive too
    window.setFastUpdates(true);
    window.hide();
    window.receivedFrames({engine(1600, 0, 9000000)}, 5000000);
    QCOMPARE(hub->value(ref("ENGINE", "RPM")).value, 400.0);
    window.setFastUpdates(false);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    //off: nothing is decoded while hidden, and the list catches it up when the window shows
    window.setKeepUpWhileHidden(false);
    QVERIFY(!window.keepsUpWhileHidden());
    QVERIFY(!QSettings().value("Dashboard/KeepUpWhileHidden", true).toBool());
    frames << engine(1600, 0, 4000000);
    window.updatedFrames(1);
    window.hide();
    frames << engine(2000, 0, 5000000);
    window.updatedFrames(1);
    QCOMPARE(hub->value(ref("ENGINE", "RPM")).value, 400.0);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    v = hub->value(ref("ENGINE", "RPM"));
    QCOMPARE(v.value, 500.0);
    QCOMPARE(v.updates, quint64(1)); //read from the list

    //turned on while hidden: what came in before is only in the list, so the next show still reads it
    window.hide();
    frames << engine(2400, 0, 6000000);
    window.updatedFrames(1);
    window.setKeepUpWhileHidden(true);
    frames << engine(2800, 0, 7000000);
    window.updatedFrames(1);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QCOMPARE(hub->value(ref("ENGINE", "RPM")).value, 700.0);
}

void TestDashboard::testWindowCaptureLogAndConnections()
{
    DashboardWindow window(&frames, dbc, 1);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    //the logging button: there once the main window says how, and it follows what is being written
    QVERIFY(!window.captureLogAction()->isVisible());
    QString logFile;
    int toggles = 0;
    window.setCaptureLog([&]() { toggles++; logFile = logFile.isEmpty() ? QString("C:/logs/run 1.csv") : QString(); },
                         [&]() { return logFile; });
    QVERIFY(window.captureLogAction()->isVisible());
    QCOMPARE(window.captureLogAction()->text(), QString("Start Logging"));
    QVERIFY(!window.isCaptureLogging());
    QCOMPARE(window.captureLogText(), QString("Not logging")); //said when it isn't, too
    window.captureLogAction()->trigger();
    QCOMPARE(toggles, 1);
    QVERIFY(window.isCaptureLogging());
    QCOMPARE(window.captureLogAction()->text(), QString("Stop Logging"));
    QVERIFY(window.captureLogText().endsWith("Logging to run 1.csv"));
    logFile.clear(); //stopped from the main window's menu: the bar follows with the next refresh
    QTRY_COMPARE(window.captureLogText(), QString("Not logging"));
    logFile = "C:/logs/run 1.csv";
    QTRY_VERIFY(window.isCaptureLogging());
    window.captureLogAction()->trigger();
    QCOMPARE(toggles, 2);
    QVERIFY(!window.isCaptureLogging());
    QCOMPARE(window.captureLogAction()->text(), QString("Start Logging"));

    //the connection bar: connects the saved connections, or disconnects them all
    DashboardWindow::ConnectionState state;
    int connects = 0, disconnects = 0, setUps = 0;
    DashboardWindow::ConnectionLink link;
    link.state = [&]() { return state; };
    link.connectSaved = [&]() { connects++; state.open = 1; state.connected = 1; state.text = "Kvaser: connected. bus 0 500k"; };
    link.disconnectAll = [&]() { disconnects++; state.open = 0; state.connected = 0; };
    link.setUp = [&]() { setUps++; };
    window.setConnectionLink(link);
    QVERIFY(window.connectionBarText().contains("No connection is set up"));
    QVERIFY(!window.connectionButton()->isEnabled()); //nothing saved to connect

    state.saved = 1;
    window.updateConnectionBar();
    QVERIFY(window.connectionBarText().contains("saved connection"));
    QVERIFY(window.connectionButton()->isEnabled());
    QCOMPARE(window.connectionButton()->text(), QString("Connect"));
    window.connectionButton()->click();
    QCOMPARE(connects, 1);
    QCOMPARE(window.connectionBarText(), QString("Kvaser: connected. bus 0 500k"));
    QCOMPARE(window.connectionButton()->text(), QString("Disconnect"));
    window.connectionButton()->click();
    QCOMPARE(disconnects, 1);
    QCOMPARE(connects, 1);
    QCOMPARE(window.connectionButton()->text(), QString("Connect"));

    //locked: the layout can't be changed
    window.setEditMode(true);
    window.setLocked(true);
    QVERIFY(window.isLocked());
    QVERIFY(!window.isEditMode());
    window.setLocked(false);
    QVERIFY(!window.isLocked());
}

void TestDashboard::testWindowFastUpdates()
{
    DashboardWindow window(&frames, dbc, 1);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *value = qobject_cast<ValueWidget *>(window.addValueForSignal(ref("ENGINE", "RPM")));
    SignalHub *hub = window.signalHub();

    //off: frames straight from the connections are left to the frame list
    window.receivedFrames({engine(400, 0, 6000000)}, 5000000);
    QVERIFY(!hub->value(ref("ENGINE", "RPM")).hasValue);

    window.setFastUpdates(true);
    QVERIFY(window.isFastUpdates());
    QVERIFY(QSettings().value("Dashboard/FastUpdates").toBool());
    //timed like the frame list: the connection's time less the list's offset
    window.receivedFrames({engine(400, 0, 6000000)}, 5000000);
    SignalValue v = hub->value(ref("ENGINE", "RPM"));
    QCOMPARE(v.value, 100.0);
    QCOMPARE(v.frameTimeUs, qint64(1000000));
    QCOMPARE(v.updates, quint64(1));
    QTest::qWait(2 * DashboardWindow::AnimationMs); //repainted with the next animation step
    QCOMPARE(value->displayText(), QString("100.00 rpm"));

    //the same frame then reaches the frame list: not decoded a second time
    frames << engine(400, 0, 1000000);
    window.updatedFrames(1);
    QCOMPARE(hub->value(ref("ENGINE", "RPM")).updates, quint64(1));

    //paused: nothing from the connections, and the list catches it up afterwards
    window.setPaused(true);
    window.receivedFrames({engine(800, 0, 7000000)}, 5000000);
    QCOMPARE(hub->value(ref("ENGINE", "RPM")).value, 100.0);
    frames << engine(800, 0, 2000000);
    window.updatedFrames(1);
    window.setPaused(false);
    QCOMPARE(hub->value(ref("ENGINE", "RPM")).value, 200.0);

    //a cleared list still clears the values
    frames.clear();
    window.updatedFrames(-1);
    QVERIFY(!hub->value(ref("ENGINE", "RPM")).hasValue);

    window.setFastUpdates(false);
    window.receivedFrames({engine(1200, 0, 8000000)}, 5000000);
    QVERIFY(!hub->value(ref("ENGINE", "RPM")).hasValue);
}

void TestDashboard::testStatsWidget()
{
    for (int i = 0; i <= 10; i++) frames << engine(quint16(i * 40), 0, qint64(i) * 1000000); //0..100 rpm over 10 s
    DashboardWindow window(&frames, dbc, 1);
    DashWidgetConfig cfg;
    cfg.type = "stats";
    QCOMPARE(cfg.windowSeconds(), 60); //a statistic's default time
    cfg.signalRefs = {ref("ENGINE", "RPM")};
    cfg.setWindowSeconds(5);
    cfg.setRect(QRect(0, 0, 3, 3));
    auto *stats = qobject_cast<StatsWidget *>(window.addWidget(cfg));
    QVERIFY(stats);
    StatsWidget::Stats s = stats->stats(); //the last 5 s: 50..100 rpm
    QCOMPARE(s.count, 6);
    QCOMPARE(s.min, 50.0);
    QCOMPARE(s.max, 100.0);
    QCOMPARE(s.mean, 75.0);
    QCOMPARE(stats->statText(75.0), QString("75.00"));

    //reviewing: the 5 s around the moment
    window.reviewAt(3.0);
    s = stats->stats();
    QCOMPARE(s.min, 10.0);
    QCOMPARE(s.max, 50.0);
    QCOMPARE(s.count, 5);
    window.endReview();

    //a statistic is listed among the types, and Properties shows its time
    QVERIFY(DashWidget::types().contains("stats"));
    DashWidgetDialog dialog(stats->config(), dbc, window.signalHub(), 1, 12);
    QVERIFY(dialog.isRowShown("seconds"));
    QVERIFY(dialog.isRowShown("signal"));
    QVERIFY(!dialog.isRowShown("signals"));
    QVERIFY(!dialog.isRowShown("range"));
    QCOMPARE(dialog.config().windowSeconds(), 5);
    stats->grab(); //paints without trouble
}

void TestDashboard::testTableWidget()
{
    frames << engine(400, 3, 1000);
    DashboardWindow window(&frames, dbc, 1);
    auto *table = qobject_cast<TableWidget *>(window.addWidgetForSignal("table", ref("ENGINE", "RPM")));
    QVERIFY(table);
    //dropping signals on a table adds rows
    window.dropSignalsOn(table, {ref("ENGINE", "Gear"), ref("ENGINE", "Coolant"), ref("MUXED", "SigA"),
                                 ref("ENGINE", "NoSuch"), ref("ENGINE", "RPM")});
    QCOMPARE(table->config().signalRefs.count(), 5); //RPM was there already
    QCOMPARE(table->rowValueText(0), QString("100.00 rpm"));
    QCOMPARE(table->rowValueText(1), QString("Drive"));
    QCOMPARE(table->rowValueText(2), QString("90 degC"));
    QCOMPARE(table->rowValueText(3), QString("—"));
    QCOMPARE(table->rowValueText(4), QString("not found"));

    DashWidgetDialog dialog(table->config(), dbc, window.signalHub(), 1, 12);
    QVERIFY(dialog.isRowShown("signals"));
    QVERIFY(!dialog.isRowShown("signal"));
    QVERIFY(dialog.isRowShown("unit"));
    QVERIFY(!dialog.isRowShown("seconds"));
    QCOMPARE(dialog.config().signalRefs.count(), 5);

    table->resize(300, 300);
    table->grab();
    QCOMPARE(table->rowsShown(), 5);
    table->resize(300, 70); //too short for all of them: the last row says how many more
    table->grab();
    QVERIFY(table->rowsShown() < 5);
}

void TestDashboard::testDerivedDialog()
{
    //tying the names in a formula to signals
    DerivedSignal d;
    d.expression = "RPM * 2 + ENGINE.Gear";
    QString error;
    QVERIFY(DerivedSignalsDialog::bindInputs(d, dbc, &error));
    QCOMPARE(d.inputs.count(), 2);
    QCOMPARE(d.inputs[0].name, QString("RPM"));
    QCOMPARE(d.inputs[0].ref, ref("ENGINE", "RPM"));
    QCOMPARE(d.inputs[1].ref, ref("ENGINE", "Gear"));
    DerivedSignal unknown;
    unknown.expression = "Speed * 2";
    QVERIFY(!DerivedSignalsDialog::bindInputs(unknown, dbc, &error));
    QVERIFY(error.contains("Speed"));

    //a second file with another RPM: the name alone is ambiguous, Message.Signal isn't, and names already tied stay
    QString path = dir.filePath("dash_gearbox.dbc");
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("VERSION \"\"\n\nBU_: ECU\n\nBO_ 768 GEARBOX: 8 ECU\n SG_ RPM : 0|16@1+ (1,0) [0|8000] \"rpm\" Vector__XXX\n");
    file.close();
    QVERIFY(dbc->loadDBCFile(path));
    DerivedSignal ambiguous;
    ambiguous.expression = "RPM";
    QVERIFY(!DerivedSignalsDialog::bindInputs(ambiguous, dbc, &error));
    QVERIFY(error.contains("ENGINE.RPM") && error.contains("GEARBOX.RPM"));
    ambiguous.expression = "GEARBOX.RPM - ENGINE.RPM";
    QVERIFY(DerivedSignalsDialog::bindInputs(ambiguous, dbc, &error));
    QCOMPARE(ambiguous.inputs[0].ref.message, QString("GEARBOX"));
    QVERIFY(DerivedSignalsDialog::bindInputs(d, dbc, &error)); //RPM was tied to ENGINE's already

    DerivedSignalsDialog dialog({}, dbc);
    QCOMPARE(dialog.count(), 0);
    QVERIFY(dialog.errorText().isEmpty());
    dialog.addDerived();
    QCOMPARE(dialog.count(), 1);
    dialog.setName("Power");
    dialog.insertSignal(ref("ENGINE", "RPM")); //ambiguous by name alone, so written as Message.Signal
    QCOMPARE(dialog.derivedSignals().first().expression, QString("ENGINE.RPM"));
    dialog.setFormula("ENGINE.RPM * Torque / 9549");
    dialog.setUnit("kW");
    QVERIFY(dialog.statusText().contains("Uses"));
    QVERIFY(dialog.statusText().contains("Torque"));
    QVERIFY(dialog.errorText().isEmpty());
    DerivedSignal power = dialog.derivedSignals().first();
    QCOMPARE(power.name, QString("Power"));
    QCOMPARE(power.unit, QString("kW"));
    QCOMPARE(power.inputs.count(), 2);
    QCOMPARE(power.inputs[1].ref, ref("ENGINE", "Torque"));

    dialog.addDerived();
    dialog.setName("Power");
    QVERIFY(dialog.errorText().contains("Two"));
    dialog.setName("Spare");
    QVERIFY(dialog.errorText().contains("Spare")); //no formula yet
    dialog.setFormula("RPM +");
    QVERIFY(dialog.errorText().contains("Spare"));
    QVERIFY(!dialog.statusText().isEmpty());
    dialog.setFormula("Torque * 2");
    dialog.setRange(true, 10, 5);
    QVERIFY(dialog.errorText().contains("Max"));
    dialog.setRange(true, 0, 500);
    QVERIFY(dialog.errorText().isEmpty());
    dialog.removeCurrent();
    QCOMPARE(dialog.count(), 1);

    //renaming one that was there when the dialog opened
    DerivedSignalsDialog edit({power}, dbc);
    QVERIFY(edit.renames().isEmpty());
    edit.selectRow(0);
    edit.setName("Engine power");
    QCOMPARE(edit.renames().value("Power"), QString("Engine power"));
}

void TestDashboard::testWindowDerived()
{
    frames << engineTorque(3000, 200, 1000);
    DashboardWindow window(&frames, dbc, 1);
    const DerivedSignal power = powerSignal(ref("ENGINE", "RPM"), ref("ENGINE", "Torque"));
    window.setDerivedSignals({power});
    QVERIFY(window.isDirty());
    QCOMPARE(window.derivedSignals(), QList<DerivedSignal>({power}));
    auto *value = qobject_cast<ValueWidget *>(window.addValueForSignal(power.ref()));
    QCOMPARE(value->displayText(), QString("62.83 kW"));
    QVERIFY(value->titleText() == "Power");

    //the Signals panel lists it, to drag onto a page
    QTreeWidgetItem *derivedRoot = window.signalsPanel()->derivedItem();
    QVERIFY(derivedRoot);
    QCOMPARE(derivedRoot->childCount(), 1);
    QCOMPARE(SignalTreeView::refFromItem(derivedRoot->child(0)), power.ref());

    //saved with the dashboard, its inputs' DBC file named
    QString path = dir.filePath("derived.sdash");
    QString error;
    QVERIFY(window.saveFile(path, &error));
    DashLayout loaded;
    QVERIFY(loaded.load(path, &error));
    QCOMPARE(loaded.derived, QList<DerivedSignal>({power}));
    QCOMPARE(loaded.usedDbcFiles(), QStringList({dbcName}));
    QCOMPARE(loaded.pages.first().widgets.first().signalRefs.first(), power.ref());
    QFile saved(path);
    QVERIFY(saved.open(QIODevice::ReadOnly));
    QJsonObject root = QJsonDocument::fromJson(saved.readAll()).object();
    QCOMPARE(root.value("derived").toArray().first().toObject().value("expression").toString(), power.expression);
    QCOMPARE(root.value("pages").toArray().first().toObject().value("widgets").toArray().first().toObject()
                 .value("signals").toArray().first().toObject().value("derived").toString(), QString("Power"));

    DashboardWindow again(&frames, dbc, 1);
    QVERIFY(again.openFile(path, &error));
    QCOMPARE(again.derivedSignals().count(), 1);
    auto *reopened = qobject_cast<ValueWidget *>(again.canvas()->dashWidgets().first());
    QCOMPARE(reopened->displayText(), QString("62.83 kW"));

    //renamed: the widget follows it
    DerivedSignal renamed = power;
    renamed.name = "Engine power";
    window.setDerivedSignals({renamed}, {{"Power", "Engine power"}});
    QCOMPARE(value->config().signalRefs.first(), renamed.ref());
    QCOMPARE(value->displayText(), QString("62.83 kW"));

    //deleted: the widget says so, and the status line names it
    window.setDerivedSignals({});
    QVERIFY(!value->primaryValue().found);
    QVERIFY(value->isMissing());
    QVERIFY(window.statusText().contains("Engine power"));
}

void TestDashboard::testScreenshotPhase4()
{
    for (int i = 0; i <= 120; i++)
    {
        double t = i * 0.25;
        frames << engineTorque(3000 + 2500 * std::sin(t / 3.0) + 400 * std::sin(t * 1.7), 120 + 90 * std::cos(t / 2.0),
                               qint64(t * 1e6));
    }
    DashboardWindow window(&frames, dbc, 1);
    window.resize(1200, 640);
    window.setSignalsPanelVisible(true);
    window.renamePage(0, "Review");
    window.setDerivedSignals({powerSignal(ref("ENGINE", "RPM"), ref("ENGINE", "Torque"))});

    DashWidgetConfig graph;
    graph.type = "graph";
    graph.setRect(QRect(0, 0, 8, 4));
    graph.title = "Engine speed and power";
    graph.signalRefs = {ref("ENGINE", "RPM"), SignalRef::derivedSignal("Power")};
    window.addWidget(graph);
    DashWidgetConfig gauge;
    gauge.type = "gauge";
    gauge.setRect(QRect(8, 0, 4, 4));
    gauge.signalRefs = {SignalRef::derivedSignal("Power")};
    gauge.setRange(0, 160);
    gauge.setDecimals(1);
    window.addWidget(gauge);
    DashWidgetConfig stats;
    stats.type = "stats";
    stats.setRect(QRect(0, 4, 4, 3));
    stats.signalRefs = {ref("ENGINE", "RPM")};
    stats.setDecimals(0);
    stats.setWindowSeconds(20);
    window.addWidget(stats);
    DashWidgetConfig table;
    table.type = "table";
    table.setRect(QRect(4, 4, 4, 3));
    table.title = "Engine";
    table.signalRefs = {ref("ENGINE", "RPM"), ref("ENGINE", "Torque"), ref("ENGINE", "Coolant"), ref("ENGINE", "Gear"),
                        SignalRef::derivedSignal("Power")};
    window.addWidget(table);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    window.gotCenterTimeID(256, 18.0);
    QVERIFY(window.isReviewing());
    QTest::qWait(250); //the throttled graph replot
    const QString shots = qEnvironmentVariable("SAVVYCAN_SCREENSHOTS");
    if (!shots.isEmpty()) window.grab().save(shots + "/dashboard-phase4.png");
}

// ---------- phase 5a: DTCs ----------

//A short diagnostic session: an engine ECU (0x7E8) answering Mode 03 and 07, a second ECU (0x7E9) answering UDS 19 02
//with a two-frame reply, the tester's flow control, and a frame that looks like a reply on an unrelated ID
QVector<CommFrame> TestDashboard::dtcFrames()
{
    return {
        frame(0x7E8, "06430203010171AA", 1000000),         //stored: P0301, P0171
        frame(0x7E9, "100B5902FF03011C", 1100000),         //UDS, first frame of 11 bytes
        frame(0x7E1, "300000AAAAAAAAAA", 1100500),         //the tester's flow control
        frame(0x7E9, "212FC1234508AAAA", 1101000),         //UDS, the rest: P0301-1C (0x2F), U0123-45 (0x08)
        frame(0x7E8, "0443010171AAAAAA", 2000000),         //stored: P0171 only now
        frame(0x123, "024300AAAAAAAAAA", 2000000),         //not a reply ID
        frame(0x7E8, "0447010420AAAAAA", 3000000),         //pending: P0420
        frame(0x7E8, "024300AAAAAAAAAA", 4000000),         //stored: none
    };
}

static QStringList dtcSummary(const QList<DtcEntry> &entries)
{
    QStringList list;
    for (const DtcEntry &e : entries)
        list << QString("%1 %2 %3 x%4 %5").arg(e.ecu, 0, 16).arg(e.dtc.text()).arg(DtcDecode::kindName(e.dtc.kind))
                    .arg(e.count).arg(e.present ? "present" : "gone");
    return list;
}

void TestDashboard::testDtcDecode()
{
    using namespace DtcDecode;
    Reply r;
    QVERIFY(decode(QByteArray::fromHex("430203010171"), &r)); //a count, then the codes
    QCOMPARE(r.kind, Kind::ObdStored);
    QCOMPARE(r.dtcs.count(), 2);
    QCOMPARE(r.dtcs[0].text(), QString("P0301"));
    QCOMPARE(r.dtcs[1].text(), QString("P0171"));
    QVERIFY(decode(QByteArray::fromHex("4303010420"), &r)); //no count
    QCOMPARE(r.dtcs.count(), 2);
    QCOMPARE(r.dtcs[1].text(), QString("P0420"));
    QVERIFY(decode(QByteArray::fromHex("4303010000"), &r)); //padding is skipped
    QCOMPARE(r.dtcs.count(), 1);
    QVERIFY(decode(QByteArray::fromHex("4300"), &r));
    QVERIFY(r.dtcs.isEmpty());
    QVERIFY(decode(QByteArray::fromHex("47010420"), &r));
    QCOMPARE(r.kind, Kind::ObdPending);
    QVERIFY(decode(QByteArray::fromHex("4A010420"), &r));
    QCOMPARE(r.kind, Kind::ObdPermanent);
    QVERIFY(!decode(QByteArray::fromHex("43030104"), &r)); //half a code
    QVERIFY(!decode(QByteArray::fromHex("410C1AF8"), &r)); //Mode 01: not DTCs
    QVERIFY(!decode(QByteArray::fromHex("7F1931"), &r));   //a negative reply
    QVERIFY(!decode(QByteArray(), &r));

    QCOMPARE(obdCode(0x0301), QString("P0301"));
    QCOMPARE(obdCode(0x4123), QString("C0123"));
    QCOMPARE(obdCode(0x8123), QString("B0123"));
    QCOMPARE(obdCode(0xC123), QString("U0123"));
    QCOMPARE(obdCode(0x1ABC), QString("P1ABC"));
    QCOMPARE(obdCode(0x3FFF), QString("P3FFF"));

    QVERIFY(decode(QByteArray::fromHex("5902FF03011C2FC1234508"), &r));
    QCOMPARE(r.kind, Kind::Uds);
    QCOMPARE(r.dtcs.count(), 2);
    QCOMPARE(r.dtcs[0].text(), QString("P0301-1C"));
    QCOMPARE(r.dtcs[0].baseText(), QString("P0301"));
    QCOMPARE(r.dtcs[0].status, quint8(0x2F));
    QCOMPARE(r.dtcs[1].text(), QString("U0123-45"));
    QVERIFY(udsStatusText(0x2F).contains("failing now"));
    QVERIFY(udsStatusText(0x2F).contains("pending"));
    QVERIFY(udsStatusText(0x2F).contains("confirmed"));
    QVERIFY(udsStatusText(0x88).contains("warning lamp"));
    QVERIFY(udsStatusText(0x00).isEmpty());
    QVERIFY(udsIsActive(0x08));
    QVERIFY(!udsIsActive(0x20)); //failed since cleared, but not now
    QVERIFY(decode(QByteArray::fromHex("5902FF"), &r));
    QVERIFY(r.dtcs.isEmpty());
    QVERIFY(!decode(QByteArray::fromHex("5902FF0301"), &r)); //a record cut short
    QVERIFY(!decode(QByteArray::fromHex("5901FF0100"), &r)); //a count by mask: not a list
}

void TestDashboard::testIsoTpListener()
{
    IsoTpListener l;
    QByteArray m;
    QVERIFY(l.feed(0, 0x7E8, QByteArray::fromHex("024300AAAAAAAAAA"), &m));
    QCOMPARE(m, QByteArray::fromHex("4300"));
    //first frame and a consecutive frame
    QVERIFY(!l.feed(0, 0x7E8, QByteArray::fromHex("100A430403010171"), &m));
    QVERIFY(!l.feed(0, 0x7E0, QByteArray::fromHex("300000"), &m)); //flow control is skipped
    QVERIFY(l.feed(0, 0x7E8, QByteArray::fromHex("2104200133AAAAAA"), &m));
    QCOMPARE(m, QByteArray::fromHex("43040301017104200133"));
    //a frame missed: the message is dropped, and a stray consecutive frame does nothing
    QVERIFY(!l.feed(0, 0x7E8, QByteArray::fromHex("100A430403010171"), &m));
    QVERIFY(!l.feed(0, 0x7E8, QByteArray::fromHex("2204200133AAAAAA"), &m));
    QVERIFY(!l.feed(0, 0x7E8, QByteArray::fromHex("2104200133AAAAAA"), &m));
    //two ECUs at once, and the same ID on two buses
    QVERIFY(!l.feed(0, 0x7E8, QByteArray::fromHex("1008430303010171"), &m));
    QVERIFY(!l.feed(0, 0x7E9, QByteArray::fromHex("1008430303020172"), &m));
    QVERIFY(!l.feed(1, 0x7E8, QByteArray::fromHex("1008430303030173"), &m));
    QVERIFY(l.feed(0, 0x7E9, QByteArray::fromHex("210420"), &m));
    QCOMPARE(m, QByteArray::fromHex("4303030201720420"));
    QVERIFY(l.feed(1, 0x7E8, QByteArray::fromHex("210430"), &m));
    QCOMPARE(m, QByteArray::fromHex("4303030301730430"));
    QVERIFY(l.feed(0, 0x7E8, QByteArray::fromHex("210410"), &m));
    QCOMPARE(m, QByteArray::fromHex("4303030101710410"));
    //CAN FD: a single frame with its length in the second byte
    QVERIFY(l.feed(0, 0x7E8, QByteArray::fromHex("000C5902FF03011C2FC1234508AA"), &m));
    QCOMPARE(m, QByteArray::fromHex("5902FF03011C2FC1234508AA"));
    //extended addressing: an address byte first
    IsoTpListener addressed;
    addressed.setExtendedAddressing(true);
    QVERIFY(addressed.feed(0, 0x6F1, QByteArray::fromHex("F1035902FFAAAAAA"), &m));
    QCOMPARE(m, QByteArray::fromHex("5902FF"));
    QVERIFY(!addressed.feed(0, 0x6F1, QByteArray::fromHex("F1"), &m));
}

void TestDashboard::testDtcSettings()
{
    DtcSettings s;
    QVERIFY(s.isReplyId(0x7E8, false));
    QVERIFY(s.isReplyId(0x7EF, false));
    QVERIFY(!s.isReplyId(0x7F0, false));
    QVERIFY(!s.isReplyId(0x7E0, false)); //a request
    QVERIFY(s.isReplyId(0x18DAF110, true));
    QVERIFY(!s.isReplyId(0x18DA10F1, true)); //a request
    s.obd11Bit = false;
    QVERIFY(!s.isReplyId(0x7E8, false));

    QList<QPair<quint32, quint32>> ranges;
    QString error;
    QVERIFY(DtcSettings::parseExtraIds("0x7A8-0x7AF, 6F1", &ranges, &error));
    QCOMPARE(ranges.count(), 2);
    QCOMPARE(ranges[0], qMakePair(quint32(0x7A8), quint32(0x7AF)));
    QCOMPARE(ranges[1], qMakePair(quint32(0x6F1), quint32(0x6F1)));
    QVERIFY(DtcSettings::parseExtraIds("", &ranges, &error));
    QVERIFY(ranges.isEmpty());
    QVERIFY(!DtcSettings::parseExtraIds("0x7A8-", &ranges, &error));
    QVERIFY(error.contains("0x7A8-"));
    QVERIFY(!DtcSettings::parseExtraIds("zz", &ranges, &error));
    QVERIFY(!DtcSettings::parseExtraIds("1-2-3", &ranges, &error));

    DtcSettings::parseExtraIds("0x7AF-0x7A8, 0x6F1", &s.extraIds, nullptr); //a range written backwards
    QCOMPARE(s.extraIdsText(), QString("0x7A8-0x7AF, 0x6F1"));
    QVERIFY(s.isReplyId(0x7AC, false));
    QVERIFY(!s.usesExtendedAddressing(0x7AC, false));
    s.extendedAddressing = true;
    QVERIFY(s.usesExtendedAddressing(0x7AC, false));
    s.obd11Bit = true;
    QVERIFY(!s.usesExtendedAddressing(0x7E8, false)); //never on the OBD-II replies
    s.descriptionsFile = "/tmp/codes.csv";
    QCOMPARE(DtcSettings::fromJson(s.toJson()), s);
    QCOMPARE(DtcSettings::fromJson(QJsonObject()), DtcSettings());
}

void TestDashboard::testDtcDescriptions()
{
    DtcDescriptions d;
    QString error;
    const QString csv = "code,description,ecu\n"
                        "# generic codes\n"
                        "P0301,Cylinder 1 misfire\n"
                        "P0420,\"Catalyst efficiency, bank 1\"\n"
                        "\n"
                        "p0301,Misfire in cylinder 1 (engine ECU),0x7E8\n"
                        "U0123-45,\"Lost \"\"yaw\"\" sensor\"\n";
    QVERIFY2(d.parse(csv, &error), qPrintable(error));
    QCOMPARE(d.count(), 4);
    DtcDecode::Dtc obd;
    obd.code = 0x0301;
    QCOMPARE(d.lookup(obd, 0x7E8), QString("Misfire in cylinder 1 (engine ECU)"));
    QCOMPARE(d.lookup(obd, 0x7E9), QString("Cylinder 1 misfire"));
    DtcDecode::Dtc uds;
    uds.kind = DtcDecode::Kind::Uds;
    uds.code = 0x03011C;
    QCOMPARE(d.lookup(uds, 0x7E9), QString("Cylinder 1 misfire")); //no P0301-1C line: P0301's
    uds.code = 0xC12345;
    QCOMPARE(d.lookup(uds, 0x7E9), QString("Lost \"yaw\" sensor"));
    obd.code = 0x0420;
    QCOMPARE(d.lookup(obd, 0x7E8), QString("Catalyst efficiency, bank 1"));
    obd.code = 0x0171;
    QVERIFY(d.lookup(obd, 0x7E8).isEmpty());

    QVERIFY(!d.parse("P0301,ok\nXYZ,not a code\n", &error));
    QVERIFY(error.contains("Line 2"));
    QVERIFY(!d.parse("P0301,ok,ZZZ\n", &error));
    QCOMPARE(d.count(), 4); //a failed parse leaves what was there

    QString path = dir.filePath("dtc_descriptions.csv");
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(csv.toUtf8());
    file.close();
    DtcDescriptions loaded;
    QVERIFY(loaded.load(path, &error));
    QCOMPARE(loaded.count(), 4);
    QVERIFY(!loaded.load(dir.filePath("missing.csv"), &error));
}

void TestDashboard::testDtcTracker()
{
    frames = dtcFrames();
    SignalHub hub(dbc);
    DtcTracker &t = hub.dtcTracker();
    QVERIFY(!t.isActive());
    t.addUser();
    for (int i = 0; i < frames.count(); i++)
    {
        QVector<CommFrame> sofar = frames.mid(0, i + 1);
        hub.framesUpdated(sofar, 1);
    }
    const QStringList live = dtcSummary(t.entries());
    QCOMPARE(live, QStringList({"7e8 P0171 stored x2 gone", "7e8 P0301 stored x1 gone", "7e9 P0301-1C UDS x1 present",
                                "7e9 U0123-45 UDS x1 present", "7e8 P0420 pending x1 present"}));
    QCOMPARE(t.presentCount(), 3);
    QCOMPARE(t.replyCount(), 5);
    QList<DtcEntry> entries = t.entries();
    QCOMPARE(entries[0].firstUs, qint64(1000000));
    QCOMPARE(entries[0].lastUs, qint64(2000000));
    QCOMPARE(entries[2].dtc.status, quint8(0x2F));

    //a reload gives the same list
    hub.framesUpdated(frames, -2);
    QCOMPARE(dtcSummary(t.entries()), live);

    //review: as things stood at 1.5 s
    hub.reviewFrames(frames, 1500000);
    QCOMPARE(dtcSummary(t.entries()), QStringList({"7e8 P0171 stored x1 present", "7e8 P0301 stored x1 present",
                                                   "7e9 P0301-1C UDS x1 present", "7e9 U0123-45 UDS x1 present"}));
    hub.reloadFromFrames(frames);

    //cleared with the frames
    hub.framesUpdated(frames, -1);
    QVERIFY(t.entries().isEmpty());

    //more reply IDs, with extended addressing, and 29-bit OBD-II
    DtcSettings s;
    s.extraIds = {{0x7A8, 0x7AF}};
    s.extendedAddressing = true;
    t.setSettings(s);
    frames = {frame(0x7AA, "F10443010301AAAA", 1000), frame(0x18DAF110, "0443010420AAAAAA", 2000)};
    hub.framesUpdated(frames, -2);
    QCOMPARE(dtcSummary(t.entries()), QStringList({"7aa P0301 stored x1 present", "18daf110 P0420 stored x1 present"}));
    s.obd29Bit = false;
    t.setSettings(s);
    hub.framesUpdated(frames, -2);
    QCOMPARE(t.entries().count(), 1);

    //nothing is decoded while no widget uses it
    t.removeUser();
    hub.framesUpdated(frames, -2);
    QVERIFY(t.entries().isEmpty());
    hub.processFrames(frames, 0, frames.count());
    QVERIFY(t.entries().isEmpty());
}

void TestDashboard::testDtcListWidget()
{
    frames = dtcFrames();
    DashboardWindow window(&frames, dbc, 1);
    window.resize(1100, 640);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *list = qobject_cast<DtcListWidget *>(window.addDtcList());
    QVERIFY(list);
    QVERIFY(list->config().signalRefs.isEmpty());
    QCOMPARE(list->titleText(), QString("Trouble codes (DTCs)"));
    QVERIFY(DashWidget::types().contains("dtclist"));
    QVERIFY(window.signalHub()->dtcTracker().isActive());

    //present codes first, the most recently seen first
    QList<DtcEntry> rows = list->rows();
    QCOMPARE(rows.count(), 5);
    QCOMPARE(rows[0].dtc.text(), QString("P0420"));
    QVERIFY(rows[2].present);
    QVERIFY(!rows[3].present);
    QCOMPARE(rows[3].dtc.text(), QString("P0171"));
    QCOMPARE(rows[4].dtc.text(), QString("P0301"));

    //Properties: no signal, the DTC settings instead
    DashWidgetDialog dialog(list->config(), dbc, window.signalHub(), 1, 12);
    QVERIFY(dialog.isRowShown("presentOnly"));
    QVERIFY(dialog.isRowShown("dtcSource"));
    QVERIFY(!dialog.isRowShown("signal"));
    QVERIFY(!dialog.isRowShown("bus"));
    QVERIFY(!dialog.isRowShown("decimals"));
    QVERIFY(!dialog.isRowShown("stale"));
    QVERIFY(dialog.config().signalRefs.isEmpty());
    QCOMPARE(dialog.config().type, QString("dtclist"));
    dialog.setType("value"); //a value needs a signal again
    QVERIFY(dialog.isRowShown("signal"));

    DashWidgetConfig cfg = list->config();
    cfg.setPresentOnly(true);
    list = qobject_cast<DtcListWidget *>(window.applyConfig(list, cfg));
    QCOMPARE(list->rows().count(), 3);
    cfg.setDtcSource("uds");
    list = qobject_cast<DtcListWidget *>(window.applyConfig(list, cfg));
    QCOMPARE(list->rows().count(), 2);
    cfg.setPresentOnly(false);
    cfg.setDtcSource("obd");
    list = qobject_cast<DtcListWidget *>(window.applyConfig(list, cfg));
    QCOMPARE(list->rows().count(), 3);
    cfg.setDtcSource("all");
    list = qobject_cast<DtcListWidget *>(window.applyConfig(list, cfg));

    //descriptions from a CSV, through DTC Settings
    QString csvPath = dir.filePath("codes.csv");
    QFile csv(csvPath);
    QVERIFY(csv.open(QIODevice::WriteOnly));
    csv.write("P0420,Catalyst efficiency below threshold\nP0301,Cylinder 1 misfire\n");
    csv.close();
    DtcSettings s;
    s.descriptionsFile = csvPath;
    window.setDtcSettings(s);
    QVERIFY(window.isDirty());
    QCOMPARE(window.dtcSettings(), s);
    rows = list->rows();
    QCOMPARE(rows[0].description, QString("Catalyst efficiency below threshold"));
    QCOMPARE(rows[1].description, QString("Cylinder 1 misfire")); //P0301-1C, by its code without the failure type
    QVERIFY(window.statusText().isEmpty());

    //a click on a row shows the log where the code was first seen, and the frame list follows
    list->resize(900, 300);
    list->grab();
    int rowY = -1;
    for (int y = 0; y < list->height() && rowY < 0; y++)
        if (list->rowAt(QPoint(20, y)) == 0) rowY = y + 3;
    QVERIFY(rowY > 0);
    QSignalSpy sent(&window, &DashboardWindow::sendCenterTimeID);
    QTest::mouseClick(list, Qt::LeftButton, {}, QPoint(20, rowY));
    QVERIFY(window.isReviewing());
    QCOMPARE(window.reviewTime(), 3.0);
    QCOMPARE(sent.count(), 1);
    QCOMPARE(sent.first().at(0).toUInt(), 0x7E8u);
    window.endReview();

    //saved with the dashboard and opened again
    QString path = dir.filePath("dtc.sdash");
    QString error;
    QVERIFY(window.saveFile(path, &error));
    DashLayout loaded;
    QVERIFY(loaded.load(path, &error));
    QCOMPARE(DtcSettings::fromJson(loaded.dtc), s);
    DashboardWindow again(&frames, dbc, 1);
    QVERIFY(again.openFile(path, &error));
    QCOMPARE(again.dtcSettings(), s);
    auto *reopened = qobject_cast<DtcListWidget *>(again.canvas()->dashWidgets().first());
    QVERIFY(reopened);
    QCOMPARE(reopened->rows().count(), 5);
    QCOMPARE(reopened->rows().first().description, QString("Catalyst efficiency below threshold"));

    //a descriptions file that can't be read is named in the status line
    s.descriptionsFile = dir.filePath("missing.csv");
    window.setDtcSettings(s);
    QVERIFY(window.statusText().contains("DTC descriptions"));

    //the settings dialog checks what it's given
    DtcSettingsDialog settingsDialog(DtcSettings{});
    settingsDialog.setExtraIdsText("0x7A8-");
    QVERIFY(!settingsDialog.errorText().isEmpty());
    settingsDialog.setExtraIdsText("0x7A8-0x7AF");
    QVERIFY(settingsDialog.errorText().isEmpty());
    QCOMPARE(settingsDialog.settings().extraIds.count(), 1);
    settingsDialog.setDescriptionsFile(csvPath);
    QVERIFY(settingsDialog.descriptionsStatus().contains("2"));
    settingsDialog.setDescriptionsFile(dir.filePath("missing.csv"));
    QVERIFY(!settingsDialog.errorText().isEmpty());

    //deleting the list stops the tracker
    window.removeWidget(list);
    QVERIFY(!window.signalHub()->dtcTracker().isActive());
}

void TestDashboard::testScreenshotDtc()
{
    frames = dtcFrames();
    for (int i = 0; i <= 40; i++) frames << engine(quint16((2000 + 30 * i) * 4), 3, 500000 + i * 100000);
    std::stable_sort(frames.begin(), frames.end(), [](const CommFrame &a, const CommFrame &b) {
        return a.timeStamp().microSeconds() < b.timeStamp().microSeconds();
    });
    QString csvPath = dir.filePath("shot_codes.csv");
    QFile csv(csvPath);
    QVERIFY(csv.open(QIODevice::WriteOnly));
    csv.write("P0420,Catalyst efficiency below threshold (bank 1)\nP0301,Cylinder 1 misfire detected\n"
              "P0171,System too lean (bank 1)\nU0123,Lost communication with yaw rate sensor module\n");
    csv.close();
    DashboardWindow window(&frames, dbc, 1);
    window.resize(1100, 520);
    window.renamePage(0, "Diagnostics");
    DtcSettings s;
    s.descriptionsFile = csvPath;
    window.setDtcSettings(s);
    DashWidgetConfig list;
    list.type = "dtclist";
    list.setRect(QRect(0, 0, 9, 4));
    window.addWidget(list);
    DashWidgetConfig rpm;
    rpm.setRect(QRect(9, 0, 3, 2));
    rpm.signalRefs = {ref("ENGINE", "RPM")};
    rpm.setDecimals(0);
    window.addWidget(rpm);
    DashWidgetConfig gear;
    gear.type = "indicator";
    gear.setRect(QRect(9, 2, 3, 2));
    gear.signalRefs = {ref("ENGINE", "Gear")};
    window.addWidget(gear);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    const QString shots = qEnvironmentVariable("SAVVYCAN_SCREENSHOTS");
    if (!shots.isEmpty()) window.grab().save(shots + "/dashboard-dtc.png");
}

// ---------- phase 5b: triggers ----------

static DashTrigger rpmTrigger(const SignalRef &rpm)
{
    DashTrigger t;
    t.name = "High RPM";
    t.expression = "RPM > 3000";
    t.inputs = {{"RPM", rpm}};
    return t;
}

static QStringList hitTimes(const QList<TriggerHit> &hits)
{
    QStringList list;
    for (const TriggerHit &hit : hits) list << QString::number(double(hit.timeUs) / 1e6, 'f', 1);
    return list;
}

void TestDashboard::testTriggerRoundTrip()
{
    DashTrigger t = rpmTrigger(ref("ENGINE", "RPM"));
    t.holdMs = 500;
    t.cooldownMs = 2000;
    t.whileTrue = true;
    t.severity = "alarm";
    t.message = "Engine speed high";
    t.alertSeconds = 10;
    t.sound = true;
    t.marker = true;
    t.showPage = "Faults";
    t.snapshotFile = "/tmp/snap.csv";
    t.logging = "start";
    t.logFile = "/tmp/fault.csv";
    t.extra["fromTheFuture"] = 1;
    QCOMPARE(DashTrigger::fromJson(t.toJson()), t);
    QCOMPARE(DashTrigger::fromJson(t.toJson()).extra.value("fromTheFuture").toInt(), 1);
    DashTrigger d;
    d.name = "Misfire";
    d.onDtc = true;
    d.dtcPattern = "P03*";
    d.dtcNewOnly = true;
    QCOMPARE(DashTrigger::fromJson(d.toJson()), d);
    QVERIFY(!d.toJson().contains("expression"));
    //defaults, and nonsense settled
    QJsonObject odd{{"name", "x"}, {"severity", "loud"}, {"logging", "maybe"}, {"holdMs", -5}};
    DashTrigger fromOdd = DashTrigger::fromJson(odd);
    QCOMPARE(fromOdd.severity, QString("warning"));
    QVERIFY(fromOdd.logging.isEmpty());
    QCOMPARE(fromOdd.holdMs, 0);
    QVERIFY(fromOdd.enabled && fromOdd.alert && fromOdd.flash && !fromOdd.sound);

    DashLayout layout = DashLayout::blank();
    layout.triggers = {t, d};
    DashLayout back;
    QString error;
    QVERIFY(back.fromJson(layout.toJson(), &error));
    QCOMPARE(back.triggers, layout.triggers);
    QCOMPARE(back.usedDbcFiles(), QStringList({dbcName})); //its input's DBC file is named
}

void TestDashboard::testHubTriggers()
{
    SignalHub hub(dbc);
    DashTrigger t = rpmTrigger(ref("ENGINE", "RPM"));
    hub.setTriggers({t});
    QVERIFY(hub.triggerProblem(0).isEmpty());
    QVERIFY(hub.signalRefs().isEmpty()); //its input is decoded, but no widget shows it
    auto feed = [&](int rpm, qint64 us) {
        frames << engine(quint16(rpm * 4), 0, us);
        hub.framesUpdated(frames, 1);
    };
    feed(1000, 0);
    QVERIFY(hub.triggerHits().isEmpty());
    feed(3500, 100000);
    QCOMPARE(hub.triggerHits().count(), 1);
    TriggerHit hit = hub.triggerHits().first();
    QCOMPARE(hit.index, 0);
    QCOMPARE(hit.name, QString("High RPM"));
    QCOMPARE(hit.text, QString("High RPM"));
    QCOMPARE(hit.timeUs, qint64(100000));
    QCOMPARE(hit.severity, QString("warning"));
    QVERIFY(hit.detail.contains("RPM = 3500"));
    feed(3600, 200000); //still true: once only
    QCOMPARE(hub.triggerHits().count(), 1);
    feed(1000, 300000);
    feed(4000, 400000);
    QCOMPARE(hitTimes(hub.triggerHits()), QStringList({"0.1", "0.4"}));

    //nothing acts on a reload or a review
    hub.framesUpdated(frames, -2);
    hub.reviewFrames(frames, 150000);
    hub.reloadFromFrames(frames);
    QCOMPARE(hub.triggerHits().count(), 2);
    //a new capture clears the hits
    frames.clear();
    hub.framesUpdated(frames, -1);
    QVERIFY(hub.triggerHits().isEmpty());

    //true for a while first
    t.holdMs = 500;
    hub.setTriggers({t});
    feed(4000, 1000000);
    feed(4000, 1200000);
    QVERIFY(hub.triggerHits().isEmpty());
    feed(4000, 1600000);
    QCOMPARE(hitTimes(hub.triggerHits()), QStringList({"1.6"}));

    //again and again while true, at most once a second
    t.holdMs = 0;
    t.whileTrue = true;
    hub.setTriggers({t});
    frames.clear();
    hub.framesUpdated(frames, -1);
    for (qint64 us : {1000000, 1200000, 1600000, 2100000, 2500000, 3200000}) feed(4000, us);
    QCOMPARE(hitTimes(hub.triggerHits()), QStringList({"1.0", "2.1", "3.2"}));

    //a wait after acting
    t.whileTrue = false;
    t.cooldownMs = 2000;
    hub.setTriggers({t});
    frames.clear();
    hub.framesUpdated(frames, -1);
    feed(4000, 0);
    feed(1000, 100000);
    feed(4000, 200000); //too soon
    feed(1000, 300000);
    feed(4000, 2500000);
    QCOMPARE(hitTimes(hub.triggerHits()), QStringList({"0.0", "2.5"}));

    //playback starting again: hold and wait start again too
    frames.clear();
    hub.framesUpdated(frames, -1);
    t.cooldownMs = 60000;
    hub.setTriggers({t});
    feed(4000, 5000000);
    feed(1000, 5100000);
    feed(4000, 100000); //back to the start of the log
    feed(4000, 200000); //(one frame far behind could be a garbled one: the next one agreeing makes it a restart)
    QCOMPARE(hitTimes(hub.triggerHits()), QStringList({"5.0", "0.1"}));

    //what can be wrong
    DashTrigger bad = t;
    bad.name = "Bad";
    bad.expression = "RPM >";
    DashTrigger unbound = t;
    unbound.name = "Unbound";
    unbound.expression = "Speed > 3";
    DashTrigger off = t;
    off.name = "Off";
    off.enabled = false;
    DashTrigger missing = t;
    missing.name = "Missing";
    missing.expression = "NoSuch > 1";
    missing.inputs = {{"NoSuch", ref("ENGINE", "NoSuch")}};
    hub.setTriggers({bad, unbound, off, missing});
    QVERIFY(!hub.triggerProblem(0).isEmpty());
    QVERIFY(hub.triggerProblem(1).contains("Speed"));
    QVERIFY(hub.triggerProblem(2).isEmpty()); //off: nothing to say
    QVERIFY(hub.triggerProblem(3).contains("NoSuch"));
    frames.clear();
    hub.framesUpdated(frames, -1);
    feed(1000, 0);
    feed(5000, 100000);
    QVERIFY(hub.triggerHits().isEmpty());

    //DTC patterns
    DtcEntry e;
    e.dtc.kind = DtcDecode::Kind::Uds;
    e.dtc.code = 0x03011C;
    QVERIFY(SignalHub::dtcMatches("", e));
    QVERIFY(SignalHub::dtcMatches("P03*", e));
    QVERIFY(SignalHub::dtcMatches("p0301", e)); //the code without its failure type, any case
    QVERIFY(SignalHub::dtcMatches("P0301-1C", e));
    QVERIFY(SignalHub::dtcMatches("P04*, P03??", e));
    QVERIFY(!SignalHub::dtcMatches("U*", e));
    QVERIFY(!SignalHub::dtcMatches("P0301-2?", e));
}

void TestDashboard::testDtcEventsAndTriggers()
{
    SignalHub hub(dbc);
    DashTrigger t;
    t.name = "Misfire";
    t.onDtc = true;
    t.dtcPattern = "P03*";
    t.severity = "alarm";
    hub.setTriggers({t});
    QVERIFY(hub.dtcTracker().isActive()); //a DTC trigger keeps the tracker working
    const QVector<CommFrame> session = dtcFrames();
    for (const CommFrame &f : session)
    {
        frames << f;
        hub.framesUpdated(frames, 1);
    }
    QStringList events;
    for (const DtcEvent &e : hub.dtcTracker().events())
        events << QString("%1 %2 %3%4").arg(double(e.timeUs) / 1e6, 0, 'f', 3).arg(e.entry.dtc.text())
                      .arg(e.appeared ? "appeared" : "cleared").arg(e.firstTime ? " new" : "");
    QCOMPARE(events, QStringList({"1.000 P0301 appeared new", "1.000 P0171 appeared new", "1.101 P0301-1C appeared new",
                                  "1.101 U0123-45 appeared new", "2.000 P0301 cleared", "3.000 P0420 appeared new",
                                  "4.000 P0171 cleared"}));
    QCOMPARE(hub.triggerHits().count(), 2);
    QCOMPARE(hub.triggerHits()[0].timeUs, qint64(1000000));
    QVERIFY(hub.triggerHits()[0].detail.startsWith("P0301 from 0x7E8"));
    QVERIFY(hub.triggerHits()[1].detail.startsWith("P0301-1C from 0x7E9"));
    QCOMPARE(hub.triggerHits()[1].severity, QString("alarm"));

    //P0301 coming back: a hit, unless only new codes count
    frames << frame(0x7E8, "0443010301AAAAAA", 5000000);
    hub.framesUpdated(frames, 1);
    QCOMPARE(hub.triggerHits().count(), 3);
    QVERIFY(!hub.dtcTracker().events().last().firstTime);
    t.dtcNewOnly = true;
    hub.setTriggers({t});
    frames << frame(0x7E8, "024300AAAAAAAAAA", 6000000) << frame(0x7E8, "0443010301AAAAAA", 7000000);
    hub.framesUpdated(frames, 2);
    QCOMPARE(hub.triggerHits().count(), 3);

    //a reload rebuilds the events, and doesn't act
    hub.framesUpdated(frames, -2);
    QCOMPARE(hub.dtcTracker().events().count(), 10); //the 7, then P0301 back, gone, back
    QCOMPARE(hub.triggerHits().count(), 3);

    //no DTC triggers: the tracker rests (no widget uses it here)
    hub.setTriggers({});
    QVERIFY(!hub.dtcTracker().isActive());
}

void TestDashboard::testWindowTriggerActions()
{
    DashboardWindow window(&frames, dbc, 1);
    window.resize(900, 600);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    window.renamePage(0, "Main");
    window.addPage("Faults");
    window.setCurrentPage(0);
    auto *value = window.addValueForSignal(ref("ENGINE", "RPM"));
    QList<QPair<qint64, QString>> markers;
    window.setMarkerCallback([&](qint64 us, const QString &text) { markers.append({us, text}); });
    QList<QPair<bool, QString>> logging;
    window.setLoggingCallback([&](bool start, const QString &path) {
        logging.append({start, path});
        return true;
    });

    DashTrigger t = rpmTrigger(ref("ENGINE", "RPM"));
    t.message = "Engine speed high";
    t.severity = "alarm";
    t.sound = true;
    t.marker = true;
    t.showPage = "Faults";
    t.snapshotFile = dir.filePath("snapshot.csv");
    QFile::remove(t.snapshotFile);
    t.logging = "start";
    t.logFile = dir.filePath("fault.csv");
    window.setTriggers({t});
    QVERIFY(window.isDirty());
    QCOMPARE(window.triggers(), QList<DashTrigger>({t}));

    frames << engine(4000, 0, 0);
    window.updatedFrames(1);
    QCOMPARE(window.alertCount(), 0);
    frames << engine(14000, 0, 100000); //3500 rpm
    window.updatedFrames(1);
    QCOMPARE(window.alertCount(), 1);
    QVERIFY(window.alertText().contains("Engine speed high"));
    QVERIFY(window.alertText().contains("0.100 s"));
    QVERIFY(value->isFlashing());
    QCOMPARE(markers.count(), 1);
    QCOMPARE(markers[0].first, qint64(100000));
    QVERIFY(markers[0].second.contains("Engine speed high"));
    QCOMPARE(window.currentPage(), 1);
    QCOMPARE(logging, (QList<QPair<bool, QString>>{{true, t.logFile}}));
    QFile snapshot(t.snapshotFile);
    QVERIFY(snapshot.open(QIODevice::ReadOnly));
    const QStringList lines = QString::fromUtf8(snapshot.readAll()).split('\n', Qt::SkipEmptyParts);
    snapshot.close();
    QCOMPARE(lines.count(), 2);
    QCOMPARE(lines[0], QString("time_s,trigger,signal,value,text,unit"));
    QVERIFY(lines[1].startsWith("0.100000,High RPM,"));
    QVERIFY(lines[1].contains("ENGINE / RPM,3500,,rpm"));
    window.acknowledgeAlerts();
    QCOMPARE(window.alertCount(), 0);

    //an alert that goes by itself, and logging stopped
    t.alertSeconds = 1;
    t.marker = false;
    t.showPage.clear();
    t.snapshotFile.clear();
    t.logging = "stop";
    window.setTriggers({t});
    frames << engine(4000, 0, 200000) << engine(14000, 0, 300000);
    window.updatedFrames(2);
    QCOMPARE(window.alertCount(), 1);
    QCOMPARE(logging.last(), qMakePair(false, QString()));
    QTRY_COMPARE_WITH_TIMEOUT(window.alertCount(), 0, 3000);

    //a broken trigger is named in the status line
    DashTrigger bad = t;
    bad.name = "Broken";
    bad.expression = "RPM +";
    window.setTriggers({bad});
    QVERIFY(window.statusText().contains("Broken"));

    //saved with the dashboard
    window.setTriggers({t});
    QString path = dir.filePath("triggers.sdash");
    QString error;
    QVERIFY(window.saveFile(path, &error));
    DashboardWindow again(&frames, dbc, 1);
    QVERIFY(again.openFile(path, &error));
    QCOMPARE(again.triggers(), QList<DashTrigger>({t}));
}

void TestDashboard::testFindInLogAndDialog()
{
    for (int i = 0; i <= 100; i++)
    {
        const bool high = (i >= 10 && i <= 12) || (i >= 50 && i <= 55);
        frames << engine(quint16((high ? 4000 : 1000) * 4), 0, qint64(i) * 100000);
    }
    DashboardWindow window(&frames, dbc, 1);
    const DashTrigger t = rpmTrigger(ref("ENGINE", "RPM"));
    QCOMPARE(window.findInLog(t), QList<qint64>({1000000, 5000000}));
    QVERIFY(window.signalHub()->triggerHits().isEmpty()); //finding doesn't act

    DashTriggerDialog dialog({}, dbc, {"Main", "Faults"});
    QCOMPARE(dialog.count(), 0);
    dialog.addTrigger();
    QCOMPARE(dialog.count(), 1);
    dialog.setFormula("RPM > 3000");
    QVERIFY(dialog.statusText().contains("Uses"));
    QCOMPARE(dialog.current().inputs.count(), 1);
    QCOMPARE(dialog.current().inputs.first().ref, ref("ENGINE", "RPM"));
    dialog.setFindFunction([&](const DashTrigger &x) { return window.findInLog(x); });
    double reviewed = -1.0;
    dialog.setReviewFunction([&](double s) { reviewed = s; });
    QCOMPARE(dialog.findInLog(), 2);
    QCOMPARE(dialog.findResults(), QStringList({"1.000 s", "5.000 s"}));
    dialog.reviewResult(1);
    QCOMPARE(reviewed, 5.0);
    QVERIFY(dialog.errorText().isEmpty());

    DashTrigger c = dialog.current();
    c.alert = false;
    c.flash = false;
    dialog.setCurrent(c);
    QVERIFY(dialog.errorText().contains("does nothing"));
    c.logging = "start";
    dialog.setCurrent(c);
    QVERIFY(dialog.errorText().contains("file"));
    c.logFile = dir.filePath("log.csv");
    dialog.setCurrent(c);
    QVERIFY(dialog.errorText().isEmpty());
    dialog.setFormula("RPM +");
    QVERIFY(!dialog.statusText().contains("Uses"));
    QVERIFY(dialog.errorText().contains(c.name));
    dialog.setFormula("RPM > 4000");
    dialog.addTrigger();
    DashTrigger twin = dialog.current();
    twin.name = c.name;
    twin.onDtc = true;
    dialog.setCurrent(twin);
    QVERIFY(dialog.errorText().contains("Two"));
    dialog.removeCurrent();
    QCOMPARE(dialog.count(), 1);
    QCOMPARE(dialog.triggers().first().expression, QString("RPM > 4000"));

    //a DTC trigger over a diagnostic session
    frames = dtcFrames();
    DashboardWindow dtcWindow(&frames, dbc, 1);
    DashTrigger misfire;
    misfire.name = "Misfire";
    misfire.onDtc = true;
    misfire.dtcPattern = "P03*";
    QCOMPARE(dtcWindow.findInLog(misfire), QList<qint64>({1000000, 1101000}));
}

void TestDashboard::testEventLogWidget()
{
    DashboardWindow window(&frames, dbc, 1);
    window.resize(1000, 600);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *log = qobject_cast<EventLogWidget *>(window.addEventLog());
    QVERIFY(log);
    QCOMPARE(log->titleText(), QString("Events"));
    QVERIFY(window.signalHub()->dtcTracker().isActive());
    DashTrigger misfire;
    misfire.name = "Misfire";
    misfire.onDtc = true;
    misfire.dtcPattern = "P03*";
    misfire.severity = "alarm";
    window.setTriggers({misfire});
    for (const CommFrame &f : dtcFrames())
    {
        frames << f;
        window.updatedFrames(1);
    }
    QList<EventLogWidget::Item> items = log->items();
    QCOMPARE(items.count(), 9); //7 DTC events, 2 trigger hits
    QCOMPARE(items[0].timeUs, qint64(4000000));
    QVERIFY(items[0].text.contains("P0171") && items[0].text.contains("cleared"));
    QCOMPARE(items[0].severity, QString("cleared"));
    int hits = 0;
    for (const auto &item : items)
        if (item.severity == "alarm") hits++;
    QCOMPARE(hits, 2);

    //Properties: no signal, what to list
    DashWidgetDialog dialog(log->config(), dbc, window.signalHub(), 1, 12);
    QVERIFY(dialog.isRowShown("triggerEvents"));
    QVERIFY(dialog.isRowShown("dtcEvents"));
    QVERIFY(!dialog.isRowShown("signal"));
    QVERIFY(!dialog.isRowShown("presentOnly"));
    DashWidgetConfig cfg = log->config();
    cfg.setShowDtcEvents(false);
    window.applyConfig(log, cfg);
    QCOMPARE(log->items().count(), 2);
    cfg.setShowDtcEvents(true);
    cfg.setShowTriggerEvents(false);
    window.applyConfig(log, cfg);
    QCOMPARE(log->items().count(), 7);

    //a click shows that moment
    log->resize(800, 300);
    log->grab();
    int rowY = -1;
    for (int y = 0; y < log->height() && rowY < 0; y++)
        if (log->rowAt(QPoint(30, y)) == 2) rowY = y + 3;
    QVERIFY(rowY > 0);
    const double clicked = double(log->items()[2].timeUs) / 1e6;
    QTest::mouseClick(log, Qt::LeftButton, {}, QPoint(30, rowY));
    QVERIFY(window.isReviewing());
    QCOMPARE(window.reviewTime(), clicked);
    window.endReview();

    //the tracker rests once nothing needs it
    window.setTriggers({});
    QVERIFY(window.signalHub()->dtcTracker().isActive()); //the event log still lists DTCs
    window.removeWidget(log);
    QVERIFY(!window.signalHub()->dtcTracker().isActive());
}

void TestDashboard::testScreenshotTriggers()
{
    DashboardWindow window(&frames, dbc, 1);
    window.resize(1100, 560);
    window.renamePage(0, "Faults");
    DashWidgetConfig list;
    list.type = "dtclist";
    list.setRect(QRect(0, 0, 7, 4));
    window.addWidget(list);
    DashWidgetConfig events;
    events.type = "eventlog";
    events.setRect(QRect(7, 0, 5, 4));
    window.addWidget(events);
    DashTrigger misfire;
    misfire.name = "Misfire";
    misfire.onDtc = true;
    misfire.dtcPattern = "P03*";
    misfire.severity = "alarm";
    misfire.message = "Misfire code reported";
    DashTrigger high = rpmTrigger(ref("ENGINE", "RPM"));
    high.message = "Engine speed over 3000 rpm";
    window.setTriggers({misfire, high});
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QVector<CommFrame> session = dtcFrames();
    session << engine(4000, 3, 500000) << engine(14000, 3, 2500000);
    std::stable_sort(session.begin(), session.end(), [](const CommFrame &a, const CommFrame &b) {
        return a.timeStamp().microSeconds() < b.timeStamp().microSeconds();
    });
    for (const CommFrame &f : session)
    {
        frames << f;
        window.updatedFrames(1);
    }
    QTest::qWait(50);
    const QString shots = qEnvironmentVariable("SAVVYCAN_SCREENSHOTS");
    if (!shots.isEmpty()) window.grab().save(shots + "/dashboard-triggers.png");
}

// ---------- phase 6a: reverse-engineering widgets ----------

void TestDashboard::testMessageRefAndSettings()
{
    MessageRef none;
    QVERIFY(!none.isValid());
    QVERIFY(MessageRef::fromJson(QJsonObject()) == none);
    MessageRef a = MessageRef::of(0x1A0);
    QCOMPARE(a.idText(), QString("0x1A0"));
    QCOMPARE(a.fullName(), QString("0x1A0"));
    QCOMPARE(MessageRef::of(0x18FEF100, 1).idText(), QString("0x18FEF100"));
    QCOMPARE(MessageRef::of(0x0, 2).fullName(), QString("0x000 (bus 2)"));
    QVERIFY(MessageRef::of(0).isValid()); //0 is a real ID
    QVERIFY(MessageRef::of(0x1A0, 1) != a);
    QVERIFY(MessageRef::fromJson(MessageRef::of(0x18FEF100, 1).toJson()) == MessageRef::of(0x18FEF100, 1));
    QVERIFY(!MessageRef::fromJson(QJsonObject{{"id", 0x40000000}}).isValid()); //past 29 bits
    QVERIFY(a.matches(0x1A0, 3));
    QVERIFY(!MessageRef::of(0x1A0, 1).matches(0x1A0, 0));

    //widget settings survive the file
    DashWidgetConfig cfg;
    cfg.type = "rawmessage";
    QCOMPARE(cfg.fadeMs(), 1500);
    QVERIFY(!cfg.hexView());
    QVERIFY(!cfg.lsbFirst());
    cfg.setMessageRef(MessageRef::of(0x300, 0));
    cfg.setHexView(true);
    cfg.setFadeMs(400);
    cfg.setLsbFirst(true);
    DashWidgetConfig back = DashWidgetConfig::fromJson(cfg.toJson());
    QVERIFY(back.messageRef() == MessageRef::of(0x300, 0));
    QVERIFY(back.hexView());
    QCOMPARE(back.fadeMs(), 400);
    QVERIFY(back.lsbFirst());

    DashWidgetConfig rate;
    rate.type = "msgrate";
    QCOMPARE(rate.windowSeconds(), 10);
    QCOMPARE(rate.missingPeriods(), 3);
    QCOMPARE(rate.expectedMs(), 0);
    rate.setMissingPeriods(5);
    rate.setExpectedMs(250);
    back = DashWidgetConfig::fromJson(rate.toJson());
    QCOMPARE(back.missingPeriods(), 5);
    QCOMPARE(back.expectedMs(), 250);

    DashWidgetConfig flags;
    flags.type = "flags";
    flags.setBitLabels({"Fault", "", "Warn", "", ""}); //trailing empty labels aren't kept
    flags.setActiveLow(true);
    flags.setFlagColumns(4);
    back = DashWidgetConfig::fromJson(flags.toJson());
    QCOMPARE(back.bitLabels(), QStringList({"Fault", "", "Warn"}));
    QVERIFY(back.activeLow());
    QCOMPARE(back.flagColumns(), 4);

    //the trigger condition
    DashTrigger t;
    t.name = "ECU gone";
    t.onMissing = true;
    t.missingMessage = MessageRef::of(0x300, 1);
    t.missingPeriods = 4;
    t.missingExpectedMs = 100;
    QVERIFY(!t.onFormula());
    QCOMPARE(t.toJson().value("condition").toString(), QString("missing"));
    DashTrigger tb = DashTrigger::fromJson(t.toJson());
    QVERIFY(tb == t);
    QVERIFY(tb.onMissing && !tb.onDtc);
    QVERIFY(tb.missingMessage == MessageRef::of(0x300, 1));
    QCOMPARE(tb.missingPeriods, 4);
    QCOMPARE(tb.missingExpectedMs, 100);
    QVERIFY(tb.extra.isEmpty());
}

void TestDashboard::testHubRawMessage()
{
    SignalHub hub(dbc);
    hub.setClock([this]() { return clockMs; });
    const MessageRef any = MessageRef::of(0x300);
    const MessageRef bus1 = MessageRef::of(0x300, 1);
    hub.addMessage(any);
    hub.addMessage(bus1);
    QCOMPARE(hub.messageRefs().count(), 2);
    QCOMPARE(hub.messageTitle(any), QString("0x300")); //no DBC has it
    QVERIFY(hub.messageName(any).isEmpty());
    QCOMPARE(hub.messageTitle(MessageRef::of(0x100)), QString("ENGINE (0x100)"));
    QVERIFY(!hub.message(any).hasValue);
    QCOMPARE(hub.bitAgeMs(any, 0), qint64(-1));

    clockMs = 1000;
    frames << frame(0x300, "0000", 0);
    hub.framesUpdated(frames, 1);
    MessageState m = hub.message(any);
    QVERIFY(m.hasValue);
    QCOMPARE(m.payload, QByteArray::fromHex("0000"));
    QVERIFY(m.previous.isEmpty());
    QCOMPARE(m.frames, quint64(1));
    QCOMPARE(m.bus, 0);
    QCOMPARE(hub.bitAgeMs(any, 0), qint64(-1)); //nothing to compare the first frame with
    QVERIFY(!hub.message(bus1).hasValue);       //a frame from bus 0

    clockMs = 1100;
    frames << frame(0x300, "0100", 100000);
    hub.framesUpdated(frames, 1);
    clockMs = 1200;
    frames << frame(0x300, "0180", 200000) << frame(0x300, "AA", 210000, 1); //and one on bus 1
    hub.framesUpdated(frames, 2);
    m = hub.message(any);
    QCOMPARE(m.payload, QByteArray::fromHex("AA"));
    QCOMPARE(m.previous, QByteArray::fromHex("0180"));
    QCOMPARE(m.frames, quint64(4));
    QCOMPARE(m.bus, 1);
    QCOMPARE(hub.message(bus1).frames, quint64(1));

    //live: by the hub clock since the change
    clockMs = 1500;
    MessageRef only0 = MessageRef::of(0x300, 0);
    hub.addMessage(only0);
    frames.clear();
    hub.framesUpdated(frames, -1);
    QVERIFY(!hub.message(any).hasValue);
    clockMs = 2000;
    for (auto [hex, us] : QList<QPair<QByteArray, qint64>>{{"0000", 0}, {"0100", 100000}, {"0180", 200000}})
    {
        frames << frame(0x300, hex, us);
        hub.framesUpdated(frames, 1);
        clockMs += 100;
    }
    clockMs = 2600;
    QCOMPARE(hub.bitAgeMs(only0, 0), qint64(500));  //byte 0 bit 0 changed with the second frame (clock 2100)
    QCOMPARE(hub.bitAgeMs(only0, 15), qint64(400)); //byte 1 bit 7 with the third (2200)
    QCOMPARE(hub.bitAgeMs(only0, 1), qint64(-1));
    QCOMPARE(hub.bitAgeMs(only0, 99), qint64(-1));
    //a frame with fewer bytes: the bits that went count as changed if they were set
    frames << frame(0x300, "01", 300000);
    hub.framesUpdated(frames, 1);
    QCOMPARE(hub.bitAgeMs(only0, 15), qint64(0));
    QCOMPARE(hub.bitAgeMs(only0, 0), qint64(500));

    //counted like signals
    hub.removeMessage(only0);
    QVERIFY(!hub.messageRefs().contains(only0));
    hub.removeMessage(any);
    QVERIFY(!hub.messageRefs().contains(any));
    QVERIFY(hub.messageRefs().contains(bus1));
}

void TestDashboard::testHubMessageRate()
{
    SignalHub hub(dbc);
    hub.setClock([this]() { return clockMs; });
    const MessageRef ref300 = MessageRef::of(0x300);
    hub.addMessage(ref300, 10000);
    QCOMPARE(hub.messageRate(ref300, 10000).frames, 0);
    for (int i = 0; i <= 10; i++) frames << frame(0x300, "00", i * 100000);
    hub.framesUpdated(frames, int(frames.count()));
    MessageRate r = hub.messageRate(ref300, 10000);
    QCOMPARE(r.frames, 11);
    QCOMPARE(r.perSecond, 10.0);
    QCOMPARE(r.periodMs, 100.0);
    QCOMPARE(r.jitterMs, 0.0);
    QCOMPARE(r.longestGapMs, 100.0);
    QCOMPARE(hub.message(ref300).periodUs, 100000.0);
    QVERIFY(!hub.isMessageMissing(ref300, 3));
    //half a second: frames 0.5 to 1.0
    QCOMPARE(hub.messageRate(ref300, 500).frames, 6);

    //the bus carries on without it
    frames << frame(0x100, "00", 1500000);
    hub.framesUpdated(frames, 1);
    r = hub.messageRate(ref300, 10000);
    QCOMPARE(r.longestGapMs, 500.0); //the time since its last frame
    QCOMPARE(r.perSecond, 10.0 / 1.5);
    QCOMPARE(hub.messageGapUs(ref300), qint64(500000));
    QVERIFY(hub.isMessageMissing(ref300, 3));       //over 3 periods of 100 ms
    QVERIFY(!hub.isMessageMissing(ref300, 6));
    QVERIFY(!hub.isMessageMissing(ref300, 3, 200)); //600 ms when it's expected every 200
    QVERIFY(hub.isMessageMissing(ref300, 2, 200));

    //jitter: gaps of 80 and 120 ms
    frames.clear();
    hub.framesUpdated(frames, -1);
    qint64 us = 0;
    for (int i = 0; i < 9; i++)
    {
        frames << frame(0x300, "00", us);
        us += i % 2 ? 120000 : 80000;
    }
    hub.framesUpdated(frames, int(frames.count()));
    r = hub.messageRate(ref300, 10000);
    QCOMPARE(r.frames, 9);
    QVERIFY(std::abs(r.periodMs - 100.0) < 1e-9);
    QVERIFY(std::abs(r.jitterMs - 20.0) < 1e-6);
    QCOMPARE(r.longestGapMs, 120.0);

    //only the time kept: a window shorter than what was asked for is fine, longer is cut to it
    frames.clear();
    hub.framesUpdated(frames, -1);
    for (int i = 0; i <= 200; i++) frames << frame(0x300, "00", i * 100000); //20 s
    hub.framesUpdated(frames, int(frames.count()));
    QCOMPARE(hub.messageRate(ref300, 10000).frames, 101);
    QCOMPARE(hub.messageRate(ref300, 10000).perSecond, 10.1);
}

void TestDashboard::testHubMessageReloadAndReview()
{
    //a capture with a counter in byte 0 and a flag in byte 1 that goes on half way, on two buses
    QVector<CommFrame> log;
    for (int i = 0; i < 40; i++)
    {
        QByteArray data(2, 0);
        data[0] = char(i);
        data[1] = char(i >= 20 ? 0x04 : 0x00);
        CommFrame f = frame(0x300, data.toHex(), qint64(i) * 50000);
        log << f;
        if (i % 4 == 0) log << frame(0x100, "0000", qint64(i) * 50000 + 10, 1);
    }
    const MessageRef ref300 = MessageRef::of(0x300);

    SignalHub live(dbc);
    live.addMessage(ref300);
    for (int i = 0; i < log.count(); i++)
    {
        frames << log[i];
        live.framesUpdated(frames, 1);
    }
    SignalHub loaded(dbc);
    loaded.addMessage(ref300);
    loaded.reloadFromFrames(log);
    const MessageState a = live.message(ref300), b = loaded.message(ref300);
    QCOMPARE(b.payload, a.payload);
    QCOMPARE(b.previous, a.previous);
    QCOMPARE(b.frames, a.frames);
    QCOMPARE(b.frameTimeUs, a.frameTimeUs);
    QCOMPARE(b.periodUs, a.periodUs);
    const MessageRate ra = live.messageRate(ref300, 10000), rb = loaded.messageRate(ref300, 10000);
    QCOMPARE(rb.frames, ra.frames);
    QCOMPARE(rb.perSecond, ra.perSecond);
    QCOMPARE(rb.periodMs, ra.periodMs);
    QCOMPARE(rb.longestGapMs, ra.longestGapMs);
    //a loaded log: change times by frame time before the newest frame (1.95 s)
    QCOMPARE(loaded.bitAgeMs(ref300, 0), qint64(0));    //the counter's low bit changes every frame
    QCOMPARE(loaded.bitAgeMs(ref300, 10), qint64(950)); //the flag went on at 1.0 s
    QCOMPARE(loaded.bitAgeMs(ref300, 15), qint64(-1));

    //review: as it was at 0.5 s
    loaded.reviewFrames(log, 500000);
    QVERIFY(loaded.isReviewing());
    const MessageState c = loaded.message(ref300);
    QCOMPARE(c.payload, QByteArray::fromHex("0a00"));
    QCOMPARE(c.frames, quint64(11));
    QCOMPARE(loaded.messageRate(ref300, 10000).frames, 11);
    QCOMPARE(loaded.bitAgeMs(ref300, 10), qint64(-1)); //not on yet
    QCOMPARE(loaded.bitAgeMs(ref300, 1), qint64(0));   //9 -> 10 at 0.5 s
    loaded.reviewFrames(log, 1200000);
    QCOMPARE(loaded.bitAgeMs(ref300, 10), qint64(200));

    //playback starting again: rate and change times start again, the payload stays
    SignalHub again(dbc);
    again.addMessage(ref300);
    frames.clear();
    for (const CommFrame &f : log) frames << f;
    again.framesUpdated(frames, int(frames.count()));
    frames << frame(0x300, "0000", 0);
    again.framesUpdated(frames, 1);
    QCOMPARE(again.messageRate(ref300, 10000).frames, 40); //the log's: one frame far behind is held until the next says what it is
    frames << frame(0x300, "0000", 50000); //the next agrees: a playback started again, from the first of the two
    again.framesUpdated(frames, 1);
    QCOMPARE(again.messageRate(ref300, 10000).frames, 2);
    QCOMPARE(again.message(ref300).previous, QByteArray::fromHex("0000"));
    QCOMPARE(again.bitAgeMs(ref300, 3), qint64(-1)); //changed before the jump (7 -> 8), not at it (0x27 -> 0)
    //and a reload of that list gives the same
    SignalHub reloaded(dbc);
    reloaded.addMessage(ref300);
    reloaded.reloadFromFrames(frames);
    QCOMPARE(reloaded.messageRate(ref300, 10000).frames, 2);
    QCOMPARE(reloaded.message(ref300).previous, QByteArray::fromHex("0000"));
}

void TestDashboard::testHubMessageLayout()
{
    //Intel counts up from the start bit; Motorola down from it, through each byte into the next
    QCOMPARE(SignalHub::signalBits(0, 4, true), QVector<int>({3, 2, 1, 0}));
    QCOMPARE(SignalHub::signalBits(7, 16, false),
             QVector<int>({7, 6, 5, 4, 3, 2, 1, 0, 15, 14, 13, 12, 11, 10, 9, 8}));
    QCOMPARE(SignalHub::signalBits(3, 6, false), QVector<int>({3, 2, 1, 0, 15, 14}));

    SignalHub hub(dbc);
    const MessageRef engineMsg = MessageRef::of(0x100);
    QList<MessageLayoutSignal> layout = hub.messageLayout(engineMsg);
    QStringList names;
    for (const MessageLayoutSignal &s : layout) names << s.name;
    QCOMPARE(names, QStringList({"RPM", "Gear", "Coolant", "Torque"})); //by where they start
    QCOMPARE(layout[0].bits.size(), 16);
    QCOMPARE(layout[1].bits, QVector<int>({23, 22, 21, 20, 19, 18, 17, 16}));
    //the DBC's bus decides: a file on bus 0 doesn't describe bus 1
    QCOMPARE(hub.messageLayout(MessageRef::of(0x100, 1)).size(), 4); //on any bus so far
    dbc->getFileByIdx(0)->setAssocBus(0);
    QVERIFY(hub.messageLayout(MessageRef::of(0x100, 1)).isEmpty());
    QCOMPARE(hub.messageLayout(MessageRef::of(0x100, 0)).size(), 4);
    QVERIFY(hub.messageLayout(MessageRef::of(0x300)).isEmpty());

    //multiplexed signals: only those the latest frame carries
    const MessageRef muxed = MessageRef::of(0x200);
    hub.addMessage(muxed);
    names.clear();
    for (const MessageLayoutSignal &s : hub.messageLayout(muxed)) names << s.name;
    QCOMPARE(names, QStringList({"Mux"}));
    frames << frame(0x200, "0207", 0);
    hub.framesUpdated(frames, 1);
    names.clear();
    for (const MessageLayoutSignal &s : hub.messageLayout(muxed)) names << s.name;
    QCOMPARE(names, QStringList({"Mux", "SigB"}));
}

void TestDashboard::testHubMissingTrigger()
{
    SignalHub hub(dbc);
    DashTrigger t;
    t.name = "BMS gone";
    t.onMissing = true;
    t.missingPeriods = 3;
    hub.setTriggers({t});
    QCOMPARE(hub.triggerProblem(0), QString("no message chosen"));
    t.missingMessage = MessageRef::of(0x300);
    hub.setTriggers({t});
    QVERIFY(hub.triggerProblem(0).isEmpty());
    QVERIFY(hub.messageRefs().contains(t.missingMessage)); //followed for the trigger

    auto feed = [&](quint32 id, qint64 ms) {
        frames << frame(id, "00", ms * 1000);
        hub.framesUpdated(frames, 1);
    };
    for (qint64 ms : {0, 100, 200}) feed(0x300, ms);
    feed(0x100, 250);
    feed(0x100, 400);
    QVERIFY(hub.triggerHits().isEmpty()); //200 ms without it: under three periods
    feed(0x100, 600);
    QCOMPARE(hitTimes(hub.triggerHits()), QStringList({"0.6"}));
    QVERIFY(hub.triggerHits().first().detail.contains("0x300"));
    QVERIFY(hub.triggerHits().first().detail.contains("400 ms"));
    QVERIFY(hub.triggerHits().first().detail.contains("period 100 ms"));
    feed(0x100, 700);
    QCOMPARE(hub.triggerHits().count(), 1); //once while it stays away
    feed(0x300, 800);                       //back, so the average period is now 267 ms
    feed(0x100, 1000);
    QCOMPARE(hub.triggerHits().count(), 1);
    feed(0x100, 1900);
    QCOMPARE(hitTimes(hub.triggerHits()), QStringList({"0.6", "1.9"}));

    //an expected period instead of the average seen
    t.missingExpectedMs = 1000;
    hub.setTriggers({t});
    frames.clear();
    hub.framesUpdated(frames, -1);
    for (qint64 ms : {0, 100, 200}) feed(0x300, ms);
    feed(0x100, 2000);
    QVERIFY(hub.triggerHits().isEmpty());
    feed(0x100, 3300);
    QCOMPARE(hitTimes(hub.triggerHits()), QStringList({"3.3"}));

    //nothing on a reload; editing the triggers keeps what the message has seen
    hub.reloadFromFrames(frames);
    QCOMPARE(hub.triggerHits().count(), 1);
    const quint64 seen = hub.message(t.missingMessage).frames;
    t.missingPeriods = 5;
    hub.setTriggers({t});
    QCOMPARE(hub.message(t.missingMessage).frames, seen);
    hub.setTriggers({});
    QVERIFY(!hub.messageRefs().contains(t.missingMessage));
}

void TestDashboard::testRawMessageWidget()
{
    SignalHub hub(dbc);
    hub.setClock([this]() { return clockMs; });
    DashWidgetConfig cfg;
    cfg.type = "rawmessage";
    cfg.setMessageRef(MessageRef::of(0x100));
    cfg.setFadeMs(1000);
    std::unique_ptr<DashWidget> w(DashWidget::create(cfg, &hub));
    auto *raw = qobject_cast<RawMessageWidget *>(w.get());
    QVERIFY(raw);
    QVERIFY(raw->usesMessage());
    QVERIFY(hub.messageRefs().contains(MessageRef::of(0x100)));
    QCOMPARE(raw->titleText(), QString("ENGINE (0x100)"));
    QCOMPARE(RawMessageWidget::bitCell(0, false), QPoint(7, 0));
    QCOMPARE(RawMessageWidget::bitCell(15, false), QPoint(0, 1));
    QCOMPARE(RawMessageWidget::bitCell(9, true), QPoint(1, 1));

    clockMs = 1000;
    frames << engine(4000, 3, 0);
    hub.framesUpdated(frames, 1);
    clockMs = 1100;
    frames << engine(4000, 2, 100000); //gear 3 -> 2: bit 16 goes off, bit 17 stays on
    hub.framesUpdated(frames, 1);
    clockMs = 1600;
    QCOMPARE(raw->bitGlow(16), 0.5);
    QCOMPARE(raw->bitGlow(17), 0.0);
    QVERIFY(raw->advanceAnimation(33));
    clockMs = 2200;
    QCOMPARE(raw->bitGlow(16), 0.0);
    QVERIFY(raw->advanceAnimation(33));  //one more to paint it dark
    QVERIFY(!raw->advanceAnimation(33));

    for (bool hex : {false, true})
    {
        for (bool lsb : {false, true})
        {
            DashWidgetConfig c = cfg;
            c.setHexView(hex);
            c.setLsbFirst(lsb);
            w->setConfig(c);
            for (QSize size : {QSize(420, 300), QSize(160, 90), QSize(30, 30), QSize(1, 1)})
            {
                w->resize(size);
                QVERIFY(!w->grab().isNull());
            }
        }
    }
    //bits view: the grid, as painted
    DashWidgetConfig c = cfg;
    c.setHexView(false);
    w->setConfig(c);
    w->resize(420, 300);
    w->grab();
    QCOMPARE(raw->bitAt(QPoint(-5, -5)), -1);
    int found = 0;
    for (int y = 0; y < 300; y += 3)
        for (int x = 0; x < 420; x += 3) found = std::max(found, raw->bitAt(QPoint(x, y)) + 1);
    QCOMPARE(found, 64); //all eight bytes' bits are somewhere in the grid

    //a CAN FD frame: 64 bytes
    clockMs = 3000;
    frames << frame(0x100, QByteArray(128, 'f'), 200000);
    hub.framesUpdated(frames, 1);
    w->resize(420, 600);
    QVERIFY(!w->grab().isNull());
    QCOMPARE(hub.message(MessageRef::of(0x100)).payload.size(), 64);

    //a message no DBC has, and none chosen
    DashWidgetConfig unknown;
    unknown.type = "rawmessage";
    unknown.setMessageRef(MessageRef::of(0x7DF, 1));
    std::unique_ptr<DashWidget> u(DashWidget::create(unknown, &hub));
    QCOMPARE(u->titleText(), QString("0x7DF (bus 1)"));
    QVERIFY(!u->grab().isNull());
    DashWidgetConfig empty;
    empty.type = "rawmessage";
    std::unique_ptr<DashWidget> e(DashWidget::create(empty, &hub));
    QCOMPARE(e->titleText(), QString("No message chosen"));
    QVERIFY(!e->grab().isNull());

    //deleting it takes the message out of the hub
    w.reset();
    QVERIFY(!hub.messageRefs().contains(MessageRef::of(0x100)));
}

void TestDashboard::testMessageRateWidget()
{
    SignalHub hub(dbc);
    hub.setClock([this]() { return clockMs; });
    DashWidgetConfig cfg;
    cfg.type = "msgrate";
    cfg.setMessageRef(MessageRef::of(0x300));
    cfg.setWindowSeconds(5);
    std::unique_ptr<DashWidget> w(DashWidget::create(cfg, &hub));
    auto *rate = qobject_cast<MessageRateWidget *>(w.get());
    QVERIFY(rate);
    QCOMPARE(rate->periodText(0), QString("—"));
    QCOMPARE(rate->periodText(20.24), QString("20.2 ms"));
    QCOMPARE(rate->periodText(250), QString("250 ms"));
    QCOMPARE(rate->periodText(1250), QString("1.25 s"));
    w->resize(240, 220);
    QVERIFY(!w->grab().isNull()); //no frames yet
    for (int i = 0; i <= 50; i++) frames << frame(0x300, "00", i * 20000);
    hub.framesUpdated(frames, int(frames.count()));
    QCOMPARE(rate->rate().perSecond, 50.0);
    QCOMPARE(rate->rate().periodMs, 20.0);
    {
        //the figure is drawn, not a dash: the widget has a message, not a signal
        QImage before = w->grab().toImage();
        frames.clear();
        hub.framesUpdated(frames, -1);
        QVERIFY(w->grab().toImage() != before);
        for (int i = 0; i <= 50; i++) frames << frame(0x300, "00", i * 20000);
        hub.framesUpdated(frames, int(frames.count()));
    }
    QVERIFY(!rate->isMessageMissing());
    QVERIFY(!w->grab().isNull());
    frames << frame(0x100, "00", 1100000);
    hub.framesUpdated(frames, 1);
    QVERIFY(rate->isMessageMissing());
    for (QSize size : {QSize(240, 220), QSize(120, 60), QSize(30, 30), QSize(1, 1)})
    {
        w->resize(size);
        QVERIFY(!w->grab().isNull());
    }
    //stale by the hub clock when nothing at all comes
    clockMs = 10000;
    QVERIFY(w->isStale());
    QVERIFY(!rate->titleText().isEmpty());
}

void TestDashboard::testBitFlagsWidget()
{
    SignalHub hub(dbc);
    DashWidgetConfig cfg;
    cfg.type = "flags";
    cfg.signalRefs.append(ref("ENGINE", "Gear")); //8 bits, with a value table
    std::unique_ptr<DashWidget> w(DashWidget::create(cfg, &hub));
    auto *flags = qobject_cast<BitFlagsWidget *>(w.get());
    QVERIFY(flags);
    QVERIFY(flags->showsBits());
    QList<BitFlagsWidget::Flag> list = flags->flags();
    QCOMPARE(list.size(), 8);
    QCOMPARE(list[0].label, QString("Reverse")); //value 1 in the value table
    QCOMPARE(list[1].label, QString("Neutral")); //value 2
    QCOMPARE(list[2].label, QString("Bit 2"));
    QVERIFY(!list[0].known);
    frames << engine(0, 3, 0);
    hub.framesUpdated(frames, 1);
    list = flags->flags();
    QVERIFY(list[0].known);
    QVERIFY(list[0].lit && list[1].lit && !list[2].lit);

    //typed labels, active low
    cfg.setBitLabels({"", "N", "Two"});
    cfg.setActiveLow(true);
    w->setConfig(cfg);
    list = flags->flags();
    QCOMPARE(list[0].label, QString("Reverse"));
    QCOMPARE(list[1].label, QString("N"));
    QCOMPARE(list[2].label, QString("Two"));
    QVERIFY(!list[0].lit && !list[1].lit && list[2].lit);

    //several signals: one lamp each, lit when not 0
    cfg.signalRefs = {ref("ENGINE", "Gear"), ref("ENGINE", "RPM"), ref("ENGINE", "Nope")};
    cfg.setActiveLow(false);
    cfg.setBitLabels({"In gear"});
    w->setConfig(cfg);
    frames << engine(0, 3, 100000); //RPM joined after the last frame
    hub.framesUpdated(frames, 1);
    QVERIFY(!flags->showsBits());
    list = flags->flags();
    QCOMPARE(list.size(), 3);
    QCOMPARE(list[0].label, QString("In gear"));
    QCOMPARE(list[1].label, QString("RPM"));
    QVERIFY(list[0].lit);
    QVERIFY(!list[1].lit && list[1].known); //0 rpm
    QVERIFY(!list[2].known);                //not in the DBC

    //lamps per row: fitted to the shape, or as set
    QCOMPARE(flags->columnsFor(8, QSize(800, 40)), 8);
    QCOMPARE(flags->columnsFor(8, QSize(100, 400)), 1);
    cfg.setFlagColumns(3);
    w->setConfig(cfg);
    QCOMPARE(flags->columnsFor(8, QSize(400, 50)), 3);
    for (QSize size : {QSize(300, 120), QSize(80, 300), QSize(30, 30), QSize(1, 1)})
    {
        w->resize(size);
        QVERIFY(!w->grab().isNull());
    }
}

void TestDashboard::testDialogsForMessages()
{
    //the message picker: DBC messages and those seen, or a typed ID
    quint32 id = 0;
    QVERIFY(MessagePickerDialog::parseId("1a0", &id));
    QCOMPARE(id, quint32(0x1A0));
    QVERIFY(MessagePickerDialog::parseId(" 0x18FEF100 ", &id));
    QCOMPARE(id, quint32(0x18FEF100));
    QVERIFY(!MessagePickerDialog::parseId("", &id));
    QVERIFY(!MessagePickerDialog::parseId("xyz", &id));
    QVERIFY(!MessagePickerDialog::parseId("20000000", &id));
    MessagePickerDialog picker(dbc, {MessageRef::of(0x300, 1), MessageRef::of(0x100, 0)}, 2);
    QCOMPARE(picker.count(), 3); //ENGINE and MUXED from the DBC, 0x300 seen
    picker.setFilterText("eng");
    QCOMPARE(picker.visibleCount(), 1);
    picker.setFilterText("300");
    QCOMPARE(picker.visibleCount(), 1);
    picker.setFilterText(QString());
    QVERIFY(!picker.selected().isValid());
    picker.setCurrent(MessageRef::of(0x300, 1));
    QVERIFY(picker.selected() == MessageRef::of(0x300, 1));
    picker.idEdit()->setText("7df");
    QVERIFY(picker.selected() == MessageRef::of(0x7DF, 1));

    //Properties: a message instead of a signal, and each type's own settings
    DashWidgetConfig cfg;
    cfg.type = "rawmessage";
    cfg.setMessageRef(MessageRef::of(0x300, 1));
    DashWidgetDialog dialog(cfg, dbc, nullptr, 2, 12);
    QVERIFY(dialog.isRowShown("message"));
    QVERIFY(!dialog.isRowShown("signal"));
    QVERIFY(dialog.isRowShown("view"));
    QVERIFY(dialog.isRowShown("fade"));
    QVERIFY(dialog.isRowShown("bitOrder"));
    QVERIFY(!dialog.isRowShown("zones"));
    QVERIFY(!dialog.isRowShown("missingPeriods"));
    QVERIFY(dialog.currentMessage() == MessageRef::of(0x300, 1));
    DashWidgetConfig out = dialog.config();
    QVERIFY(out.messageRef() == MessageRef::of(0x300, 1));
    QVERIFY(out.signalRefs.isEmpty());
    QCOMPARE(out.fadeMs(), 1500);
    dialog.setMessage(MessageRef::of(0x7DF));
    QVERIFY(dialog.config().messageRef() == MessageRef::of(0x7DF, -1));

    dialog.setType("msgrate");
    QVERIFY(dialog.isRowShown("missingPeriods"));
    QVERIFY(dialog.isRowShown("expectedMs"));
    QVERIFY(dialog.isRowShown("seconds"));
    QVERIFY(!dialog.isRowShown("view"));
    out = dialog.config();
    QCOMPARE(out.type, QString("msgrate"));
    QCOMPARE(out.windowSeconds(), 10);
    QCOMPARE(out.missingPeriods(), 3);

    DashWidgetConfig fc;
    fc.type = "flags";
    fc.signalRefs.append(ref("ENGINE", "Gear"));
    fc.setBitLabels({"A", "", "C"});
    fc.setActiveLow(true);
    DashWidgetDialog flagsDialog(fc, dbc, nullptr, 1, 12);
    QVERIFY(flagsDialog.isRowShown("signals"));
    QVERIFY(flagsDialog.isRowShown("labels"));
    QVERIFY(flagsDialog.isRowShown("activeLow"));
    QVERIFY(flagsDialog.isRowShown("columns"));
    QVERIFY(flagsDialog.isRowShown("lit"));
    QVERIFY(!flagsDialog.isRowShown("message"));
    out = flagsDialog.config();
    QCOMPARE(out.signalRefs.size(), 1);
    QCOMPARE(out.bitLabels(), QStringList({"A", "", "C"}));
    QVERIFY(out.activeLow());

    //Triggers: the message-missing condition
    DashTriggerDialog triggers({}, dbc, {});
    triggers.setMessageSources({MessageRef::of(0x300, 2)}, 1);
    triggers.addTrigger();
    triggers.setMissingMessage(MessageRef::of(0x300, 2), 4, 250);
    DashTrigger t = triggers.current();
    QVERIFY(t.onMissing);
    QVERIFY(t.missingMessage == MessageRef::of(0x300, 2));
    QCOMPARE(t.missingPeriods, 4);
    QCOMPARE(t.missingExpectedMs, 250);
    QVERIFY(triggers.errorText().isEmpty());
    QVERIFY(triggers.statusText().contains("0x300 (bus 2)"));
    QCOMPARE(triggers.triggers().first().toJson().value("condition").toString(), QString("missing"));
    triggers.setMissingMessage(MessageRef(), 4, 250);
    QVERIFY(triggers.errorText().contains("choose the message"));
    //and it comes back as it was
    DashTriggerDialog reopened({t}, dbc, {});
    QVERIFY(reopened.current() == t);
}

void TestDashboard::testWindowMessageWidgets()
{
    DashboardWindow window(&frames, dbc, 1);
    window.resize(900, 600);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    DashWidget *raw = window.addWidgetForMessage("rawmessage", MessageRef::of(0x300));
    QVERIFY(qobject_cast<RawMessageWidget *>(raw));
    QCOMPARE(raw->config().rect(), QRect(0, 0, 6, 4));
    DashWidget *rate = window.addWidgetForMessage("msgrate", MessageRef::of(0x300));
    QVERIFY(qobject_cast<MessageRateWidget *>(rate));
    QCOMPARE(window.signalHub()->messageRefs(), QList<MessageRef>({MessageRef::of(0x300)}));

    for (int i = 0; i < 5; i++)
    {
        frames << frame(0x300, QByteArray::number(i, 16).rightJustified(2, '0'), i * 100000);
        window.updatedFrames(1);
    }
    QCOMPARE(window.signalHub()->message(MessageRef::of(0x300)).frames, quint64(5));
    QCOMPARE(window.seenMessages(), QList<MessageRef>({MessageRef::of(0x300, 0)}));

    //a missing trigger flashes the widgets showing the message
    DashTrigger t;
    t.name = "Gone";
    t.onMissing = true;
    t.missingMessage = MessageRef::of(0x300, 0);
    window.setTriggers({t});
    QVERIFY(!rate->isFlashing());
    frames << frame(0x100, "00", 1000000);
    window.updatedFrames(1);
    QCOMPARE(window.alertCount(), 1);
    QVERIFY(rate->isFlashing());
    QVERIFY(raw->isFlashing());
    QCOMPARE(window.findInLog(t), QList<qint64>({1000000}));

    //saved and reopened
    QString path = dir.filePath("re.sdash");
    QString error;
    QVERIFY(window.saveFile(path, &error));
    DashboardWindow reopened(&frames, dbc, 1);
    QCOMPARE(reopened.canvas()->dashWidgets().count(), 2);
    QVERIFY(reopened.canvas()->dashWidgets()[0]->messageRef() == MessageRef::of(0x300));
    QVERIFY(qobject_cast<MessageRateWidget *>(reopened.canvas()->dashWidgets()[1]));
    QCOMPARE(reopened.triggers().first().missingMessage, MessageRef::of(0x300, 0));

    //removing them takes the message out of the hub (the trigger still follows its own)
    window.setTriggers({});
    window.removeWidget(raw);
    window.removeWidget(rate);
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QVERIFY(window.signalHub()->messageRefs().isEmpty());
}

void TestDashboard::testScreenshotRe()
{
    DashboardWindow window(&frames, dbc, 1);
    window.resize(1100, 560);
    window.renamePage(0, "Reverse engineering");
    DashWidgetConfig bits;
    bits.type = "rawmessage";
    bits.setMessageRef(MessageRef::of(0x100));
    bits.setFadeMs(10000);
    bits.setRect(QRect(0, 0, 5, 5));
    window.addWidget(bits);
    DashWidgetConfig hex;
    hex.type = "rawmessage";
    hex.setMessageRef(MessageRef::of(0x3A1));
    hex.setHexView(true);
    hex.setFadeMs(10000);
    hex.setRect(QRect(5, 0, 4, 2));
    window.addWidget(hex);
    DashWidgetConfig rate;
    rate.type = "msgrate";
    rate.setMessageRef(MessageRef::of(0x100));
    rate.setRect(QRect(9, 0, 3, 3));
    window.addWidget(rate);
    DashWidgetConfig missing = rate;
    missing.setMessageRef(MessageRef::of(0x3A1));
    missing.setRect(QRect(9, 3, 3, 2));
    window.addWidget(missing);
    DashWidgetConfig flags;
    flags.type = "flags";
    flags.signalRefs.append(ref("ENGINE", "Gear"));
    flags.setBitLabels({"", "", "Brake", "Door", "Belt", "ABS", "Lights", "Horn"});
    flags.setRect(QRect(5, 2, 4, 3));
    window.addWidget(flags);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    for (int i = 0; i < 100; i++)
    {
        frames << engine(quint16(3000 + i * 40), quint8(i < 90 ? 1 : 0x2D), i * 20000);
        if (i < 40) frames << frame(0x3A1, i < 30 ? "11223344" : "11A23345", i * 20000 + 5);
        window.updatedFrames(i < 40 ? 2 : 1);
    }
    QTest::qWait(50);
    const QString shots = qEnvironmentVariable("SAVVYCAN_SCREENSHOTS");
    if (!shots.isEmpty()) window.grab().save(shots + "/dashboard-re.png");
}

// ---------- phase 6b: analysis widgets ----------

//24 cells over six messages, each message listing its cells backwards, and a message of temperatures and a state
static QString cellsDbc()
{
    QString text = "VERSION \"\"\n\nBU_: BMS\n\n";
    for (int k = 0; k < 6; k++)
    {
        text += QString("BO_ %1 BMS_CELLS_%2: 8 BMS\n").arg(0x600 + k).arg(k);
        for (int j = 0; j < 4; j++)
            text += QString(" SG_ Cell_V_%1 : %2|16@1+ (0.001,0) [0|5] \"V\" Vector__XXX\n").arg(4 * k + 4 - j).arg(16 * j);
        text += "\n";
    }
    text += "BO_ 1552 BMS_TEMPS: 8 BMS\n"
            " SG_ Temp1 : 0|8@1+ (1,-40) [-40|215] \"degC\" Vector__XXX\n"
            " SG_ Temp2 : 8|8@1+ (1,-40) [-40|215] \"degC\" Vector__XXX\n"
            " SG_ Status : 16|8@1+ (1,0) [0|3] \"\" Vector__XXX\n\n"
            "VAL_ 1552 Status 0 \"Idle\" 1 \"Charging\" 2 \"Driving\" 3 \"Fault\" ;\n";
    return text;
}

static QString loadCellsDbc(DBCHandler *dbc, const QTemporaryDir &dir)
{
    const QString path = dir.filePath("cells_test.dbc");
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) return QString();
    file.write(cellsDbc().toUtf8());
    file.close();
    DBCFile *loaded = dbc->loadDBCFile(path);
    return loaded ? loaded->getFilename() : QString();
}

static int cellMv(int n)
{
    return n == 17 ? 3240 : n == 8 ? 3350 : 3290 + (n * 7) % 20;
}

//every cell's voltage and the temperatures, at one moment
static QVector<CommFrame> cellFrames(qint64 us, int status = 1)
{
    QVector<CommFrame> list;
    for (int k = 0; k < 6; k++)
    {
        QByteArray data(8, 0);
        for (int j = 0; j < 4; j++)
        {
            const int mv = cellMv(4 * k + 4 - j);
            data[2 * j] = char(mv & 0xFF);
            data[2 * j + 1] = char(mv >> 8);
        }
        CommFrame f;
        f.setFrameId(quint32(0x600 + k));
        f.setPayload(data);
        f.setTimeStamp(CommFrame::TimeStamp::fromMicroSeconds(us + k));
        list << f;
    }
    QByteArray temps(8, 0);
    temps[0] = char(65); //25 degC
    temps[1] = char(68); //28 degC
    temps[2] = char(status);
    CommFrame f;
    f.setFrameId(0x610);
    f.setPayload(temps);
    f.setTimeStamp(CommFrame::TimeStamp::fromMicroSeconds(us + 6));
    list << f;
    return list;
}

//gear 0 (Park) for 2 s, 3 (Drive) to 5 s, then 1 (Reverse) to 8 s, every half second
static QVector<CommFrame> gearFrames()
{
    QVector<CommFrame> list;
    for (int i = 0; i <= 16; i++)
    {
        const double t = i * 0.5;
        QByteArray data(8, 0);
        data[2] = char(t < 2.0 ? 0 : t < 5.0 ? 3 : 1);
        data[3] = char(130); //90 degC
        CommFrame f;
        f.setFrameId(256);
        f.setPayload(data);
        f.setTimeStamp(CommFrame::TimeStamp::fromMicroSeconds(qint64(i) * 500000));
        list << f;
    }
    return list;
}

void TestDashboard::testMatchSignals()
{
    QVERIFY(naturalLess("Cell2", "Cell10"));
    QVERIFY(!naturalLess("Cell10", "Cell2"));
    QVERIFY(naturalLess("a", "B"));
    QVERIFY(!naturalLess("Cell_1", "Cell_1"));
    QVERIFY(naturalLess("Cell_1", "Cell_1a"));
    QCOMPARE(nameNumber("Cell_V_12"), 12);
    QCOMPARE(nameNumber("T2_Cell_7"), 7);
    QCOMPARE(nameNumber("RPM"), -1);

    const QString cells = loadCellsDbc(dbc, dir);
    QVERIFY(!cells.isEmpty());
    QList<SignalRef> found = matchSignals("Cell_V_*", dbc);
    QCOMPARE(found.size(), 24);
    for (int i = 0; i < found.size(); i++) QCOMPARE(found[i].signal, QString("Cell_V_%1").arg(i + 1)); //by number
    QCOMPARE(found.first().file, cells);
    QCOMPARE(found.first().message, QString("BMS_CELLS_0"));
    QCOMPARE(found.first().bus, -1);
    QCOMPARE(matchSignals("cell_v_1?", dbc).size(), 10); //10..19, case ignored
    QCOMPARE(matchSignals("Cell_V_2*", dbc).size(), 6);  //2, 20..24
    found = matchSignals("BMS_CELLS_1.*", dbc);          //a whole message
    QCOMPARE(found.size(), 4);
    QCOMPARE(found.first().signal, QString("Cell_V_5"));
    QCOMPARE(found.last().signal, QString("Cell_V_8"));
    found = matchSignals("ENGINE.*", dbc);
    QStringList names;
    for (const SignalRef &r : found) names << r.signal;
    QCOMPARE(names, QStringList({"Coolant", "Gear", "RPM", "Torque"}));
    QCOMPARE(matchSignals("BMS_CELLS_?.Cell_V_1", dbc).size(), 1);
    QVERIFY(matchSignals("", dbc).isEmpty());
    QVERIFY(matchSignals("Nothing*", dbc).isEmpty());
    QVERIFY(matchSignals("Cell_V_*", nullptr).isEmpty());

    //a pattern from one signal: its number becomes *, or else its whole message
    SignalRef cell;
    cell.file = cells;
    cell.message = "BMS_CELLS_0";
    cell.signal = "Cell_V_3";
    QCOMPARE(patternFor(cell), QString("Cell_V_*"));
    QCOMPARE(patternFor(ref("ENGINE", "RPM")), QString("ENGINE.*"));
    QCOMPARE(matchSignals(patternFor(ref("ENGINE", "RPM")), dbc).size(), 4);
    QVERIFY(patternFor(SignalRef()).isEmpty());
}

void TestDashboard::testCellGridWidget()
{
    const QString cells = loadCellsDbc(dbc, dir);
    frames << cellFrames(1000000);
    DashboardWindow window(&frames, dbc, 1);
    QVERIFY(!window.addCellGrid("Nothing*"));
    auto *grid = qobject_cast<CellGridWidget *>(window.addCellGrid("Cell_V_*"));
    QVERIFY(grid);
    QCOMPARE(grid->config().signalRefs.size(), 24);
    QCOMPARE(grid->config().signalPattern(), QString("Cell_V_*"));
    QCOMPARE(grid->config().rect(), QRect(0, 0, 8, 4));
    QCOMPARE(grid->titleText(), QString("Cell_V_* (24 cells)"));

    CellGridWidget::Stats s = grid->stats();
    QCOMPARE(s.count, 24);
    QVERIFY(std::fabs(s.min - 3.240) < 1e-9);
    QVERIFY(std::fabs(s.max - 3.350) < 1e-9);
    QCOMPARE(s.minIndex, 16); //Cell_V_17
    QCOMPARE(s.maxIndex, 7);  //Cell_V_8
    double sum = 0.0;
    for (int n = 1; n <= 24; n++) sum += cellMv(n) / 1000.0;
    QVERIFY(std::fabs(s.mean - sum / 24) < 1e-9);
    QVERIFY(std::fabs(s.spread() - 0.110) < 1e-9);
    QCOMPARE(grid->cellLabel(16), QString("17"));
    QCOMPARE(grid->cellLabel(99), QString());
    QCOMPARE(grid->figureText(3.3), QString("3.300"));

    //bars span the values seen (the differences are what matter), or the range set
    double lo, hi;
    grid->barRange(&lo, &hi);
    QVERIFY(std::fabs(lo - (3.240 - 0.055)) < 1e-9);
    QVERIFY(std::fabs(hi - (3.350 + 0.0275)) < 1e-9);
    DashWidgetConfig cfg = grid->config();
    cfg.setRange(3.0, 4.2);
    grid->setConfig(cfg);
    grid->barRange(&lo, &hi);
    QCOMPARE(lo, 3.0);
    QCOMPARE(hi, 4.2);

    //cells per row: fitted to the shape, or as set
    QCOMPARE(grid->columnsFor(8, QSize(800, 100)), 8);
    QCOMPARE(grid->columnsFor(8, QSize(100, 800)), 1);
    QCOMPARE(grid->columnsFor(24, QSize(600, 300)), 8);
    QCOMPARE(grid->columnsFor(0, QSize(600, 300)), 1);
    cfg.setFlagColumns(5);
    grid->setConfig(cfg);
    QCOMPARE(grid->columnsFor(24, QSize(600, 300)), 5);
    QCOMPARE(grid->columnsFor(3, QSize(600, 300)), 3);

    //signals not in the DBC are left out of the figures; a dropped signal becomes a cell
    window.dropSignalsOn(grid, {ref("ENGINE", "Nope")});
    QCOMPARE(grid->config().signalRefs.size(), 25);
    QCOMPARE(grid->stats().count, 24);
    QCOMPARE(grid->cellLabel(24), QString("25")); //no number in its name: its place

    //one cell, or none with a value
    DashWidgetConfig one;
    one.type = "cells";
    one.signalRefs = {ref("ENGINE", "Nope")};
    std::unique_ptr<DashWidget> empty(DashWidget::create(one, window.signalHub()));
    auto *emptyGrid = qobject_cast<CellGridWidget *>(empty.get());
    QCOMPARE(emptyGrid->stats().count, 0);
    emptyGrid->barRange(&lo, &hi);
    QCOMPARE(lo, 0.0);
    QCOMPARE(hi, 1.0);
    for (QSize size : {QSize(700, 300), QSize(200, 500), QSize(60, 40), QSize(1, 1)})
    {
        grid->resize(size);
        QVERIFY(!grid->grab().isNull());
        empty->resize(size);
        QVERIFY(!empty->grab().isNull());
    }
    Q_UNUSED(cells);
}

void TestDashboard::testXYPlotWidget()
{
    //each change of either gives a point of both latest values; a frame changing both gives one
    QVector<XYPlotWidget::Point> pts = XYPlotWidget::pair({{0, 1}, {1, 2}, {3, 3}}, {{0.5, 10}, {1, 20}, {2, 30}});
    QCOMPARE(pts.size(), 4);
    QCOMPARE(pts[0].x, 1.0);
    QCOMPARE(pts[0].y, 10.0);
    QCOMPARE(pts[0].t, 0.5);
    QCOMPARE(pts[1].x, 2.0);
    QCOMPARE(pts[1].y, 20.0);
    QCOMPARE(pts[2].y, 30.0);
    QCOMPARE(pts[3].x, 3.0);
    QCOMPARE(pts[3].t, 3.0);
    QVERIFY(XYPlotWidget::pair({{0, 1}}, {}).isEmpty());
    QVERIFY(XYPlotWidget::pair({}, {}).isEmpty());

    for (int i = 0; i <= 20; i++) frames << engineTorque(1000 + i * 100, i * 10, qint64(i) * 500000); //0..10 s
    DashboardWindow window(&frames, dbc, 1);
    auto *xy = qobject_cast<XYPlotWidget *>(window.addXYPlot(ref("ENGINE", "RPM"), ref("ENGINE", "Torque")));
    QVERIFY(xy);
    QCOMPARE(xy->config().windowSeconds(), 10); //an XY plot's default trail
    QCOMPARE(xy->config().rect(), QRect(0, 0, 5, 4));
    pts = xy->points();
    QCOMPARE(pts.size(), 21);

    //the trail: the last 4 s
    DashWidgetConfig cfg = xy->config();
    cfg.setWindowSeconds(4);
    xy = qobject_cast<XYPlotWidget *>(window.applyConfig(xy, cfg));
    QVERIFY(xy);
    pts = xy->points();
    QCOMPARE(pts.size(), 9); //6..10 s
    QCOMPARE(pts.first().x, 2200.0);
    QCOMPARE(pts.last().x, 3000.0);
    QCOMPARE(pts.last().y, 200.0);
    double x0, x1, y0, y1;
    xy->ranges(pts, &x0, &x1, &y0, &y1);
    QVERIFY(std::fabs(x0 - (2200 - 48)) < 1e-6);
    QVERIFY(std::fabs(x1 - (3000 + 48)) < 1e-6);
    QVERIFY(y0 < 120.0 && y1 > 200.0);
    cfg = xy->config();
    cfg.setXRange(0, 8000);
    cfg.setRange(0, 400);
    xy->setConfig(cfg);
    xy->ranges(pts, &x0, &x1, &y0, &y1);
    QCOMPARE(x0, 0.0);
    QCOMPARE(x1, 8000.0);
    QCOMPARE(y0, 0.0);
    QCOMPARE(y1, 400.0);
    xy->ranges({}, &x0, &x1, &y0, &y1); //nothing yet: still a range to draw
    QCOMPARE(x1, 8000.0);

    //reviewing: the trail up to the moment
    window.reviewAt(5.0);
    pts = xy->points();
    QVERIFY(!pts.isEmpty());
    QCOMPARE(pts.last().x, 2000.0);
    for (const auto &pt : pts) QVERIFY(pt.t <= 5.0 + 1e-9);
    window.endReview();
    QCOMPARE(xy->points().last().x, 3000.0);

    for (QSize size : {QSize(400, 300), QSize(120, 300), QSize(40, 40), QSize(1, 1)})
    {
        xy->resize(size);
        QVERIFY(!xy->grab().isNull());
    }
    //one signal: says it needs two
    DashWidgetConfig single;
    single.type = "xy";
    single.signalRefs = {ref("ENGINE", "RPM")};
    std::unique_ptr<DashWidget> w(DashWidget::create(single, window.signalHub()));
    QVERIFY(qobject_cast<XYPlotWidget *>(w.get())->points().isEmpty());
    w->resize(300, 200);
    QVERIFY(!w->grab().isNull());
}

void TestDashboard::testTimelineWidget()
{
    frames << gearFrames();
    DashboardWindow window(&frames, dbc, 1);
    DashWidgetConfig cfg;
    cfg.type = "timeline";
    cfg.signalRefs = {ref("ENGINE", "Gear"), ref("ENGINE", "Coolant"), ref("ENGINE", "Nope")};
    cfg.setRect(QRect(0, 0, 8, 3));
    QCOMPARE(cfg.windowSeconds(), 30);
    auto *timeline = qobject_cast<TimelineWidget *>(window.addWidget(cfg));
    QVERIFY(timeline);
    double from, to;
    timeline->timeSpan(&from, &to);
    QCOMPARE(from, -22.0);
    QCOMPARE(to, 8.0);

    QList<TimelineWidget::Band> bands = timeline->bands(0);
    QCOMPARE(bands.size(), 3);
    QCOMPARE(bands[0].label, QString("Park"));
    QCOMPARE(bands[0].from, 0.0);
    QCOMPARE(bands[0].to, 2.0);
    QCOMPARE(bands[1].label, QString("Drive"));
    QCOMPARE(bands[1].to, 5.0);
    QCOMPARE(bands[2].label, QString("Reverse"));
    QCOMPARE(bands[2].to, 8.0);
    QCOMPARE(bands[0].colour, TimelineWidget::stateColour(0));
    QCOMPARE(bands[1].colour, TimelineWidget::stateColour(3));
    QVERIFY(bands[0].colour != bands[1].colour);
    bands = timeline->bands(1); //no value table: the number
    QCOMPARE(bands.size(), 1);
    QCOMPARE(bands[0].label, QString("90"));
    QVERIFY(timeline->bands(2).isEmpty());
    QVERIFY(timeline->bands(3).isEmpty());
    QCOMPARE(TimelineWidget::stateColour(10), TimelineWidget::stateColour(0));
    QVERIFY(TimelineWidget::stateColour(-1).isValid());

    //zones colour the states; a shorter time clips the bands
    cfg = timeline->config();
    cfg.setZones({{2.5, 3.5, QColor(Qt::red)}});
    cfg.setWindowSeconds(4);
    timeline = qobject_cast<TimelineWidget *>(window.applyConfig(timeline, cfg));
    bands = timeline->bands(0);
    QCOMPARE(bands.size(), 2);
    QCOMPARE(bands[0].from, 4.0);
    QCOMPARE(bands[0].colour, QColor(Qt::red));
    QCOMPARE(bands[1].colour, TimelineWidget::stateColour(1));

    //reviewing: the time around the moment
    window.reviewAt(3.0);
    timeline->timeSpan(&from, &to);
    QCOMPARE(from, 1.0);
    QCOMPARE(to, 5.0);
    bands = timeline->bands(0);
    QCOMPARE(bands.size(), 2);
    QCOMPARE(bands[0].label, QString("Park"));
    QCOMPARE(bands[0].from, 1.0);
    window.endReview();

    //a click on a band reviews that moment
    window.resize(900, 500);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    timeline->resize(600, 200);
    QVERIFY(!timeline->grab().isNull());
    double picked = 0.0;
    QVERIFY(!timeline->timeAt(QPoint(1, 1), &picked)); //the title
    const QPoint at(timeline->width() / 2, timeline->height() / 2);
    QVERIFY(timeline->timeAt(at, &picked));
    QVERIFY(picked > 4.0 && picked < 8.0);
    QTest::mouseClick(timeline, Qt::LeftButton, {}, at);
    QVERIFY(window.isReviewing());
    QVERIFY(std::fabs(window.reviewTime() - picked) < 0.1);
    window.endReview();
    window.setEditMode(true); //in edit mode a click doesn't
    QTest::mouseClick(timeline, Qt::LeftButton, {}, at);
    QVERIFY(!window.isReviewing());
    window.setEditMode(false);

    for (QSize size : {QSize(600, 200), QSize(120, 300), QSize(40, 30), QSize(1, 1)})
    {
        timeline->resize(size);
        QVERIFY(!timeline->grab().isNull());
    }
}

void TestDashboard::testHistogramWidget()
{
    QCOMPARE(HistogramWidget::autoBinWidth(0, 100, 100, 0), 10.0);
    QCOMPARE(HistogramWidget::autoBinWidth(0, 100, 4, 0), 20.0);  //at least 5 bins
    QCOMPARE(HistogramWidget::autoBinWidth(0, 1, 10000, 0), 0.05); //at most 40
    QCOMPARE(HistogramWidget::autoBinWidth(0, 3, 1000, 1), 1.0);   //no finer than one step
    QCOMPARE(HistogramWidget::autoBinWidth(0, 100, 100, 3), 9.0);  //whole steps
    QCOMPARE(HistogramWidget::autoBinWidth(5, 5, 10, 0.25), 0.25);
    QCOMPARE(HistogramWidget::autoBinWidth(5, 5, 10, 0), 1.0);

    frames << gearFrames(); //0 four times, 3 six times, 1 seven times
    DashboardWindow window(&frames, dbc, 1);
    auto *histogram = qobject_cast<HistogramWidget *>(window.addWidgetForSignal("histogram", ref("ENGINE", "Gear")));
    QVERIFY(histogram);
    QCOMPARE(histogram->config().windowSeconds(), 60);
    QCOMPARE(histogram->config().rect(), QRect(0, 0, 4, 3));
    QCOMPARE(histogram->sampleCount(), 17);
    QList<HistogramWidget::Bin> bins = histogram->bins(); //one bin per value, centred
    QCOMPARE(bins.size(), 4);
    QCOMPARE(bins[0].from, -0.5);
    QCOMPARE(bins[0].count, 4);
    QCOMPARE(bins[1].count, 7);
    QCOMPARE(bins[2].count, 0);
    QCOMPARE(bins[3].count, 6);
    QCOMPARE(bins[3].to, 3.5);

    DashWidgetConfig cfg = histogram->config();
    cfg.setBinWidth(2);
    histogram = qobject_cast<HistogramWidget *>(window.applyConfig(histogram, cfg));
    bins = histogram->bins();
    QCOMPARE(bins.size(), 2);
    QCOMPARE(bins[0].from, 0.0);
    QCOMPARE(bins[0].count, 11);
    QCOMPARE(bins[1].count, 6);
    cfg.setBinWidth(0.001); //too fine to draw
    histogram = qobject_cast<HistogramWidget *>(window.applyConfig(histogram, cfg));
    QVERIFY(histogram->bins().size() <= HistogramWidget::MaxBins);
    int total = 0;
    for (const auto &b : histogram->bins()) total += b.count;
    QCOMPARE(total, 17);

    //the last 2 s: only Reverse
    cfg.setBinWidth(0);
    cfg.setWindowSeconds(2);
    histogram = qobject_cast<HistogramWidget *>(window.applyConfig(histogram, cfg));
    QCOMPARE(histogram->sampleCount(), 5);
    bins = histogram->bins();
    QCOMPARE(bins.size(), 1);
    QCOMPARE(bins[0].count, 5);
    window.reviewAt(1.0); //around a moment: Park
    QCOMPARE(histogram->bins().first().from, -0.5);
    window.endReview();

    for (QSize size : {QSize(400, 250), QSize(120, 300), QSize(40, 40), QSize(1, 1)})
    {
        histogram->resize(size);
        QVERIFY(!histogram->grab().isNull());
    }
}

void TestDashboard::testDialogAnalysis()
{
    loadCellsDbc(dbc, dir);
    DashWidgetConfig cfg;
    cfg.type = "cells";
    cfg.signalRefs = {ref("ENGINE", "RPM")};
    DashWidgetDialog dialog(cfg, dbc, nullptr, 1, 12);
    QVERIFY(dialog.isRowShown("pattern"));
    QVERIFY(dialog.isRowShown("signals"));
    QVERIFY(dialog.isRowShown("columns"));
    QVERIFY(dialog.isRowShown("range"));
    QVERIFY(dialog.isRowShown("zones"));
    QVERIFY(dialog.isRowShown("unit"));
    QVERIFY(!dialog.isRowShown("signal"));
    QVERIFY(!dialog.isRowShown("xRange"));
    QVERIFY(!dialog.isRowShown("binWidth"));
    QVERIFY(!dialog.isRowShown("seconds"));
    QCOMPARE(dialog.applyPattern("Nothing*"), 0);
    QCOMPARE(dialog.config().signalRefs.size(), 1); //left as it was
    QCOMPARE(dialog.applyPattern("Cell_V_*"), 24);
    DashWidgetConfig out = dialog.config();
    QCOMPARE(out.signalRefs.size(), 24);
    QCOMPARE(out.signalRefs[9].signal, QString("Cell_V_10"));
    QCOMPARE(out.signalPattern(), QString("Cell_V_*"));
    QVERIFY(!out.hasRange());
    QVERIFY(dialog.errorText().isEmpty());

    dialog.setType("histogram");
    QVERIFY(dialog.isRowShown("binWidth"));
    QVERIFY(dialog.isRowShown("seconds"));
    QVERIFY(dialog.isRowShown("signal"));
    QVERIFY(!dialog.isRowShown("pattern"));
    QVERIFY(!dialog.isRowShown("columns"));
    out = dialog.config();
    QCOMPARE(out.type, QString("histogram"));
    QCOMPARE(out.windowSeconds(), 60);
    QCOMPARE(out.binWidth(), 0.0);

    dialog.setType("timeline");
    QVERIFY(dialog.isRowShown("signals"));
    QVERIFY(dialog.isRowShown("seconds"));
    QVERIFY(dialog.isRowShown("zones"));
    QVERIFY(!dialog.isRowShown("unit"));
    QVERIFY(!dialog.isRowShown("range"));
    QCOMPARE(dialog.config().windowSeconds(), 30);

    dialog.setType("xy");
    QVERIFY(dialog.isRowShown("xRange"));
    QVERIFY(dialog.isRowShown("range"));
    QVERIFY(dialog.isRowShown("seconds"));
    QVERIFY(!dialog.isRowShown("zones"));
    QVERIFY(dialog.errorText().contains("two signals")); //one signal carried across
    QCOMPARE(dialog.config().windowSeconds(), 10);

    //an XY plot's settings come back as they were
    DashWidgetConfig xy;
    xy.type = "xy";
    xy.signalRefs = {ref("ENGINE", "RPM"), ref("ENGINE", "Torque")};
    xy.setXRange(0, 8000);
    xy.setRange(-100, 400);
    xy.setWindowSeconds(5);
    DashWidgetDialog xyDialog(xy, dbc, nullptr, 1, 12);
    QVERIFY(xyDialog.errorText().isEmpty());
    out = xyDialog.config();
    QCOMPARE(out.signalRefs, xy.signalRefs);
    QVERIFY(out.hasXRange());
    QCOMPARE(out.xRangeMin(), 0.0);
    QCOMPARE(out.xRangeMax(), 8000.0);
    QCOMPARE(out.rangeMin(), -100.0);
    QCOMPARE(out.windowSeconds(), 5);

    DashWidgetConfig hist;
    hist.type = "histogram";
    hist.signalRefs = {ref("ENGINE", "RPM")};
    hist.setBinWidth(250);
    DashWidgetDialog histDialog(hist, dbc, nullptr, 1, 12);
    QCOMPARE(histDialog.config().binWidth(), 250.0);
}

void TestDashboard::testAnalysisSettings()
{
    DashWidgetConfig cfg;
    cfg.type = "cells";
    QCOMPARE(cfg.signalPattern(), QString());
    cfg.setSignalPattern("Cell_V_*");
    cfg.setFlagColumns(12);
    cfg.setXRange(1, 2);
    cfg.setBinWidth(0.5);
    DashLayout layout;
    layout.pages.append(DashPage());
    layout.pages[0].widgets.append(cfg);
    const QString path = dir.filePath("analysis.sdash");
    QString error;
    QVERIFY(layout.save(path, &error));
    DashLayout loaded;
    QVERIFY(loaded.load(path, &error));
    const DashWidgetConfig back = loaded.pages[0].widgets[0];
    QCOMPARE(back.signalPattern(), QString("Cell_V_*"));
    QCOMPARE(back.flagColumns(), 12);
    QVERIFY(back.hasXRange());
    QCOMPARE(back.xRangeMin(), 1.0);
    QCOMPARE(back.xRangeMax(), 2.0);
    QCOMPARE(back.binWidth(), 0.5);
    cfg.setSignalPattern(QString());
    cfg.clearXRange();
    cfg.setBinWidth(0);
    QVERIFY(!cfg.extra.contains("pattern"));
    QVERIFY(!cfg.hasXRange());
    QVERIFY(!cfg.extra.contains("binWidth"));
    for (const QString &type : {"cells", "xy", "timeline", "histogram"})
    {
        QVERIFY(DashWidget::types().contains(type));
        QVERIFY(!DashWidget::typeName(type).isEmpty());
    }
    QVERIFY(DashWidget::keepsHistory("xy") && DashWidget::keepsHistory("timeline") && DashWidget::keepsHistory("histogram"));
    QVERIFY(!DashWidget::keepsHistory("cells"));
    QVERIFY(DashWidget::takesSignalList("cells") && DashWidget::takesSignalList("xy") && DashWidget::takesSignalList("timeline"));
    QVERIFY(!DashWidget::takesSignalList("histogram"));
}

void TestDashboard::testWindowAnalysisWidgets()
{
    loadCellsDbc(dbc, dir);
    frames << cellFrames(0);
    DashboardWindow window(&frames, dbc, 1);
    QVERIFY(window.addCellGrid("Cell_V_*"));
    QVERIFY(window.addXYPlot(ref("ENGINE", "RPM"), ref("ENGINE", "Torque")));
    DashWidget *timeline = window.addWidgetForSignal("timeline", ref("ENGINE", "Gear"));
    QVERIFY(qobject_cast<TimelineWidget *>(timeline));
    window.dropSignalsOn(timeline, {ref("ENGINE", "Coolant")});
    QCOMPARE(timeline->config().signalRefs.size(), 2);
    QVERIFY(qobject_cast<HistogramWidget *>(window.addWidgetForSignal("histogram", ref("ENGINE", "RPM"))));

    QString path = dir.filePath("analysis-window.sdash");
    QString error;
    QVERIFY(window.saveFile(path, &error));
    DashboardWindow reopened(&frames, dbc, 1);
    const QList<DashWidget *> widgets = reopened.canvas()->dashWidgets();
    QCOMPARE(widgets.count(), 4);
    QVERIFY(qobject_cast<CellGridWidget *>(widgets[0]));
    QCOMPARE(widgets[0]->config().signalRefs.size(), 24);
    QCOMPARE(widgets[0]->config().signalPattern(), QString("Cell_V_*"));
    QVERIFY(qobject_cast<XYPlotWidget *>(widgets[1]));
    QVERIFY(qobject_cast<TimelineWidget *>(widgets[2]));
    QVERIFY(qobject_cast<HistogramWidget *>(widgets[3]));
    QCOMPARE(qobject_cast<CellGridWidget *>(widgets[0])->stats().count, 24);
}

void TestDashboard::testScreenshotAnalysis()
{
    loadCellsDbc(dbc, dir);
    DashboardWindow window(&frames, dbc, 1);
    window.resize(1200, 640);
    window.renamePage(0, "Analysis");
    auto *grid = window.addCellGrid("Cell_V_*");
    QVERIFY(grid);
    DashWidgetConfig cells = grid->config();
    cells.setRect(QRect(0, 0, 7, 4));
    cells.setZones({{0.0, 3.25, QColor(0x3b, 0x8e, 0xd0)}, {3.34, 5.0, QColor(0xd0, 0x40, 0x40)}});
    window.applyConfig(grid, cells);
    DashWidgetConfig xy;
    xy.type = "xy";
    xy.signalRefs = {ref("ENGINE", "RPM"), ref("ENGINE", "Torque")};
    xy.setWindowSeconds(8);
    xy.setRect(QRect(7, 0, 5, 4));
    window.addWidget(xy);
    DashWidgetConfig timeline;
    timeline.type = "timeline";
    timeline.signalRefs = {ref("ENGINE", "Gear")};
    timeline.signalRefs.append(matchSignals("BMS_TEMPS.Status", dbc).value(0));
    timeline.setWindowSeconds(10);
    timeline.setRect(QRect(0, 4, 7, 2));
    window.addWidget(timeline);
    DashWidgetConfig hist;
    hist.type = "histogram";
    hist.signalRefs = {ref("ENGINE", "RPM")};
    hist.setRect(QRect(7, 4, 5, 2));
    window.addWidget(hist);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    for (int i = 0; i < 200; i++)
    {
        const double t = i * 0.05;
        const double rpm = 2500 + 1500 * std::sin(t * 0.9) + 300 * std::sin(t * 3.1);
        const double torque = 80 + rpm * 0.04 + 40 * std::sin(t * 1.7);
        CommFrame e = engineTorque(rpm, torque, qint64(i) * 50000);
        QByteArray data = e.payload();
        data[2] = char(t < 2.5 ? 0 : t < 6.0 ? 3 : t < 8.0 ? 2 : 3);
        e.setPayload(data);
        frames << e;
        int n = 1;
        if (i % 10 == 0)
        {
            const QVector<CommFrame> c = cellFrames(qint64(i) * 50000 + 10, t < 3.0 ? 0 : t < 7.0 ? 2 : 1);
            frames << c;
            n += int(c.size());
        }
        window.updatedFrames(n);
    }
    QTest::qWait(50);
    const QString shots = qEnvironmentVariable("SAVVYCAN_SCREENSHOTS");
    if (!shots.isEmpty()) window.grab().save(shots + "/dashboard-analysis.png");
}

// ---------- phase 6c: label, sparkline, several needles, compass ----------

//a heading, a steering angle, a speed and a target speed
static const char *navDbc = R"(VERSION ""

BU_: NAV

BO_ 1792 NAV: 8 NAV
 SG_ Heading : 0|16@1+ (0.01,0) [0|360] "deg" Vector__XXX
 SG_ Steering : 16|16@1- (0.1,0) [-720|720] "deg" Vector__XXX
 SG_ Speed : 32|16@1+ (0.01,0) [0|200] "km/h" Vector__XXX
 SG_ TargetSpeed : 48|16@1+ (0.01,0) [0|200] "km/h" Vector__XXX
)";

static QString loadNavDbc(DBCHandler *dbc, const QTemporaryDir &dir)
{
    const QString path = dir.filePath("nav_test.dbc");
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) return QString();
    file.write(navDbc);
    file.close();
    DBCFile *loaded = dbc->loadDBCFile(path);
    return loaded ? loaded->getFilename() : QString();
}

static CommFrame navFrame(double heading, double steering, double speed, double target, qint64 us)
{
    QByteArray data(8, 0);
    auto put = [&data](int at, int raw) {
        data[at] = char(raw & 0xFF);
        data[at + 1] = char((raw >> 8) & 0xFF);
    };
    put(0, int(std::lround(heading * 100)));
    put(2, int(std::lround(steering * 10)));
    put(4, int(std::lround(speed * 100)));
    put(6, int(std::lround(target * 100)));
    CommFrame f;
    f.setFrameId(0x700);
    f.setPayload(data);
    f.setTimeStamp(CommFrame::TimeStamp::fromMicroSeconds(us));
    return f;
}

static SignalRef navRef(const QString &file, const QString &signal)
{
    SignalRef r;
    r.file = file;
    r.message = "NAV";
    r.signal = signal;
    return r;
}

void TestDashboard::testLabelWidget()
{
    DashWidgetConfig cfg;
    cfg.type = "label";
    std::unique_ptr<DashWidget> w(DashWidget::create(cfg, nullptr));
    auto *label = qobject_cast<LabelWidget *>(w.get());
    QVERIFY(label);
    QCOMPARE(label->frameShape(), QFrame::NoFrame);
    QVERIFY(label->shownText().contains("Double-click")); //nothing written yet
    QVERIFY(label->alignment() & Qt::AlignHCenter);

    cfg.setLabelText("Pack status");
    w->setConfig(cfg);
    QCOMPARE(label->shownText(), QString("Pack status"));
    const int big = label->pixelSizeFor(QRect(0, 0, 600, 60));
    QVERIFY(big > 20 && big <= 60);
    QVERIFY(label->pixelSizeFor(QRect(0, 0, 60, 60)) < big); //narrower: smaller
    cfg.setLabelText("A long note that has to wrap onto several lines to fit the widget at all");
    w->setConfig(cfg);
    QVERIFY(label->pixelSizeFor(QRect(0, 0, 200, 80)) < 40);
    cfg.setTextSize(18);
    cfg.setTextAlign("left");
    w->setConfig(cfg);
    QCOMPARE(label->pixelSizeFor(QRect(0, 0, 600, 60)), 18);
    QVERIFY(label->alignment() & Qt::AlignLeft);
    for (QSize size : {QSize(400, 40), QSize(80, 200), QSize(20, 10), QSize(1, 1)})
    {
        w->resize(size);
        QVERIFY(!w->grab().isNull());
    }

    //on a page: no signal in the hub, and it comes back as it was
    DashboardWindow window(&frames, dbc, 1);
    DashWidget *added = window.addWidgetOfType("label");
    QVERIFY(qobject_cast<LabelWidget *>(added));
    QCOMPARE(added->config().rect(), QRect(0, 0, 4, 1));
    DashWidgetConfig heading = added->config();
    heading.setLabelText("Drive unit\nbench test");
    heading.setTextAlign("right");
    heading.setLabelColour(QColor(0x12, 0x34, 0x56));
    heading.setTextSize(24);
    window.applyConfig(added, heading);
    QVERIFY(window.signalHub()->signalRefs().isEmpty());
    const QString path = dir.filePath("label.sdash");
    QString error;
    QVERIFY(window.saveFile(path, &error));
    DashboardWindow reopened(&frames, dbc, 1);
    QCOMPARE(reopened.canvas()->dashWidgets().count(), 1);
    const DashWidgetConfig back = reopened.canvas()->dashWidgets().first()->config();
    QCOMPARE(back.type, QString("label"));
    QCOMPARE(back.labelText(), QString("Drive unit\nbench test"));
    QCOMPARE(back.textAlign(), QString("right"));
    QCOMPARE(back.labelColour(), QColor(0x12, 0x34, 0x56));
    QCOMPARE(back.textSize(), 24);
    QVERIFY(back.signalRefs.isEmpty());

    //Properties: the text and its look, nothing about signals
    DashWidgetDialog dialog(back, dbc, nullptr, 1, 12);
    for (const char *row : {"text", "textSize", "align", "textColour"}) QVERIFY2(dialog.isRowShown(row), row);
    for (const char *row : {"signal", "signals", "bus", "title", "decimals", "unit", "zones", "stale", "seconds"})
        QVERIFY2(!dialog.isRowShown(row), row);
    QVERIFY(dialog.errorText().isEmpty());
    dialog.setLabelText("Changed");
    DashWidgetConfig out = dialog.config();
    QCOMPARE(out.labelText(), QString("Changed"));
    QCOMPARE(out.textAlign(), QString("right"));
    QCOMPARE(out.labelColour(), QColor(0x12, 0x34, 0x56));
    QVERIFY(out.signalRefs.isEmpty());
    //a value turned into a label drops its signal
    DashWidgetConfig value;
    value.type = "value";
    value.signalRefs = {ref("ENGINE", "RPM")};
    DashWidgetDialog toLabel(value, dbc, nullptr, 1, 12);
    toLabel.setType("label");
    QVERIFY(toLabel.config().signalRefs.isEmpty());
}

void TestDashboard::testCompassWidget()
{
    QCOMPARE(CompassWidget::wrap360(-90), 270.0);
    QCOMPARE(CompassWidget::wrap360(720), 0.0);
    QCOMPARE(CompassWidget::wrap360(359.5), 359.5);
    QCOMPARE(CompassWidget::wrap360(std::nan("")), 0.0);
    QCOMPARE(CompassWidget::pointName(0), QString("N"));
    QCOMPARE(CompassWidget::pointName(44), QString("NE"));
    QCOMPARE(CompassWidget::pointName(350), QString("N"));
    QCOMPARE(CompassWidget::pointName(180), QString("S"));
    QCOMPARE(CompassWidget::pointName(-45), QString("NW"));

    const QString nav = loadNavDbc(dbc, dir);
    SignalHub hub(dbc);
    DashWidgetConfig cfg;
    cfg.type = "compass";
    cfg.signalRefs = {navRef(nav, "Heading")};
    std::unique_ptr<DashWidget> w(DashWidget::create(cfg, &hub));
    auto *compass = qobject_cast<CompassWidget *>(w.get());
    QVERIFY(compass);
    QVERIFY(!compass->hasNeedle());
    frames << navFrame(350, 0, 0, 0, 0);
    hub.framesUpdated(frames, 1);
    QVERIFY(compass->hasNeedle());
    QCOMPARE(compass->heading(), 350.0);

    //350 to 10: the short way, across north
    frames << navFrame(10, 0, 0, 0, 100000);
    hub.framesUpdated(frames, 1);
    QVERIFY(compass->advanceAnimation(45));
    const double between = compass->heading();
    QVERIFY2(between > 350.0 || between < 10.0, qPrintable(QString::number(between)));
    compass->advanceAnimation(2000);
    QVERIFY(std::fabs(compass->heading() - 10.0) < 1e-6);
    frames << navFrame(0, 0, 0, 0, 200000); //10 to 0 (360): back a little, not a turn
    hub.framesUpdated(frames, 1);
    compass->advanceAnimation(45);
    QVERIFY(compass->heading() < 10.0);
    compass->advanceAnimation(2000);
    QVERIFY(std::fabs(compass->heading()) < 1e-6 || std::fabs(compass->heading() - 360.0) < 1e-6);
    QVERIFY(!compass->advanceAnimation(30)); //arrived

    //a steering angle past a turn wraps; without motion the needle jumps
    cfg.signalRefs = {navRef(nav, "Steering")};
    cfg.setSmooth(false);
    cfg.setCompassPoints(false);
    w->setConfig(cfg);
    frames << navFrame(0, -450, 0, 0, 300000);
    hub.framesUpdated(frames, 1);
    QCOMPARE(compass->heading(), 270.0);
    cfg.setZones({{350, 370, QColor(Qt::red)}});
    w->setConfig(cfg);
    for (QSize size : {QSize(300, 300), QSize(120, 300), QSize(300, 80), QSize(30, 30), QSize(1, 1)})
    {
        w->resize(size);
        QVERIFY(!w->grab().isNull());
    }

    //Properties: motion, the scale and zones; no range or sweep
    DashWidgetDialog dialog(cfg, dbc, &hub, 1, 12);
    for (const char *row : {"signal", "smooth", "compassPoints", "zones", "decimals", "unit"}) QVERIFY2(dialog.isRowShown(row), row);
    for (const char *row : {"range", "sweep", "needles", "sparkline"}) QVERIFY2(!dialog.isRowShown(row), row);
    DashWidgetConfig out = dialog.config();
    QVERIFY(!out.compassPoints());
    QVERIFY(!out.smooth());
    QCOMPARE(out.zones().size(), 1);
}

void TestDashboard::testGaugeNeedles()
{
    const QString nav = loadNavDbc(dbc, dir);
    SignalHub hub(dbc);
    DashWidgetConfig cfg;
    cfg.type = "gauge";
    cfg.signalRefs = {navRef(nav, "Speed"), navRef(nav, "TargetSpeed"), navRef(nav, "Nope"), navRef(nav, "Heading")};
    std::unique_ptr<DashWidget> w(DashWidget::create(cfg, &hub));
    auto *gauge = qobject_cast<GaugeWidget *>(w.get());
    QVERIFY(gauge);
    QCOMPARE(gauge->needleCount(), 3); //the fourth is past the most
    frames << navFrame(0, 0, 50, 80, 0);
    hub.framesUpdated(frames, 1);
    QCOMPARE(gauge->needleValue(0), 50.0);
    QCOMPARE(gauge->needleValue(1), 80.0);
    QVERIFY(gauge->hasNeedle(1));
    QVERIFY(!gauge->hasNeedle(2)); //not in the DBC
    QVERIFY(!gauge->hasNeedle(3));
    QCOMPARE(gauge->needleColour(1), GaugeWidget::extraNeedleColour(1));
    QVERIFY(GaugeWidget::extraNeedleColour(1) != GaugeWidget::extraNeedleColour(2));

    //each eases on its own
    frames << navFrame(0, 0, 60, 120, 100000);
    hub.framesUpdated(frames, 1);
    QVERIFY(gauge->advanceAnimation(45));
    QVERIFY(gauge->needleValue(1) > 80.0 && gauge->needleValue(1) < 120.0);
    QVERIFY(gauge->needleValue(0) > 50.0 && gauge->needleValue(0) < 60.0);
    gauge->advanceAnimation(2000);
    QCOMPARE(gauge->needleValue(1), 120.0);
    QVERIFY(!gauge->advanceAnimation(30));
    for (QSize size : {QSize(300, 300), QSize(300, 120), QSize(120, 300), QSize(30, 30), QSize(1, 1)})
    {
        w->resize(size);
        QVERIFY(!w->grab().isNull());
    }
    //one signal: as before
    cfg.signalRefs = {navRef(nav, "Speed")};
    w->setConfig(cfg);
    QCOMPARE(gauge->needleCount(), 1);
    QCOMPARE(gauge->needleValue(0), 60.0);

    //Properties: the second and third needles
    cfg.signalRefs = {navRef(nav, "Speed"), navRef(nav, "TargetSpeed")};
    DashWidgetDialog dialog(cfg, dbc, &hub, 1, 12);
    QVERIFY(dialog.isRowShown("needles"));
    QVERIFY(dialog.isRowShown("signal"));
    QCOMPARE(dialog.extraNeedles(), QList<SignalRef>({navRef(nav, "TargetSpeed")}));
    dialog.setExtraNeedle(1, navRef(nav, "Heading"));
    QCOMPARE(dialog.config().signalRefs.size(), 3);
    QCOMPARE(dialog.config().signalRefs[2], navRef(nav, "Heading"));
    dialog.setExtraNeedle(0, SignalRef());
    QCOMPARE(dialog.config().signalRefs, QList<SignalRef>({navRef(nav, "Speed"), navRef(nav, "Heading")}));
    dialog.setType("bar"); //a bar has one signal
    QVERIFY(!dialog.isRowShown("needles"));
    QCOMPARE(dialog.config().signalRefs.size(), 1);

    //dropped on a gauge: needles up to three, the rest into free space
    DashboardWindow window(&frames, dbc, 1);
    DashWidget *placed = window.addWidgetForSignal("gauge", navRef(nav, "Speed"));
    window.dropSignalsOn(placed, {navRef(nav, "TargetSpeed"), navRef(nav, "Speed"), navRef(nav, "Heading"), navRef(nav, "Steering")});
    QCOMPARE(placed->config().signalRefs.size(), 3);
    QCOMPARE(window.canvas()->dashWidgets().count(), 2);
    QCOMPARE(window.canvas()->dashWidgets()[1]->config().signalRefs.first(), navRef(nav, "Steering"));
}

void TestDashboard::testValueSparkline()
{
    for (int i = 0; i <= 10; i++) frames << engine(quint16(i * 40), 0, qint64(i) * 1000000); //0..100 rpm over 10 s
    DashboardWindow window(&frames, dbc, 1);
    DashWidgetConfig cfg;
    cfg.type = "value";
    cfg.signalRefs = {ref("ENGINE", "RPM")};
    cfg.setSparkline(true);
    cfg.setWindowSeconds(5);
    QVERIFY(DashWidget::keepsHistory(cfg));
    auto *value = qobject_cast<ValueWidget *>(window.addWidget(cfg));
    QVERIFY(value);
    QCOMPARE(window.signalHub()->historyMs(ref("ENGINE", "RPM")), 5000);
    double from, to;
    value->sparkSpan(&from, &to);
    QCOMPARE(from, 5.0);
    QCOMPARE(to, 10.0);
    QVector<QPointF> points = value->sparkPoints();
    QCOMPARE(points.size(), 6);
    QCOMPARE(points.first(), QPointF(5.0, 50.0));
    QCOMPARE(points.last(), QPointF(10.0, 100.0));

    window.reviewAt(3.0); //around the moment
    value->sparkSpan(&from, &to);
    QCOMPARE(from, 0.5);
    QCOMPARE(to, 5.5);
    QCOMPARE(value->sparkPoints().size(), 5);
    window.endReview();
    for (QSize size : {QSize(300, 160), QSize(300, 40), QSize(80, 300), QSize(30, 30), QSize(1, 1)})
    {
        value->resize(size);
        QVERIFY(!value->grab().isNull());
    }

    //Properties: the sparkline and its time
    DashWidgetDialog dialog(value->config(), dbc, window.signalHub(), 1, 12);
    QVERIFY(dialog.isRowShown("sparkline"));
    QVERIFY(dialog.isRowShown("seconds"));
    QVERIFY(!dialog.isRowShown("needles"));
    DashWidgetConfig out = dialog.config();
    QVERIFY(out.sparkline());
    QCOMPARE(out.windowSeconds(), 5);

    //off again: the hub lets the history go
    cfg = value->config();
    cfg.setSparkline(false);
    value = qobject_cast<ValueWidget *>(window.applyConfig(value, cfg));
    QVERIFY(value->sparkPoints().isEmpty());

    //a sparkline of very many points is thinned to what its pixels can show, and keeps its shape
    QVector<QPointF> many;
    for (int i = 0; i < 200000; i++) many.append(QPointF(i / 20000.0, i == 123456 ? 99.0 : (i == 150000 ? -99.0 : i % 7)));
    const QVector<QPointF> few = ValueWidget::thinned(many, 0.0, 10.0, 100);
    QVERIFY(few.size() <= 400);
    QVERIFY(few.size() >= 200);
    QCOMPARE(few.first(), many.first());
    QCOMPARE(few.last(), many.last());
    double low = 0, high = 0;
    for (int i = 0; i < few.size(); i++)
    {
        low = std::min(low, few[i].y());
        high = std::max(high, few[i].y());
        if (i > 0) QVERIFY(few[i].x() >= few[i - 1].x()); //still in time order
    }
    QCOMPARE(low, -99.0);
    QCOMPARE(high, 99.0);
    //all at one instant (a clock that doesn't move): one column's worth
    QVector<QPointF> instant(50000, QPointF(5.0, 1.0));
    QVERIFY(ValueWidget::thinned(instant, 0.0, 10.0, 100).size() <= 4);
    //few points are left alone
    QCOMPARE(ValueWidget::thinned(many.mid(0, 300), 0.0, 10.0, 100).size(), 300);
    QCOMPARE(window.signalHub()->historyMs(ref("ENGINE", "RPM")), 0);
    QVERIFY(!DashWidget::keepsHistory(value->config()));
    QVERIFY(!value->config().extra.contains("sparkline"));
    DashWidgetConfig plain;
    plain.type = "value";
    plain.signalRefs = {ref("ENGINE", "RPM")};
    DashWidgetDialog plainDialog(plain, dbc, nullptr, 1, 12);
    QVERIFY(!plainDialog.config().extra.contains("seconds")); //nothing written for a value without a sparkline
}

void TestDashboard::testPolishSettings()
{
    for (const QString &type : {"label", "compass"})
    {
        QVERIFY(DashWidget::types().contains(type));
        QVERIFY(DashWidget::typeName(type) != type);
    }
    QCOMPARE(DashWidget::defaultSize("label"), QSize(4, 1));
    QCOMPARE(DashWidget::defaultSize("compass"), QSize(3, 3));
    DashWidgetConfig cfg;
    QCOMPARE(cfg.textAlign(), QString("center"));
    QVERIFY(!cfg.labelColour().isValid());
    QCOMPARE(cfg.textSize(), 0);
    QVERIFY(!cfg.sparkline());
    QVERIFY(cfg.compassPoints());
    cfg.setTextAlign("middle"); //unknown: centred
    QVERIFY(!cfg.extra.contains("align"));
    cfg.setTextSize(0);
    cfg.setLabelColour(QColor());
    QVERIFY(!cfg.extra.contains("textSize") && !cfg.extra.contains("textColour"));
    cfg.setTextSize(9999);
    QCOMPARE(cfg.textSize(), 400);
    cfg.setSparkline(true);
    cfg.setCompassPoints(false);
    const DashWidgetConfig back = DashWidgetConfig::fromJson(cfg.toJson());
    QVERIFY(back.sparkline());
    QVERIFY(!back.compassPoints());
    QCOMPARE(back.textSize(), 400);
}

void TestDashboard::testScreenshotPolish()
{
    const QString nav = loadNavDbc(dbc, dir);
    DashboardWindow window(&frames, dbc, 1);
    window.resize(1100, 520);
    window.renamePage(0, "Bench");
    DashWidgetConfig heading;
    heading.type = "label";
    heading.setLabelText("Drive unit: bench test 14");
    heading.setTextAlign("left");
    heading.setRect(QRect(0, 0, 8, 1));
    window.addWidget(heading);
    DashWidgetConfig note = heading;
    note.setLabelText("Keep speed under 120 km/h");
    note.setTextAlign("right");
    note.setTextSize(14);
    note.setLabelColour(QColor(0xd0, 0x40, 0x40));
    note.setRect(QRect(8, 0, 4, 1));
    window.addWidget(note);
    DashWidgetConfig rpm;
    rpm.type = "value";
    rpm.signalRefs = {ref("ENGINE", "RPM")};
    rpm.setSparkline(true);
    rpm.setRect(QRect(0, 1, 3, 2));
    window.addWidget(rpm);
    DashWidgetConfig speed;
    speed.type = "value";
    speed.signalRefs = {navRef(nav, "Speed")};
    speed.setSparkline(true);
    speed.setWindowSeconds(10);
    speed.setRect(QRect(0, 3, 3, 2));
    window.addWidget(speed);
    DashWidgetConfig gauge;
    gauge.type = "gauge";
    gauge.title = "Speed and target";
    gauge.signalRefs = {navRef(nav, "Speed"), navRef(nav, "TargetSpeed")};
    gauge.setZones({{120, 200, QColor(0xd0, 0x40, 0x40)}});
    gauge.setRect(QRect(3, 1, 3, 4));
    window.addWidget(gauge);
    DashWidgetConfig compass;
    compass.type = "compass";
    compass.signalRefs = {navRef(nav, "Heading")};
    compass.setRect(QRect(6, 1, 3, 4));
    window.addWidget(compass);
    DashWidgetConfig wheel = compass;
    wheel.signalRefs = {navRef(nav, "Steering")};
    wheel.setCompassPoints(false);
    wheel.title = "Steering wheel";
    wheel.setRect(QRect(9, 1, 3, 4));
    window.addWidget(wheel);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    for (int i = 0; i < 200; i++)
    {
        const double t = i * 0.05;
        frames << engine(quint16(4 * (2500 + 1500 * std::sin(t * 0.9))), 3, qint64(i) * 50000);
        frames << navFrame(std::fmod(300 + t * 9, 360), -200 + 30 * t, 60 + 50 * std::sin(t * 0.5), 100, qint64(i) * 50000 + 10);
        window.updatedFrames(2);
    }
    QTest::qWait(300); //needles arrive
    const QString shots = qEnvironmentVariable("SAVVYCAN_SCREENSHOTS");
    if (!shots.isEmpty()) window.grab().save(shots + "/dashboard-polish.png");
}

// ---------- phase 5e: J1939 DM1/DM2 and KWP2000 trouble codes ----------

void TestDashboard::testJ1939Decode()
{
    using namespace DtcDecode;
    QCOMPARE(j1939Pgn(0x18FECA00), PgnDm1);
    QCOMPARE(j1939Pgn(0x18FECB03), PgnDm2);
    QCOMPARE(j1939Pgn(0x1CECFF00), PgnTpCm);
    QCOMPARE(j1939Pgn(0x1CEBF903), PgnTpDt); //PDU1: the destination isn't part of the PGN
    QCOMPARE(j1939Pgn(0x18DAF110), 0xDA00u);

    //DM1 in one frame: MIL and amber lamps on, SPN 110 FMI 0 seen once, then padding
    Reply r;
    QVERIFY(decodeJ1939(QByteArray::fromHex("44FF6E000001FFFF"), false, &r));
    QCOMPARE(r.kind, Kind::J1939Active);
    QCOMPARE(r.dtcs.count(), 1);
    Dtc d = r.dtcs.first();
    QCOMPARE(d.text(), QString("SPN 110 FMI 0"));
    QCOMPARE(d.baseText(), QString("SPN 110"));
    QCOMPARE(j1939Spn(d.code), 110u);
    QCOMPARE(j1939Fmi(d.code), 0);
    QCOMPARE(d.status, quint8(1));
    QCOMPARE(d.lamps, quint8(0x44));
    QCOMPARE(statusText(d), QString("MIL, amber warning, 1 occurrence"));
    QVERIFY(warningLamp(d));
    QVERIFY(isActive(d));
    QCOMPARE(sourceOf(d.kind), QString("j1939"));
    QCOMPARE(kindName(d.kind), QString("active (DM1)"));

    //the top three SPN bits sit in byte 2 over the FMI; byte 3's top bit is the conversion method
    QVERIFY(decodeJ1939(QByteArray::fromHex("10FF341283850000"), true, &r));
    QCOMPARE(r.kind, Kind::J1939Previous);
    QCOMPARE(r.dtcs.count(), 1);
    d = r.dtcs.first();
    QCOMPARE(d.text(), QString("SPN 266804 FMI 3"));
    QCOMPARE(d.status, quint8(5));
    QCOMPARE(statusText(d), QString("red stop, 5 occurrences"));
    QVERIFY(warningLamp(d));
    QCOMPARE(kindName(d.kind), QString("previously active (DM2)"));
    QCOMPARE(j1939LampText(0x00), QString());
    QCOMPARE(j1939LampText(0xFF), QString()); //11: not available
    QCOMPARE(j1939LampText(0x05), QString("amber warning, protect"));
    d.lamps = 0x04;
    QVERIFY(!warningLamp(d)); //amber alone isn't the warning lamp

    //an ECU with nothing to report sends zeros; too short is no DM at all
    QVERIFY(decodeJ1939(QByteArray::fromHex("00FF00000000FFFF"), false, &r));
    QVERIFY(r.dtcs.isEmpty());
    QVERIFY(!decodeJ1939(QByteArray::fromHex("00FF0000"), false, &r));

    //KWP2000 ReadDTCsByStatus: a count, then code and status
    QVERIFY(decode(QByteArray::fromHex("580203 01E0 042020"), &r));
    QCOMPARE(r.kind, Kind::Kwp);
    QCOMPARE(r.dtcs.count(), 2);
    QCOMPARE(r.dtcs[0].text(), QString("P0301"));
    QCOMPARE(r.dtcs[0].status, quint8(0xE0));
    QCOMPARE(statusText(r.dtcs[0]), QString("present now, warning lamp"));
    QVERIFY(warningLamp(r.dtcs[0]));
    QCOMPARE(r.dtcs[1].text(), QString("P0420"));
    QCOMPARE(statusText(r.dtcs[1]), QString("stored"));
    QVERIFY(!warningLamp(r.dtcs[1]));
    QCOMPARE(sourceOf(Kind::Kwp), QString("kwp"));
    QCOMPARE(kindName(Kind::Kwp), QString("KWP2000"));
    QCOMPARE(kwpStatusText(0x40), QString("intermittent"));
    QCOMPARE(kwpStatusText(0x00), QString("not detected"));
    Dtc gone;
    gone.kind = Kind::Kwp;
    gone.status = 0x00;
    QVERIFY(!isActive(gone));
    QVERIFY(decode(QByteArray::fromHex("5800"), &r));
    QVERIFY(r.dtcs.isEmpty());
    QVERIFY(!decode(QByteArray::fromHex("580203"), &r)); //cut short
    QCOMPARE(sourceOf(Kind::ObdStored), QString("obd"));
    QCOMPARE(sourceOf(Kind::Uds), QString("uds"));
}

void TestDashboard::testJ1939Transport()
{
    const QByteArray bam = QByteArray::fromHex("200A0002FFCAFE00"); //10 bytes in 2 packets, PGN 0xFECA
    const QByteArray dt1 = QByteArray::fromHex("0144FF6E00000134");
    const QByteArray dt2 = QByteArray::fromHex("02128385FFFFFFFF");
    J1939TransportListener l;
    quint32 pgn = 0;
    quint8 sa = 0;
    QByteArray msg;
    QVERIFY(!l.feed(0, 0x1CECFF03, bam, &pgn, &sa, &msg));
    QVERIFY(!l.feed(0, 0x1CEBFF03, dt1, &pgn, &sa, &msg));
    QVERIFY(l.feed(0, 0x1CEBFF03, dt2, &pgn, &sa, &msg));
    QCOMPARE(pgn, DtcDecode::PgnDm1);
    QCOMPARE(sa, quint8(3));
    QCOMPARE(msg, QByteArray::fromHex("44FF6E00000134128385")); //cut to the announced size
    DtcDecode::Reply r;
    QVERIFY(DtcDecode::decodeJ1939(msg, false, &r));
    QCOMPARE(r.dtcs.count(), 2);
    QCOMPARE(r.dtcs[1].text(), QString("SPN 266804 FMI 3"));
    QCOMPARE(r.dtcs[1].lamps, quint8(0x44));

    //a missed packet drops the message
    QVERIFY(!l.feed(0, 0x1CECFF03, bam, &pgn, &sa, &msg));
    QVERIFY(!l.feed(0, 0x1CEBFF03, dt2, &pgn, &sa, &msg));
    QVERIFY(!l.feed(0, 0x1CEBFF03, dt1, &pgn, &sa, &msg));
    QVERIFY(!l.feed(0, 0x1CEBFF03, dt2, &pgn, &sa, &msg));

    //so does an abort
    QVERIFY(!l.feed(0, 0x1CECFF03, bam, &pgn, &sa, &msg));
    QVERIFY(!l.feed(0, 0x1CEBFF03, dt1, &pgn, &sa, &msg));
    QVERIFY(!l.feed(0, 0x1CECFF03, QByteArray::fromHex("FF01FFFFFFCAFE00"), &pgn, &sa, &msg));
    QVERIFY(!l.feed(0, 0x1CEBFF03, dt2, &pgn, &sa, &msg));

    //senders and buses are kept apart
    QVERIFY(!l.feed(0, 0x1CECFF03, bam, &pgn, &sa, &msg));
    QVERIFY(!l.feed(1, 0x1CECFF03, bam, &pgn, &sa, &msg));
    QVERIFY(!l.feed(0, 0x1CEBFF03, dt1, &pgn, &sa, &msg));
    QVERIFY(!l.feed(1, 0x1CEBFF03, dt1, &pgn, &sa, &msg));
    QVERIFY(!l.feed(0, 0x1CEBFF05, dt2, &pgn, &sa, &msg)); //another sender: nothing to add to
    QVERIFY(l.feed(1, 0x1CEBFF03, dt2, &pgn, &sa, &msg));
    QVERIFY(l.feed(0, 0x1CEBFF03, dt2, &pgn, &sa, &msg));

    //to one address (RTS/CTS): it reads the data while the two ECUs talk; the CTS is skipped
    QVERIFY(!l.feed(0, 0x1CECF903, QByteArray::fromHex("100A0002FFCBFE00"), &pgn, &sa, &msg));
    QVERIFY(!l.feed(0, 0x1CEC03F9, QByteArray::fromHex("1102 01FFFFCBFE00"), &pgn, &sa, &msg));
    QVERIFY(!l.feed(0, 0x1CEBF903, dt1, &pgn, &sa, &msg));
    QVERIFY(l.feed(0, 0x1CEBF903, dt2, &pgn, &sa, &msg));
    QCOMPARE(pgn, DtcDecode::PgnDm2);

    //sizes that don't add up are ignored
    QVERIFY(!l.feed(0, 0x1CECFF03, QByteArray::fromHex("20140002FFCAFE00"), &pgn, &sa, &msg)); //20 bytes in 2
    QVERIFY(!l.feed(0, 0x1CEBFF03, dt1, &pgn, &sa, &msg));
    QVERIFY(!l.feed(0, 0x1CEBFF03, dt2, &pgn, &sa, &msg));
    QVERIFY(!l.feed(0, 0x18FECA00, QByteArray::fromHex("44FF6E000001FFFF"), &pgn, &sa, &msg)); //not transport
}

//J1939 from two ECUs and a KWP2000 reply over ISO-TP
QVector<CommFrame> TestDashboard::j1939Frames()
{
    return {frame(0x18FECA00, "44FF6E000001FFFF", 1000000),
            frame(0x7E8, "0558010301E0AAAA", 1500000),
            frame(0x18FECA00, "44FF6E000002FFFF", 2000000),
            frame(0x1CECFF03, "200A0002FFCAFE00", 2500000),
            frame(0x1CEBFF03, "0144FF6E00000134", 2510000),
            frame(0x1CEBFF03, "02128385FFFFFFFF", 2520000),
            frame(0x18FECB00, "00FF5B00030AFFFF", 3000000),
            frame(0x18FECA00, "00FF00000000FFFF", 4000000),
            frame(0x100, "00", 6000000)};
}

//Trouble codes an ECU broadcasts in a message of its own, taking turns when it has several
void TestDashboard::testDbcTextEncodings()
{
    //told apart
    QCOMPARE(DbcText::detect("SG_ T : 0|8@1+ (1,0) [0|0] \"degC\" X"), DbcText::Utf8);
    QCOMPARE(DbcText::detect(QString::fromUtf8("\"\u00B0C\" \"\u2103\"").toUtf8()), DbcText::Utf8);
    QCOMPARE(DbcText::detect(QByteArray("\"\xA1\xE6\" \"\xA3\xA5\"")), DbcText::Gbk);
    QCOMPARE(DbcText::detect(QByteArray("\"\xB0" "C\" \"\xB5s\"")), DbcText::Latin1);
    QCOMPARE(DbcText::detect(QByteArray("caf\xE9")), DbcText::Latin1); //a high byte at the very end
    //decoded
    const QString celsius = QString(QChar(0x2103)), percent = QString(QChar(0xFF05));
    QCOMPARE(DbcText::decode(QByteArray("\xA1\xE6"), DbcText::Gbk), celsius);
    QCOMPARE(DbcText::decode(QByteArray("a\xA3\xA5z"), DbcText::Gbk), "a" + percent + "z");
    QCOMPARE(DbcText::decode(QByteArray("\xB0" "C"), DbcText::Latin1), QString(QChar(0xB0)) + "C");
    QCOMPARE(DbcText::decode(QByteArray("\xE2\x84\x83"), DbcText::Utf8), celsius);
    //and without any codec, the characters units are made of
    QCOMPARE(DbcText::decodeGbkSymbols(QByteArray("\xA1\xE6 \xA3\xA5 \xA1\xE3 \xA6\xB8 \xA6\xCC")),
             celsius + " " + percent + " " + QChar(0xB0) + " " + QChar(0x3A9) + " " + QChar(0x3BC));
    QCOMPARE(DbcText::decodeGbkSymbols(QByteArray("\xA6\xA1\xA6\xB1\xA6\xB2\xA6\xC1\xA6\xD8")),
             QString() + QChar(0x391) + QChar(0x3A1) + QChar(0x3A3) + QChar(0x3B1) + QChar(0x3C9));
    QCOMPARE(DbcText::decodeGbkSymbols(QByteArray("\xD6\xD0")), QString(QChar(0xFFFD))); //a Chinese character

    //a GBK file loads with its units right, where they were two "unknown character" marks each
    auto unitsOf = [&](const QByteArray &celsiusBytes, const QByteArray &percentBytes) {
        const QString path = dir.filePath("encoded.dbc");
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly)) return QStringList();
        file.write("VERSION \"\"\n\nBU_: ECU\n\nBO_ 256 COOLING: 8 ECU\n"
                   " SG_ InletTemp : 0|12@1+ (0.1,-40) [-40|4055] \"" + celsiusBytes + "\"  ECU\n"
                   " SG_ Duty : 16|8@1+ (1,0) [0|100] \"" + percentBytes + "\"  ECU\n"
                   " SG_ Speed : 24|16@1+ (1,0) [0|0] \"rpm\"  ECU\n\n");
        file.close();
        dbc->removeAllFiles();
        DBCFile *loaded = dbc->loadDBCFile(path);
        if (!loaded) return QStringList();
        DBC_MESSAGE *msg = loaded->messageHandler->findMsgByID(256);
        if (!msg) return QStringList();
        QStringList units;
        for (const char *name : {"InletTemp", "Duty", "Speed"})
        {
            DBC_SIGNAL *sig = msg->sigHandler->findSignalByName(name);
            units << (sig ? sig->unitName : QString("(no signal)"));
        }
        return units;
    };
    QCOMPARE(unitsOf("\xA1\xE6", "\xA3\xA5"), QStringList({celsius, percent, "rpm"}));              //GBK
    QCOMPARE(unitsOf("\xB0" "C", "%"), QStringList({QString(QChar(0xB0)) + "C", "%", "rpm"}));      //Latin-1
    QCOMPARE(unitsOf("\xC2\xB0" "C", "%"), QStringList({QString(QChar(0xB0)) + "C", "%", "rpm"}));  //UTF-8
    QCOMPARE(unitsOf("degC", "%"), QStringList({"degC", "%", "rpm"}));                              //ASCII
    dbc->removeAllFiles();
}

void TestDashboard::testDtcBroadcast()
{
    QList<DtcBroadcast> list;
    QString error;
    QVERIFY2(DtcSettings::parseBroadcasts("EMS = 0x18AAFAF1 @0; BMS 1 = 18AA2701 bytes 1-3 none FFFFFF\nLow = 0x123",
                                          &list, &error), qPrintable(error));
    QCOMPARE(list.count(), 3);
    QCOMPARE(list[0].name, QString("EMS"));
    QCOMPARE(list[0].id, quint32(0x18AAFAF1));
    QVERIFY(list[0].extended);
    QCOMPARE(list[0].bus, 0);
    QCOMPARE(list[0].firstByte, 0);
    QCOMPARE(list[0].bytes, 3);
    QCOMPARE(list[0].none, quint32(0));
    QCOMPARE(list[1].name, QString("BMS 1"));
    QCOMPARE(list[1].bus, -1);
    QCOMPARE(list[1].firstByte, 1);
    QCOMPARE(list[1].bytes, 3);
    QCOMPARE(list[1].none, quint32(0xFFFFFF));
    QVERIFY(!list[2].extended);
    DtcSettings s;
    s.broadcasts = list;
    QCOMPARE(s.broadcastsText(), QString("EMS = 0x18AAFAF1 @0; BMS 1 = 0x18AA2701 bytes 1-3 none 0xFFFFFF; Low = 0x123"));
    QCOMPARE(DtcSettings::fromJson(s.toJson()), s);
    QVERIFY(s.broadcastFor(0, 0x18AAFAF1, true));
    QVERIFY(!s.broadcastFor(1, 0x18AAFAF1, true)); //that one is for bus 0
    QVERIFY(s.broadcastFor(5, 0x18AA2701, true));
    QVERIFY(!s.broadcastFor(0, 0x123, true));      //an 11-bit ID
    QVERIFY(!DtcSettings::parseBroadcasts("EMS 0x18AAFAF1", &list, &error));
    QVERIFY(error.contains("EMS 0x18AAFAF1"));
    QVERIFY(!DtcSettings::parseBroadcasts("EMS = 0x18AAFAF1 bytes 5-9", &list, &error));
    QVERIFY(!DtcSettings::parseBroadcasts("EMS = 0x18AAFAF1 bytes 0-5", &list, &error)); //more than four bytes
    QVERIFY(DtcSettings::parseBroadcasts("", &list, &error));
    QVERIFY(list.isEmpty());
    QVERIFY(!DtcSettings().toJson().contains("broadcast"));

    //a descriptions file beside the dashboard
    QCOMPARE(DtcSettings::descriptionsPath("codes.csv", "/some/where/dash.sdash"), QString("/some/where/codes.csv"));
    QCOMPARE(DtcSettings::descriptionsPath("codes.csv", QString()), QString("codes.csv"));
    QCOMPARE(DtcSettings::descriptionsPath(QString(), "/some/where/dash.sdash"), QString());

    DtcTracker t;
    DtcSettings cfg;
    QVERIFY(DtcSettings::parseBroadcasts("EMS = 0x18AAFAF1 @0", &cfg.broadcasts, &error));
    t.setSettings(cfg);
    DtcDescriptions d;
    QVERIFY2(d.parse("code,description,ecu\nC10987,AC meter timeout,18AAFAF1\n094800,No grid\nC10987,someone else's,0x7E8\n",
                     &error), qPrintable(error));
    QCOMPARE(d.count(), 3);
    t.setDescriptions(d);

    qint64 us = 1000000;
    auto send = [&](const char *code, int bus = 0) {
        const bool changed = t.feed(frame(0x18AAFAF1, QByteArray(code) + "FFFFFFFFFF", us, bus), us);
        us += 200000;
        return changed;
    };
    auto turn = [&](const char *code) { for (int i = 0; i < 5; i++) send(code); }; //a second of it, as the ECU does

    QVERIFY(send("C10987"));
    QCOMPARE(t.appeared().count(), 1);
    QVERIFY(t.appeared().first().firstTime);
    QCOMPARE(t.appeared().first().entry.description, QString("AC meter timeout"));
    for (int i = 0; i < 4; i++) send("C10987");
    turn("094800");
    turn("094900");
    turn("C10987");
    turn("094800");
    turn("094900");
    QCOMPARE(dtcSummary(t.entries()), QStringList({"18aafaf1 C10987 broadcast x2 present", "18aafaf1 094800 broadcast x2 present",
                                                   "18aafaf1 094900 broadcast x2 present"}));
    QList<DtcEntry> entries = t.entries();
    QCOMPARE(entries[0].ecuText(), QString("EMS"));
    QCOMPARE(entries[0].description, QString("AC meter timeout"));
    QCOMPARE(entries[1].description, QString("No grid"));
    QVERIFY(entries[2].description.isEmpty());
    QCOMPARE(entries[0].firstUs, qint64(1000000));
    QCOMPARE(DtcDecode::sourceOf(entries[0].dtc.kind), QString("broadcast"));
    QCOMPARE(t.presentCount(), 3);
    QCOMPARE(t.events().count(), 3);
    QVERIFY(t.replyCount() > 0);

    //the same ID on another bus isn't this message
    QVERIFY(!send("0A0B0C", 2));
    QCOMPARE(t.entries().count(), 3);

    //one code clears: the ECU goes round the other two, and after two rounds without it, it is gone
    turn("C10987");
    turn("094800");
    QCOMPARE(t.presentCount(), 3);
    for (int round = 0; round < 2; round++) { turn("C10987"); turn("094800"); }
    QCOMPARE(dtcSummary(t.entries()), QStringList({"18aafaf1 C10987 broadcast x5 present", "18aafaf1 094800 broadcast x5 present",
                                                   "18aafaf1 094900 broadcast x2 gone"}));
    QVERIFY(!t.events().last().appeared);
    QCOMPARE(t.events().last().entry.dtc.text(), QString("094900"));

    //one code alone for more than 5 s: the other is gone
    for (int i = 0; i < 20; i++) send("C10987");
    QCOMPARE(t.presentCount(), 2);
    for (int i = 0; i < 10; i++) send("C10987");
    QCOMPARE(dtcSummary(t.entries()), QStringList({"18aafaf1 C10987 broadcast x6 present", "18aafaf1 094800 broadcast x5 gone",
                                                   "18aafaf1 094900 broadcast x2 gone"}));

    //it comes back: present again, and that is an event, but not a first time
    QVERIFY(send("094900"));
    QCOMPARE(t.appeared().count(), 1);
    QVERIFY(!t.appeared().first().firstTime);
    QCOMPARE(t.presentCount(), 2);

    //"no code": everything is gone
    QVERIFY(send("000000"));
    QCOMPARE(t.presentCount(), 0);
    QVERIFY(!send("000000")); //and nothing more to say
    QVERIFY(!t.feed(frame(0x18AAFAF1, "C1", us), us)); //too short to hold a code

    t.clear();
    QVERIFY(t.entries().isEmpty());
    QVERIFY(send("094800"));
    QCOMPARE(dtcSummary(t.entries()), QStringList({"18aafaf1 094800 broadcast x1 present"}));

    //in the list they sit in the order of their numbers whichever was seen last, the cleared ones below
    frames.clear();
    DashboardWindow window(&frames, dbc, 1);
    window.resize(900, 500);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    window.setDtcSettings(cfg);
    auto *widget = qobject_cast<DtcListWidget *>(window.addDtcList());
    QVERIFY(widget);
    DashWidgetConfig listCfg = widget->config();
    listCfg.setDtcSource("broadcast");
    widget = qobject_cast<DtcListWidget *>(window.applyConfig(widget, listCfg));
    QVERIFY(widget);
    auto texts = [&]() {
        QStringList codes;
        for (const DtcEntry &e : widget->rows()) codes << e.dtc.text() + (e.present ? "" : " gone");
        return codes;
    };
    qint64 at = 1000000;
    auto add = [&](const char *code) {
        for (int i = 0; i < 5; i++, at += 200000) frames.append(frame(0x18AAFAF1, QByteArray(code) + "FFFFFFFFFF", at));
        window.signalHub()->framesUpdated(frames, 5);
    };
    add("C10987");
    add("094900");
    add("094800");
    QCOMPARE(texts(), QStringList({"094800", "094900", "C10987"}));
    add("C10987");
    QCOMPARE(texts(), QStringList({"094800", "094900", "C10987"})); //still, though C10987 is the latest
    for (int round = 0; round < 3; round++) { add("094900"); add("C10987"); } //094800 has gone
    QCOMPARE(texts(), QStringList({"094900", "C10987", "094800 gone"}));
}

void TestDashboard::testDtcJ1939Tracker()
{
    frames = j1939Frames();
    QVERIFY(frames.first().hasExtendedFrameFormat());
    SignalHub hub(dbc);
    DtcTracker &t = hub.dtcTracker();
    t.addUser();
    for (int i = 0; i < frames.count(); i++)
        hub.framesUpdated(frames.mid(0, i + 1), 1);
    const QStringList live = dtcSummary(t.entries());
    QCOMPARE(live, QStringList({"0 SPN 110 FMI 0 active (DM1) x2 gone", "7e8 P0301 KWP2000 x1 present",
                                "3 SPN 110 FMI 0 active (DM1) x1 present", "3 SPN 266804 FMI 3 active (DM1) x1 present",
                                "0 SPN 91 FMI 3 previously active (DM2) x1 present"}));
    QList<DtcEntry> e = t.entries();
    QCOMPARE(e[0].dtc.status, quint8(2)); //the latest occurrence count
    QCOMPARE(e[0].ecuText(), QString("SA 0x00"));
    QCOMPARE(e[1].ecuText(), QString("0x7E8"));
    QCOMPARE(e[2].ecuText(), QString("SA 0x03"));
    QCOMPARE(e[2].frameId, 0x1CEBFF03u);
    QCOMPARE(e[0].frameId, 0x18FECA00u);
    QCOMPARE(e[3].dtc.lamps, quint8(0x44));

    //SA 0x03's DM1 stopped at 2.5 s: stale by 6 s; DM2 and KWP2000 codes don't go stale
    QVERIFY(!e[0].stale);
    QVERIFY(!e[1].stale);
    QVERIFY(e[2].stale);
    QVERIFY(e[3].stale);
    QVERIFY(!e[4].stale);
    hub.reviewFrames(frames, 4500000);
    e = t.entries();
    QVERIFY(!e[2].stale);
    QCOMPARE(e[0].present, false); //the empty DM1 at 4 s
    hub.reviewFrames(frames, 3500000);
    e = t.entries();
    QVERIFY(e[0].present);
    hub.reloadFromFrames(frames);
    QCOMPARE(dtcSummary(t.entries()), live);

    //a reload gives the same list
    hub.framesUpdated(frames, -2);
    QCOMPARE(dtcSummary(t.entries()), live);

    //J1939 switched off: only the KWP2000 reply is left
    DtcSettings s;
    s.j1939 = false;
    t.setSettings(s);
    hub.framesUpdated(frames, -2);
    QCOMPARE(dtcSummary(t.entries()), QStringList({"7e8 P0301 KWP2000 x1 present"}));

    //saved only when off
    QVERIFY(!DtcSettings().toJson().contains("j1939"));
    QCOMPARE(s.toJson().value("j1939").toBool(true), false);
    QCOMPARE(DtcSettings::fromJson(s.toJson()), s);
    QVERIFY(DtcSettings::fromJson(QJsonObject()).j1939);
    QVERIFY(!(s == DtcSettings()));
    DtcSettingsDialog dialog(s);
    QCOMPARE(dialog.settings().j1939, false);
    t.removeUser();

    //descriptions for J1939 codes, written as the list shows them; the ECU is the source address
    DtcDescriptions descriptions;
    QVERIFY(descriptions.parse("code,description,ecu\nSPN 110 FMI 0,Coolant temperature high\n"
                               "spn91,Accelerator pedal\nSPN 0110,Coolant temperature,0x03\n", nullptr));
    QCOMPARE(descriptions.count(), 3);
    DtcDecode::Dtc d;
    d.kind = DtcDecode::Kind::J1939Active;
    d.code = 110u << 5;
    QCOMPARE(descriptions.lookup(d, 0), QString("Coolant temperature high"));
    d.code = (110u << 5) | 1u;
    QCOMPARE(descriptions.lookup(d, 3), QString("Coolant temperature"));
    QCOMPARE(descriptions.lookup(d, 0), QString());
    d.code = (91u << 5) | 3u;
    QCOMPARE(descriptions.lookup(d, 0), QString("Accelerator pedal"));
    QString error;
    QVERIFY(!descriptions.parse("P0301,Misfire\nSPN x,Nothing\n", &error));
    QVERIFY(error.contains("Line 2"));
}

void TestDashboard::testDtcJ1939List()
{
    frames = j1939Frames();
    DashboardWindow window(&frames, dbc, 1);
    window.resize(1100, 640);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *list = qobject_cast<DtcListWidget *>(window.addDtcList());
    QVERIFY(list);
    QCOMPARE(list->rows().count(), 5);

    DashWidgetConfig cfg = list->config();
    cfg.setDtcSource("j1939");
    list = qobject_cast<DtcListWidget *>(window.applyConfig(list, cfg));
    QCOMPARE(list->rows().count(), 4);
    cfg.setDtcSource("kwp");
    list = qobject_cast<DtcListWidget *>(window.applyConfig(list, cfg));
    QCOMPARE(list->rows().count(), 1);
    QCOMPARE(list->rows().first().dtc.text(), QString("P0301"));
    cfg.setDtcSource("obd");
    list = qobject_cast<DtcListWidget *>(window.applyConfig(list, cfg));
    QCOMPARE(list->rows().count(), 0);
    cfg.setDtcSource("j1939");
    cfg.setPresentOnly(true);
    list = qobject_cast<DtcListWidget *>(window.applyConfig(list, cfg));
    QCOMPARE(list->rows().count(), 3); //stale codes still count as present

    //the source box offers the new kinds
    DashWidgetDialog dialog(list->config(), dbc, window.signalHub(), 1, 12);
    QCOMPARE(dialog.config().dtcSource(), QString("j1939"));

    //a click goes to the frame the code came in
    list->resize(900, 300);
    list->grab();
    int rowY = -1;
    for (int y = 0; y < list->height() && rowY < 0; y++)
        if (list->rowAt(QPoint(20, y)) == 0) rowY = y + 3;
    QVERIFY(rowY > 0);
    const DtcEntry first = list->rows().first();
    QSignalSpy sent(&window, &DashboardWindow::sendCenterTimeID);
    QTest::mouseClick(list, Qt::LeftButton, {}, QPoint(20, rowY));
    QCOMPARE(sent.count(), 1);
    QCOMPARE(sent.first().at(0).toUInt(), first.frameId);
    window.endReview();

    //trigger patterns: "SPN 110" keeps its space; FMI is optional
    DtcEntry entry = first;
    entry.dtc.kind = DtcDecode::Kind::J1939Active;
    entry.dtc.code = (110u << 5) | 3u;
    QVERIFY(SignalHub::dtcMatches("SPN 110", entry));
    QVERIFY(SignalHub::dtcMatches("spn110 fmi 3", entry));
    QVERIFY(SignalHub::dtcMatches("P0301, SPN 110 FMI 3", entry));
    QVERIFY(SignalHub::dtcMatches("SPN 11*", entry));
    QVERIFY(!SignalHub::dtcMatches("SPN 110 FMI 4", entry));
    QVERIFY(!SignalHub::dtcMatches("SPN 11", entry));
    QVERIFY(!SignalHub::dtcMatches("110", entry));

    list->resize(700, 260);
    QImage shot = list->grab().toImage();
    QVERIFY(!shot.isNull());
    const QString shots = qEnvironmentVariable("SAVVYCAN_SCREENSHOTS");
    if (!shots.isEmpty()) shot.save(QDir(shots).filePath("dashboard-dtc-j1939.png"));
}

// ---------- phase 5f: clearing DTCs from the list ----------

void TestDashboard::testDtcPollerLink()
{
    frames.clear();
    DashboardWindow window(&frames, dbc, 2);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *list = qobject_cast<DtcListWidget *>(window.addDtcList());
    QVERIFY(list);
    QString error;
    QVERIFY(window.saveFile(dir.filePath("poller.sdash"), &error));
    QVERIFY(!window.isDirty());

    //a gateway answering 19 02 on 0x7A8, which DTC Settings doesn't read
    frames << frame(0x7A8, "075902FF03011C2F", 1000000, 1);
    window.updatedFrames(1);
    QVERIFY(list->rows().isEmpty());
    QVERIFY(!window.pollerStatus().exists);

    //the poller lists it: read from now on, on the poller's bus; what was there isn't read again
    PollerStatus poller;
    poller.exists = true;
    poller.bus = 1;
    poller.udsEcus = {{"Gateway", 0x7A0, 0x7A8}};
    window.pollerChanged(poller);
    QCOMPARE(window.pollerStatus(), poller);
    QVERIFY(list->rows().isEmpty());
    frames << frame(0x7A8, "075902FF04201C2F", 2000000, 1);
    window.updatedFrames(1);
    QCOMPARE(list->rows().count(), 1);
    QCOMPARE(list->rows()[0].dtc.text(), QString("P0420-1C"));
    QCOMPARE(list->rows()[0].ecu, 0x7A8u);
    QCOMPARE(list->rows()[0].bus, 1);
    frames << frame(0x7A8, "075902FF01711C2F", 3000000, 0); //another bus: not the poller's
    window.updatedFrames(1);
    QCOMPARE(list->rows().count(), 1);

    //not saved, and the dashboard isn't changed by it
    QVERIFY(!window.isDirty());
    QVERIFY(window.currentLayout().dtc.isEmpty());
    QCOMPARE(window.dtcSettings(), DtcSettings{});

    //the tracker: normal addressing, and 29-bit IDs only in 29-bit frames
    DtcTracker &t = window.signalHub()->dtcTracker();
    QVERIFY(t.isLinkedReplyId(1, 0x7A8, false));
    QVERIFY(!t.isLinkedReplyId(0, 0x7A8, false));
    QVERIFY(!t.isLinkedReplyId(1, 0x7A8, true));
    poller.udsEcus.append({QString(), 0x18DA58F1, 0x18DAF158});
    window.pollerChanged(poller);
    QVERIFY(t.isLinkedReplyId(1, 0x18DAF158, true));
    QVERIFY(!t.isLinkedReplyId(1, 0x18DAF158, false));
    DtcSettings addressed; //extended addressing on the extra IDs doesn't apply to the poller's
    addressed.extendedAddressing = true;
    t.setSettings(addressed);
    window.updatedFrames(-2);
    QCOMPARE(list->rows().count(), 2); //read again with the settings: both of the poller's bus-1 replies
    t.setSettings(DtcSettings{});
    window.updatedFrames(-2);
    QCOMPARE(list->rows().count(), 2);

    //DTC Settings shows them, not before the poller window exists
    DtcSettingsDialog dialog(window.dtcSettings());
    QVERIFY(dialog.pollerText().isEmpty());
    dialog.setPollerStatus(PollerStatus{});
    QVERIFY(dialog.pollerText().isEmpty());
    dialog.setPollerStatus(poller);
    QCOMPARE(dialog.pollerText(), QString("From the OBD-II Poller (bus 1, not saved): Gateway 0x7A8, 0x18DAF158"));
    PollerStatus none;
    none.exists = true;
    QCOMPARE(DtcSettingsDialog::pollerIdsText(none), QString("From the OBD-II Poller: no UDS ECUs listed there."));

    //listed no more: no longer read, and what's in the list stays
    window.pollerChanged(none);
    const int before = int(list->rows().count());
    frames << frame(0x7A8, "075902FF03001C2F", 4000000, 1);
    window.updatedFrames(1);
    QCOMPARE(int(list->rows().count()), before);
    QVERIFY(!window.isDirty());
}

void TestDashboard::testDtcPollerHints()
{
    DtcSettings defaults;
    PollerStatus p;
    for (const QString &source : {"all", "obd", "uds", "kwp", "j1939"})
        QVERIFY(DtcListWidget::pollerHints(source, p, defaults).isEmpty()); //no poller: nothing to say
    p.exists = true;
    QVERIFY(DtcListWidget::pollerHints("obd", p, defaults).isEmpty()); //a poller that reads no codes

    p.dtcIntervalMs = 5000;
    p.udsEcus = {{"Gateway", 0x7A0, 0x7A8}};
    QVERIFY(DtcListWidget::pollerHints("all", p, defaults).isEmpty());
    QCOMPARE(DtcListWidget::pollerHints("obd", p, defaults),
             QStringList{"The OBD-II Poller also reads UDS (1 ECU) codes; this list shows OBD-II codes only (Properties)."});
    QCOMPARE(DtcListWidget::pollerHints("uds", p, defaults),
             QStringList{"The OBD-II Poller also reads OBD-II codes; this list shows UDS codes only (Properties)."});
    p.udsEcus.append({"BCM", 0x7A1, 0x7A9});
    QCOMPARE(DtcListWidget::pollerHints("j1939", p, defaults),
             QStringList{"The OBD-II Poller also reads OBD-II and UDS (2 ECUs) codes; this list shows J1939 codes only "
                         "(Properties)."});
    QCOMPARE(DtcListWidget::pollerHints("kwp", p, defaults).first(),
             QString("The OBD-II Poller also reads OBD-II and UDS (2 ECUs) codes; this list shows KWP2000 codes only "
                     "(Properties)."));

    //DTC Settings not reading the poller's OBD-II replies
    DtcSettings no11 = defaults;
    no11.obd11Bit = false;
    QCOMPARE(DtcListWidget::pollerHints("all", p, no11),
             QStringList{"The OBD-II Poller asks 0x7DF, but DTC Settings doesn't read 0x7E8-0x7EF."});
    QCOMPARE(DtcListWidget::pollerHints("obd", p, no11).size(), 2);
    QCOMPARE(DtcListWidget::pollerHints("uds", p, no11).size(), 1); //a UDS list doesn't show OBD-II codes anyway
    no11.extraIds = {{0x7E0, 0x7EF}};
    QVERIFY(DtcListWidget::pollerHints("all", p, no11).isEmpty()); //read as extra IDs
    p.addressing29 = true;
    QVERIFY(DtcListWidget::pollerHints("all", p, no11).isEmpty());
    DtcSettings no29 = defaults;
    no29.obd29Bit = false;
    QCOMPARE(DtcListWidget::pollerHints("all", p, no29),
             QStringList{"The OBD-II Poller asks 0x18DB33F1, but DTC Settings doesn't read 0x18DAF1xx."});
    p.dtcIntervalMs = 0; //only UDS codes read: nothing about OBD-II addressing
    QVERIFY(DtcListWidget::pollerHints("all", p, no29).isEmpty());

    //in the window: a list showing OBD-II only, with the poller reading UDS codes
    frames = dtcFrames();
    DashboardWindow window(&frames, dbc, 1);
    window.resize(1000, 600);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *list = qobject_cast<DtcListWidget *>(window.addDtcList());
    QVERIFY(list);
    QVERIFY(list->pollerHints().isEmpty());
    PollerStatus status;
    status.exists = true;
    status.udsEcus = {{"Gateway", 0x7A0, 0x7A8}};
    window.pollerChanged(status);
    QVERIFY(list->pollerHints().isEmpty()); //an "all" list shows them
    DashWidgetConfig cfg = list->config();
    cfg.setDtcSource("obd");
    list = qobject_cast<DtcListWidget *>(window.applyConfig(list, cfg));
    QCOMPARE(list->pollerHints().size(), 1);
    list->resize(700, 300);
    QVERIFY(!list->grab().isNull()); //rows and the hint line
    cfg.setDtcSource("kwp"); //no KWP2000 codes: the empty text and the hint
    list = qobject_cast<DtcListWidget *>(window.applyConfig(list, cfg));
    QVERIFY(list->rows().isEmpty());
    QCOMPARE(list->pollerHints().size(), 1);
    QVERIFY(!list->grab().isNull());
}

//A stand-in for the OBD-II Poller behind the link (phase 9c): what it was asked, and the status it would report,
//passed back at once (the real one comes a moment later)
struct FakePoller
{
    PollerStatus status;
    QStringList calls;
    DashboardWindow *window = nullptr;

    void push() { if (window) window->pollerChanged(status); }
    void apply(const OBD2PollSet::PollSet &set)
    {
        status.exists = true;
        status.bus = set.bus;
        status.addressing29 = set.addressing29;
        status.items.clear();
        for (const OBD2PollSet::Item &i : set.items) status.items.append({i.ecu, i.pid, i.intervalMs});
        status.dtcIntervalMs = set.dtcIntervalMs;
        status.udsEcus.clear();
        for (const OBD2PollSet::UdsEcu &e : set.udsEcus) status.udsEcus.append({e.name, e.request, e.reply});
    }
    void userPolls(const QString &json) //started in the poller window
    {
        OBD2PollSet::PollSet set;
        OBD2PollSet::PollSet::fromJson(QJsonDocument::fromJson(json.toUtf8()).object(), &set);
        apply(set);
        status.running = true;
        status.startedBy.clear();
        push();
    }
    PollerLink link()
    {
        PollerLink l;
        l.readDtcsNow = [this]() { calls << "read"; return QString("Reading."); };
        l.setDtcPolling = [this](bool, int, const QString &) { calls << "dtc"; return QString(); };
        l.usePollSet = [this](const QJsonObject &obd2, PollerLink::Use use, const QString &path) {
            static const char *names[] = {"Load", "Start", "Add", "Replace"};
            calls << QString("%1 %2").arg(names[int(use)], QFileInfo(path).fileName());
            OBD2PollSet::PollSet set;
            OBD2PollSet::PollSet::fromJson(obd2, &set);
            if (use == PollerLink::Use::Add) set = OBD2PollSet::merged(status.pollSet(), set);
            apply(set);
            if (use != PollerLink::Use::Load)
            {
                status.running = true;
                status.startedBy = path;
            }
            push();
            return QString("Polling.");
        };
        l.stopPolling = [this](const QString &path) {
            calls << ("stop " + QFileInfo(path).fileName()).trimmed();
            if (!status.running || (!path.isEmpty() && status.startedBy != path)) return QString();
            status.running = false;
            status.startedBy.clear();
            push();
            return QString("Polling stopped.");
        };
        l.showPoller = [this]() { calls << "show"; };
        l.currentPollSet = [this]() { return status.pollSet().toJson(); };
        l.renameOwner = [this](const QString &from, const QString &to) {
            calls << "rename";
            if (status.startedBy != from) return;
            status.startedBy = to;
            push();
        };
        return l;
    }
};

static const char *astraPolls = R"({"bus": 1, "items": [{"ecu": "0x7E8", "pid": "0x0C"},
    {"ecu": "0x7E8", "pid": "0x05", "intervalMs": 1000}], "dtcIntervalMs": 5000})";

static QString writePollDash(const QString &path, const QString &obd2Json)
{
    DashLayout layout = DashLayout::blank();
    layout.obd2 = QJsonDocument::fromJson(obd2Json.toUtf8()).object();
    QString error;
    layout.save(path, &error);
    return error;
}

void TestDashboard::testPollSetInFile()
{
    //the "obd2" object goes through save and open as it was, with keys this version doesn't know
    QJsonObject obd2 = QJsonDocument::fromJson(astraPolls).object();
    obd2["onOpen"] = "off";
    obd2["comment"] = "the Astra's five PIDs";
    DashLayout layout = DashLayout::blank();
    layout.obd2 = obd2;
    QString error;
    const QString path = dir.filePath("polls.sdash");
    QVERIFY(layout.save(path, &error));
    DashLayout loaded;
    QVERIFY(loaded.load(path, &error));
    QCOMPARE(loaded.obd2, obd2);
    QVERIFY(loaded.extra.isEmpty());
    QVERIFY(!DashLayout::blank().toJson().contains("obd2")); //none: no key

    //pasted: read, said, never started
    DashLayoutImport import(dbc);
    QVERIFY2(import.read(QString(R"({"pages": [{"name": "OBD", "widgets": []}], "obd2": %1})").arg(astraPolls).toUtf8()),
             qPrintable(import.errorString()));
    QCOMPARE(import.layout().obd2, QJsonDocument::fromJson(astraPolls).object());
    bool said = false;
    for (const DashImportNote &note : import.notes())
        said = said || note.text.contains("Polls 2 PIDs from 0x7E8 and DTCs every 5 s on bus 1 with the OBD-II "
                                           "Poller; you'll be asked before it starts");
    QVERIFY(said);
    QVERIFY(import.read(R"({"pages": [{"name": "OBD", "widgets": [{"type": "value", "signals": [{"file": "dash_test.dbc",
        "message": "ENGINE", "signal": "RPM"}]}]}], "obd2": {"items": [{"pid": "0x1FF"}]}})"));
    QVERIFY(import.layout().obd2.isEmpty());
    bool problem = false;
    for (const DashImportNote &note : import.notes())
        problem = problem || (note.kind == DashImportNote::Problem && note.text.contains("can't be read"));
    QVERIFY(problem);

    //pasted onto a dashboard: stored (when it has none), nothing asked of the poller
    DashboardWindow window(&frames, dbc, 1);
    FakePoller poller;
    poller.window = &window;
    window.setPollerLink(poller.link());
    QVERIFY(import.read(QString(R"({"pages": [{"name": "OBD", "widgets": []}], "obd2": %1})").arg(astraPolls).toUtf8()));
    window.addImportedLayout(import.layout(), false);
    QCOMPARE(window.pollSet(), QJsonDocument::fromJson(astraPolls).object());
    QVERIFY(window.isDirty());
    QVERIFY(poller.calls.isEmpty());
    QVERIFY(!window.isPollOfferPending());

    //a poll set that can't be read: said in the status line
    window.setPollSet(QJsonDocument::fromJson(R"({"items": [{"pid": "0x1FF"}]})").object());
    QVERIFY(window.statusText().contains("The OBD-II poll set isn't used: A PID in the poll set can't be read"));
    poller.window = nullptr;
}

void TestDashboard::testPollOffer()
{
    const QString path = dir.filePath("astra.sdash");
    QCOMPARE(writePollDash(path, astraPolls), QString());
    FakePoller poller;
    int sends = 0; //the dashboard never sends for polling
    auto window = std::make_unique<DashboardWindow>(&frames, dbc, 2);
    poller.window = window.get();
    window->setSendCallback([&](const CommFrame &, QString *) { sends++; return true; });
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window.get()));
    QString error;
    QVERIFY(window->openFile(path, &error));

    //no poller link: no bar, the offer waits
    QVERIFY(window->isPollOfferPending());
    QVERIFY(!window->isPollBarShown());
    window->setPollerLink(poller.link());
    QVERIFY(window->isPollBarShown());
    QCOMPARE(window->pollBarText(), QString("This dashboard polls 2 PIDs from 0x7E8 and DTCs every 5 s on bus 1 with "
                                            "the OBD-II Poller."));
    QCOMPARE(window->pollBarButtons(), (QStringList{"Start Polling", "Load Only", "Not Now"}));
    auto *always = window->findChild<QCheckBox *>("pollAlways");
    QVERIFY(always && !always->isHidden());
    QVERIFY(poller.calls.isEmpty()); //nothing without a click

    //Not Now: nothing; the bar goes
    window->answerPollOffer(DashboardWindow::PollAnswer::NotNow);
    QVERIFY(!window->isPollBarShown());
    QVERIFY(poller.calls.isEmpty());

    //Load Only: into the poller, not started
    window->offerPollSet();
    QVERIFY(window->isPollBarShown());
    window->answerPollOffer(DashboardWindow::PollAnswer::LoadOnly);
    QCOMPARE(poller.calls, QStringList{"Load astra.sdash"});
    QVERIFY(!window->isPollBarShown());

    //Start: started for this file; the polling line with Stop and Show Poller
    window->offerPollSet();
    window->findChild<QPushButton *>("pollStart")->click();
    QCOMPARE(poller.calls.last(), QString("Start astra.sdash"));
    QCOMPARE(poller.status.startedBy, QFileInfo(path).absoluteFilePath());
    QCOMPARE(window->pollBarText(), QString("Polling for this dashboard: 2 PIDs from 0x7E8 and DTCs every 5 s on bus 1."));
    QCOMPARE(window->pollBarButtons(), (QStringList{"Stop", "Show Poller"}));
    QVERIFY(window->statusText().contains("OBD-II Poller: Polling."));
    window->findChild<QPushButton *>("pollShow")->click();
    QCOMPARE(poller.calls.last(), QString("show"));
    window->findChild<QPushButton *>("pollStop")->click();
    QCOMPARE(poller.calls.last(), QString("stop")); //any poll
    QVERIFY(!poller.status.running);
    QVERIFY(!window->isPollBarShown());

    //log review: the offer waits, and can't be answered; Live brings it back
    frames.clear();
    frames << engine(40, 0, 10);
    window->offerPollSet();
    window->reviewAt(0.0);
    QVERIFY(!window->isPollBarShown());
    poller.calls.clear();
    window->answerPollOffer(DashboardWindow::PollAnswer::Start);
    QVERIFY(poller.calls.isEmpty());
    QVERIFY(window->pollerNote().contains("log review"));
    window->endReview();
    QVERIFY(window->isPollBarShown());

    //the poll set's bus can't send: Start waits, with the reason; Load Only can still be used
    window->setBusCheck([](int bus) { return bus == 1 ? QString("Bus 1 is listen-only.") : QString(); });
    window->connectionsChanged();
    QVERIFY(window->pollBarText().endsWith("Can't start: Bus 1 is listen-only."));
    QVERIFY(!window->findChild<QPushButton *>("pollStart")->isEnabled());
    QVERIFY(window->findChild<QPushButton *>("pollLoad")->isEnabled());
    window->setBusCheck([](int) { return QString(); });
    window->connectionsChanged();
    QVERIFY(window->findChild<QPushButton *>("pollStart")->isEnabled());

    //the user polls already: covered, partly covered, another bus
    window->answerPollOffer(DashboardWindow::PollAnswer::NotNow);
    poller.calls.clear();
    poller.userPolls(R"({"bus": 1, "items": [{"ecu": "all", "pid": "0x0C"}, {"ecu": "0x7E8", "pid": "0x05"},
                        {"ecu": "0x7E8", "pid": "0x0D"}], "dtcIntervalMs": 2000})");
    QCOMPARE(window->pollBarText(), QString("The OBD-II Poller is polling 3 PIDs from 2 ECUs and DTCs every 2 s on bus 1."));
    QCOMPARE(window->pollBarButtons(), (QStringList{"Stop", "Show Poller"}));
    window->offerPollSet();
    QVERIFY(!window->isPollOfferPending()); //nothing to ask
    QCOMPARE(window->pollerNote(), QString("Already polling what this dashboard needs."));
    QVERIFY(poller.calls.isEmpty()); //the user's poll stays theirs

    poller.userPolls(R"({"bus": 1, "items": [{"ecu": "0x7E8", "pid": "0x0D"}]})");
    window->offerPollSet();
    QCOMPARE(window->pollBarText(), QString("The OBD-II Poller is polling 1 PID from 0x7E8 on bus 1. This dashboard also "
                                            "needs 2 PIDs from 0x7E8 and DTCs every 5 s on bus 1."));
    QCOMPARE(window->pollBarButtons(), (QStringList{"Add to Current Poll", "Replace", "Not Now"}));
    QVERIFY(always->isHidden());
    window->findChild<QPushButton *>("pollAdd")->click();
    QCOMPARE(poller.calls, QStringList{"Add astra.sdash"});
    QCOMPARE(poller.status.items.size(), 3);
    QCOMPARE(poller.status.startedBy, QFileInfo(path).absoluteFilePath()); //Add takes the poll over

    poller.userPolls(R"({"bus": 0, "items": [{"ecu": "0x7E8", "pid": "0x0C"}]})");
    window->offerPollSet();
    QCOMPARE(window->pollBarButtons(), (QStringList{"Replace", "Not Now"}));
    QVERIFY(window->pollBarText().contains("one poller, one bus"));
    window->answerPollOffer(DashboardWindow::PollAnswer::Replace);
    QCOMPARE(poller.calls.last(), QString("Replace astra.sdash"));
    QCOMPARE(poller.status.bus, 1);

    //Read DTCs with the poller stopped: the dashboard's poll set is loaded first (bus, addressing, UDS ECUs)
    window->stopPolling();
    poller.calls.clear();
    window->readDtcsNow();
    QCOMPARE(poller.calls, (QStringList{"Load astra.sdash", "read"}));

    QCOMPARE(sends, 0);
    poller.window = nullptr;
}

void TestDashboard::testPollAlwaysStart()
{
    const QString path = dir.filePath("always.sdash");
    QCOMPARE(writePollDash(path, astraPolls), QString());
    FakePoller poller;
    auto open = [&](const QString &file) {
        auto w = std::make_unique<DashboardWindow>(&frames, dbc, 2);
        poller.window = w.get();
        w->setPollerLink(poller.link());
        QString error;
        if (!w->openFile(file, &error)) qWarning() << error;
        w->show();
        return w;
    };

    //ticked with Start: remembered for this file and this poll set, on this computer only
    auto window = open(path);
    QVERIFY(window->isPollBarShown());
    QVERIFY(!window->alwaysStartsPolling());
    window->findChild<QCheckBox *>("pollAlways")->setChecked(true);
    window->answerPollOffer(DashboardWindow::PollAnswer::Start);
    QVERIFY(window->alwaysStartsPolling());
    {
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QVERIFY(!file.readAll().contains("lways")); //not in the file
    }
    DashLayout saved;
    QString error;
    QVERIFY(saved.load(path, &error));
    QCOMPARE(saved.obd2, QJsonDocument::fromJson(astraPolls).object());

    //closing stops the poll it started, and offers it again when the window shows
    poller.calls.clear();
    window->hide();
    QCOMPARE(poller.calls, QStringList{"stop always.sdash"});
    QVERIFY(!poller.status.running);
    QVERIFY(window->isPollOfferPending());
    poller.window = nullptr;
    window.reset();

    //next time: started on open, and said so
    poller.calls.clear();
    window = open(path);
    QCOMPARE(poller.calls, QStringList{"Start always.sdash"});
    QCOMPARE(window->pollBarText(), QString("Polling started (this file's choice): 2 PIDs from 0x7E8 and DTCs every 5 s "
                                            "on bus 1."));
    QCOMPARE(window->pollBarButtons(), (QStringList{"Stop", "Don't Start It Again", "Show Poller"}));
    window->findChild<QPushButton *>("pollForget")->click();
    QVERIFY(!window->alwaysStartsPolling());
    QCOMPARE(window->pollBarText(), QString("Polling for this dashboard: 2 PIDs from 0x7E8 and DTCs every 5 s on bus 1."));
    window->setAlwaysStartPolling(true);
    window->stopPolling();
    poller.window = nullptr;
    window.reset();

    //a changed poll set asks again
    QCOMPARE(writePollDash(path, R"({"bus": 1, "items": [{"ecu": "0x7E8", "pid": "0x0D"}]})"), QString());
    poller.calls.clear();
    window = open(path);
    QVERIFY(poller.calls.isEmpty());
    QVERIFY(window->isPollBarShown());
    QCOMPARE(window->pollBarButtons(), (QStringList{"Start Polling", "Load Only", "Not Now"}));
    window->findChild<QCheckBox *>("pollAlways")->setChecked(true);
    window->answerPollOffer(DashboardWindow::PollAnswer::Start);
    window->stopPolling();
    poller.window = nullptr;
    window.reset();

    //...and so does the file moved; "onOpen": "off" never offers; in log review it waits
    const QString moved = dir.filePath("moved.sdash");
    QFile::remove(moved);
    QVERIFY(QFile::copy(path, moved));
    poller.calls.clear();
    window = open(moved);
    QVERIFY(poller.calls.isEmpty());
    QVERIFY(window->isPollOfferPending());
    poller.window = nullptr;
    window.reset();
    QCOMPARE(writePollDash(moved, R"({"bus": 1, "items": [{"pid": "0x0C"}], "onOpen": "off"})"), QString());
    window = open(moved);
    QVERIFY(!window->isPollOfferPending());
    QVERIFY(!window->isPollBarShown());
    poller.window = nullptr;
    window.reset();
    QCOMPARE(poller.calls, QStringList{});
}

void TestDashboard::testPollStopsWithDashboard()
{
    const QString a = dir.filePath("a.sdash"), b = dir.filePath("b.sdash"), plain = dir.filePath("plain.sdash");
    QCOMPARE(writePollDash(a, astraPolls), QString());
    QCOMPARE(writePollDash(b, R"({"bus": 1, "items": [{"ecu": "0x7E8", "pid": "0x0F"}]})"), QString());
    DashLayout none = DashLayout::blank();
    QString error;
    QVERIFY(none.save(plain, &error));
    FakePoller poller;
    auto window = std::make_unique<DashboardWindow>(&frames, dbc, 2);
    poller.window = window.get();
    window->setPollerLink(poller.link());
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window.get()));

    //a poll the user started is never stopped by closing the dashboard
    QVERIFY(window->openFile(a, &error));
    window->answerPollOffer(DashboardWindow::PollAnswer::NotNow);
    poller.userPolls(astraPolls);
    window->hide();
    QVERIFY(poller.status.running);
    QVERIFY(!window->isPollOfferPending());
    window->show();

    //one it started is, unless the user took it over in the poller since
    window->stopPolling();
    window->offerPollSet();
    window->answerPollOffer(DashboardWindow::PollAnswer::Start);
    poller.status.startedBy.clear(); //changed in the poller window
    poller.push();
    window->hide();
    QVERIFY(poller.status.running);
    window->show();
    window->stopPolling();

    //minimising doesn't count
    window->offerPollSet();
    window->answerPollOffer(DashboardWindow::PollAnswer::Start);
    window->showMinimized();
    QCoreApplication::processEvents();
    QVERIFY(poller.status.running);
    window->showNormal();
    QCoreApplication::processEvents();

    //another file opened: the poll carries on until its offer is answered; Replace takes it over without a gap
    poller.calls.clear();
    QVERIFY(window->openFile(b, &error));
    QVERIFY(poller.status.running);
    QCOMPARE(window->pollBarButtons(), (QStringList{"Add to Current Poll", "Replace", "Not Now"}));
    window->answerPollOffer(DashboardWindow::PollAnswer::Replace);
    QCOMPARE(poller.calls, QStringList{"Replace b.sdash"});
    QCOMPARE(poller.status.startedBy, QFileInfo(b).absoluteFilePath());

    //declined: the previous file's poll stops
    poller.calls.clear();
    QVERIFY(window->openFile(a, &error));
    QVERIFY(poller.status.running);
    window->answerPollOffer(DashboardWindow::PollAnswer::NotNow);
    QCOMPARE(poller.calls, QStringList{"stop b.sdash"});
    QVERIFY(!poller.status.running);

    //a file with none: stops at once; so do New and pasting in place of the dashboard
    window->offerPollSet();
    window->answerPollOffer(DashboardWindow::PollAnswer::Start);
    QVERIFY(window->openFile(plain, &error));
    QVERIFY(!poller.status.running);
    QVERIFY(window->openFile(a, &error));
    window->answerPollOffer(DashboardWindow::PollAnswer::Start);
    window->newDashboard();
    QVERIFY(!poller.status.running);
    QVERIFY(window->openFile(a, &error));
    window->answerPollOffer(DashboardWindow::PollAnswer::Start);
    window->addImportedLayout(DashLayout::blank(), true);
    QVERIFY(!poller.status.running);

    //saved under another name: still its own, so closing still stops it
    window->setPollSet(QJsonDocument::fromJson(astraPolls).object());
    window->offerPollSet();
    window->answerPollOffer(DashboardWindow::PollAnswer::Start);
    QCOMPARE(poller.status.startedBy, QString("(unsaved dashboard)"));
    const QString named = dir.filePath("named.sdash");
    QVERIFY(window->saveFile(named, &error));
    QCOMPARE(poller.status.startedBy, QFileInfo(named).absoluteFilePath());
    window->hide();
    QVERIFY(!poller.status.running);
    poller.window = nullptr;
}

void TestDashboard::testPollSetDialog()
{
    QJsonObject obd2 = QJsonDocument::fromJson(astraPolls).object();
    obd2["comment"] = "kept";
    obd2["onOpen"] = "off";
    PollSetDialog dialog(obd2);
    QJsonObject out;
    QString error;
    QVERIFY(dialog.readForm(&out, &error));
    QCOMPARE(out["comment"].toString(), QString("kept"));
    QCOMPARE(out["onOpen"].toString(), QString("off"));
    OBD2PollSet::PollSet set, expected;
    QVERIFY(OBD2PollSet::PollSet::fromJson(out, &set));
    QVERIFY(OBD2PollSet::PollSet::fromJson(obd2, &expected));
    QVERIFY(set == expected);

    auto *table = dialog.findChild<QTableWidget *>("itemTable");
    QVERIFY(table);
    QCOMPARE(table->rowCount(), 2);
    QCOMPARE(table->item(0, 2)->text(), QString("Engine speed")); //from the PID table
    table->item(1, 1)->setText("zz");
    QVERIFY(!dialog.readForm(&out, &error));
    QVERIFY(error.contains("can't be read"));
    table->item(1, 1)->setText("0D");
    QVERIFY(dialog.readForm(&out, &error));
    QCOMPARE(out["items"].toArray()[1].toObject()["pid"].toString(), QString("0x0D"));

    //From Poller copies what it has; nothing polled: the key goes
    OBD2PollSet::PollSet running;
    running.bus = 0;
    running.items = {{0, 0x0C, 0}};
    dialog.setFromPoller([running]() { return running.toJson(); });
    dialog.showPollSet(running);
    QVERIFY(dialog.readForm(&out, &error));
    QCOMPARE(out["items"].toArray().size(), 1);
    QCOMPARE(out["bus"].toInt(), 0);
    dialog.showPollSet(OBD2PollSet::PollSet());
    QVERIFY(dialog.readForm(&out, &error));
    QVERIFY(out.isEmpty());
}

static SignalRef obdRef(const QString &ecu, const QString &pid, int bus = 0, const QString &name = "Value")
{
    SignalRef r;
    r.file = "OBD2_bus0.dbc";
    r.message = "OBD2_ECU_" + ecu;
    r.signal = QString("PID_%1_%2").arg(pid, name);
    r.bus = bus;
    return r;
}

static DashWidgetConfig obdValue(const SignalRef &r, int x, const QString &type = "value")
{
    DashWidgetConfig w;
    w.type = type;
    w.x = x;
    w.y = 0;
    w.w = 2;
    w.h = 2;
    w.signalRefs = {r};
    return w;
}

void TestDashboard::testDashPollSetFromLayout()
{
    DashLayout layout = DashLayout::blank();
    QList<DashWidgetConfig> &widgets = layout.pages[0].widgets;
    widgets << obdValue(obdRef("7E8", "0C", -1, "EngineSpeed"), 0)  //the DBC isn't loaded: bus 0
            << obdValue(obdRef("7e8", "0D", 0, "VehicleSpeed"), 2)
            << obdValue(obdRef("7E8", "0C", 0, "EngineSpeed"), 4, "gauge") //the same PID again
            << obdValue(obdRef("7E8", "00", 0, "SupportedPids"), 6)       //discovery asks those
            << obdValue(obdRef("18DAF110", "0C", 0, "EngineSpeed"), 8)    //29-bit: left out
            << obdValue(obdRef("7E8", "0C", 2, "EngineSpeed"), 10)        //another bus: left out
            << obdValue(ref("ENGINE", "RPM"), 0);                         //not OBD-II
    DerivedSignal power;
    power.name = "Power";
    power.expression = "a";
    power.inputs = {{"a", obdRef("7E8", "05", 0, "CoolantTemp")}};
    layout.derived = {power};
    DashTrigger hot;
    hot.name = "Throttle";
    hot.expression = "t > 90";
    hot.inputs = {{"t", obdRef("7E9", "11", 0, "ThrottlePosition")}};
    layout.triggers = {hot};

    DashPollSet::Result result = DashPollSet::fromLayout(layout, dbc);
    QCOMPARE(result.set.bus, 0);
    QVERIFY(!result.set.addressing29);
    QCOMPARE(result.set.items.size(), 4);
    QCOMPARE(result.set.items[0], (OBD2PollSet::Item{0x7E8, 0x0C, 0}));
    QCOMPARE(result.set.items[1], (OBD2PollSet::Item{0x7E8, 0x0D, 0}));
    QCOMPARE(result.set.items[2], (OBD2PollSet::Item{0x7E8, 0x05, 0})); //a derived signal's input
    QCOMPARE(result.set.items[3], (OBD2PollSet::Item{0x7E9, 0x11, 0})); //a trigger's input
    QCOMPARE(result.set.dtcIntervalMs, 0); //no DTC list, DTC event log or DTC trigger
    QCOMPARE(result.leftOut, (QStringList{"1 PID on 29-bit addressing left out: one poller, one bus.",
                                          "1 PID on bus 2 left out: one poller, one bus."}));

    //showing codes adds reading them every 5 s; an event log only with DTC events
    DashWidgetConfig log;
    log.type = "eventlog";
    log.setShowDtcEvents(false);
    widgets << log;
    QCOMPARE(DashPollSet::fromLayout(layout, dbc).set.dtcIntervalMs, 0);
    widgets.last().setShowDtcEvents(true);
    QCOMPARE(DashPollSet::fromLayout(layout, dbc).set.dtcIntervalMs, 5000);
    widgets.removeLast();
    layout.triggers[0].onDtc = true;
    QVERIFY(DashPollSet::showsDtcs(layout));

    //29-bit names; the most PIDs win
    DashLayout trucks = DashLayout::blank();
    trucks.pages[0].widgets << obdValue(obdRef("18DAF110", "0C"), 0) << obdValue(obdRef("18DAF110", "0D"), 2)
                            << obdValue(obdRef("7E8", "0C"), 4);
    result = DashPollSet::fromLayout(trucks, dbc);
    QVERIFY(result.set.addressing29);
    QCOMPARE(result.set.items.size(), 2);
    QCOMPARE(result.set.items[0].ecu, 0x18DAF110u);
    QCOMPARE(DashPollSet::pidText(result.pids[0]), QString("PID 0C from 0x18DAF110"));
    QVERIFY(!DashPollSet::fromLayout(DashLayout::blank(), dbc).hasPids());

    //the bus the DBC file is attached to, when the reference names none
    QVERIFY(DashPollSet::isObdMessage("OBD2_ECU_7E8"));
    QVERIFY(!DashPollSet::isObdMessage("OBD2_ECU_7E"));
    DashPollSet::Pid pid;
    QVERIFY(!DashPollSet::pidOf(ref("ENGINE", "RPM"), dbc, &pid));
    QVERIFY(!DashPollSet::pidOf(SignalRef::derivedSignal("PID_0C_X"), dbc, &pid));

    //polled: running, same bus and addressing, that ECU or all
    PollerStatus poller;
    QVERIFY(DashPollSet::pidOf(obdRef("7E8", "0C"), dbc, &pid));
    QVERIFY(!DashPollSet::isPolled(pid, poller));
    poller.exists = poller.running = true;
    poller.items = {{0, 0x0C, 0}};
    QVERIFY(DashPollSet::isPolled(pid, poller));
    poller.items = {{0x7E9, 0x0C, 0}};
    QVERIFY(!DashPollSet::isPolled(pid, poller));
    poller.items = {{0x7E8, 0x0C, 1000}};
    QVERIFY(DashPollSet::isPolled(pid, poller));
    poller.bus = 1;
    QVERIFY(!DashPollSet::isPolled(pid, poller));
    poller.bus = 0;
    poller.running = false;
    QVERIFY(!DashPollSet::isPolled(pid, poller));
}

void TestDashboard::testPollHints()
{
    FakePoller poller;
    auto window = std::make_unique<DashboardWindow>(&frames, dbc, 2);
    poller.window = window.get();
    int sends = 0;
    window->setSendCallback([&](const CommFrame &, QString *) { sends++; return true; });
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window.get()));
    DashLayout layout = DashLayout::blank();
    layout.pages[0].widgets << obdValue(obdRef("7E8", "0C", 0, "EngineSpeed"), 0)
                            << obdValue(obdRef("7E8", "0D", 0, "VehicleSpeed"), 2)
                            << obdValue(ref("ENGINE", "RPM"), 4);
    window->setDashLayout(layout);
    const SignalRef rpm = obdRef("7E8", "0C", 0, "EngineSpeed");

    //no poller to ask: nothing said
    QCOMPARE(window->notPolledCount(), 0);
    window->setPollerLink(poller.link());
    QCOMPARE(window->notPolledCount(), 2);
    QCOMPARE(window->signalHub()->notPolledReason(rpm), QString("PID 0C from 0x7E8 isn't in the OBD-II Poller's poll."));
    QVERIFY(window->signalHub()->notPolledReason(ref("ENGINE", "RPM")).isEmpty());
    QCOMPARE(window->pollBarText(), QString("2 OBD-II PIDs on this dashboard aren't polled, so their values won't come."));
    QCOMPARE(window->pollBarButtons(), (QStringList{"Not Now", "Poll Them"}));
    QVERIFY(poller.calls.isEmpty());

    //Poll Them: the PIDs offered as a poll set of their own; "always" is only for a file's own set
    window->findChild<QPushButton *>("pollThem")->click();
    QVERIFY(window->isPollOfferPending());
    QCOMPARE(window->pollBarText(), QString("This dashboard shows OBD-II PIDs that nothing is polling: 2 PIDs from 0x7E8 "
                                            "on bus 0."));
    QCOMPARE(window->pollBarButtons(), (QStringList{"Start Polling", "Load Only", "Not Now"}));
    QVERIFY(window->findChild<QCheckBox *>("pollAlways")->isHidden());
    window->answerPollOffer(DashboardWindow::PollAnswer::Start);
    QCOMPARE(poller.calls, QStringList{"Start (unsaved dashboard)"});
    QCOMPARE(window->notPolledCount(), 0);
    QVERIFY(window->signalHub()->notPolledReason(rpm).isEmpty());
    QVERIFY(window->pollSet().isEmpty()); //nothing written
    QCOMPARE(window->pollBarButtons(), (QStringList{"Stop", "Show Poller"}));

    //the user's poll without one of them: said on the polling line, and Poll Them adds it
    poller.userPolls(R"({"bus": 0, "items": [{"ecu": "0x7E8", "pid": "0x0C"}]})");
    QCOMPARE(window->notPolledCount(), 1);
    QCOMPARE(window->pollBarText(), QString("The OBD-II Poller is polling 1 PID from 0x7E8 on bus 0. 1 PID this dashboard "
                                            "shows isn't in it."));
    QCOMPARE(window->pollBarButtons(), (QStringList{"Stop", "Poll Them", "Show Poller"}));
    window->findChild<QPushButton *>("pollThem")->click();
    QCOMPARE(window->pollBarButtons(), (QStringList{"Add to Current Poll", "Replace", "Not Now"}));
    window->answerPollOffer(DashboardWindow::PollAnswer::Add);
    QCOMPARE(poller.calls.last(), QString("Add (unsaved dashboard)"));
    QCOMPARE(window->notPolledCount(), 0);

    //none in log review, or while the bus can't send; Not Now hides the line
    window->stopPolling();
    QCOMPARE(window->notPolledCount(), 2);
    window->reviewAt(0.0);
    QCOMPARE(window->notPolledCount(), 0);
    QVERIFY(!window->isPollBarShown());
    window->endReview();
    QCOMPARE(window->notPolledCount(), 2);
    window->setBusCheck([](int) { return QString("The connection for bus 0 isn't connected."); });
    window->connectionsChanged();
    QCOMPARE(window->notPolledCount(), 0);
    window->setBusCheck([](int) { return QString(); });
    window->connectionsChanged();
    QCOMPARE(window->notPolledCount(), 2);
    window->answerPollOffer(DashboardWindow::PollAnswer::NotNow);
    QVERIFY(!window->isPollBarShown());
    QCOMPARE(window->notPolledCount(), 2); //the widgets still say so

    //Read DTCs with the poller stopped loads the worked-out set (it has the bus)
    poller.calls.clear();
    window->readDtcsNow();
    QCOMPARE(poller.calls, (QStringList{"Load (unsaved dashboard)", "read"}));

    //a file with PID signals and no poll set: offered on open, never written to the file
    QString error;
    const QString path = dir.filePath("pids.sdash");
    QVERIFY(layout.save(path, &error));
    QVERIFY(window->openFile(path, &error));
    QVERIFY(window->isPollOfferPending());
    QVERIFY(window->pollBarText().startsWith("This dashboard shows OBD-II PIDs that nothing is polling"));
    window->answerPollOffer(DashboardWindow::PollAnswer::Start);
    QCOMPARE(poller.calls.last(), QString("Start pids.sdash"));
    QVERIFY(!window->isDirty());
    QVERIFY(window->pollSet().isEmpty());
    DashLayout again;
    QVERIFY(again.load(path, &error));
    QVERIFY(again.obd2.isEmpty());
    window->stopPolling();

    //a file whose poll set misses a PID its widgets show: opening offers the file's own; Poll Them adds the PID
    layout.obd2 = QJsonDocument::fromJson(R"({"bus": 0, "items": [{"ecu": "0x7E8", "pid": "0x0C"}],
                                              "dtcIntervalMs": 5000, "comment": "kept"})").object();
    QVERIFY(layout.save(path, &error));
    QVERIFY(window->openFile(path, &error));
    QCOMPARE(window->offeredPollSet(), layout.obd2);
    QCOMPARE(window->pollBarText(), QString("This dashboard polls 1 PID from 0x7E8 and DTCs every 5 s on bus 0 with the "
                                            "OBD-II Poller."));
    window->answerPollOffer(DashboardWindow::PollAnswer::NotNow);
    const QJsonObject both = window->pollThemSet();
    QCOMPARE(both["comment"].toString(), QString("kept"));
    QCOMPARE(both["dtcIntervalMs"].toInt(), 5000);
    QCOMPARE(both["items"].toArray().size(), 2);
    //...and covered, the file's own as it is
    layout.obd2["items"] = QJsonDocument::fromJson(R"([{"ecu": "all", "pid": "0x0C"}, {"ecu": "all", "pid": "0x0D"}])").array();
    window->setPollSet(layout.obd2);
    QCOMPARE(window->pollThemSet(), layout.obd2);

    QCOMPARE(sends, 0);
    poller.window = nullptr;
}

void TestDashboard::testDtcCodesHint()
{
    FakePoller poller;
    DashboardWindow window(&frames, dbc, 1);
    poller.window = &window;
    window.resize(1000, 600);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *list = qobject_cast<DtcListWidget *>(window.addDtcList());
    QVERIFY(list);

    //no poller to ask: the usual text; nothing to say under a DTC trigger
    QVERIFY(list->emptyText().startsWith("No DTCs seen yet."));
    QVERIFY(window.dtcTriggerNote().isEmpty());

    //a poller that isn't reading codes
    window.setPollerLink(poller.link());
    QCOMPARE(list->emptyText(), QString("Nothing is asking for trouble codes: the OBD-II Poller isn't reading DTCs."));
    QVERIFY(window.dtcTriggerNote().startsWith("Nothing is asking for trouble codes"));
    DashTriggerDialog dialog({}, dbc, {"Page 1"});
    dialog.addTrigger();
    DashTrigger onDtc = dialog.current();
    onDtc.onDtc = true;
    dialog.setCurrent(onDtc);
    dialog.setDtcNote(window.dtcTriggerNote());
    QVERIFY(dialog.statusText().startsWith("Nothing is asking for trouble codes"));

    //reading them while polling: nothing to say
    poller.userPolls(R"({"bus": 0, "dtcIntervalMs": 5000})");
    QVERIFY(list->emptyText().startsWith("No DTCs seen yet."));
    QVERIFY(window.dtcTriggerNote().isEmpty());

    //in log review: the usual text
    poller.status.running = false;
    poller.push();
    window.reviewAt(0.0);
    QVERIFY(list->emptyText().startsWith("No DTCs seen yet."));
    poller.window = nullptr;
}

void TestDashboard::testPollSetDialogFromLayout()
{
    QJsonObject obd2 = QJsonDocument::fromJson(R"({"bus": 1, "items": [{"pid": "0x0C"}],
        "udsEcus": [{"name": "BCM", "request": "0x7E2", "reply": "0x7EA"}], "udsStatusMask": "0x09"})").object();
    PollSetDialog dialog(obd2);
    QVERIFY(!dialog.findChild<QPushButton *>("fromLayoutButton")->isEnabled());
    OBD2PollSet::PollSet derived;
    derived.bus = 0;
    derived.items = {{0x7E8, 0x0C, 0}, {0x7E8, 0x0D, 0}};
    derived.dtcIntervalMs = 5000;
    dialog.setFromLayout([derived](QStringList *leftOut) {
        *leftOut = QStringList{"1 PID on bus 2 left out: one poller, one bus."};
        return derived;
    });
    QVERIFY(dialog.findChild<QPushButton *>("fromLayoutButton")->isEnabled());
    dialog.useLayout();
    QJsonObject out;
    QVERIFY(dialog.readForm(&out));
    OBD2PollSet::PollSet set;
    QVERIFY(OBD2PollSet::PollSet::fromJson(out, &set));
    QCOMPARE(set.bus, 0);
    QCOMPARE(set.items, derived.items);
    QCOMPARE(set.dtcIntervalMs, 5000);
    QCOMPARE(set.udsEcus.size(), 1); //kept
    QCOMPARE(set.udsStatusMask, 0x09);
    QCOMPARE(dialog.findChild<QLabel *>("layoutNote")->text(), QString("1 PID on bus 2 left out: one poller, one bus."));

    //a layout without PIDs: said, the form left alone
    dialog.setFromLayout([](QStringList *) { return OBD2PollSet::PollSet(); });
    dialog.useLayout();
    QVERIFY(dialog.findChild<QLabel *>("layoutNote")->text().startsWith("This dashboard shows no OBD-II PIDs"));
    QVERIFY(dialog.readForm(&out));
    QCOMPARE(out["items"].toArray().size(), 2);
}

static QAction *menuAction(QMenu &menu, const QString &startsWith)
{
    for (QAction *a : menu.actions())
        if (a->text().startsWith(startsWith)) return a;
    return nullptr;
}

void TestDashboard::testDtcReadFromDashboard()
{
    frames.clear();
    frames << engine(40, 0, 10);
    DashboardWindow window(&frames, dbc, 1);
    window.resize(1000, 600);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    int sends = 0; //the dashboard never sends for this
    window.setSendCallback([&](const CommFrame &, QString *) { sends++; return true; });
    auto *list = qobject_cast<DtcListWidget *>(window.addDtcList());
    QVERIFY(list);

    //no poller to ask: offered, but not available
    QVERIFY(!window.hasPollerLink());
    QVERIFY(!list->canAskPoller());
    {
        QMenu menu;
        list->populateMenu(&menu, QPoint(5, list->height() - 5)); //empty space
        QAction *read = menuAction(menu, "Read DTCs Now");
        QVERIFY(read);
        QVERIFY(!read->isEnabled());
    }
    QCOMPARE(window.readDtcsNow(), QString("There's no OBD-II Poller to ask."));

    QStringList calls;
    PollerLink link;
    link.readDtcsNow = [&]() {
        calls << "read";
        return QString("Finding the ECUs on bus 0 first...");
    };
    link.setDtcPolling = [&](bool on, int seconds, const QString &path) {
        calls << QString("poll %1 %2 %3").arg(on ? "on" : "off").arg(seconds).arg(path);
        return on ? QString("Reading DTCs every %1 s.").arg(seconds) : QString("DTCs are no longer read while polling.");
    };
    window.setPollerLink(link);
    QVERIFY(window.hasPollerLink());
    QVERIFY(list->canAskPoller());

    //the right-click menu on empty space: Read DTCs Now, and Every 5 s
    {
        QMenu menu;
        list->populateMenu(&menu, QPoint(5, 5));
        QAction *read = menuAction(menu, "Read DTCs Now");
        QAction *every = menuAction(menu, "Read DTCs Every");
        QVERIFY(read && every);
        QVERIFY(read->isEnabled());
        QCOMPARE(every->text(), QString("Read DTCs Every 5 s"));
        QVERIFY(every->isCheckable());
        QVERIFY(!every->isChecked());
        read->trigger();
        QCOMPARE(calls, QStringList{"read"});
        QVERIFY(window.statusText().contains("OBD-II Poller: Finding the ECUs on bus 0 first..."));
        every->trigger();
        QCOMPARE(calls.last(), QString("poll on 5 (unsaved dashboard)"));
    }

    //how it went follows from the poller, while the note is up
    PollerStatus status;
    status.exists = true;
    status.dtcStatus = "No ECU answered on bus 0.";
    window.pollerChanged(status);
    QVERIFY(window.statusText().contains("OBD-II Poller: No ECU answered on bus 0."));
    QCOMPARE(window.pollerNote(), QString("No ECU answered on bus 0."));

    //a saved dashboard names its file; the poller's own interval is used
    QString error;
    const QString path = dir.filePath("read.sdash");
    QVERIFY(window.saveFile(path, &error));
    status.running = true;
    status.dtcIntervalMs = 10000;
    window.pollerChanged(status);
    {
        QMenu menu;
        list->populateMenu(&menu, QPoint(5, 5));
        QAction *every = menuAction(menu, "Read DTCs Every");
        QCOMPARE(every->text(), QString("Read DTCs Every 10 s"));
        QVERIFY(every->isChecked());
        every->trigger(); //unticks it
        QCOMPARE(calls.last(), QString("poll off 10 %1").arg(path));
    }

    //the empty list's links
    status.running = false;
    status.dtcIntervalMs = 0;
    window.pollerChanged(status);
    list->resize(600, 300);
    list->grab();
    QVERIFY(!list->readNowLink().isEmpty());
    QVERIFY(!list->everyLink().isEmpty());
    calls.clear();
    QTest::mouseClick(list, Qt::LeftButton, {}, list->readNowLink().center());
    QTest::mouseClick(list, Qt::LeftButton, {}, list->everyLink().center());
    QCOMPARE(calls, QStringList({"read", QString("poll on 5 %1").arg(path)}));
    status.running = true; //already reading every few seconds: only Read DTCs now
    status.dtcIntervalMs = 5000;
    window.pollerChanged(status);
    list->grab();
    QVERIFY(!list->readNowLink().isEmpty());
    QVERIFY(list->everyLink().isEmpty());
    window.setEditMode(true); //editing: no links
    list->grab();
    QVERIFY(list->readNowLink().isEmpty());
    window.setEditMode(false);

    //log review: refused, and nothing offered
    window.reviewAt(0.0);
    QVERIFY(window.isReviewing());
    QVERIFY(!list->canAskPoller());
    calls.clear();
    QCOMPARE(window.readDtcsNow(), QString("Read DTCs isn't available in log review: click Live first."));
    QVERIFY(window.setDtcPolling(true).contains("log review"));
    list->requestReadDtcs();
    list->requestDtcPolling(true);
    QVERIFY(calls.isEmpty());
    {
        QMenu menu;
        list->populateMenu(&menu, QPoint(5, 5));
        QVERIFY(!menuAction(menu, "Read DTCs Now")->isEnabled());
        QVERIFY(!menuAction(menu, "Read DTCs Every")->isEnabled());
    }
    list->grab();
    QVERIFY(list->readNowLink().isEmpty());
    window.endReview();
    QVERIFY(list->canAskPoller());

    //a DTC list made after the link is set can ask too
    auto *second = qobject_cast<DtcListWidget *>(window.addDtcList());
    QVERIFY(second->canAskPoller());
    QCOMPARE(sends, 0);
}

void TestDashboard::testDtcClearCodes()
{
    frames = dtcFrames();
    frames.append(frame(0x18FECA00, "44FF6E000001FFFF", 4000000)); //a J1939 code: not cleared from here
    DashboardWindow window(&frames, dbc, 1);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *list = qobject_cast<DtcListWidget *>(window.addDtcList());
    QVERIFY(list);
    QList<std::tuple<int, quint32, bool>> asked;
    window.setClearCodesCallback([&](int bus, quint32 ecu, bool uds) { asked.append({bus, ecu, uds}); });

    const QList<DtcEntry> rows = list->rows();
    int obd = -1, uds = -1, j1939 = -1;
    for (int i = 0; i < rows.size(); i++)
    {
        const QString source = DtcDecode::sourceOf(rows[i].dtc.kind);
        if (source == "obd" && obd < 0) obd = i;
        if (source == "uds" && uds < 0) uds = i;
        if (source == "j1939" && j1939 < 0) j1939 = i;
    }
    QVERIFY(obd >= 0 && uds >= 0 && j1939 >= 0);
    QVERIFY(list->canClear(obd));
    QVERIFY(list->canClear(uds));
    QVERIFY(!list->canClear(j1939));
    QVERIFY(!list->canClear(-1));
    QVERIFY(!list->canClear(rows.size()));

    //the dashboard only passes the ECU on: the OBD-II Poller asks, and sends
    list->requestClear(obd);
    list->requestClear(uds);
    list->requestClear(j1939);
    QCOMPARE(asked.size(), 2);
    QCOMPARE(asked[0], std::make_tuple(0, 0x7E8u, false));
    QCOMPARE(asked[1], std::make_tuple(0, 0x7E9u, true));
}

// ---------- phase 7b: controls that send frames ----------

static const char *controlDbc = R"(VERSION ""

BU_: ECU

BO_ 1024 FDMSG: 10 ECU
 SG_ Mode : 0|8@1+ (1,0) [0|255] "" Vector__XXX
 SG_ Level : 72|8@1+ (1,0) [0|255] "%" Vector__XXX

BO_ 2566844672 EXTMSG: 8 ECU
 SG_ Speed : 0|8@1+ (1,0) [0|255] "km/h" Vector__XXX

BA_DEF_ SG_ "GenSigStartValue" INT 0 1000;
BA_DEF_DEF_ "GenSigStartValue" 0;
BA_ "GenSigStartValue" SG_ 1024 Mode 7;
)";

static QString loadControlDbc(DBCHandler *dbc, QTemporaryDir &dir)
{
    const QString path = dir.filePath("dash_controls.dbc");
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) return QString();
    file.write(controlDbc);
    file.close();
    DBCFile *loaded = dbc->loadDBCFile(path);
    return loaded ? loaded->getFilename() : QString();
}

void TestDashboard::testControlSettings()
{
    DashWidgetConfig cfg;
    cfg.type = "button";
    QVERIFY(cfg.isControl());
    QCOMPARE(cfg.pressValue(), QString("1"));
    QCOMPARE(cfg.releaseValue(), QString());
    QCOMPARE(cfg.onValue(), QString("1"));
    QCOMPARE(cfg.offValue(), QString("0"));
    QVERIFY(cfg.confirmSend());
    QVERIFY(cfg.showControlEvents());

    cfg.signalRefs = {ref("ENGINE", "Gear", 1)};
    cfg.setPressValue(" Drive ");
    cfg.setReleaseValue("Park");
    cfg.setConfirmSend(false);
    DashWidgetConfig back = DashWidgetConfig::fromJson(cfg.toJson());
    QCOMPARE(back.type, QString("button"));
    QCOMPARE(back.pressValue(), QString("Drive"));
    QCOMPARE(back.releaseValue(), QString("Park"));
    QVERIFY(!back.confirmSend());
    QCOMPARE(back.signalRefs.first().bus, 1);
    back.setReleaseValue("  ");
    QVERIFY(!back.extra.contains("releaseValue"));

    DashWidgetConfig toggle;
    toggle.type = "toggle";
    toggle.setOnValue("Reverse");
    toggle.setOffValue("Park");
    back = DashWidgetConfig::fromJson(toggle.toJson());
    QCOMPARE(back.onValue(), QString("Reverse"));
    QCOMPARE(back.offValue(), QString("Park"));
    QVERIFY(DashWidget::types().contains("button") && DashWidget::types().contains("toggle"));
    QCOMPARE(DashWidget::typeName("toggle"), QString("Toggle"));

    //the armed state is never saved: nothing in the file says "armed"
    DashLayout layout = DashLayout::blank();
    layout.pages[0].widgets = {cfg, toggle};
    QVERIFY(!QString::fromUtf8(layout.toJson()).contains("armed"));
}

void TestDashboard::testSenderBuildsFrames()
{
    const QString file2 = loadControlDbc(dbc, dir);
    QVERIFY(!file2.isEmpty());
    SignalHub hub(dbc);
    DashSender sender(&hub, dbc);
    QList<CommFrame> sent;
    sender.setSendFunction([&](const CommFrame &f, QString *) { sent.append(f); return true; });
    sender.setArmed(true);

    ControlSend req;
    req.control = "a";
    req.name = "Gear button";
    req.ref = ref("ENGINE", "Gear", 0);
    req.valueText = "drive"; //value names ignore case
    ControlFrame r = sender.send(req);
    QVERIFY2(r.ok, qPrintable(r.error));
    QCOMPARE(sent.size(), 1);
    QCOMPARE(sent[0].frameId(), 256u);
    QCOMPARE(sent[0].getBus(), 0);
    QVERIFY(!sent[0].hasExtendedFrameFormat());
    QVERIFY(!sent[0].hasFlexibleDataRateFormat());
    QCOMPARE(sent[0].payload().toHex(), QByteArray("0000030000000000"));
    QCOMPARE(r.valueShown, QString("Drive"));
    QCOMPARE(r.base, QString("zeros"));

    //once the message has been seen on that bus, its other signals keep that frame's bytes
    hub.addMessage(MessageRef::of(256, 0));
    frames = {engine(4000, 1, 1000)};
    hub.processFrames(frames, 0, 1);
    req.valueText = "2";
    r = sender.build(req);
    QVERIFY(r.ok);
    QCOMPARE(r.frame.payload().toHex(), QByteArray("a00f028200000000"));
    QCOMPARE(r.base, QString("the last frame seen"));
    QCOMPARE(sender.baseText(req.ref), QString("the last frame seen"));
    req.ref.bus = 1; //not seen on bus 1
    QCOMPARE(sender.build(req).base, QString("zeros"));
    QCOMPARE(sender.build(req).frame.payload().toHex(), QByteArray("0000020000000000"));
    QCOMPARE(sender.build(req).frame.getBus(), 1);

    //a number in the signal's unit
    ControlSend rpm = req;
    rpm.ref = ref("ENGINE", "RPM", 0);
    rpm.valueText = "1000";
    r = sender.build(rpm);
    QVERIFY(r.ok);
    QCOMPARE(r.valueShown, QString("1000 rpm"));
    QCOMPARE(r.frame.payload().toHex(), QByteArray("a00f018200000000")); //4000 raw: unchanged from the frame seen

    //outside the DBC's range: sent, with a warning; outside the bits: refused
    ControlSend gear = req;
    gear.ref = ref("ENGINE", "Gear", 0);
    gear.valueText = "9";
    r = sender.build(gear);
    QVERIFY(r.ok);
    QVERIFY2(r.warning.contains("0 to 5"), qPrintable(r.warning));
    gear.valueText = "300";
    r = sender.build(gear);
    QVERIFY(!r.ok);
    QVERIFY2(r.error.contains("0 to 255"), qPrintable(r.error));
    gear.valueText = "Fast";
    r = sender.build(gear);
    QVERIFY(!r.ok);
    QVERIFY2(r.error.contains("Park") && r.error.contains("Fast"), qPrintable(r.error));

    //a multiplexed signal sets its multiplexor
    ControlSend mux = req;
    mux.ref = ref("MUXED", "SigB", 0);
    mux.valueText = "10";
    r = sender.build(mux);
    QVERIFY(r.ok);
    QCOMPARE(r.frame.payload().toHex(), QByteArray("0214000000000000"));

    //CAN FD from the DBC: start values, padded to a length CAN FD has, bit rate switching
    ControlSend fd;
    fd.ref.file = file2;
    fd.ref.message = "FDMSG";
    fd.ref.signal = "Level";
    fd.ref.bus = 0;
    fd.valueText = "200";
    r = sender.build(fd);
    QVERIFY2(r.ok, qPrintable(r.error));
    QCOMPARE(r.base, QString("the DBC's start values"));
    QCOMPARE(r.frame.payload().toHex(), QByteArray("070000000000000000c80000"));
    QVERIFY(r.frame.hasFlexibleDataRateFormat());
    QVERIFY(r.frame.hasBitrateSwitch());

    //an extended ID
    ControlSend ext = fd;
    ext.ref.message = "EXTMSG";
    ext.ref.signal = "Speed";
    ext.valueText = "88";
    r = sender.build(ext);
    QVERIFY(r.ok);
    QCOMPARE(r.frame.frameId(), 0x18FEF100u);
    QVERIFY(r.frame.hasExtendedFrameFormat());
    QVERIFY(!r.frame.hasFlexibleDataRateFormat());
    QCOMPARE(r.frame.payload().toHex(), QByteArray("5800000000000000"));
    QCOMPARE(sender.messageFor(ext.ref), MessageRef::of(0x18FEF100u, 0));
}

void TestDashboard::testSenderRefuses()
{
    SignalHub hub(dbc);
    DashSender sender(&hub, dbc);
    ControlSend req;
    req.control = "a";
    req.ref = ref("ENGINE", "Gear", 0);
    req.valueText = "1";
    QVERIFY2(sender.problem(req.ref).contains("isn't available"), qPrintable(sender.problem(req.ref)));

    QList<CommFrame> sent;
    bool accept = true;
    sender.setSendFunction([&](const CommFrame &f, QString *error) {
        if (!accept)
        {
            *error = "Adapter busy";
            return false;
        }
        sent.append(f);
        return true;
    });
    QVERIFY(sender.problem(req.ref).isEmpty());

    //nothing while disarmed
    ControlFrame r = sender.send(req);
    QVERIFY(!r.ok);
    QVERIFY2(r.error.contains("armed"), qPrintable(r.error));
    QVERIFY(sent.isEmpty());
    sender.setArmed(true);

    SignalRef noBus = ref("ENGINE", "Gear");
    QVERIFY(sender.problem(noBus).contains("Choose the bus"));
    QVERIFY(sender.problem(ref("ENGINE", "Nope", 0)).contains("isn't in the loaded DBC files"));
    QVERIFY(sender.problem(SignalRef::derivedSignal("Power")).contains("derived"));
    QVERIFY(!sender.messageFor(noBus).isValid());

    //the bus check: listen-only, not connected ...
    sender.setBusCheck([](int bus) { return bus == 1 ? QString("Bus 1 is listen-only.") : QString(); });
    ControlSend other = req;
    other.ref.bus = 1;
    r = sender.send(other);
    QVERIFY(!r.ok);
    QCOMPARE(r.error, QString("Bus 1 is listen-only."));
    QCOMPARE(sender.busProblem(1), QString("Bus 1 is listen-only."));
    QVERIFY(sender.busProblem(0).isEmpty());

    //the connection refusing it
    accept = false;
    r = sender.send(req);
    QVERIFY(!r.ok);
    QCOMPARE(r.error, QString("Adapter busy"));
    QVERIFY(sent.isEmpty());
    accept = true;
    QVERIFY(sender.send(req).ok);
    QCOMPARE(sent.size(), 1);

    //nothing in the log for what wasn't sent
    int sentEvents = 0;
    for (const ControlEvent &e : hub.controlEvents())
        if (e.severity == "sent") sentEvents++;
    QCOMPARE(sentEvents, 1);
}

void TestDashboard::testSenderRateLimits()
{
    SignalHub hub(dbc);
    DashSender sender(&hub, dbc);
    int sent = 0;
    sender.setSendFunction([&](const CommFrame &, QString *) { sent++; return true; });
    qint64 ms = 5000;
    sender.setClock([&]() { return ms; });
    sender.setArmed(true);
    ControlSend req;
    req.ref = ref("ENGINE", "Gear", 0);
    req.valueText = "1";

    req.control = "a";
    for (int i = 0; i < DashSender::ControlRate; i++) QVERIFY(sender.send(req).ok);
    ControlFrame r = sender.send(req);
    QVERIFY(!r.ok);
    QVERIFY2(r.error.contains("10 frames a second"), qPrintable(r.error));
    //a held button's release always goes out
    ControlSend release = req;
    release.release = true;
    QVERIFY(sender.send(release).ok);
    //another control has its own limit
    ControlSend b = req;
    b.control = "b";
    QVERIFY(sender.send(b).ok);
    //a second later the first can send again
    ms += 1001;
    QVERIFY(sender.send(req).ok);

    //the whole dashboard: 50 a second
    ms += 2000;
    for (int c = 0; c < 5; c++)
    {
        ControlSend each = req;
        each.control = QString("c%1").arg(c);
        for (int i = 0; i < 10; i++) QVERIFY(sender.send(each).ok);
    }
    ControlSend late = req;
    late.control = "late";
    r = sender.send(late);
    QVERIFY(!r.ok);
    QVERIFY2(r.error.contains("50 frames a second"), qPrintable(r.error));
    late.release = true;
    QVERIFY(sender.send(late).ok);
    QCOMPARE(sent, 10 + 1 + 1 + 1 + 50 + 1);
}

void TestDashboard::testSenderEventLog()
{
    SignalHub hub(dbc);
    DashSender sender(&hub, dbc);
    sender.setSendFunction([](const CommFrame &, QString *) { return true; });
    QSignalSpy armed(&sender, &DashSender::armedChanged);
    sender.setArmed(true);
    sender.setArmed(true); //no change, no second event
    QCOMPARE(armed.count(), 1);
    ControlSend req;
    req.control = "a";
    req.name = "Gear button";
    req.ref = ref("ENGINE", "Gear", 0);
    req.valueText = "Reverse";
    QVERIFY(sender.send(req).ok);
    sender.setArmed(false, "the test ended");
    QCOMPARE(armed.count(), 2);

    const QList<ControlEvent> &events = hub.controlEvents();
    QCOMPARE(events.size(), 3);
    QCOMPARE(events[0].text, QString("Controls armed"));
    QCOMPARE(events[0].severity, QString("info"));
    QCOMPARE(events[1].text, QString("Gear button: sent Gear = Reverse in 0x100 on bus 0"));
    QCOMPARE(events[1].severity, QString("sent"));
    QCOMPARE(events[1].id, 256u);
    QCOMPARE(events[2].text, QString("Controls disarmed: the test ended"));

    //confirmations are remembered only until the controls are disarmed
    sender.setArmed(true);
    sender.markConfirmed("held");
    QVERIFY(sender.confirmedSinceArmed("held"));
    sender.setArmed(false);
    QVERIFY(!sender.confirmedSinceArmed("held"));
}

void TestDashboard::testButtonWidget()
{
    DashboardWindow window(&frames, dbc, 2);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QList<CommFrame> sent;
    window.setSendCallback([&](const CommFrame &f, QString *) { sent.append(f); return true; });
    window.setBusCheck([](int) { return QString(); });
    QStringList asked;
    bool answer = true;
    window.setConfirmCallback([&](const QString &q) { asked << q; return answer; });

    DashWidgetConfig cfg;
    cfg.type = "button";
    cfg.title = "Drive";
    cfg.signalRefs = {ref("ENGINE", "Gear", 0)};
    cfg.setPressValue("Drive");
    cfg.setConfirmSend(false);
    cfg.setRect(QRect(0, 0, 3, 2));
    auto *button = qobject_cast<ButtonWidget *>(window.addWidget(cfg));
    QVERIFY(button);
    QCOMPARE(button->sender(), window.controlSender());
    QVERIFY(!button->isMomentary());
    QCOMPARE(button->faceText(), QString("Send Drive"));

    //disarmed: nothing, and it says why
    QTest::mouseClick(button, Qt::LeftButton, {}, button->rect().center());
    QVERIFY(sent.isEmpty());
    QVERIFY2(button->statusText().contains("Not armed"), qPrintable(button->statusText()));

    QVERIFY(window.setControlsArmed(true));
    QTest::mouseClick(button, Qt::LeftButton, {}, button->rect().center());
    QCOMPARE(sent.size(), 1);
    QCOMPARE(sent[0].payload().toHex(), QByteArray("0000030000000000"));
    QCOMPARE(button->lastSent(), QString("Drive"));
    QVERIFY2(button->statusText().startsWith("Sent Drive at"), qPrintable(button->statusText()));
    //a double-click outside edit mode is two clicks, not Properties
    QSignalSpy props(button, &DashWidget::propertiesRequested);
    QTest::mouseDClick(button, Qt::LeftButton, {}, button->rect().center());
    QCOMPARE(props.count(), 0);

    //asking first: refused sends nothing, accepted sends
    sent.clear();
    DashWidgetConfig ask = button->config();
    ask.setConfirmSend(true);
    button->setConfig(ask);
    answer = false;
    button->click();
    QVERIFY(sent.isEmpty());
    QCOMPARE(asked.size(), 1);
    QVERIFY2(asked[0].contains("Send Gear = Drive in 0x100 on bus 0?"), qPrintable(asked[0]));
    QVERIFY2(asked[0].contains("zeros"), qPrintable(asked[0]));
    answer = true;
    button->click();
    QCOMPARE(sent.size(), 1);
    QCOMPARE(asked.size(), 2);

    //a held button: asks once per arming, sends its value when pressed and the other when let go
    sent.clear();
    asked.clear();
    DashWidgetConfig held = cfg;
    held.title = "Reverse while held";
    held.setPressValue("Reverse");
    held.setReleaseValue("Park");
    held.setConfirmSend(true);
    held.setRect(QRect(3, 0, 3, 2));
    auto *hold = qobject_cast<ButtonWidget *>(window.addWidget(held));
    QVERIFY(hold && hold->isMomentary());
    QCOMPARE(hold->faceText(), QString("Hold: Reverse"));
    hold->press();
    QCOMPARE(asked.size(), 1); //the press that asks doesn't send
    QVERIFY2(asked[0].contains("while the button is held, and Park when it's let go"), qPrintable(asked[0]));
    QVERIFY(sent.isEmpty());
    QVERIFY(!hold->isHeld());
    QTest::mousePress(hold, Qt::LeftButton, {}, hold->rect().center());
    QVERIFY(hold->isHeld());
    QCOMPARE(sent.size(), 1);
    QCOMPARE(quint8(sent[0].payload()[2]), quint8(1));
    QTest::mouseRelease(hold, Qt::LeftButton, {}, QPoint(-50, -50)); //let go outside: still undone
    QVERIFY(!hold->isHeld());
    QCOMPARE(sent.size(), 2);
    QCOMPARE(quint8(sent[1].payload()[2]), quint8(0));
    QCOMPARE(asked.size(), 1);

    //disarming while held lets go first
    hold->press();
    QVERIFY(hold->isHeld());
    window.setEditMode(true);
    QVERIFY(!window.controlsArmed());
    QVERIFY(!hold->isHeld());
    QCOMPARE(sent.size(), 4);
    QCOMPARE(quint8(sent[3].payload()[2]), quint8(0));
    window.setEditMode(false);

    //armed again: asked again
    QVERIFY(window.setControlsArmed(true));
    hold->press();
    QCOMPARE(asked.size(), 2);
    QVERIFY(!hold->isHeld());
    QCOMPARE(sent.size(), 4);
}

void TestDashboard::testToggleWidget()
{
    DashboardWindow window(&frames, dbc, 2);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QList<CommFrame> sent;
    window.setSendCallback([&](const CommFrame &f, QString *) { sent.append(f); return true; });
    bool answer = true;
    window.setConfirmCallback([&](const QString &) { return answer; });

    //a toggle starts with the value table's names for 0 and 1
    auto *toggle = qobject_cast<ToggleWidget *>(window.addWidgetForSignal("toggle", ref("ENGINE", "Gear", 0)));
    QVERIFY(toggle);
    QCOMPARE(toggle->config().offValue(), QString("Park"));
    QCOMPARE(toggle->config().onValue(), QString("Reverse"));
    QCOMPARE(toggle->config().staleMs, 0);
    QVERIFY(!toggle->hasState());
    QCOMPARE(toggle->stateText(), QString("—"));

    toggle->toggle(); //disarmed
    QVERIFY(sent.isEmpty());
    QVERIFY(!toggle->hasState());

    QVERIFY(window.setControlsArmed(true));
    toggle->toggle();
    QCOMPARE(sent.size(), 1);
    QCOMPARE(quint8(sent[0].payload()[2]), quint8(1));
    QVERIFY(toggle->isOn());
    QCOMPARE(toggle->stateText(), QString("Reverse"));
    QTest::mouseClick(toggle, Qt::LeftButton, {}, toggle->rect().center());
    QCOMPARE(sent.size(), 2);
    QCOMPARE(quint8(sent[1].payload()[2]), quint8(0));
    QVERIFY(!toggle->isOn());
    QCOMPARE(toggle->stateText(), QString("Park"));

    //refused at the question: stays as it was
    answer = false;
    toggle->toggle();
    QCOMPARE(sent.size(), 2);
    QVERIFY(!toggle->isOn());

    //a control whose bus is "the DBC's" when the DBC has none can't send
    window.setControlsArmed(false);
    auto *noBus = qobject_cast<ToggleWidget *>(window.addWidgetForSignal("toggle", ref("ENGINE", "Gear")));
    QVERIFY(noBus);
    QCOMPARE(noBus->primarySignal().bus, -1);
    QVERIFY2(noBus->blockedText().contains("Choose the bus"), qPrintable(noBus->blockedText()));
    //with a DBC on bus 1, it starts on bus 1
    dbc->removeAllFiles();
    loadTestDbc(1);
    auto *onBus = qobject_cast<ToggleWidget *>(window.addWidgetForSignal("toggle", ref("ENGINE", "Gear")));
    QVERIFY(onBus);
    QCOMPARE(onBus->primarySignal().bus, 1);
}

void TestDashboard::testControlArming()
{
    {
        DashboardWindow bare(&frames, dbc, 1);
        QVERIFY(!bare.setControlsArmed(true));
        QVERIFY2(bare.armProblem().contains("no controls"), qPrintable(bare.armProblem()));
        DashWidgetConfig t;
        t.type = "toggle";
        t.signalRefs = {ref("ENGINE", "Gear", 0)};
        bare.addWidget(t);
        QVERIFY(!bare.setControlsArmed(true)); //no send callback
        QVERIFY2(bare.armProblem().contains("isn't available"), qPrintable(bare.armProblem()));
        QVERIFY(bare.statusText().contains("Controls not armed"));
    }

    frames = {engine(4000, 1, 1000)};
    DashboardWindow window(&frames, dbc, 2);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QString busProblem;
    window.setSendCallback([](const CommFrame &, QString *) { return true; });
    window.setBusCheck([&](int) { return busProblem; });
    window.setConfirmCallback([](const QString &) { return true; });
    DashWidgetConfig t;
    t.type = "toggle";
    t.signalRefs = {ref("ENGINE", "Gear", 0)};
    t.setConfirmSend(false);
    t.setRect(QRect(0, 0, 3, 2));
    auto *toggle = qobject_cast<ToggleWidget *>(window.addWidget(t));
    QVERIFY(toggle);
    window.addEventLog();
    auto lastEvent = [&]() { return window.signalHub()->controlEvents().last().text; };

    QVERIFY(window.setControlsArmed(true));
    QVERIFY(window.controlsArmed());
    QCOMPARE(window.armedText(), QString("Controls armed: using a control sends frames on bus 0."));
    DashWidgetConfig t1 = t;
    t1.signalRefs = {ref("ENGINE", "Gear", 1)};
    t1.setRect(QRect(3, 0, 3, 2));
    window.addWidget(t1);
    QVERIFY(window.armedText().contains("on buses 0, 1"));

    //the frame seen in the list: the toggle keeps its other bytes
    toggle->toggle();
    QVERIFY2(toggle->lastError().isEmpty(), qPrintable(toggle->lastError()));
    QCOMPARE(window.controlSender()->baseText(toggle->primarySignal()), QString("the last frame seen"));

    //everything that disarms
    window.setEditMode(true);
    QVERIFY(!window.controlsArmed());
    QCOMPARE(lastEvent(), QString("Controls disarmed: edit mode"));
    QVERIFY(!window.setControlsArmed(true));
    QVERIFY(window.armProblem().contains("Edit Layout"));
    window.setEditMode(false);

    QVERIFY(window.setControlsArmed(true));
    window.setPaused(true);
    QVERIFY(!window.controlsArmed());
    QCOMPARE(lastEvent(), QString("Controls disarmed: paused"));
    QVERIFY(!window.setControlsArmed(true));
    QVERIFY(window.armProblem().contains("unpause"));
    window.setPaused(false);

    QVERIFY(window.setControlsArmed(true));
    window.reviewAt(0.001);
    QVERIFY(!window.controlsArmed());
    QCOMPARE(lastEvent(), QString("Controls disarmed: log review"));
    QVERIFY(!window.setControlsArmed(true));
    QVERIFY(window.armProblem().contains("Live"));
    window.endReview();

    QVERIFY(window.setControlsArmed(true));
    DashWidgetConfig changed = toggle->config();
    changed.setOnValue("Drive");
    toggle = qobject_cast<ToggleWidget *>(window.applyConfig(toggle, changed));
    QVERIFY(toggle);
    QVERIFY(!window.controlsArmed());
    QCOMPARE(lastEvent(), QString("Controls disarmed: a control was changed"));

    QVERIFY(window.setControlsArmed(true));
    busProblem = "Bus 0 is listen-only.";
    QVERIFY(toggle->blockedText().contains("listen-only"));
    window.connectionsChanged();
    QVERIFY(!window.controlsArmed());
    QCOMPARE(lastEvent(), QString("Controls disarmed: Bus 0 is listen-only."));
    busProblem.clear();
    window.connectionsChanged(); //disarmed already: nothing more
    QCOMPARE(lastEvent(), QString("Controls disarmed: Bus 0 is listen-only."));

    QVERIFY(window.setControlsArmed(true));
    window.hide();
    QVERIFY(!window.controlsArmed());
    QCOMPARE(lastEvent(), QString("Controls disarmed: the window closed"));
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    QVERIFY(window.setControlsArmed(true));
    QVERIFY(window.setControlsArmed(false, "Disarm clicked"));
    QCOMPARE(lastEvent(), QString("Controls disarmed: Disarm clicked"));

    //the event log lists the controls' events
    auto *log = qobject_cast<EventLogWidget *>(window.canvas()->dashWidgets().at(1));
    QVERIFY(log);
    bool sentListed = false;
    for (const EventLogWidget::Item &item : log->items())
        if (item.severity == "sent" && item.text.contains("sent Gear = 1 in 0x100 on bus 0")) sentListed = true;
    QVERIFY(sentListed);

    QVERIFY(window.setControlsArmed(true));
    window.setDashLayout(DashLayout::blank());
    QVERIFY(!window.controlsArmed());
    QCOMPARE(lastEvent(), QString("Controls disarmed: another dashboard was opened"));
    QVERIFY(window.controls().isEmpty());
}

void TestDashboard::testControlDialog()
{
    SignalHub hub(dbc);
    DashWidgetConfig cfg;
    cfg.type = "button";
    cfg.signalRefs = {ref("ENGINE", "Gear")};
    {
        DashWidgetDialog dialog(cfg, dbc, &hub, 2, 12);
        QVERIFY(dialog.isRowShown("pressValue"));
        QVERIFY(dialog.isRowShown("releaseValue"));
        QVERIFY(dialog.isRowShown("confirm"));
        QVERIFY(dialog.isRowShown("otherSignals"));
        QVERIFY(dialog.isRowShown("bus"));
        QVERIFY(!dialog.isRowShown("onValue"));
        QVERIFY(!dialog.isRowShown("zones"));
        QVERIFY(!dialog.isRowShown("stale"));
        QVERIFY2(dialog.errorText().contains("Choose the bus"), qPrintable(dialog.errorText()));
        dialog.setType("toggle");
        QVERIFY(dialog.isRowShown("onValue"));
        QVERIFY(dialog.isRowShown("offValue"));
        QVERIFY(!dialog.isRowShown("pressValue"));
        QVERIFY(dialog.isRowShown("decimals"));
        dialog.setType("eventlog");
        QVERIFY(dialog.isRowShown("controlEvents"));
        QVERIFY(!dialog.isRowShown("confirm"));
    }

    cfg.signalRefs = {ref("ENGINE", "Gear", 0)};
    cfg.setPressValue("Drive");
    cfg.setReleaseValue("Park");
    cfg.setConfirmSend(false);
    {
        DashWidgetDialog dialog(cfg, dbc, &hub, 2, 12);
        QVERIFY2(dialog.errorText().isEmpty(), qPrintable(dialog.errorText()));
        QVERIFY2(dialog.otherSignalsText().contains("zeros"), qPrintable(dialog.otherSignalsText()));
        const DashWidgetConfig out = dialog.config();
        QCOMPARE(out.pressValue(), QString("Drive"));
        QCOMPARE(out.releaseValue(), QString("Park"));
        QVERIFY(!out.confirmSend());
        QCOMPARE(out.signalRefs.first().bus, 0);
    }

    //values the signal can't hold
    cfg.setPressValue("300");
    {
        DashWidgetDialog dialog(cfg, dbc, &hub, 2, 12);
        QVERIFY2(dialog.errorText().contains("0 to 255"), qPrintable(dialog.errorText()));
    }
    cfg.setPressValue("1");
    cfg.setReleaseValue("Sideways");
    {
        DashWidgetDialog dialog(cfg, dbc, &hub, 2, 12);
        QVERIFY2(dialog.errorText().contains("Sideways"), qPrintable(dialog.errorText()));
    }
    cfg.setPressValue("");
    cfg.setReleaseValue("");
    {
        DashWidgetDialog dialog(cfg, dbc, &hub, 2, 12);
        QVERIFY2(dialog.errorText().contains("Fill in"), qPrintable(dialog.errorText()));
    }
    cfg.setPressValue("1");
    cfg.signalRefs = {SignalRef::derivedSignal("Power")};
    {
        DashWidgetDialog dialog(cfg, dbc, &hub, 2, 12);
        QVERIFY2(dialog.errorText().contains("derived"), qPrintable(dialog.errorText()));
    }
}

void TestDashboard::testScreenshotControls()
{
    frames.clear();
    DashboardWindow window(&frames, dbc, 1);
    window.resize(1000, 460);
    window.renamePage(0, "Bench controls");
    window.setSendCallback([](const CommFrame &, QString *) { return true; });
    window.setBusCheck([](int) { return QString(); });
    window.setConfirmCallback([](const QString &) { return true; });
    DashWidgetConfig drive;
    drive.type = "button";
    drive.title = "Drive";
    drive.signalRefs = {ref("ENGINE", "Gear", 0)};
    drive.setPressValue("Drive");
    drive.setRect(QRect(0, 0, 3, 2));
    auto *driveButton = qobject_cast<ButtonWidget *>(window.addWidget(drive));
    DashWidgetConfig held = drive;
    held.title = "Reverse while held";
    held.setPressValue("Reverse");
    held.setReleaseValue("Park");
    held.setRect(QRect(3, 0, 3, 2));
    window.addWidget(held);
    DashWidgetConfig gear;
    gear.type = "toggle";
    gear.title = "Park / Reverse";
    gear.signalRefs = {ref("ENGINE", "Gear", 0)};
    gear.setOnValue("Reverse");
    gear.setOffValue("Park");
    gear.setRect(QRect(6, 0, 3, 2));
    auto *toggle = qobject_cast<ToggleWidget *>(window.addWidget(gear));
    DashWidgetConfig value;
    value.type = "value";
    value.signalRefs = {ref("ENGINE", "Gear")};
    value.setRect(QRect(9, 0, 3, 2));
    window.addWidget(value);
    DashWidgetConfig log;
    log.type = "eventlog";
    log.setRect(QRect(0, 2, 12, 3));
    window.addWidget(log);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    frames << engine(3200, 0, 1000);
    window.updatedFrames(1);
    QVERIFY(window.setControlsArmed(true));
    QVERIFY(driveButton && toggle);
    driveButton->click();
    toggle->toggle();
    QTest::qWait(100);
    const QString shots = qEnvironmentVariable("SAVVYCAN_SCREENSHOTS");
    if (!shots.isEmpty()) window.grab().save(shots + "/dashboard-controls.png");
}

// ---------- phase 7c: sliders, number boxes and keep-alives ----------

void TestDashboard::testValueControlSettings()
{
    DashWidgetConfig cfg;
    cfg.type = "slider";
    QVERIFY(cfg.isControl());
    QCOMPARE(cfg.step(), 0.0);
    QVERIFY(!cfg.sendWhileHeld());
    QCOMPARE(cfg.holdRate(), 5);
    cfg.setStep(0.5);
    cfg.setSendWhileHeld(true);
    cfg.setHoldRate(50); //at most a control's limit
    cfg.setRange(-10, 90);
    DashWidgetConfig back = DashWidgetConfig::fromJson(cfg.toJson());
    QCOMPARE(back.step(), 0.5);
    QVERIFY(back.sendWhileHeld());
    QCOMPARE(back.holdRate(), 10);
    QVERIFY(back.hasRange());
    back.setStep(0);
    QVERIFY(!back.extra.contains("step"));

    DashWidgetConfig keep;
    keep.type = "periodic";
    QVERIFY(keep.isControl());
    QCOMPARE(keep.intervalMs(), 500);
    keep.setIntervalMs(20); //at least 100 ms: a control's limit
    QCOMPARE(keep.intervalMs(), 100);
    keep.setSendValues({" Drive ", "", "1000"});
    back = DashWidgetConfig::fromJson(keep.toJson());
    QCOMPARE(back.sendValues(), QStringList({"Drive", "", "1000"}));
    QCOMPARE(back.intervalMs(), 100);

    for (const QString &type : {"slider", "numberbox", "periodic"}) QVERIFY(DashWidget::types().contains(type));
    QCOMPARE(DashWidget::typeName("numberbox"), QString("Number Box"));
    QCOMPARE(DashWidget::typeName("periodic"), QString("Keep-Alive"));
    QVERIFY(DashWidget::takesSignalList("periodic"));
}

void TestDashboard::testSenderSeveralSignals()
{
    SignalHub hub(dbc);
    DashSender sender(&hub, dbc);
    QList<CommFrame> sent;
    sender.setSendFunction([&](const CommFrame &f, QString *) { sent.append(f); return true; });
    sender.setArmed(true);

    ControlSend req;
    req.control = "keep";
    req.name = "Wake";
    req.ref = ref("ENGINE", "Gear", 0);
    req.valueText = "Drive";
    req.more = {{"RPM", "1000"}, {"Coolant", ""}};
    req.blankKeepsBase = true;
    ControlFrame built = sender.build(req);
    QVERIFY2(built.ok, qPrintable(built.error));
    QCOMPARE(built.assignments, QString("Gear = Drive, RPM = 1000 rpm"));
    QCOMPARE(built.frame.payload().toHex(), QByteArray("a00f030000000000")); //RPM 4000 raw, Gear 3, Coolant kept

    //a blank value: an error, unless blanks keep the base
    ControlSend blank = req;
    blank.valueText.clear();
    blank.more.clear();
    built = sender.build(blank);
    QVERIFY(built.ok);
    QVERIFY(built.assignments.isEmpty());
    QCOMPARE(built.frame.payload().toHex(), QByteArray("0000000000000000"));
    blank.blankKeepsBase = false;
    built = sender.build(blank);
    QVERIFY(!built.ok);
    QVERIFY2(built.error.contains("No value to send for Gear"), qPrintable(built.error));

    ControlSend wrong = req;
    wrong.more = {{"Nope", "1"}};
    built = sender.build(wrong);
    QVERIFY(!built.ok);
    QVERIFY2(built.error.contains("Nope isn't in ENGINE"), qPrintable(built.error));
    wrong.more = {{"RPM", "lots"}};
    QVERIFY(sender.build(wrong).error.contains("\"lots\" isn't a number"));

    //the log: several values on one line, the base when none were set, nothing when the caller logs itself
    QVERIFY(sender.send(req).ok);
    ControlSend none = req;
    none.valueText.clear();
    none.more.clear();
    none.control = "none";
    QVERIFY(sender.send(none).ok);
    ControlSend quiet = req;
    quiet.control = "quiet";
    quiet.logEach = false;
    QVERIFY(sender.send(quiet).ok);
    const QList<ControlEvent> &events = hub.controlEvents();
    QCOMPARE(events.size(), 3);
    QCOMPARE(events[1].text, QString("Wake: sent Gear = Drive, RPM = 1000 rpm in 0x100 on bus 0"));
    QCOMPARE(events[2].text, QString("Wake: sent 0x100 (zeros) on bus 0"));
    QCOMPARE(sent.size(), 3);

    //a rate limit says so
    qint64 ms = 1000;
    sender.setClock([&]() { return ms; });
    ControlSend fast = req;
    fast.control = "fast";
    for (int i = 0; i < DashSender::ControlRate; i++) QVERIFY(sender.send(fast).ok);
    ControlFrame refused = sender.send(fast);
    QVERIFY(!refused.ok);
    QVERIFY(refused.heldBack);
    sender.setArmed(false);
    refused = sender.send(fast);
    QVERIFY(!refused.heldBack); //refused for not being armed
}

void TestDashboard::testSliderWidget()
{
    frames.clear();
    DashboardWindow window(&frames, dbc, 1);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QList<CommFrame> sent;
    window.setSendCallback([&](const CommFrame &f, QString *) { sent.append(f); return true; });
    window.setBusCheck([](int) { return QString(); });
    QStringList asked;
    bool answer = true;
    window.setConfirmCallback([&](const QString &q) { asked << q; return answer; });
    auto rpmOf = [](const CommFrame &f) {
        return (quint8(f.payload()[0]) | (quint8(f.payload()[1]) << 8)) * 0.25;
    };

    DashWidgetConfig cfg;
    cfg.type = "slider";
    cfg.title = "Target RPM";
    cfg.signalRefs = {ref("ENGINE", "RPM", 0)};
    cfg.setConfirmSend(false);
    cfg.setRect(QRect(0, 0, 6, 2));
    auto *slider = qobject_cast<SliderWidget *>(window.addWidget(cfg));
    QVERIFY(slider);
    double lo = 0, hi = 0;
    slider->rangeOf(&lo, &hi);
    QCOMPARE(lo, 0.0);
    QCOMPARE(hi, 16000.0);
    QCOMPARE(slider->stepSize(), 0.25); //the DBC's factor
    QCOMPARE(slider->snapped(100.1), 100.0);
    QCOMPARE(slider->snapped(-5), 0.0);

    //its own range and step
    cfg.setRange(0, 1000);
    cfg.setStep(300);
    slider->setConfig(cfg);
    QCOMPARE(slider->snapped(1000), 900.0); //the last step inside the range
    QCOMPARE(slider->snapped(440), 300.0);
    QCOMPARE(slider->snapped(460), 600.0);
    cfg.setStep(100);
    slider->setConfig(cfg);

    //before it's moved it follows the bus
    QCOMPARE(slider->value(), 0.0);
    frames << engine(3200, 0, 1000); //800 rpm
    window.updatedFrames(1);
    QCOMPARE(slider->value(), 800.0);
    QVERIFY(!slider->hasSetValue());

    //disarmed: nothing moves or sends
    const QRect track = slider->trackRect();
    const QPoint quarter(track.left() + track.width() * 32 / 100, track.center().y()); //320: 300 on the step
    QTest::mousePress(slider, Qt::LeftButton, {}, quarter);
    QTest::mouseRelease(slider, Qt::LeftButton, {}, quarter);
    QVERIFY(sent.isEmpty());
    QVERIFY(!slider->hasSetValue());

    //armed, once when let go: drag, then one frame
    QVERIFY(window.setControlsArmed(true));
    QTest::mousePress(slider, Qt::LeftButton, {}, quarter);
    QVERIFY(sent.isEmpty());
    QCOMPARE(slider->value(), 300.0);
    const QPoint half(track.left() + track.width() / 2, track.center().y());
    QTest::mouseMove(slider, half);
    QCOMPARE(slider->value(), 500.0);
    QTest::mouseRelease(slider, Qt::LeftButton, {}, half);
    QCOMPARE(sent.size(), 1);
    QCOMPARE(rpmOf(sent[0]), 500.0);
    QCOMPARE(slider->lastSent(), QString("500 rpm"));

    //asking first: refused, it goes back to what it sent
    cfg.setConfirmSend(true);
    slider->setConfig(cfg);
    answer = false;
    slider->setValue(700);
    QVERIFY(!slider->sendNow(true));
    QCOMPARE(sent.size(), 1);
    QCOMPARE(slider->value(), 500.0);
    QVERIFY2(asked.last().contains("Send RPM = 700 rpm in 0x100 on bus 0?"), qPrintable(asked.last()));
    answer = true;

    //sending while held: asks once per arming, the press that asks doesn't send or move it
    sent.clear();
    asked.clear();
    cfg.setSendWhileHeld(true);
    cfg.setHoldRate(5);
    slider->setConfig(cfg);
    QVERIFY(window.setControlsArmed(true));
    QCOMPARE(slider->holdIntervalMs(), 200);
    QVERIFY(!slider->beginHoldAt(900));
    QCOMPARE(asked.size(), 1);
    QVERIFY2(asked[0].contains("5 times a second while held, with values from 0 to 1000"), qPrintable(asked[0]));
    QVERIFY(sent.isEmpty());
    QVERIFY(slider->value() != 900.0);
    QVERIFY(slider->beginHoldAt(900));
    QVERIFY(slider->isHolding());
    QCOMPARE(sent.size(), 1);
    QCOMPARE(rpmOf(sent[0]), 900.0);
    slider->holdTick();
    QCOMPARE(sent.size(), 2);
    slider->setValue(200);
    slider->endHold(); //the last value wasn't sent yet: it goes when let go
    QVERIFY(!slider->isHolding());
    QCOMPARE(sent.size(), 3);
    QCOMPARE(rpmOf(sent[2]), 200.0);
    QCOMPARE(asked.size(), 1);

    //the timer sends while held, and disarming stops it
    cfg.setHoldRate(10);
    cfg.setConfirmSend(false);
    slider->setConfig(cfg);
    QVERIFY(window.setControlsArmed(true));
    sent.clear();
    QVERIFY(slider->beginHold());
    QTRY_VERIFY_WITH_TIMEOUT(sent.size() >= 4, 3000);
    window.setControlsArmed(false);
    QVERIFY(!slider->isHolding());
    const int afterDisarm = int(sent.size());
    QTest::qWait(250);
    QCOMPARE(int(sent.size()), afterDisarm);
}

void TestDashboard::testNumberBoxWidget()
{
    frames.clear();
    DashboardWindow window(&frames, dbc, 1);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QList<CommFrame> sent;
    window.setSendCallback([&](const CommFrame &f, QString *) { sent.append(f); return true; });
    window.setBusCheck([](int) { return QString(); });
    window.setConfirmCallback([](const QString &) { return true; });

    DashWidgetConfig cfg;
    cfg.type = "numberbox";
    cfg.title = "Coolant";
    cfg.signalRefs = {ref("ENGINE", "Coolant", 0)};
    cfg.setConfirmSend(false);
    cfg.setRect(QRect(0, 0, 3, 2));
    auto *box = qobject_cast<NumberBoxWidget *>(window.addWidget(cfg));
    QVERIFY(box);
    double lo = 0, hi = 0;
    box->rangeOf(&lo, &hi);
    QCOMPARE(lo, -40.0);
    QCOMPARE(hi, 215.0);
    QCOMPARE(box->value(), 0.0);

    box->pressStep(1);
    box->releaseStep();
    QVERIFY(sent.isEmpty()); //not armed
    QVERIFY(window.setControlsArmed(true));

    //each press of + or - is a step, sent when let go
    QTest::mousePress(box, Qt::LeftButton, {}, box->plusRect().center());
    QVERIFY(sent.isEmpty());
    QTest::mouseRelease(box, Qt::LeftButton, {}, box->plusRect().center());
    QCOMPARE(sent.size(), 1);
    QCOMPARE(quint8(sent[0].payload()[3]), quint8(41)); //1 degC
    box->pressStep(-1);
    box->releaseStep();
    box->pressStep(-1);
    box->releaseStep();
    QCOMPARE(sent.size(), 3);
    QCOMPARE(box->value(), -1.0);
    QCOMPARE(box->lastSent(), QString("-1 degC"));

    //typed: kept in the range
    QVERIFY(box->enterValue("300"));
    QCOMPARE(box->value(), 215.0);
    QCOMPARE(quint8(sent.last().payload()[3]), quint8(255));
    QVERIFY(!box->enterValue("warm"));
    QVERIFY2(box->statusText().contains("\"warm\" isn't a number"), qPrintable(box->statusText()));
    QVERIFY(box->enterValue("-100"));
    QCOMPARE(box->value(), -40.0);

    //held: a step and a send at once, then one each tick
    sent.clear();
    cfg.setSendWhileHeld(true);
    cfg.setStep(5);
    box->setConfig(cfg);
    QVERIFY(window.setControlsArmed(true));
    box->pressStep(1);
    QVERIFY(box->isHolding());
    QCOMPARE(sent.size(), 1);
    QCOMPARE(box->value(), -35.0);
    box->holdTick();
    QCOMPARE(sent.size(), 2);
    QCOMPARE(box->value(), -30.0);
    box->releaseStep();
    QVERIFY(!box->isHolding());
    QCOMPARE(sent.size(), 2); //the last value went out already
}

void TestDashboard::testKeepAliveWidget()
{
    frames.clear();
    DashboardWindow window(&frames, dbc, 1);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QList<CommFrame> sent;
    bool takes = true;
    window.setSendCallback([&](const CommFrame &f, QString *error) {
        if (!takes)
        {
            *error = "The adapter went away.";
            return false;
        }
        sent.append(f);
        return true;
    });
    window.setBusCheck([](int) { return QString(); });
    QStringList asked;
    bool answer = false;
    window.setConfirmCallback([&](const QString &q) { asked << q; return answer; });

    DashWidgetConfig cfg;
    cfg.type = "periodic";
    cfg.title = "Wake";
    cfg.signalRefs = {ref("ENGINE", "Gear", 0), ref("ENGINE", "RPM", 0)};
    cfg.setSendValues({"Drive", ""});
    cfg.setIntervalMs(200);
    cfg.setRect(QRect(0, 0, 3, 2));
    auto *keep = qobject_cast<KeepAliveWidget *>(window.addWidget(cfg));
    QVERIFY(keep);
    window.addEventLog();
    auto lastEvent = [&]() { return window.signalHub()->controlEvents().last().text; };
    QCOMPARE(keep->messageText(), QString("ENGINE (0x100)"));
    QCOMPARE(keep->valuesText(), QString("Gear = Drive; the others as in zeros"));

    QVERIFY(!keep->start()); //not armed
    QVERIFY(window.setControlsArmed(true));
    QVERIFY(keep->statusText().contains("click to start"));

    //asks first each time it starts
    QVERIFY(!keep->start());
    QVERIFY(!keep->isRunning());
    QVERIFY2(asked.last().contains("Send ENGINE (0x100) on bus 0 every 200 ms"), qPrintable(asked.last()));
    answer = true;
    QVERIFY(keep->start());
    QVERIFY(keep->isRunning());
    QCOMPARE(keep->timerInterval(), 200);
    QCOMPARE(sent.size(), 1); //one at once
    QCOMPARE(sent[0].payload().toHex(), QByteArray("0000030000000000"));
    QCOMPARE(keep->sentCount(), 1);
    QCOMPARE(lastEvent(), QString("Wake: started sending ENGINE (0x100) every 200 ms on bus 0 "
                                  "(Gear = Drive; the others as in zeros)"));
    keep->tick();
    QCOMPARE(keep->sentCount(), 2);
    QCOMPARE(keep->statusText(), QString("Sending every 200 ms: 2 frames sent"));
    //each frame isn't logged, only starting and stopping
    QCOMPARE(window.signalHub()->controlEvents().size(), 2);
    keep->toggleRunning();
    QVERIFY(!keep->isRunning());
    QCOMPARE(lastEvent(), QString("Wake: stopped sending ENGINE (0x100) after 2 frames: stopped by hand"));

    //the timer sends; edit mode disarms and stops it
    sent.clear();
    QVERIFY(keep->start());
    QTRY_VERIFY_WITH_TIMEOUT(sent.size() >= 3, 3000);
    window.setEditMode(true);
    QVERIFY(!keep->isRunning());
    QVERIFY2(lastEvent().endsWith(": the controls were disarmed"), qPrintable(lastEvent()));
    const int afterStop = int(sent.size());
    QTest::qWait(450);
    QCOMPARE(int(sent.size()), afterStop);
    window.setEditMode(false);

    //a rate limit holds a frame back but it keeps going; a frame the connection won't take stops it
    QVERIFY(window.setControlsArmed(true));
    qint64 ms = 100000;
    window.controlSender()->setClock([&]() { return ms; });
    QVERIFY(keep->start());
    for (int i = 1; i < DashSender::ControlRate; i++) keep->tick();
    QCOMPARE(keep->sentCount(), DashSender::ControlRate);
    keep->tick();
    QVERIFY(keep->isRunning());
    QCOMPARE(keep->heldBackCount(), 1);
    QVERIFY2(keep->statusText().contains("1 held back"), qPrintable(keep->statusText()));
    ms += 2000;
    takes = false;
    keep->tick();
    QVERIFY(!keep->isRunning());
    QVERIFY2(lastEvent().contains("after 10 frames (1 held back by the rate limits): The adapter went away."),
             qPrintable(lastEvent()));
    QCOMPARE(keep->statusText(), QString("The adapter went away."));
    window.controlSender()->setClock(nullptr);
}

void TestDashboard::testValueControlDialog()
{
    SignalHub hub(dbc);
    DashWidgetConfig cfg;
    cfg.type = "slider";
    cfg.signalRefs = {ref("ENGINE", "Gear", 0)};
    {
        DashWidgetDialog dialog(cfg, dbc, &hub, 2, 12);
        for (const QString &row : {"step", "sendMode", "holdRate", "range", "confirm", "decimals", "otherSignals"})
            QVERIFY2(dialog.isRowShown(row), qPrintable(row));
        QVERIFY(!dialog.isRowShown("interval"));
        QVERIFY(!dialog.isRowShown("values"));
        QVERIFY(!dialog.isRowShown("pressValue"));
        QVERIFY2(dialog.errorText().isEmpty(), qPrintable(dialog.errorText()));
        dialog.setType("numberbox");
        QVERIFY(dialog.isRowShown("step"));
        dialog.setType("periodic");
        QVERIFY(dialog.isRowShown("interval"));
        QVERIFY(dialog.isRowShown("values"));
        QVERIFY(dialog.isRowShown("signals"));
        QVERIFY(!dialog.isRowShown("signal"));
        QVERIFY(!dialog.isRowShown("range"));
        QVERIFY(!dialog.isRowShown("step"));
        QCOMPARE(dialog.sendValueList(), QStringList({""}));
        dialog.setSendValue(0, "Reverse");
        const DashWidgetConfig out = dialog.config();
        QCOMPARE(out.sendValues(), QStringList({"Reverse"}));
        QCOMPARE(out.signalRefs.first().bus, 0);
    }

    //a range the signal can't hold
    cfg.setRange(-10, 5);
    cfg.setStep(1);
    cfg.setSendWhileHeld(true);
    cfg.setHoldRate(8);
    {
        DashWidgetDialog dialog(cfg, dbc, &hub, 2, 12);
        QVERIFY2(dialog.errorText().contains("The range doesn't fit"), qPrintable(dialog.errorText()));
        const DashWidgetConfig out = dialog.config();
        QVERIFY(out.sendWhileHeld());
        QCOMPARE(out.holdRate(), 8);
        QCOMPARE(out.step(), 1.0);
    }

    //a keep-alive: one message, values it can hold
    DashWidgetConfig keep;
    keep.type = "periodic";
    keep.signalRefs = {ref("ENGINE", "Gear", 0), ref("ENGINE", "RPM", 0)};
    keep.setSendValues({"Drive", ""});
    keep.setIntervalMs(250);
    {
        DashWidgetDialog dialog(keep, dbc, &hub, 2, 12);
        QVERIFY2(dialog.errorText().isEmpty(), qPrintable(dialog.errorText()));
        QCOMPARE(dialog.sendValueList(), QStringList({"Drive", ""}));
        QCOMPARE(dialog.config().intervalMs(), 250);
        QVERIFY2(dialog.otherSignalsText().contains("zeros"), qPrintable(dialog.otherSignalsText()));
        dialog.setSendValue(1, "fast");
        QVERIFY2(dialog.errorText().contains("\"fast\" isn't a number"), qPrintable(dialog.errorText()));
    }
    keep.signalRefs.append(ref("MUXED", "SigA", 0));
    keep.setSendValues({"Drive", "", "1"});
    {
        DashWidgetDialog dialog(keep, dbc, &hub, 2, 12);
        QVERIFY2(dialog.errorText().contains("one message"), qPrintable(dialog.errorText()));
    }
}

void TestDashboard::testScreenshotValueControls()
{
    frames.clear();
    DashboardWindow window(&frames, dbc, 1);
    window.resize(1000, 460);
    window.renamePage(0, "Bench values");
    window.setSendCallback([](const CommFrame &, QString *) { return true; });
    window.setBusCheck([](int) { return QString(); });
    window.setConfirmCallback([](const QString &) { return true; });
    DashWidgetConfig slider;
    slider.type = "slider";
    slider.title = "Target RPM";
    slider.signalRefs = {ref("ENGINE", "RPM", 0)};
    slider.setRange(0, 6000);
    slider.setStep(50);
    slider.setRect(QRect(0, 0, 5, 2));
    auto *sliderWidget = qobject_cast<SliderWidget *>(window.addWidget(slider));
    DashWidgetConfig box;
    box.type = "numberbox";
    box.title = "Coolant setpoint";
    box.signalRefs = {ref("ENGINE", "Coolant", 0)};
    box.setRect(QRect(5, 0, 4, 2));
    auto *boxWidget = qobject_cast<NumberBoxWidget *>(window.addWidget(box));
    DashWidgetConfig keep;
    keep.type = "periodic";
    keep.title = "Wake ECU";
    keep.signalRefs = {ref("ENGINE", "Gear", 0)};
    keep.setSendValues({"Neutral"});
    keep.setIntervalMs(500);
    keep.setRect(QRect(9, 0, 3, 2));
    auto *keepWidget = qobject_cast<KeepAliveWidget *>(window.addWidget(keep));
    DashWidgetConfig log;
    log.type = "eventlog";
    log.setRect(QRect(0, 2, 12, 3));
    window.addWidget(log);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    frames << engine(3200, 2, 1000);
    window.updatedFrames(1);
    QVERIFY(window.setControlsArmed(true));
    QVERIFY(sliderWidget && boxWidget && keepWidget);
    sliderWidget->setValue(2450);
    sliderWidget->sendNow(false);
    boxWidget->enterValue("92");
    QVERIFY(keepWidget->start());
    keepWidget->tick();
    keepWidget->tick();
    QTest::qWait(100);
    const QString shots = qEnvironmentVariable("SAVVYCAN_SCREENSHOTS");
    if (!shots.isEmpty()) window.grab().save(shots + "/dashboard-value-controls.png");
    window.setControlsArmed(false);
}

void TestDashboard::testKeepAliveCounter()
{
    frames.clear();
    DashboardWindow window(&frames, dbc, 1);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QList<CommFrame> sent;
    bool takes = true;
    window.setSendCallback([&](const CommFrame &f, QString *) {
        if (takes) sent.append(f);
        return takes;
    });
    window.setBusCheck([](int) { return QString(); });
    window.setConfirmCallback([](const QString &) { return true; });

    DashWidgetConfig cfg;
    cfg.type = "periodic";
    cfg.title = "Alive";
    cfg.signalRefs = {ref("ENGINE", "Gear", 0), ref("ENGINE", "Coolant", 0)};
    cfg.setSendValues({"Counter", "20"});
    cfg.setConfirmSend(false);
    cfg.setRect(QRect(0, 0, 3, 2));
    auto *keep = qobject_cast<KeepAliveWidget *>(window.addWidget(cfg));
    QVERIFY(keep);
    window.addEventLog();
    QVERIFY(KeepAliveWidget::isCounter(" counter "));
    QVERIFY(!KeepAliveWidget::isCounter("count"));
    double lo = -1, hi = -1, step = 0;
    QVERIFY(keep->counterRange(0, &lo, &hi, &step));
    QCOMPARE(lo, 0.0); //Gear: the DBC's [0|5]
    QCOMPARE(hi, 5.0);
    QCOMPARE(step, 1.0);
    QVERIFY(!keep->counterRange(5, &lo, &hi, &step));
    QVERIFY2(keep->valuesText().contains("Gear counts 0 to 5"), qPrintable(keep->valuesText()));

    //each frame one more, round to the lowest again after the highest
    QVERIFY(window.setControlsArmed(true));
    QVERIFY(keep->start());
    QVERIFY2(window.signalHub()->controlEvents().last().text.contains("Gear = 0, Coolant = 20 degC"),
             qPrintable(window.signalHub()->controlEvents().last().text));
    for (int i = 0; i < 6; i++) keep->tick();
    QCOMPARE(sent.size(), 7);
    QList<int> gears;
    for (const CommFrame &f : sent) gears << quint8(f.payload()[2]);
    QCOMPARE(gears, QList<int>({0, 1, 2, 3, 4, 5, 0}));
    QCOMPARE(quint8(sent[3].payload()[3]), quint8(60)); //Coolant stays at 20 degC

    //a frame not sent doesn't count: the next one sends the same value
    takes = false;
    keep->tick(); //refused: stops it
    QVERIFY(!keep->isRunning());
    takes = true;
    //starting again counts from the lowest
    sent.clear();
    QVERIFY(keep->start());
    QCOMPARE(quint8(sent[0].payload()[2]), quint8(0));
    keep->stop();

    //Properties takes "counter" for a whole-number signal
    DashWidgetDialog dialog(keep->config(), dbc, window.signalHub(), 1, 12);
    QVERIFY2(dialog.errorText().isEmpty(), qPrintable(dialog.errorText()));
}

// ---------- layouts written by AI: format examples, schema, signal list, forgiving import ----------

static const char *aiDbc = R"(VERSION ""

BU_: ECU

BO_ 768 BMS: 8 ECU
 SG_ Pack_V : 0|16@1+ (0.1,0) [0|1000] "V" Vector__XXX
 SG_ RPM : 16|16@1+ (1,0) [0|10000] "rpm" Vector__XXX
 SG_ Fan_Cmd : 32|8@1+ (1,0) [0|1] "" Vector__XXX

VAL_ 768 Fan_Cmd 0 "Off" 1 "On" ;
)";

static QString loadAiDbc(DBCHandler *dbc, QTemporaryDir &dir, int bus = -1)
{
    const QString path = dir.filePath("dash_ai.dbc");
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) return QString();
    file.write(aiDbc);
    file.close();
    DBCFile *loaded = dbc->loadDBCFile(path);
    if (!loaded) return QString();
    loaded->setAssocBus(bus);
    return loaded->getFilename();
}

static const QStringList sdashExamples = {"ev-battery.sdash", "engine.sdash", "reverse-engineering.sdash", "bench-controls.sdash",
                                           "obd2-poll.sdash"};

static QString notesText(const DashLayoutImport &import)
{
    QStringList lines;
    for (const DashImportNote &n : import.notes()) lines << n.text;
    return lines.join("\n");
}

void TestDashboard::testSdashExamples()
{
    dbc->removeAllFiles(); //the examples name DBC files that aren't loaded: nothing may be "corrected" to another file
    QSet<QString> types;
    for (const QString &name : sdashExamples)
    {
        const QString path = QFINDTESTDATA(QString("../docs/sdash-examples/") + name);
        QVERIFY2(!path.isEmpty(), qPrintable(name));
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QByteArray data = file.readAll();

        DashLayout layout;
        QString error;
        QVERIFY2(layout.fromJson(data, &error), qPrintable(name + ": " + error));
        QVERIFY(!layout.pages.isEmpty());
        int count = 0;
        for (const DashPage &page : layout.pages)
        {
            QVERIFY(!page.name.isEmpty());
            for (int i = 0; i < page.widgets.size(); i++)
            {
                const DashWidgetConfig &w = page.widgets[i];
                QVERIFY2(DashWidget::types().contains(w.type), qPrintable(name + ": " + w.type));
                QVERIFY2(w.x + w.w <= page.columns, qPrintable(name + ": " + w.type + " off the grid"));
                QVERIFY2(!DashGrid::overlapsAny(page.widgets, w.rect(), i), qPrintable(name + ": " + w.type + " overlaps"));
                for (const QString &key : w.extra.keys())
                    QVERIFY2(DashAi::settingKeys(w.type).contains(key), qPrintable(name + ": " + w.type + " " + key));
                if (!DashWidget::takesSignalList(w.type) && w.type != "gauge") QVERIFY(w.signalRefs.size() <= 1);
                types.insert(w.type);
                count++;
            }
        }
        //written as an AI should write them: the forgiving import finds nothing to repair
        DashLayoutImport import(dbc);
        QVERIFY2(import.read(data), qPrintable(import.errorString()));
        QVERIFY(import.isWholeLayout());
        QCOMPARE(import.widgetCount(), count);
        QCOMPARE(import.movedCount(), 0);
        QCOMPARE(import.unknownTypeCount(), 0);
        QVERIFY2(import.unknownKeyCount() == 0, qPrintable(notesText(import)));
        QCOMPARE(import.layout().pages.size(), layout.pages.size());
        QCOMPARE(import.layout().derived.size(), layout.derived.size());
        QCOMPARE(import.layout().triggers.size(), layout.triggers.size());
        QCOMPARE(import.layout().obd2, layout.obd2);
        OBD2PollSet::PollSet pollSet;
        QVERIFY2(OBD2PollSet::PollSet::fromJson(layout.obd2, &pollSet, &error), qPrintable(name + ": " + error));
        for (int p = 0; p < layout.pages.size(); p++)
            for (int i = 0; i < layout.pages[p].widgets.size(); i++)
                QCOMPARE(import.layout().pages[p].widgets[i].toJson(), layout.pages[p].widgets[i].toJson());
    }
    for (const QString &type : DashWidget::types()) QVERIFY2(types.contains(type), qPrintable("no example of " + type));
}

void TestDashboard::testSdashSchema()
{
    const QString path = QFINDTESTDATA("../docs/sdash.schema.json");
    QVERIFY(!path.isEmpty());
    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QJsonParseError parseError;
    const QJsonObject schema = QJsonDocument::fromJson(file.readAll(), &parseError).object();
    QVERIFY2(!schema.isEmpty(), qPrintable(parseError.errorString()));
    QCOMPARE(schema.value("$schema").toString(), QString("https://json-schema.org/draft/2020-12/schema"));
    QCOMPARE(schema.value("properties").toObject().value("format").toObject().value("const").toString(), QString(DashLayout::FormatName));
    QCOMPARE(schema.value("properties").toObject().value("version").toObject().value("maximum").toInt(), int(DashLayout::FormatVersion));

    const QJsonObject defs = schema.value("$defs").toObject();
    const QJsonObject widget = defs.value("widget").toObject();
    QStringList listed;
    for (const QJsonValue &v : widget.value("properties").toObject().value("type").toObject().value("enum").toArray())
        listed << v.toString();
    QCOMPARE(listed, DashWidget::types());

    //each type's settings, as the import knows them
    const QJsonObject settings = defs.value("settings").toObject();
    QSet<QString> blocks;
    for (const QJsonValue &v : widget.value("allOf").toArray())
    {
        const QJsonObject block = v.toObject();
        const QString type = block.value("if").toObject().value("properties").toObject().value("type").toObject().value("const").toString();
        QVERIFY2(DashWidget::types().contains(type), qPrintable(type));
        blocks.insert(type);
        QStringList keys = block.value("then").toObject().value("properties").toObject().keys();
        QStringList expected = DashAi::settingKeys(type);
        keys.sort();
        expected.sort();
        QCOMPARE(keys, expected);
        for (const QString &key : keys) QVERIFY2(settings.contains(key), qPrintable(key));
    }
    for (const QString &type : DashWidget::types()) QVERIFY2(blocks.contains(type), qPrintable("schema has no settings for " + type));

    //the OBD-II poll set: every key the poller reads
    QCOMPARE(schema.value("properties").toObject().value("obd2").toObject().value("$ref").toString(), QString("#/$defs/obd2"));
    QStringList pollKeys = defs.value("obd2").toObject().value("properties").toObject().keys();
    pollKeys.sort();
    QStringList writtenKeys = OBD2PollSet::PollSet().toJson().keys();
    writtenKeys << "maxRequestRate" << "udsEcus" << "onOpen";
    writtenKeys.sort();
    QCOMPARE(pollKeys, writtenKeys);
    QStringList importKeys = DashLayoutImport::pollSetKeys(); //what the paste import knows
    importKeys.sort();
    QCOMPARE(pollKeys, importKeys);

    //and the spec has a section for each type
    QFile spec(QFINDTESTDATA("../docs/sdash-format.md"));
    QVERIFY(spec.open(QIODevice::ReadOnly));
    const QString text = QString::fromUtf8(spec.readAll());
    for (const QString &type : DashWidget::types())
        QVERIFY2(text.contains("### `" + type + "`"), qPrintable("docs/sdash-format.md has no section for " + type));
    QVERIFY(text.contains("## OBD-II polling"));
    QVERIFY(text.contains("\"pids\"")); //the paste shorthands are described
    QVERIFY(text.contains("\"dtcSeconds\""));
}

// ---------- phase 9e: poll sets written by an AI ----------

static const char *obdDbc = R"(VERSION ""

BU_: ECU

BO_ 2024 OBD2_ECU_7E8: 8 ECU
 SG_ PID_00_SupportedPids : 24|32@1+ (1,0) [0|4294967295] "" Vector__XXX
 SG_ PID_0C_EngineSpeed : 8|16@1+ (0.25,0) [0|16383.75] "rpm" Vector__XXX
)";

void TestDashboard::testAiPollSetSignalList()
{
    //no OBD DBC: nothing said about polling
    QVERIFY(!DashAi::signalListText(dbc).contains("\"obd2\""));

    const QString path = dir.filePath("OBD2_bus1.dbc");
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(obdDbc);
    file.close();
    DBCFile *loaded = dbc->loadDBCFile(path);
    QVERIFY(loaded);
    loaded->setAssocBus(1);
    const QString text = DashAi::signalListText(dbc);
    //a real example: that file's bus, its first PID (not the supported-PIDs bitmap)
    QVERIFY2(text.contains("\"obd2\": {\"bus\": 1, \"items\": [{\"ecu\": \"0x7E8\", \"pid\": \"0x0C\"}], \"dtcIntervalMs\": 5000}"),
             qPrintable(text));
    QCOMPARE(text.count("\"obd2\""), 1);
    QVERIFY(text.indexOf("OBD-II: messages named") < text.indexOf("\nFILE "));
    QVERIFY(text.contains("SavvyCAN asks the user before it polls"));
}

void TestDashboard::testAiPollSetImport()
{
    auto importObd2 = [this](const QString &obd2, DashLayoutImport &import) {
        return import.read(QString(R"({"pages": [{"name": "OBD", "widgets": []}], "obd2": %1})").arg(obd2).toUtf8());
    };

    //the shorthands: "pids" for items from all ECUs, "dtcSeconds"; onOpen's case; unknown keys kept and named
    {
        DashLayoutImport import(dbc);
        QVERIFY(importObd2(R"({"bus": 1, "pids": ["0C", 13, {"ecu": "7E9", "pid": "05"}], "dtcSeconds": 5,
                               "onOpen": "Off", "note": "from the chat"})", import));
        const QJsonObject obd2 = import.layout().obd2;
        QVERIFY(!obd2.contains("pids"));
        QVERIFY(!obd2.contains("dtcSeconds"));
        QCOMPARE(obd2["onOpen"].toString(), QString("off"));
        QCOMPARE(obd2["note"].toString(), QString("from the chat"));
        OBD2PollSet::PollSet set;
        QVERIFY(OBD2PollSet::PollSet::fromJson(obd2, &set));
        QCOMPARE(set.bus, 1);
        QCOMPARE(set.items, (QList<OBD2PollSet::Item>{{0, 0x0C, 0}, {0, 0x0D, 0}, {0x7E9, 0x05, 0}}));
        QCOMPARE(set.dtcIntervalMs, 5000);
        const QString notes = notesText(import);
        QVERIFY2(notes.contains("OBD-II poll set: read \"pids\" as 3 PIDs from all ECUs, \"dtcSeconds\" as dtcIntervalMs 5000."),
                 qPrintable(notes));
        QVERIFY(notes.contains("The OBD-II poll set's note isn't used by this version; kept."));
        QVERIFY(notes.contains("you'll be asked before it starts"));
    }
    //"pids" next to items: both kept; dtcIntervalMs wins over dtcSeconds
    {
        DashLayoutImport import(dbc);
        QVERIFY(importObd2(R"({"items": [{"ecu": "0x7E8", "pid": "0x05"}], "pids": "0C", "dtcIntervalMs": 2000,
                               "dtcSeconds": 9})", import));
        OBD2PollSet::PollSet set;
        QVERIFY(OBD2PollSet::PollSet::fromJson(import.layout().obd2, &set));
        QCOMPARE(set.items, (QList<OBD2PollSet::Item>{{0x7E8, 0x05, 0}, {0, 0x0C, 0}}));
        QCOMPARE(set.dtcIntervalMs, 2000);
        QVERIFY(notesText(import).contains("read \"pids\" as 1 PID from all ECUs."));
    }
    //onOpen can't start polling: anything but ask or off is dropped, and said
    for (const QString &onOpen : {QString("\"start\""), QString("\"always\""), QString("true")})
    {
        DashLayoutImport import(dbc);
        QVERIFY(importObd2(QString(R"({"pids": ["0C"], "onOpen": %1})").arg(onOpen), import));
        QVERIFY(!import.layout().obd2.contains("onOpen"));
        QVERIFY2(notesText(import).contains(QString("The OBD-II poll set's \"onOpen\": %1 left out: only \"ask\" and "
                                                    "\"off\" are allowed").arg(onOpen)),
                 qPrintable(notesText(import)));
        bool problem = false;
        for (const DashImportNote &n : import.notes()) problem = problem || (n.kind == DashImportNote::Problem && n.text.contains("onOpen"));
        QVERIFY(problem);
    }
    //a PID that can't be read leaves the whole set out
    {
        DashLayoutImport import(dbc);
        importObd2(R"({"pids": ["engine speed"]})", import);
        QVERIFY(import.layout().obd2.isEmpty());
        QVERIFY(notesText(import).contains("OBD-II poll set left out"));
    }
}

// ---------- phase 9f: Make DBC from the dashboard ----------

void TestDashboard::testMakeObdDbc()
{
    FakePoller poller;
    auto window = std::make_unique<DashboardWindow>(&frames, dbc, 2);
    poller.window = window.get();
    int sends = 0;
    window->setSendCallback([&](const CommFrame &, QString *) { sends++; return true; });
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window.get()));

    auto obdSignal = [](const QString &file, const QString &message, int bus) {
        SignalRef r;
        r.file = file;
        r.message = message;
        r.signal = "PID_0C_EngineSpeed";
        r.bus = bus;
        return r;
    };
    DashLayout layout = DashLayout::blank();
    layout.pages[0].widgets << obdValue(obdSignal("OBD2_bus0.dbc", "OBD2_ECU_7E8", -1), 0)
                            << obdValue(ref("ENGINE", "RPM"), 2); //loaded: not missing
    DerivedSignal second;
    second.name = "Second";
    second.expression = "a";
    second.inputs = {{"a", obdSignal("obd2_BUS0.dbc", "OBD2_ECU_7E9", -1)}}; //the same file, in another case
    layout.derived = {second};
    DashTrigger truck;
    truck.name = "Truck";
    truck.expression = "t > 1";
    truck.inputs = {{"t", obdSignal("OBD2_bus1_29bit.dbc", "OBD2_ECU_18DAF110", 1)}};
    layout.triggers = {truck};
    layout.obd2 = QJsonDocument::fromJson(R"({"bus": 2, "items": [{"pid": "0x0C"}]})").object();

    QList<DashPollSet::MissingDbc> missing = DashPollSet::missingDbcs(layout, dbc);
    QCOMPARE(missing.size(), 2);
    QCOMPARE(missing[0].file, QString("OBD2_bus0.dbc"));
    QCOMPARE(missing[0].bus, -1);
    QCOMPARE(missing[0].ecus, (QList<quint32>{0x7E8, 0x7E9}));
    QCOMPARE(missing[1].file, QString("OBD2_bus1_29bit.dbc"));
    QCOMPARE(missing[1].bus, 1);
    QCOMPARE(missing[1].ecus, QList<quint32>{0x18DAF110});

    //without Make DBC in the link: nothing offered
    window->setDashLayout(layout);
    window->setPollerLink(poller.link());
    QVERIFY(window->missingObdDbcs().isEmpty());

    //the poller's Make DBC, faked: writes an OBD DBC and loads it
    QStringList made;
    QString makeError;
    PollerLink link = poller.link();
    link.makeDbc = [&](const QString &path, int bus, const QList<quint32> &ecus) {
        QStringList ids;
        for (quint32 e : ecus) ids << OBD2PollSet::hexId(e);
        made << QString("%1 bus %2 %3").arg(QFileInfo(path).fileName()).arg(bus).arg(ids.join(","));
        if (!makeError.isEmpty()) return makeError;
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly)) return QString("can't write");
        file.write(obdDbc);
        file.close();
        DBCFile *loaded = dbc->loadDBCFile(path);
        if (!loaded) return QString("can't load");
        loaded->setAssocBus(bus);
        return QString();
    };
    window->setPollerLink(link);
    QCOMPARE(window->missingObdDbcs(), missing);
    QCOMPARE(window->pollBarText(), QString("2 OBD-II DBC files this dashboard's signals use aren't loaded: OBD2_bus0.dbc, "
                                            "OBD2_bus1_29bit.dbc. Make DBC... writes the first."));
    QCOMPARE(window->pollBarButtons(), (QStringList{"Not Now", "Make DBC..."}));
    //in log review too: it sends nothing
    window->reviewAt(0.0);
    QCOMPARE(window->pollBarButtons(), (QStringList{"Not Now", "Make DBC..."}));
    window->endReview();

    //made for the ECUs the signals name, on the poll set's bus (no signal names one)
    QCOMPARE(window->makeObdDbcAt(dir.filePath("OBD2_bus0.dbc")), QString());
    QCOMPARE(made, QStringList{"OBD2_bus0.dbc bus 2 0x7E8,0x7E9"});
    QCOMPARE(window->missingObdDbcs().size(), 1);
    QVERIFY(window->statusText().contains("OBD2_bus0.dbc written and attached to bus 2."));
    QCOMPARE(window->pollBarText(), QString("This dashboard's OBD-II signals are in OBD2_bus1_29bit.dbc, which isn't "
                                            "loaded, so they can't show. Make DBC... writes it and loads it."));

    //saved under another name: said; the signals still name the first
    QCOMPARE(window->makeObdDbcAt(dir.filePath("trucks.dbc")), QString());
    QCOMPARE(made.last(), QString("trucks.dbc bus 1 0x18DAF110")); //the bus the signal names
    QVERIFY(window->statusText().contains("DBC saved as trucks.dbc, but this dashboard's signals name "
                                          "OBD2_bus1_29bit.dbc, so they stay \"not found\"."));
    QCOMPARE(window->missingObdDbcs().size(), 1);

    //the poller's error comes back
    makeError = "OBD2_bus1_29bit.dbc is already loaded";
    QCOMPARE(window->makeObdDbcAt(dir.filePath("OBD2_bus1_29bit.dbc")), makeError);

    //Not Now hides it; nothing left: nothing to make
    window->answerPollOffer(DashboardWindow::PollAnswer::NotNow);
    QVERIFY(!window->isPollBarShown());
    makeError.clear();
    QCOMPARE(window->makeObdDbcAt(dir.filePath("OBD2_bus1_29bit.dbc")), QString());
    QVERIFY(window->missingObdDbcs().isEmpty());
    QCOMPARE(window->makeObdDbcAt(dir.filePath("again.dbc")), QString("Every OBD-II DBC file this dashboard names is loaded."));

    QCOMPARE(sends, 0);
    QVERIFY(!poller.calls.join(" ").contains("Start"));
    poller.window = nullptr;
}

void TestDashboard::testAiPollSetJoin()
{
    const QJsonObject own = QJsonDocument::fromJson(
        R"({"bus": 0, "items": [{"ecu": "0x7E8", "pid": "0x0C", "intervalMs": 0}], "onOpen": "off", "x": 1})").object();
    const QJsonObject more = QJsonDocument::fromJson(R"({"bus": 0, "items": [{"pid": "0x0D"}],
                                                        "dtcIntervalMs": 5000, "onOpen": "ask"})").object();
    QString note;
    QJsonObject out = DashPollSet::joined(own, more, &note);
    OBD2PollSet::PollSet set;
    QVERIFY(OBD2PollSet::PollSet::fromJson(out, &set));
    QCOMPARE(set.items, (QList<OBD2PollSet::Item>{{0x7E8, 0x0C, 0}, {0, 0x0D, 0}}));
    QCOMPARE(set.dtcIntervalMs, 5000);
    QCOMPARE(out["onOpen"].toString(), QString("off")); //the dashboard's
    QCOMPARE(out["x"].toInt(), 1);
    QCOMPARE(note, QString("Add as pages: the pasted OBD-II poll set joins the dashboard's: 2 PIDs from 2 ECUs and DTCs "
                           "every 5 s on bus 0."));
    //already there
    QCOMPARE(DashPollSet::joined(out, more, &note), out);
    QCOMPARE(note, QString("Add as pages: the dashboard's OBD-II poll set already has what the pasted one polls."));
    //another bus: the dashboard's kept
    const QJsonObject bus1 = QJsonDocument::fromJson(R"({"bus": 1, "items": [{"pid": "0x0D"}]})").object();
    QCOMPARE(DashPollSet::joined(own, bus1, &note), own);
    QCOMPARE(note, QString("Add as pages: the dashboard's OBD-II poll set (1 PID from 0x7E8 on bus 0) is kept, and the "
                           "pasted one (1 PID from all ECUs on bus 1) left out: one poller, one bus."));
    //one of them empty
    QCOMPARE(DashPollSet::joined(QJsonObject(), bus1, &note), bus1);
    QVERIFY(note.isEmpty());
    QCOMPARE(DashPollSet::joined(own, QJsonObject(), &note), own);
    QVERIFY(note.isEmpty());
    out = DashPollSet::joined(QJsonObject{{"onOpen", "off"}}, bus1, &note);
    QCOMPARE(out["bus"].toInt(), 1);
    QCOMPARE(out["onOpen"].toString(), QString("off"));

    //the window: Add joins, Replace takes the pasted one, nothing starts; the paste report says what Add does
    FakePoller poller;
    DashboardWindow window(&frames, dbc, 1);
    poller.window = &window;
    window.setPollerLink(poller.link());
    window.setPollSet(own);
    DashLayoutImport import(dbc);
    QVERIFY(import.read(R"({"pages": [{"name": "OBD", "widgets": [{"type": "value", "signals": [{"file": "x.dbc",
        "message": "OBD2_ECU_7E8", "signal": "PID_0D_VehicleSpeed"}]}]}], "obd2": {"pids": ["0D"], "dtcSeconds": 5}})"));
    window.addImportedLayout(import.layout(), false);
    QVERIFY(OBD2PollSet::PollSet::fromJson(window.pollSet(), &set));
    QCOMPARE(set.items.size(), 2);
    QCOMPARE(window.pollSet()["onOpen"].toString(), QString("off"));
    window.addImportedLayout(import.layout(), true);
    QCOMPARE(window.pollSet(), import.layout().obd2);
    QVERIFY(!poller.calls.join(" ").contains("Start"));

    window.setPollSet(own);
    PasteLayoutDialog dialog(dbc, {}, &window);
    dialog.setCurrentPollSet(own);
    dialog.setText(R"({"pages": [{"name": "OBD", "widgets": []}], "obd2": {"bus": 1, "pids": ["0D"]}})");
    dialog.setReplace(false);
    dialog.check();
    QVERIFY2(dialog.reportText().contains("the pasted one (1 PID from all ECUs on bus 1) left out"), qPrintable(dialog.reportText()));
    dialog.setReplace(true);
    dialog.check();
    QVERIFY(!dialog.reportText().contains("Add as pages"));
    poller.window = nullptr;
}

void TestDashboard::testSignalListText()
{
    QCOMPARE(DashAi::signalListText(nullptr).contains("(No DBC files are loaded.)"), true);
    dbc->getFileByIdx(0)->setAssocBus(1);
    QVERIFY(!loadControlDbc(dbc, dir).isEmpty());
    const QString text = DashAi::signalListText(dbc, {powerSignal(ref("ENGINE", "RPM"), ref("ENGINE", "Torque"))});
    const QStringList lines = text.split('\n');
    //one paragraph first, pointing to the spec
    QVERIFY(lines.first().contains(DashAi::specUrl()));
    QVERIFY(lines.first().contains("savvycan-dashboard"));
    QVERIFY(lines.first().contains(DashWidget::types().join(", ")));
    QVERIFY(lines.at(1).isEmpty());
    auto has = [&](const QString &line) { return lines.contains(line); };
    QVERIFY2(has("FILE dash_test.dbc (bus 1)"), qPrintable(text));
    QVERIFY(has("  MSG ENGINE 0x100 std 8B CAN"));
    QVERIFY(has("    RPM [rpm] 0..16000 -- Engine speed"));
    QVERIFY(has("    Gear [] 0..5 {0=Park, 1=Reverse, 2=Neutral, 3=Drive}"));
    QVERIFY(has("    Coolant [degC] -40..215"));
    QVERIFY(has("  MSG MUXED 0x200 std 8B CAN"));
    QVERIFY(has("    Mux [] 0..255 multiplexor"));
    QVERIFY(has("    SigA [] 0..255 mux=1 of Mux"));
    QVERIFY(has("    SigB [V] 0..127 mux=2 of Mux"));
    QVERIFY(has("FILE dash_controls.dbc (bus any)"));
    QVERIFY(has("  MSG FDMSG 0x400 std 10B CAN FD"));
    QVERIFY(has("  MSG EXTMSG 0x18FEF100 ext 8B CAN"));
    QVERIFY(has("    Speed [km/h] 0..255"));
    QVERIFY(has("DERIVED (worked out by the dashboard; refer to one as {\"derived\": \"Name\"})"));
    QVERIFY(has("  Power [kW] = RPM * Torque / 9549"));
    //messages by ID within a file, files in the DBC Manager's order
    QVERIFY(text.indexOf("MSG ENGINE") < text.indexOf("MSG MUXED"));
    QVERIFY(text.indexOf("FILE dash_test.dbc") < text.indexOf("FILE dash_controls.dbc"));

    //the window's: with its derived signals
    DashboardWindow window(&frames, dbc, 1);
    QVERIFY(!window.signalListText().contains("DERIVED"));
    window.setDerivedSignals({powerSignal(ref("ENGINE", "RPM"), ref("ENGINE", "Torque"))});
    QVERIFY(window.signalListText().contains("  Power [kW] = RPM * Torque / 9549"));
    //Copy Signal List for AI: the clipboard, and a word on what to do with it
    QApplication::clipboard()->clear();
    QString shown;
    QTimer::singleShot(0, [&]() {
        if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
        {
            shown = box->text();
            box->accept();
        }
    });
    window.copySignalList();
    QCOMPARE(QApplication::clipboard()->text(), window.signalListText());
    QVERIFY2(shown.contains("Paste Layout"), qPrintable(shown));
}

void TestDashboard::testImportShapes()
{
    const QString widget = R"({"type": "value", "x": 0, "y": 0, "signals": [{"file": "dash_test.dbc", "message": "ENGINE", "signal": "RPM"}]})";
    DashLayoutImport import(dbc);

    //a whole file, with format and version left out
    QVERIFY(import.read(QString(R"({"pages": [{"name": "A", "widgets": [%1]}, {"name": "B", "columns": 6, "widgets": []}]})").arg(widget).toUtf8()));
    QVERIFY(import.isWholeLayout());
    QCOMPARE(import.layout().pages.size(), 2);
    QCOMPARE(import.layout().pages[1].columns, 6);
    QCOMPARE(import.summary(), QString("Read a whole dashboard: 2 pages, 1 widget. Nothing needed fixing."));
    QCOMPARE(import.layout().pages[0].widgets[0].signalRefs, QList<SignalRef>{ref("ENGINE", "RPM")});
    QCOMPARE(import.layout().pages[0].widgets[0].rect(), QRect(0, 0, 3, 2)); //the type's size

    //one page
    QVERIFY(import.read(QString(R"({"name": "Engine", "columns": 8, "widgets": [%1, %1]})").arg(widget).toUtf8()));
    QVERIFY(!import.isWholeLayout());
    QCOMPARE(import.layout().pages.size(), 1);
    QCOMPARE(import.layout().pages[0].name, QString("Engine"));
    QCOMPARE(import.layout().pages[0].columns, 8);
    QCOMPARE(import.widgetCount(), 2);
    QCOMPARE(import.movedCount(), 1);
    QVERIFY(import.summary().startsWith("Read one page with 2 widgets."));

    //a list of pages, a list of widgets, one widget
    QVERIFY(import.read(QString(R"([{"widgets": [%1]}, {"widgets": [%1]}])").arg(widget).toUtf8()));
    QCOMPARE(import.layout().pages.size(), 2);
    QCOMPARE(import.layout().pages[1].name, QString("Page 2"));
    QVERIFY(import.read(QString("[%1, %1, %1]").arg(widget).toUtf8()));
    QCOMPARE(import.layout().pages.size(), 1);
    QCOMPARE(import.layout().pages[0].name, QString("Pasted"));
    QCOMPARE(import.widgetCount(), 3);
    QVERIFY(import.summary().startsWith("Read 3 widgets."));
    QVERIFY(import.read(widget.toUtf8()));
    QCOMPARE(import.widgetCount(), 1);

    //as a chat writes it: prose and a Markdown fence around it, and a trailing comma
    QVERIFY(import.read(QString("Here's your dashboard:\n\n```json\n[%1,\n]\n```\n\nEnjoy!").arg(widget).toUtf8()));
    QCOMPARE(import.widgetCount(), 1);
    QVERIFY2(notesText(import).contains("text around the JSON"), qPrintable(notesText(import)));
    QVERIFY(notesText(import).contains("Commas before a closing bracket"));

    //nothing usable
    QVERIFY(!import.read(""));
    QVERIFY(import.errorString().contains("nothing to read"));
    QVERIFY(!import.read("Sorry, I can't do that."));
    QVERIFY(import.errorString().contains("No JSON found"));
    QVERIFY(!import.read("{\"pages\": [{\"widgets\": [ {\"type\": } ]}]}"));
    QVERIFY2(import.errorString().startsWith("Not valid JSON"), qPrintable(import.errorString()));
    QVERIFY(!import.read("{\"hello\": 1}"));
    QVERIFY(import.errorString().contains("isn't a layout"));
    QVERIFY(!import.read("{\"pages\": []}"));
    QVERIFY(import.errorString().contains("no widgets"));
    QVERIFY(!import.read("[]"));

    //newer format version, another format name: read anyway, and said
    QVERIFY(import.read(QString(R"({"format": "other", "version": 9, "pages": [{"widgets": [%1]}], "theme": "dark"})").arg(widget).toUtf8()));
    QVERIFY(notesText(import).contains("not \"savvycan-dashboard\""));
    QVERIFY(notesText(import).contains("format version 9"));
    QCOMPARE(import.layout().extra.value("theme").toString(), QString("dark"));
}

void TestDashboard::testImportSignals()
{
    const QString aiFile = loadAiDbc(dbc, dir);
    QVERIFY(!aiFile.isEmpty());
    DerivedSignal power = powerSignal(ref("ENGINE", "RPM"), ref("ENGINE", "Torque"));
    DashLayoutImport import(dbc, {power});
    auto read = [&](const QString &signalsJson) -> QList<SignalRef> {
        if (!import.read(QString(R"({"type": "graph", "signals": %1})").arg(signalsJson).toUtf8())) return {};
        return import.layout().pages[0].widgets[0].signalRefs;
    };
    SignalRef packV;
    packV.file = aiFile;
    packV.message = "BMS";
    packV.signal = "Pack_V";

    //a bare name, unique: file and message filled in
    QCOMPARE(read(R"(["Pack_V"])"), QList<SignalRef>{packV});
    QVERIFY(notesText(import).contains("File and message filled in for 1 signal"));
    //case ignored, as an object or Message.Signal
    QCOMPARE(read(R"([{"signal": "pack_v"}, "engine.gear", {"message": "engine", "signal": "COOLANT", "bus": 1}])"),
             (QList<SignalRef>{packV, ref("ENGINE", "Gear"), ref("ENGINE", "Coolant", 1)}));
    QVERIFY(notesText(import).contains("written in another case"));
    //"file / message / signal", and the DBC file without its extension
    QCOMPARE(read(R"(["dash_test.dbc / ENGINE / RPM", {"file": "dash_test", "message": "ENGINE", "signal": "Torque"}])"),
             (QList<SignalRef>{ref("ENGINE", "RPM"), ref("ENGINE", "Torque")}));
    //the message wrong: the signal found where it is
    QCOMPARE(read(R"([{"file": "dash_test.dbc", "message": "MOTOR", "signal": "Gear"}])"), QList<SignalRef>{ref("ENGINE", "Gear")});
    QVERIFY2(notesText(import).contains("Gear isn't in dash_test.dbc / MOTOR; used the one in ENGINE (dash_test.dbc)"), qPrintable(notesText(import)));
    //in two messages: the first, and said
    QCOMPARE(read(R"(["RPM"])").size(), 1);
    QVERIFY(notesText(import).contains("RPM is in more than one message"));
    QCOMPARE(read(R"(["BMS.RPM"])").first().message, QString("BMS"));
    //no such signal: the closest name, and left out when it can't be kept as written
    QCOMPARE(read(R"(["Pack_Volts", {"file": "x.dbc", "message": "M", "signal": "Nope"}])").size(), 1);
    QCOMPARE(import.unresolvedCount(), 2);
    QVERIFY2(notesText(import).contains("Pack_Volts: no such signal; closest: Pack_V (Graph; left out)."), qPrintable(notesText(import)));
    QVERIFY(notesText(import).contains("Nope: no such signal"));
    QVERIFY(notesText(import).contains("kept as written"));
    //derived signals by name, the dashboard's or the pasted ones
    QCOMPARE(read(R"(["power", {"derived": "POWER"}])"), (QList<SignalRef>{SignalRef::derivedSignal("Power"), SignalRef::derivedSignal("Power")}));
    QCOMPARE(read(R"([{"derived": "Powr"}])"), QList<SignalRef>{});
    QVERIFY(notesText(import).contains("no derived signal \"Powr\"; closest: Power"));
    //"signal" and "bus" on the widget itself
    QVERIFY(import.read(R"({"type": "value", "signal": "Pack_V", "bus": 2})"));
    SignalRef onBus2 = packV;
    onBus2.bus = 2;
    QCOMPARE(import.layout().pages[0].widgets[0].signalRefs, QList<SignalRef>{onBus2});
    QVERIFY(!import.layout().pages[0].widgets[0].extra.contains("signal"));
    QVERIFY(!import.layout().pages[0].widgets[0].extra.contains("bus"));

    //no DBC files: complete references kept unchecked, bare names left out
    dbc->removeAllFiles();
    DashLayoutImport bare(dbc);
    QVERIFY(bare.read(R"({"type": "table", "signals": [{"file": "a.dbc", "message": "M", "signal": "S"}, "Pack_V"]})"));
    QCOMPARE(bare.layout().pages[0].widgets[0].signalRefs.size(), 1);
    QCOMPARE(bare.unresolvedCount(), 1);
    QVERIFY(notesText(bare).contains("No DBC files are loaded, so the signals couldn't be checked."));
    QVERIFY(notesText(bare).contains("no DBC files are loaded to find the file and message of Pack_V"));

    QCOMPARE(DashAi::closestName("Pack_Volts", {"RPM", "Pack_V", "Gear"}), QString("Pack_V"));
    QCOMPARE(DashAi::closestName("Speedometer", {"RPM", "Gear"}), QString());
    QCOMPARE(DashAi::matchType("Bit Flags"), QString("flags"));
    QCOMPARE(DashAi::matchType("keep-alive"), QString("periodic"));
    QCOMPARE(DashAi::matchType("GAUGE"), QString("gauge"));
    QCOMPARE(DashAi::matchType("Number Box"), QString("numberbox"));
    QCOMPARE(DashAi::matchType("speedo"), QString());
}

void TestDashboard::testImportRepairs()
{
    const QByteArray json = R"({"name": "Repairs", "columns": 12, "widgets": [
        {"type": "gauge", "x": 0, "y": 0, "title": "Speed", "signals": ["RPM"], "range": [0, 8000], "sweep": "270",
         "zones": [{"from": 6000, "to": 8000, "color": "red"}, {"from": "a", "to": 2, "colour": "#00ff00"}],
         "needleColor": "blue"},
        {"type": "speedo", "x": 1, "y": 1, "w": 3, "h": 2, "title": "Speedo", "signals": ["Gear"]},
        {"type": "Bar", "x": "10", "y": 0, "w": 4, "h": 1, "signals": ["Coolant"], "orientation": "Vertical", "smooth": "no"},
        {"type": "indicator", "x": -2, "y": 0, "signals": ["Gear"], "litColor": "#ff8800",
         "extra": {"showValue": false, "showUnit": "yes"}},
        {"type": "label", "x": 0, "y": 6, "w": 20, "h": 1, "text": 42, "align": "Centre", "textColor": "notacolour"},
        {"type": "keep-alive", "signals": ["ENGINE.Gear"], "values": [3], "intervalMs": "250"},
        {"type": "button", "x": 6, "y": 8, "signals": ["Gear"], "pressValue": 3, "confirm": "false"},
        {"text": "No type, so a label"}
    ]})";
    DashLayoutImport import(dbc);
    QVERIFY2(import.read(json), qPrintable(import.errorString()));
    const QString notes = notesText(import);
    const QList<DashWidgetConfig> &w = import.layout().pages[0].widgets;
    QCOMPARE(w.size(), 8);

    //gauge: a range pair, a number as text, zones in American spelling, an unknown key kept and named
    QCOMPARE(w[0].rect(), QRect(0, 0, 3, 3));
    QVERIFY(w[0].hasRange());
    QCOMPARE(w[0].rangeMax(), 8000.0);
    QCOMPARE(w[0].sweep(), 270);
    QCOMPARE(w[0].zones().size(), 1);
    QCOMPARE(w[0].zones()[0].colour, QColor(Qt::red));
    QVERIFY(notes.contains("1 zone without a number from, to or a colour left out"));
    QCOMPARE(w[0].extra.value("needleColor").toString(), QString("blue"));
    QCOMPARE(import.unknownKeyCount(), 1);
    QVERIFY(notes.contains("Gauge \"Speed\": \"needleColor\" isn't a setting of this type; kept, but not used."));
    //an unknown type: a value, said
    QCOMPARE(w[1].type, QString("value"));
    QCOMPARE(import.unknownTypeCount(), 1);
    QVERIFY(notes.contains("Type \"speedo\" unknown (\"Speedo\"); shown as a value."));
    //overlapping the gauge: moved
    QVERIFY(!w[1].rect().intersects(w[0].rect()));
    //type in another case, place as text, off the grid: moved; choices and booleans put right
    QCOMPARE(w[2].type, QString("bar"));
    QVERIFY(w[2].vertical());
    QVERIFY(!w[2].smooth());
    QVERIFY(w[2].x + w[2].w <= 12);
    //negative place: moved; "extra" merged into the widget; American spelling
    QCOMPARE(w[3].type, QString("indicator"));
    QVERIFY(!w[3].showValue());
    QVERIFY(w[3].showUnit());
    QCOMPARE(w[3].litColour(), QColor("#ff8800"));
    QVERIFY(!w[3].extra.contains("extra"));
    QCOMPARE(import.movedCount(), 3);
    QVERIFY2(notes.contains("Page \"Repairs\": 3 widgets moved to free cells (overlapping or off the grid): Value \"Speedo\", Bar, Indicator."),
             qPrintable(notes));
    //wider than the page: narrowed; text from a number; a colour that isn't one left out
    QCOMPARE(w[4].w, 12);
    QCOMPARE(w[4].labelText(), QString("42"));
    QCOMPARE(w[4].textAlign(), QString("center"));
    QVERIFY(!w[4].labelColour().isValid());
    QVERIFY(notes.contains("\"textColour\" isn't a colour"));
    QVERIFY(notes.contains("1 widget wider than its 12 columns, made narrower: Label."));
    //no place at all: the first free cells, not counted as moved; values as text
    QCOMPARE(w[5].type, QString("periodic"));
    QCOMPARE(w[5].sendValues(), QStringList{"3"});
    QCOMPARE(w[5].intervalMs(), 250);
    QCOMPARE(w[6].pressValue(), QString("3"));
    QVERIFY(!w[6].confirmSend());
    QCOMPARE(w[7].type, QString("label"));
    QCOMPARE(w[7].labelText(), QString("No type, so a label"));
    //nothing overlaps, everything on the grid
    for (int i = 0; i < w.size(); i++)
    {
        QVERIFY(!DashGrid::overlapsAny(w, w[i].rect(), i));
        QVERIFY(w[i].x >= 0 && w[i].x + w[i].w <= 12);
    }

    //a raw message by ID as hex text, by message name, or from its signal
    QVERIFY(import.read(R"([{"type": "rawmessage", "message": "0x100"}, {"type": "msgrate", "message": {"id": "200", "bus": 1}},
                           {"type": "rawmessage", "message": "muxed"}, {"type": "msgrate", "signals": ["Coolant"]},
                           {"type": "rawmessage"}])"));
    const QList<DashWidgetConfig> &m = import.layout().pages[0].widgets;
    QCOMPARE(m[0].messageRef(), MessageRef::of(0x100));
    QCOMPARE(m[1].messageRef(), MessageRef::of(0x200, 1));
    QCOMPARE(m[2].messageRef(), MessageRef::of(0x200));
    QCOMPARE(m[3].messageRef(), MessageRef::of(0x100));
    QVERIFY(!m[4].messageRef().isValid());
    QVERIFY(notesText(import).contains("Raw Message: no message to show"));

    //columns out of range
    QVERIFY(import.read(R"({"columns": 99, "widgets": [{"type": "value", "signal": "RPM"}]})"));
    QCOMPARE(import.layout().pages[0].columns, int(DashLayout::MaxColumns));
    QVERIFY(notesText(import).contains("99 columns isn't possible"));
}

void TestDashboard::testImportControlsAndFormulas()
{
    const QString aiFile = loadAiDbc(dbc, dir, 1);
    DashLayoutImport import(dbc);
    QVERIFY(import.read(R"({"pages": [{"widgets": [
        {"type": "toggle", "title": "Fan", "signals": ["Fan_Cmd"], "onValue": "On", "offValue": "Off"},
        {"type": "slider", "signals": [{"signal": "Gear", "bus": 0}], "confirm": false},
        {"type": "button", "signals": ["Coolant"]}
    ]}],
    "derived": [{"name": "Watts", "expression": "Pack_V * Torque"}, {"name": "Broken", "expression": "Nope * 2"}],
    "triggers": [{"name": "Hot", "expression": "Coolant > 100", "snapshotFile": "C:/snap.csv"}]})"));
    QCOMPARE(import.controlCount(), 3);
    const QList<DashWidgetConfig> &w = import.layout().pages[0].widgets;
    //a control takes the bus its DBC file is attached to; with none, it says so
    QCOMPARE(w[0].signalRefs.first().bus, 1);
    QCOMPARE(w[1].signalRefs.first().bus, 0);
    QCOMPARE(w[2].signalRefs.first().bus, -1);
    const QString notes = notesText(import);
    QVERIFY2(notes.contains("Toggle \"Fan\" sends Fan_Cmd on bus 1, asking first. Not armed: it sends nothing until you click Arm Controls."),
             qPrintable(notes));
    QVERIFY(notes.contains("Slider sends Gear on bus 0, without asking first."));
    QVERIFY(notes.contains("Button: no bus to send on"));
    QVERIFY(notes.contains("Trigger Hot writes snapshots to C:/snap.csv."));
    int controlNotes = 0;
    for (const DashImportNote &n : import.notes()) controlNotes += n.kind == DashImportNote::Control;
    QCOMPARE(controlNotes, 4);
    //the report lists problems first, then controls
    const QString report = import.reportText();
    QVERIFY(report.indexOf("no bus to send on") < report.indexOf("Toggle \"Fan\" sends"));

    //formulas bound to signals by name
    QCOMPARE(import.layout().derived.size(), 2);
    const DerivedSignal &watts = import.layout().derived[0];
    QCOMPARE(watts.inputs.size(), 2);
    QCOMPARE(watts.inputs[0].ref.file, aiFile);
    QCOMPARE(watts.inputs[1].ref, ref("ENGINE", "Torque"));
    QVERIFY(notes.contains("Derived signal Broken: \"Nope\" isn't a signal in the loaded DBC files."));
    QCOMPARE(import.layout().triggers.size(), 1);
    QCOMPARE(import.layout().triggers[0].inputs.size(), 1);
    QCOMPARE(import.layout().triggers[0].inputs[0].ref, ref("ENGINE", "Coolant"));
}

void TestDashboard::testWindowPasteLayout()
{
    frames = {engine(4000, 1, 1000)};
    DashboardWindow window(&frames, dbc, 2);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    window.setSendCallback([](const CommFrame &, QString *) { return true; });
    window.setBusCheck([](int) { return QString(); });
    window.setConfirmCallback([](const QString &) { return true; });
    DashWidgetConfig t;
    t.type = "toggle";
    t.signalRefs = {ref("ENGINE", "Gear", 0)};
    window.addWidget(t);
    window.setDerivedSignals({powerSignal(ref("ENGINE", "RPM"), ref("ENGINE", "Torque"))});
    QVERIFY(window.setControlsArmed(true));

    const QByteArray json = R"({"pages": [
        {"name": "Page 1", "widgets": [{"type": "gauge", "signal": "rpm"}, {"type": "value", "signal": "power"},
                                       {"type": "toggle", "signal": "Gear", "bus": 0}]},
        {"name": "Faults", "widgets": [{"type": "dtclist"}]}],
        "derived": [{"name": "Power", "expression": "RPM * 2"}, {"name": "Twice", "expression": "Coolant * 2"}]})";
    DashLayoutImport import(dbc, window.derivedSignals());
    QVERIFY(import.read(json));
    QVERIFY(notesText(import).contains("Derived signal Power is already on the dashboard; that one is kept."));

    //added as pages: names kept apart, derived signals joined (the dashboard's Power stays), controls disarmed
    window.addImportedLayout(import.layout(), false);
    QVERIFY(!window.controlsArmed());
    QCOMPARE(window.pageCount(), 3);
    QCOMPARE(window.canvasAt(1)->pageName, QString("Page 1 (2)"));
    QCOMPARE(window.canvasAt(2)->pageName, QString("Faults"));
    QCOMPARE(window.currentPage(), 1);
    QCOMPARE(window.canvasAt(1)->dashWidgets().size(), 3);
    QCOMPARE(window.derivedSignals().size(), 2);
    QCOMPARE(window.derivedSignals()[0].expression, QString("RPM * Torque / 9549"));
    QCOMPARE(window.derivedSignals()[1].name, QString("Twice"));
    QVERIFY(window.isDirty());
    QCOMPARE(window.canvasAt(1)->dashWidgets()[0]->primarySignal(), ref("ENGINE", "RPM"));
    QCOMPARE(window.canvasAt(1)->dashWidgets()[1]->primarySignal(), SignalRef::derivedSignal("Power"));

    //replacing: only what was pasted
    DashLayoutImport fresh(dbc);
    QVERIFY(fresh.read(json));
    window.addImportedLayout(fresh.layout(), true);
    QCOMPARE(window.pageCount(), 2);
    QCOMPARE(window.canvasAt(0)->pageName, QString("Page 1"));
    QCOMPARE(window.derivedSignals().size(), 2);
    QCOMPARE(window.derivedSignals()[0].expression, QString("RPM * 2"));
    QVERIFY(window.fileName().isEmpty());
    QVERIFY(window.isDirty());

    //the dialog: from the clipboard, a report, add or replace
    QApplication::clipboard()->setText("```json\n[{\"type\": \"gauge\", \"signal\": \"Pack_Volts\"}, {\"type\": \"slider\", \"signal\": \"Gear\", \"bus\": 1}]\n```");
    {
        PasteLayoutDialog dialog(dbc, window.derivedSignals(), &window);
        QVERIFY(dialog.text().contains("Pack_Volts"));
        QVERIFY(dialog.canApply());
        QVERIFY2(dialog.reportText().startsWith("Read 2 widgets."), qPrintable(dialog.reportText()));
        QVERIFY(dialog.reportText().contains("Pack_Volts: no such signal"));
        QVERIFY(dialog.reportText().contains("Slider sends Gear on bus 1"));
        QVERIFY(!dialog.replaceChosen());
        dialog.setText("not json");
        QVERIFY(!dialog.canApply());
        QVERIFY(dialog.reportText().startsWith("Can't use this: No JSON found"));
        dialog.setText("{\"widgets\": [{\"type\": \"value\", \"signal\": \"power\"}]}");
        QVERIFY(dialog.canApply());
        QVERIFY(dialog.reportText().contains("Nothing needed fixing"));
        //replacing: the dashboard's derived signals don't come along, so "power" is no longer known to it
        dialog.setReplace(true);
        QVERIFY(dialog.replaceChosen());
        QVERIFY(dialog.canApply());
        QVERIFY2(!dialog.reportText().contains("Nothing needed fixing"), qPrintable(dialog.reportText()));
    }

    //Paste Layout... in the window: the dialog, then the pages added
    QApplication::clipboard()->setText("{\"name\": \"From AI\", \"widgets\": [{\"type\": \"value\", \"signal\": \"Coolant\"}]}");
    bool sawDialog = false;
    QTimer::singleShot(0, [&]() {
        if (auto *dialog = qobject_cast<PasteLayoutDialog *>(QApplication::activeModalWidget()))
        {
            sawDialog = dialog->canApply();
            dialog->accept();
        }
    });
    window.pasteLayout();
    QVERIFY(sawDialog);
    QCOMPARE(window.pageCount(), 3);
    QCOMPARE(window.canvasAt(2)->pageName, QString("From AI"));
    QCOMPARE(window.canvasAt(2)->dashWidgets().first()->primarySignal(), ref("ENGINE", "Coolant"));
}

QTEST_MAIN(TestDashboard)
#include "test_dashboard.moc"
