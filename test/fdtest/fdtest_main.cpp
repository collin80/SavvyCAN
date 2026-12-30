// CAN-FD regression harness for SavvyCAN tool windows.
// Builds against the real sources; opens each tool window with >8 byte frames under ASan/UBSan
// and checks a few observable results. Exit code is the number of failed checks.
#include <QApplication>
#include <QSettings>
#include <QTimer>
#include <QEventLoop>
#include <QListWidget>
#include <QMetaObject>
#include <QDebug>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <cstdio>

// Test-only hack so the harness can poke private members of the windows under test.
#define private public
#define protected public
#include "mainwindow.h"
#include "connections/canconmanager.h"
#include "framefileio.h"
#include "bus_protocols/isotp_handler.h"
#include "re/frameinfowindow.h"
#include "re/flowviewwindow.h"
#include "re/sniffer/snifferwindow.h"
#include "re/sniffer/sniffermodel.h"
#include "re/filecomparatorwindow.h"
#include "re/rangestatewindow.h"
#include "re/discretestatewindow.h"
#include "re/fuzzingwindow.h"
#include "re/graphingwindow.h"
#include "re/temporalgraphwindow.h"
#include "bisectwindow.h"
#include "frameplaybackwindow.h"
#include "signalviewerwindow.h"
#include "re/isotp_interpreterwindow.h"
#include "canbridgewindow.h"
#include "ui_frameinfowindow.h"
#include "ui_flowviewwindow.h"
#include "ui_snifferwindow.h"
#include "ui_filecomparatorwindow.h"
#include "ui_rangestatewindow.h"
#include "ui_graphingwindow.h"
#include "dbc/dbcsignaleditor.h"
#include "ui_dbcsignaleditor.h"
#undef private
#undef protected

static int failures = 0;
#define CHECK(cond, ...) do { if (cond) { fprintf(stderr, "  PASS: " __VA_ARGS__); } else { failures++; fprintf(stderr, "  FAIL: " __VA_ARGS__); } fprintf(stderr, "\n"); } while (0)
#define SECTION(name) fprintf(stderr, "\n===== %s =====\n", name); fflush(stderr);

static void pump(int ms)
{
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}

static CANFrame mkFrame(uint32_t id, const QByteArray &payload, uint64_t micros)
{
    CANFrame f;
    f.bus = 0;
    f.isReceived = true;
    f.setFrameId(id);
    f.setExtendedFrameFormat(id > 0x7FF);
    f.setFrameType(QCanBusFrame::DataFrame);
    f.setFlexibleDataRateFormat(payload.size() > 8);
    f.setPayload(payload);
    f.setTimeStamp(QCanBusFrame::TimeStamp(0, micros));
    return f;
}

static QVector<CANFrame> makeFrames(int count, uint64_t startMicros)
{
    struct Spec { uint32_t id; int len; };
    const Spec specs[] = { {0x100, 8}, {0x110, 12}, {0x120, 16}, {0x130, 20}, {0x140, 24},
                           {0x150, 32}, {0x160, 48}, {0x170, 64}, {0x18F00400u, 64} };
    QVector<CANFrame> frames;
    uint64_t t = startMicros;
    for (int i = 0; i < count; i++)
    {
        for (const Spec &s : specs)
        {
            QByteArray p(s.len, 0);
            for (int b = 0; b < s.len; b++) p[b] = static_cast<char>((b * 7 + i * 13 + (s.id & 0xFF)) & 0xFF);
            if (s.len > 8) p[s.len - 1] = static_cast<char>(i & 0xFF);   // last byte always changes
            frames.append(mkFrame(s.id, p, t));
            t += 1000 + (s.id & 0x7F);
        }
    }
    return frames;
}

static void selectAllRows(QWidget *w, const char *listName, int pumpMs = 50)
{
    QListWidget *list = w->findChild<QListWidget *>(listName);
    if (!list) { fprintf(stderr, "  (no list widget %s)\n", listName); return; }
    fprintf(stderr, "  %d ids in %s\n", list->count(), listName);
    for (int i = 0; i < list->count(); i++)
    {
        list->setCurrentRow(i);
        pump(pumpMs);
    }
}

static QByteArray seq(int len, int seed)
{
    QByteArray b(len, 0);
    for (int i = 0; i < len; i++) b[i] = static_cast<char>((seed + i * 3) & 0xFF);
    return b;
}

int main(int argc, char *argv[])
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication a(argc, argv);
    a.setOrganizationName("EVTV");
    a.setApplicationName("SavvyCAN");
    a.setOrganizationDomain("evtv.me");
    QSettings::setDefaultFormat(QSettings::IniFormat);
    // keep the harness away from the user's real settings file
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, QCoreApplication::applicationDirPath() + "/settings");

    SECTION("MainWindow");
    MainWindow *mw = new MainWindow();
    mw->show();
    pump(300);
    CANFrameModel *model = mw->getCANFrameModel();

    QVector<CANFrame> frames = makeFrames(60, 1000000);
    for (const CANFrame &f : frames) model->addFrame(f, false);
    model->sendRefresh();
    pump(400);
    emit mw->framesUpdated(-2);
    pump(200);
    fprintf(stderr, "model has %d frames\n", model->getListReference()->count());
    const QVector<CANFrame> *list = model->getListReference();

    SECTION("FrameInfoWindow (Frame Data Analysis)");
    {
        FrameInfoWindow *w = new FrameInfoWindow(list);
        w->show();
        pump(200);
        selectAllRows(w, "listFrameID", 100);
        CHECK(w->byteGraphsShown == 64, "64 byte plots shown for a 64 byte frame (got %d)", w->byteGraphsShown);
        // back to a classic 8 byte id
        w->ui->listFrameID->setCurrentRow(0);
        pump(100);
        CHECK(w->byteGraphsShown == 8, "8 byte plots shown for an 8 byte frame (got %d)", w->byteGraphsShown);
        QMetaObject::invokeMethod(w, "mouseDoubleClick");
        pump(50);
        w->close();
        delete w;
    }

    SECTION("FlowViewWindow");
    {
        FlowViewWindow *w = new FlowViewWindow(list);
        w->show();
        pump(200);
        selectAllRows(w, "listFrameID", 100);
        CHECK(w->ui->graphView->graphCount() == 64, "64 byte graphs for the 64 byte id (got %d)", w->ui->graphView->graphCount());
        // step through a few frames of the last (64 byte) id
        for (int i = 0; i < 5; i++) { QMetaObject::invokeMethod(w, "btnFwdOneClick"); pump(30); }
        QMetaObject::invokeMethod(w, "btnPlayClick"); pump(400);
        QMetaObject::invokeMethod(w, "btnStopClick"); pump(50);
        // set a trigger bit on byte 40 then play; must not crash
        QMetaObject::invokeMethod(w, "gotCellClick", Q_ARG(int, 40 * 8 + 3)); pump(20);
        QMetaObject::invokeMethod(w, "btnPlayClick"); pump(300);
        QMetaObject::invokeMethod(w, "btnStopClick"); pump(50);
        // live-mode incremental path: append more frames while window is open
        w->ui->cbLiveMode->setChecked(true);
        QVector<CANFrame> more = makeFrames(5, 5000000);
        for (const CANFrame &f : more) model->addFrame(f, false);
        model->sendRefresh();
        emit mw->framesUpdated(more.count());
        pump(300);
        // clear + re-add path (dangling graph references)
        emit mw->framesUpdated(-1);
        pump(100);
        emit mw->framesUpdated(more.count());
        pump(100);
        w->close();
        delete w;
    }

    SECTION("SnifferWindow");
    {
        SnifferWindow *w = new SnifferWindow();
        w->show();
        pump(200);
        w->ui->cbViewBits->setChecked(true); // bit-grid delegate paints every data column
        for (int round = 0; round < 6; round++)
        {
            QVector<CANFrame> batch = makeFrames(1, 9000000 + round * 100000);
            w->mModel.update(nullptr, batch);
            pump(250);
        }
        CHECK(w->mModel.columnCount() == 3 + 64 + 1, "sniffer grew to 64 data columns (columnCount=%d)", w->mModel.columnCount());
        QMetaObject::invokeMethod(&w->mModel, "notch");
        pump(250);
        QMetaObject::invokeMethod(&w->mModel, "unNotch");
        pump(250);
        w->close();
        pump(50);
        CHECK(w->mModel.columnCount() == 3 + 8 + 1, "sniffer resets to 8 data columns on close (columnCount=%d)", w->mModel.columnCount());
        delete w;
    }

    SECTION("FileComparatorWindow");
    {
        FileComparatorWindow *w = new FileComparatorWindow();
        w->show();
        pump(100);
        w->interestedFrames = makeFrames(20, 1000000);
        w->referenceFrames = makeFrames(20, 2000000);
        // make the reference side differ: extra id and a shorter version of the 64 byte id
        w->referenceFrames.append(mkFrame(0x555, seq(24, 1), 3000000));
        w->referenceFrames.append(mkFrame(0x170, seq(12, 9), 3000100));
        w->interestedFilename = "fd_interested";
        w->calculateDetails();
        pump(200);
        CHECK(w->ui->treeDetails->topLevelItemCount() == 3, "comparison tree populated (%d top level items)", w->ui->treeDetails->topLevelItemCount());
        w->ui->ckUniqueToInterested->setChecked(true);
        w->calculateDetails();
        pump(200);
        w->referenceFrames.clear();
        w->calculateDetails();
        pump(200);
        w->close();
        delete w;
    }

    SECTION("ISO-TP handler with CAN-FD framing");
    {
        ISOTP_HANDLER handler;
        handler.setProcessAll(true);
        QList<ISOTP_MESSAGE> got;
        QObject::connect(&handler, &ISOTP_HANDLER::newISOMessage, [&got](ISOTP_MESSAGE m) { got.append(m); });

        QVector<CANFrame> v;
        uint64_t t = 100;
        // 1. classic single frame
        v.append(mkFrame(0x7E8, QByteArray::fromHex("0362F19000000000"), t++));
        // 2. CAN-FD single frame escape: 00 <len> data...
        QByteArray sf = QByteArray::fromHex("000A") + seq(10, 0x40) + QByteArray(4, 0);
        v.append(mkFrame(0x7E9, sf, t++));
        // 3. classic multi frame, 20 bytes
        QByteArray m3 = seq(20, 0x60);
        v.append(mkFrame(0x7EA, QByteArray::fromHex("1014") + m3.mid(0, 6), t++));
        v.append(mkFrame(0x7EA, QByteArray::fromHex("21") + m3.mid(6, 7), t++));
        v.append(mkFrame(0x7EA, QByteArray::fromHex("22") + m3.mid(13, 7), t++));
        // 4. CAN-FD multi frame with 12 bit length (100 bytes): 64 byte first frame, 48 byte consecutive frame
        QByteArray m4 = seq(100, 0x80);
        v.append(mkFrame(0x7EB, QByteArray::fromHex("1064") + m4.mid(0, 62), t++));
        v.append(mkFrame(0x7EB, QByteArray::fromHex("21") + m4.mid(62, 38) + QByteArray(9, 0), t++));
        // 5. CAN-FD multi frame with 32 bit length escape (256 bytes)
        QByteArray m5 = seq(256, 0xA0);
        v.append(mkFrame(0x7EC, QByteArray::fromHex("100000000100") + m5.mid(0, 58), t++));
        int pos = 58, sn = 1;
        while (pos < 256)
        {
            int n = qMin(63, 256 - pos);
            QByteArray cf; cf.append(static_cast<char>(0x20 | (sn & 0xF))); cf.append(m5.mid(pos, n));
            if (cf.size() < 64 && n == 63) cf.append(QByteArray(64 - cf.size(), 0));
            v.append(mkFrame(0x7EC, cf, t++));
            pos += n; sn++;
        }
        // 6. junk that must be ignored without crashing
        v.append(mkFrame(0x7ED, QByteArray(), t++));                       // empty payload
        v.append(mkFrame(0x7ED, QByteArray::fromHex("10"), t++));           // truncated first frame
        v.append(mkFrame(0x7ED, QByteArray::fromHex("003F") + seq(10, 1), t++)); // FD escape claiming more than present
        v.append(mkFrame(0x7ED, QByteArray::fromHex("3000"), t++));         // flow control missing separation time

        handler.rapidFrames(nullptr, v);
        pump(50);

        CHECK(got.count() == 5, "decoded 5 ISO-TP messages (got %d)", got.count());
        auto check = [&](int idx, uint32_t id, const QByteArray &expect)
        {
            bool ok = idx < got.count() && got[idx].frameId() == id && got[idx].payload() == expect;
            CHECK(ok, "message %d id 0x%X len %d decoded correctly%s", idx, id, expect.size(),
                  ok ? "" : (idx < got.count() ? QString(" (got id 0x%1 len %2)").arg(got[idx].frameId(), 0, 16).arg(got[idx].payload().size()).toUtf8().constData() : " (missing)"));
        };
        check(0, 0x7E8, QByteArray::fromHex("62F190"));
        check(1, 0x7E9, seq(10, 0x40));
        check(2, 0x7EA, m3);
        check(3, 0x7EB, m4);
        check(4, 0x7EC, m5);
    }

    SECTION("Native CSV round trip with CAN-FD frames");
    {
        QString path = QCoreApplication::applicationDirPath() + "/fd_roundtrip.csv";
        QVector<CANFrame> out = makeFrames(3, 1000000);
        CHECK(FrameFileIO::saveNativeCSVFile(path, &out), "saved native CSV");
        CHECK(FrameFileIO::isNativeCSVFile(path), "file recognised as native CSV");
        QVector<CANFrame> in;
        CHECK(FrameFileIO::loadNativeCSVFile(path, &in), "loaded native CSV");
        bool same = in.count() == out.count();
        for (int i = 0; same && i < in.count(); i++)
            same = in[i].frameId() == out[i].frameId() && in[i].payload() == out[i].payload();
        CHECK(same, "all %d frames (up to 64 bytes) survived the round trip (loaded %d)", out.count(), in.count());
        QVector<CANFrame> auto_;
        CHECK(FrameFileIO::autoDetectLoadFile(path, &auto_) && auto_.count() == out.count(), "auto detect load works (%d frames)", auto_.count());
    }

    SECTION("GraphingWindow with signals beyond bit 64");
    {
        GraphingWindow *g = new GraphingWindow(list);
        g->show();
        pump(200);
        GraphParams gp;
        gp.ID = 0x170; gp.startBit = 496; gp.numBits = 16; gp.intelFormat = true; gp.graphName = "fd tail";
        g->createGraph(gp);
        pump(150);
        GraphParams gp2;
        gp2.ID = 0x18F00400u; gp2.startBit = 200; gp2.numBits = 32; gp2.intelFormat = false; gp2.isSigned = true; gp2.graphName = "fd big endian";
        g->createGraph(gp2);
        pump(150);
        QVector<CANFrame> more = makeFrames(5, 7000000);
        for (const CANFrame &f : more) model->addFrame(f, false);
        model->sendRefresh();
        emit mw->framesUpdated(more.count());
        pump(300);
        CHECK(g->ui->graphingView->graphCount() == 2, "two graphs present (got %d)", g->ui->graphingView->graphCount());
        g->close();
        delete g;
    }

    SECTION("RangeStateWindow recalc over 64 byte frames");
    {
        RangeStateWindow *r = new RangeStateWindow(list);
        r->show();
        pump(200);
        r->ui->spinMaxSigSize->setValue(16);
        r->ui->spinMinSigSize->setValue(8);
        r->ui->spinGranularity->setValue(8);
        QMetaObject::invokeMethod(r, "recalcButton");
        pump(200);
        fprintf(stderr, "  range candidates found: %d\n", r->ui->listCandidates->count());
        if (r->ui->listCandidates->count() > 0) { r->ui->listCandidates->setCurrentRow(r->ui->listCandidates->count() - 1); pump(100); }
        r->close();
        delete r;
    }

    SECTION("Other windows: open, refresh, close");
    {
        QList<QDialog *> wins;
        wins << new DiscreteStateWindow(list) << new FuzzingWindow(list)
             << new TemporalGraphWindow(list) << new BisectWindow(list)
             << new FramePlaybackWindow(list) << new SignalViewerWindow(list)
             << new ISOTP_InterpreterWindow(list) << new CANBridgeWindow(list);
        for (QDialog *w : wins)
        {
            fprintf(stderr, "  -- %s\n", w->metaObject()->className()); fflush(stderr);
            w->show();
            pump(200);
            emit mw->framesUpdated(-2);
            pump(200);
            selectAllRows(w, "listFrameID", 50);
            if (QString(w->metaObject()->className()) == "FuzzingWindow")
            {
                QMetaObject::invokeMethod(w, "changedNumDataBytes", Q_ARG(int, 64));
                pump(100);
            }
            w->close();
            pump(50);
            delete w;
        }
    }

    SECTION("Multiplexed overwrite decoding");
    {
        // Message 0x321: MuxSel (byte 0) selects TempA (mux 0) or SpeedB (mux 1) in byte 1; Always is byte 2.
        QString dbcPath = QCoreApplication::applicationDirPath() + "/fd_mux_test.dbc";
        QFile dbcFile(dbcPath);
        dbcFile.open(QIODevice::WriteOnly | QIODevice::Truncate);
        dbcFile.write("VERSION \"\"\n\nNS_ :\n\nBS_:\n\nBU_: ECU\n\n"
                      "BO_ 801 MuxMsg: 8 ECU\n"
                      " SG_ MuxSel M : 0|8@1+ (1,0) [0|255] \"\" Vector__XXX\n"
                      " SG_ TempA m0 : 8|8@1+ (1,0) [0|255] \"C\" Vector__XXX\n"
                      " SG_ SpeedB m1 : 8|8@1+ (1,0) [0|255] \"kph\" Vector__XXX\n"
                      " SG_ Always : 16|8@1+ (1,0) [0|255] \"\" Vector__XXX\n");
        dbcFile.close();
        DBCHandler *dbc = DBCHandler::getReference();
        dbc->removeAllFiles();
        dbc->loadDBCFile(dbcPath);
        CHECK(dbc->findMessage(801) != nullptr, "test DBC loaded (message 0x321 found)");

        QSettings().setValue("Main/MaximumFrames", 300000); // keep the model's preallocation small for ASan

        auto muxFrame = [](int bus, int mux, int value, uint64_t micros)
        {
            QByteArray p(8, 0);
            p[0] = static_cast<char>(mux);
            p[1] = static_cast<char>(value);
            p[2] = 7;
            CANFrame f = mkFrame(0x321, p, micros);
            f.bus = bus;
            return f;
        };
        // Decoded text of the Data column for the row with this ID and bus
        auto rowText = [](CANFrameModel &m, uint32_t id, int bus) -> QString
        {
            const QVector<CANFrame> *rows = m.getFilteredListReference();
            for (int i = 0; i < rows->count(); i++)
                if (rows->at(i).frameId() == id && rows->at(i).bus == bus)
                    return m.data(m.index(i, static_cast<int>(Column::Data)), Qt::DisplayRole).toString();
            return QString("<no row>");
        };
        auto lineWith = [](const QString &text, const QString &prefix) -> QString
        {
            for (const QString &l : text.split('\n')) if (l.trimmed().startsWith(prefix)) return l.trimmed();
            return QString();
        };
        auto countOf = [](const QString &text, const QString &needle) { return text.count(needle); };

        CANFrameModel m;
        m.setOverwriteMode(true);
        m.setInterpretMode(true);

        // (a) section 0 arrives first, section 1 is the newest frame
        m.addFrame(muxFrame(0, 0, 42, 1000), false);
        m.addFrame(muxFrame(0, 1, 77, 2000), false);
        m.sendRefresh();
        QString t = rowText(m, 0x321, 0);
        fprintf(stderr, "  (a) text:\n%s\n", t.toUtf8().constData());
        CHECK(!t.contains("kphTempA") && !t.contains("kphSpeedB") && !t.contains("CSpeedB"), "(a) every signal is on its own line");
        CHECK(countOf(t, "SpeedB:") == 1, "(a) newest section SpeedB printed exactly once (got %d)", countOf(t, "SpeedB:"));
        CHECK(lineWith(t, "SpeedB:").startsWith("SpeedB: 77") && !lineWith(t, "SpeedB:").contains("ms old"), "(a) SpeedB: 77 has no age marker (got '%s')", lineWith(t, "SpeedB:").toUtf8().constData());
        CHECK(lineWith(t, "TempA:").startsWith("TempA: 42") && lineWith(t, "TempA:").contains("ms old]"), "(a) older section TempA: 42 shown with an age marker (got '%s')", lineWith(t, "TempA:").toUtf8().constData());
        CHECK(lineWith(t, "TempA:").contains("1.0 ms old]"), "(a) TempA age is 1.0 ms (got '%s')", lineWith(t, "TempA:").toUtf8().constData());
        CHECK(countOf(t, "Always:") == 1, "(a) non-multiplexed Always printed once (got %d)", countOf(t, "Always:"));

        // (b) a newer section 0 frame replaces the old one, then section 1 again
        m.addFrame(muxFrame(0, 0, 43, 3000), false);
        m.addFrame(muxFrame(0, 1, 78, 4000), false);
        m.sendRefresh();
        t = rowText(m, 0x321, 0);
        CHECK(lineWith(t, "TempA:").startsWith("TempA: 43"), "(b) TempA shows the newer section frame (got '%s')", lineWith(t, "TempA:").toUtf8().constData());
        CHECK(lineWith(t, "SpeedB:").startsWith("SpeedB: 78"), "(b) SpeedB shows 78 (got '%s')", lineWith(t, "SpeedB:").toUtf8().constData());

        // (b2) when the newest frame is section 0, the old section 1 value is shown with its age
        m.addFrame(muxFrame(0, 0, 44, 6000), false);
        m.sendRefresh();
        t = rowText(m, 0x321, 0);
        CHECK(countOf(t, "TempA:") == 1 && !lineWith(t, "TempA:").contains("ms old"), "(b2) newest section TempA printed once without age (got %d)", countOf(t, "TempA:"));
        CHECK(lineWith(t, "SpeedB:").startsWith("SpeedB: 78") && lineWith(t, "SpeedB:").contains("2.0 ms old]"), "(b2) SpeedB: 78 kept from its own frame, 2.0 ms older (got '%s')", lineWith(t, "SpeedB:").toUtf8().constData());

        // (c) same ID on bus 1 with only section 1 must not inherit bus 0's TempA
        m.addFrame(muxFrame(1, 1, 99, 7000), false);
        m.sendRefresh();
        QString t1 = rowText(m, 0x321, 1);
        CHECK(lineWith(t1, "SpeedB:").startsWith("SpeedB: 99"), "(c) bus 1 shows its own SpeedB (got '%s')", lineWith(t1, "SpeedB:").toUtf8().constData());
        CHECK(!t1.contains("TempA:"), "(c) bus 1 has no TempA text at all (got '%s')", t1.simplified().toUtf8().constData());

        // (e) a section that never arrived is omitted rather than shown as 0
        CANFrameModel fresh;
        fresh.setOverwriteMode(true);
        fresh.setInterpretMode(true);
        fresh.addFrame(muxFrame(0, 1, 55, 1000), false);
        fresh.sendRefresh();
        QString tf = rowText(fresh, 0x321, 0);
        CHECK(!tf.contains("TempA:"), "(e) never-received section TempA is omitted (got '%s')", tf.simplified().toUtf8().constData());

        // (f) an RTR frame with the same ID must not replace a cached section
        CANFrame rtr = mkFrame(0x321, QByteArray(), 9000);
        rtr.setFrameType(QCanBusFrame::RemoteRequestFrame);
        m.addFrame(muxFrame(0, 1, 80, 8000), false);
        m.addFrame(rtr, false);
        m.addFrame(muxFrame(0, 0, 45, 10000), false); // a later section 0 frame; section 1 must still come from the t=8000 frame
        m.sendRefresh();
        t = rowText(m, 0x321, 0);
        CHECK(lineWith(t, "SpeedB:").startsWith("SpeedB: 80") && lineWith(t, "SpeedB:").contains("2.0 ms old]"), "(f) RTR frame did not clobber SpeedB (got '%s')", lineWith(t, "SpeedB:").toUtf8().constData());

        // (d) frames received while Interpret was off are decoded per section once it is switched on
        CANFrameModel late;
        late.setOverwriteMode(true);
        late.addFrame(muxFrame(0, 0, 11, 1000), false);
        late.addFrame(muxFrame(0, 1, 22, 2000), false);
        late.sendRefresh();
        late.setInterpretMode(true);
        QString tl = rowText(late, 0x321, 0);
        CHECK(lineWith(tl, "TempA:").startsWith("TempA: 11") && lineWith(tl, "SpeedB:").startsWith("SpeedB: 22"), "(d) sections decoded after enabling Interpret (TempA '%s', SpeedB '%s')", lineWith(tl, "TempA:").toUtf8().constData(), lineWith(tl, "SpeedB:").toUtf8().constData());

        // (d2) DBC reload: the cache is invalidated and rebuilt from history, and values stay attached to their own sections
        dbc->removeAllFiles();
        dbc->loadDBCFile(dbcPath);
        late.invalidateMuxSections();
        late.sendRefresh();
        tl = rowText(late, 0x321, 0);
        CHECK(lineWith(tl, "TempA:").startsWith("TempA: 11") && lineWith(tl, "SpeedB:").startsWith("SpeedB: 22"), "(d2) sections intact after DBC reload (TempA '%s', SpeedB '%s')", lineWith(tl, "TempA:").toUtf8().constData(), lineWith(tl, "SpeedB:").toUtf8().constData());

        // (d3) loading a file with both modes already on: same call order as MainWindow
        CANFrameModel loaded;
        loaded.setOverwriteMode(true);
        loaded.setInterpretMode(true);
        loaded.clearFrames();
        loaded.insertFrames({muxFrame(0, 0, 42, 1000), muxFrame(0, 1, 77, 2000)});
        loaded.recalcOverwrite();
        QString tn = rowText(loaded, 0x321, 0);
        CHECK(lineWith(tn, "TempA:").startsWith("TempA: 42") && lineWith(tn, "TempA:").contains("1.0 ms old]"), "(d3) older section shown after file load (got '%s')", lineWith(tn, "TempA:").toUtf8().constData());

        // (d4) Normalize Frame Timing must not change the age of an older section
        CANFrameModel norm;
        norm.setOverwriteMode(true);
        norm.setInterpretMode(true);
        norm.addFrame(muxFrame(0, 0, 42, 5001000), false);
        norm.addFrame(muxFrame(0, 1, 77, 5002000), false);
        norm.sendRefresh();
        norm.normalizeTiming();
        tn = rowText(norm, 0x321, 0);
        CHECK(lineWith(tn, "TempA:").contains("1.0 ms old]"), "(d4) age unchanged after normalize (got '%s')", lineWith(tn, "TempA:").toUtf8().constData());

        // (g) 200k frames of history: enabling Interpret (rebuild) and toggling an unrelated filter must both stay quick
        CANFrameModel big;
        big.setOverwriteMode(true);
        for (int i = 0; i < 200000; i++)
        {
            big.addFrame(muxFrame(0, i % 8, i & 0xFF, 10000 + i), false);
            if ((i % 4) == 0) big.addFrame(mkFrame(0x700 + (i % 16), seq(8, i), 10000 + i), false);
        }
        QElapsedTimer timer;
        timer.start();
        big.setInterpretMode(true);
        qint64 rebuildMs = timer.elapsed();
        timer.restart();
        big.setFilterState(0x700, false);
        qint64 toggleMs = timer.elapsed();
        fprintf(stderr, "  (g) enable Interpret over 250k frames: %lld ms, unrelated filter toggle: %lld ms\n", (long long)rebuildMs, (long long)toggleMs);
        CHECK(rebuildMs < 10000, "(g) enabling Interpret over 250k frames took %lld ms (< 10000)", (long long)rebuildMs);
        CHECK(toggleMs < 2000, "(g) filter toggle took %lld ms (< 2000)", (long long)toggleMs);

        dbc->removeAllFiles(); // the DBC handler is a process-wide singleton, leave it clean
        QFile::remove(dbcPath);
    }

    SECTION("Extended multiplexing: editor, save and reload");
    {
        QString dir = QCoreApplication::applicationDirPath();
        QString srcPath = dir + "/fd_extmux_src.dbc";
        QString savedPath = dir + "/fd_extmux_saved.dbc";
        QString orphanPath = dir + "/fd_extmux_orphan.dbc";
        QFile src(srcPath);
        src.open(QIODevice::WriteOnly | QIODevice::Truncate);
        src.write("VERSION \"\"\n\nNS_ :\n\nBS_:\n\nBU_: ECU\n\n"
                  "BO_ 1024 ExtMsg: 8 ECU\n"
                  " SG_ Sel M : 0|8@1+ (1,0) [0|255] \"\" Vector__XXX\n"
                  " SG_ A m0 : 8|8@1+ (1,0) [0|255] \"\" Vector__XXX\n"
                  " SG_ B m1 : 8|8@1+ (1,0) [0|255] \"\" Vector__XXX\n"
                  " SG_ Plain : 16|8@1+ (1,0) [0|255] \"\" Vector__XXX\n");
        src.close();
        auto slurp = [](const QString &path) { QFile f(path); f.open(QIODevice::ReadOnly); return QString::fromUtf8(f.readAll()); };

        DBCHandler *dbc = DBCHandler::getReference();
        dbc->removeAllFiles();
        DBCFile *file = dbc->loadDBCFile(srcPath);
        DBC_MESSAGE *msg = dbc->findMessage(1024);
        CHECK(file != nullptr && msg != nullptr, "source DBC with message 0x400 loaded");
        DBC_SIGNAL *sel = msg->sigHandler->findSignalByName("Sel");
        DBC_SIGNAL *plain = msg->sigHandler->findSignalByName("Plain");
        DBC_SIGNAL *sigB = msg->sigHandler->findSignalByName("B");

        // The user's steps: pick a plain signal, choose "Extended", pick its parent, type the values
        DBCSignalEditor *ed = new DBCSignalEditor();
        ed->setFileIdx(0);
        ed->setMessageRef(msg);
        ed->setSignalRef(plain);
        ed->refreshView();
        ed->ui->rbExtended->setChecked(true);
        pump(50);
        CHECK(plain->isMultiplexed && plain->isMultiplexor, "choosing Extended marks the signal multiplexed and a multiplexor");
        CHECK(plain->multiplexParent == sel, "choosing Extended gives the signal the message's multiplexor as its parent");
        ed->ui->cbMultiplexParent->setCurrentText("Sel");
        emit ed->ui->cbMultiplexParent->textActivated("Sel");
        ed->ui->txtMultiplexValues->setText("1;3-5");
        emit ed->ui->txtMultiplexValues->editingFinished();
        CHECK(plain->multiplexParent == sel && sel->multiplexedChildren.count(plain) == 1, "parent set once (children entries: %d)", (int)sel->multiplexedChildren.count(plain));
        CHECK(plain->multiplexDbcString(DBC_SIGNAL::MuxStringFormat_UI) == "1;3-5", "values stored (got '%s')", plain->multiplexDbcString(DBC_SIGNAL::MuxStringFormat_UI).toUtf8().constData());

        // existing file on disk must survive a failed attempt and be replaced by a complete one on success
        QFile::remove(savedPath);
        QFile keep(savedPath); keep.open(QIODevice::WriteOnly); keep.write("previous contents"); keep.close();
        CHECK(file->saveFile(savedPath), "saving the DBC with extended multiplexing succeeds");
        QString saved = slurp(savedPath);
        CHECK(saved.contains("BO_ 1024 ExtMsg"), "saved file is complete, not truncated (%d bytes)", (int)saved.size());
        CHECK(saved.contains("SG_MUL_VAL_ 1024 Plain Sel 1-1, 3-5;"), "ranges written in DBC syntax, comma separated");

        // reload what we just wrote and check the relationships survived
        dbc->removeAllFiles();
        DBCFile *again = dbc->loadDBCFile(savedPath);
        CHECK(again != nullptr, "saved DBC loads again");
        DBC_MESSAGE *msg2 = dbc->findMessage(1024);
        DBC_SIGNAL *sel2 = msg2 ? msg2->sigHandler->findSignalByName("Sel") : nullptr;
        DBC_SIGNAL *plain2 = msg2 ? msg2->sigHandler->findSignalByName("Plain") : nullptr;
        DBC_SIGNAL *a2 = msg2 ? msg2->sigHandler->findSignalByName("A") : nullptr;
        DBC_SIGNAL *b2 = msg2 ? msg2->sigHandler->findSignalByName("B") : nullptr;
        CHECK(plain2 && plain2->isMultiplexed && plain2->multiplexParent == sel2, "reloaded Plain is multiplexed under Sel");
        CHECK(plain2 && plain2->isValueMatchingMultiplex(1) && plain2->isValueMatchingMultiplex(3) && plain2->isValueMatchingMultiplex(5) && !plain2->isValueMatchingMultiplex(2) && !plain2->isValueMatchingMultiplex(6), "reloaded Plain matches 1 and 3-5 only");
        CHECK(a2 && a2->isMultiplexed && a2->isValueMatchingMultiplex(0) && b2 && b2->isMultiplexed && b2->isValueMatchingMultiplex(1), "A (mux 0) and B (mux 1) unchanged");
        if (plain2 && sel2)
        {
            QByteArray pl(8, 0); pl[0] = 4; pl[2] = 9;
            CANFrame f = mkFrame(0x400, pl, 1000);
            CHECK(plain2->isSignalInMessage(f) && !a2->isSignalInMessage(f), "decoding picks Plain (mux 4) and not A for a mux 4 frame");
        }

        // a signal flagged multiplexed with no parent and no values (all the editor used to require) must not crash anything
        if (a2 && msg2)
        {
            QString err;
            a2->multiplexParent = nullptr;
            a2->parseDbcMultiplexUiString("", err);
            a2->isMultiplexed = true;
            QByteArray pl(8, 0);
            CANFrame f = mkFrame(0x400, pl, 2000);
            CHECK(!a2->isSignalInMessage(f), "multiplexed signal without a parent is simply 'not in the message'");
            QFile::remove(orphanPath);
            CHECK(again->saveFile(orphanPath), "saving with a parentless multiplexed signal succeeds");
            QString orphan = slurp(orphanPath);
            CHECK(orphan.contains("BO_ 1024 ExtMsg") && !orphan.contains("SG_MUL_VAL_ 1024 A "), "orphan saved without a bogus SG_MUL_VAL_ line");
            dbc->removeAllFiles();
            CHECK(dbc->loadDBCFile(orphanPath) != nullptr && dbc->findMessage(1024) != nullptr, "file saved with a parentless multiplexed signal still loads");
        }

        // parent loops must be refused (a loop recurses forever when decoding)
        dbc->removeAllFiles();
        dbc->loadDBCFile(srcPath);
        DBC_MESSAGE *msg3 = dbc->findMessage(1024);
        DBC_SIGNAL *sel3 = msg3->sigHandler->findSignalByName("Sel");
        DBC_SIGNAL *b3 = msg3->sigHandler->findSignalByName("B");
        DBC_SIGNAL *plain3 = msg3->sigHandler->findSignalByName("Plain");
        DBCSignalEditor *ed3 = new DBCSignalEditor();
        ed3->setFileIdx(0);
        ed3->setMessageRef(msg3);
        ed3->setSignalRef(b3);
        ed3->refreshView();
        ed3->ui->rbExtended->setChecked(true);              // B is now a multiplexor under Sel
        ed3->setSignalRef(plain3);
        ed3->refreshView();
        ed3->ui->rbExtended->setChecked(true);              // Plain extended too
        ed3->ui->cbMultiplexParent->setCurrentText("B");
        emit ed3->ui->cbMultiplexParent->textActivated("B"); // chain Sel -> B -> Plain
        CHECK(plain3->multiplexParent == b3, "Plain can be placed under extended signal B");
        ed3->setSignalRef(b3);
        ed3->refreshView();
        ed3->ui->cbMultiplexParent->clear();
        ed3->ui->cbMultiplexParent->addItem("Plain");
        emit ed3->ui->cbMultiplexParent->textActivated("Plain"); // would make B -> Plain -> B
        CHECK(b3->multiplexParent == sel3, "making B a child of its own descendant is refused");
        delete ed3;
        delete ed;
        dbc->removeAllFiles();
        QFile::remove(srcPath); QFile::remove(savedPath); QFile::remove(orphanPath);
    }

    SECTION("DONE");
    fprintf(stderr, "%d check(s) failed\n", failures);
    mw->close();
    delete mw;
    return failures;
}
