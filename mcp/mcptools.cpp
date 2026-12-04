#include "mcptools.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStringList>
#include <algorithm>

#include "canframemodel.h"
#include "config.h"
#include "connections/canconmanager.h"
#include "connections/canconnection.h"
#include "dbc/dbchandler.h"
#include "mcpdispatcher.h"
#include "mcpframetap.h"
#include "mcphost.h"
#include "mcptransmit.h"
#include "lognotes.h"

namespace {

constexpr int DefaultFrameLimit = 100;
constexpr int MaxFrameLimit = 2000;
constexpr int DefaultSummaryLimit = 300;

QString connTypeName(CANCon::type t)
{
    switch (t)
    {
    case CANCon::GVRET_SERIAL: return "GVRET";
    case CANCon::KVASER: return "Kvaser";
    case CANCon::SERIALBUS: return "QtSerialBus";
    case CANCon::REMOTE: return "Remote";
    case CANCon::KAYAK: return "Kayak";
    case CANCon::MQTT: return "MQTT";
    case CANCon::LAWICEL: return "LAWICEL";
    case CANCon::CANSERVER: return "CANserver";
    case CANCon::CANLOGSERVER: return "CANlogserver";
    case CANCon::PICOFLEXRAY: return "PiFlex";
    default: return "None";
    }
}

QString frameTime(const CommFrame &f)
{
    return QString::number(McpFrameTap::frameUs(f) / 1000000.0, 'f', 6);
}

QString dbcName(const CommFrame &f)
{
    DBCHandler *dbc = DBCHandler::getReference();
    if (!dbc || dbc->getFileCount() == 0) return QString();
    DBC_MESSAGE *msg = dbc->findMessage(f);
    return msg ? msg->name : QString();
}

//Builds the filter for the optional "bus" and "ids" arguments. Returns false (with *error set)
//if an ID does not parse.
bool makeFilter(const QJsonObject &args, std::function<bool(const CommFrame &)> *filter, QString *error)
{
    const bool hasBus = args.contains("bus");
    const int bus = args.value("bus").toInt();
    QSet<quint32> ids;
    for (const QJsonValue &v : args.value("ids").toArray())
    {
        quint32 id;
        if (!McpFrameTap::parseId(v, &id))
        {
            const QByteArray asJson = QJsonDocument(QJsonArray{v}).toJson(QJsonDocument::Compact);
            *error = "Could not read ID " + QString::fromUtf8(asJson.mid(1, asJson.size() - 2))
                     + ". Use a number or a hex string like \"0x7E8\".";
            return false;
        }
        ids.insert(id);
    }
    if (!hasBus && ids.isEmpty())
    {
        *filter = nullptr;
        return true;
    }
    *filter = [hasBus, bus, ids](const CommFrame &f) {
        if (hasBus && f.getBus() != bus) return false;
        if (!ids.isEmpty() && !ids.contains(f.frameId())) return false;
        return true;
    };
    return true;
}

QJsonObject busAndIdsProps()
{
    return QJsonObject{
        {"bus", QJsonObject{{"type", "integer"}, {"minimum", 0},
                            {"description", "Only this bus number (as shown in SavvyCAN, starting at 0)."}}},
        {"ids", QJsonObject{{"type", "array"}, {"items", QJsonObject{{"type", QJsonArray{"integer", "string"}}}},
                            {"description", "Only these frame IDs. Numbers, or hex strings such as \"0x7E8\"."}}}
    };
}

// ---------------------------------------------------------------- get_status

McpToolResult getStatus(McpDispatcher *dispatcher, McpFrameTap *tap, CommFrameModel *model, McpHost *host,
                        McpTransmitter *tx)
{
    QJsonArray conns;
    CANConManager *mgr = CANConManager::getInstance();
    int busBase = 0;
    for (CANConnection *c : mgr->getConnections())
    {
        QJsonArray buses;
        for (int b = 0; b < c->getNumBuses(); b++)
        {
            CANBus bus;
            QJsonObject jb{{"bus", busBase + b}};
            if (c->getBusSettings(b, bus))
            {
                jb.insert("active", bus.isActive());
                jb.insert("speed", bus.getSpeed());
                jb.insert("listen_only", bus.isListenOnly());
                if (bus.isCanFD())
                {
                    jb.insert("can_fd", true);
                    jb.insert("data_rate", bus.getDataRate());
                }
            }
            buses.append(jb);
        }
        QJsonObject jc{
            {"type", connTypeName(c->getType())},
            {"driver", c->getDriver()},
            {"port", c->getPort()},
            {"connected", c->getStatus() == CANCon::CONNECTED},
            {"buses", buses}
        };
        if (!c->getName().isEmpty()) jc.insert("name", c->getName());
        conns.append(jc);
        busBase += c->getNumBuses();
    }

    QJsonArray dbcFiles;
    DBCHandler *dbc = DBCHandler::getReference();
    for (int i = 0; dbc && i < dbc->getFileCount(); i++)
    {
        DBCFile *f = dbc->getFileByIdx(i);
        if (!f) continue;
        dbcFiles.append(QJsonObject{
            {"file", f->getFilename()},
            {"bus", f->getAssocBus()},  //-1 = all buses
            {"messages", f->messageHandler ? f->messageHandler->getCount() : 0}
        });
    }

    QJsonObject mainWindow{
        {"frames_captured", model->totalFrameCount()},
        {"frames_shown", model->rowCount()},
        {"interpret_frames", model->getInterpretMode()},
        {"overwrite_mode", model->getOverwriteMode()}
    };
    int hiddenIds = 0, hiddenBuses = 0;
    for (bool on : *model->getFiltersReference()) if (!on) hiddenIds++;
    for (bool on : *model->getBusFiltersReference()) if (!on) hiddenBuses++;
    mainWindow.insert("ids", model->getFiltersReference()->size());
    if (hiddenIds) mainWindow.insert("ids_hidden_by_filters", hiddenIds);
    if (hiddenBuses) mainWindow.insert("buses_hidden_by_filters", hiddenBuses);
    if (host)
    {
        mainWindow.insert("capturing", host->mcpCaptureRunning());
        const QString file = host->mcpLoadedFileName();
        if (!file.isEmpty()) mainWindow.insert("file", file);
        mainWindow.insert("unsaved_frames", host->mcpUnsavedFrames());
        mainWindow.insert("markers", host->mcpLogNotes().markers.size());
    }

    QJsonObject status{
        {"savvycan_version", VERSION},
        {"agent_access", dispatcher->controlAllowed() ? "control" : "read-only"},
        {"connections", conns},
        {"main_window", mainWindow},
        {"live", QJsonObject{
             {"frames_per_sec", qRound(tap->framesPerSecond())},
             {"frames_since_start", (qint64)tap->totalFrames()},
             {"distinct_ids", tap->idStats().size()},
             {"next_since_seq", (qint64)tap->nextSeq()}
         }},
        {"dbc_files", dbcFiles}
    };
    if (tx)
    {
        QJsonObject transmit{{"allowed", dispatcher->transmitAllowed()}};
        if (dispatcher->transmitAllowed())
        {
            transmit.insert("buses", McpTransmitter::busesText(tx->allBuses(), tx->buses()));
            transmit.insert("max_frames_per_sec", tx->maxPerSecond());
            transmit.insert("user_confirms_each", tx->confirm());
            transmit.insert("frames_sent", (qint64)tx->framesSent());
            QJsonArray periodic;
            for (const McpTransmitter::Periodic &p : tx->periodic())
            {
                QJsonObject jp{{"id", p.id}, {"frame", McpFrameTap::formatFrame(p.frame)}, {"interval_ms", p.intervalMs},
                               {"sent", (qint64)p.sent}};
                if (p.count) jp.insert("count", p.count);
                if (p.skipped)
                {
                    jp.insert("skipped", (qint64)p.skipped);
                    jp.insert("last_skip_reason", p.lastSkip);
                }
                periodic.append(jp);
            }
            transmit.insert("periodic", periodic);
        }
        status.insert("agent_transmit", transmit);
    }
    return McpToolResult::ok(QString::fromUtf8(QJsonDocument(status).toJson(QJsonDocument::Compact)));
}

// ---------------------------------------------------------------- get_id_summary

McpToolResult getIdSummary(McpFrameTap *tap, CommFrameModel *model, const QJsonObject &args)
{
    const QString source = args.value("source").toString("live");
    const QString sort = args.value("sort").toString("id");
    const int limit = args.value("limit").toInt(DefaultSummaryLimit);
    const bool changingOnly = args.value("changing_only").toBool(false);

    std::function<bool(const CommFrame &)> filter;
    QString err;
    if (!makeFilter(args, &filter, &err)) return McpToolResult::error(err);

    QHash<quint64, McpFrameTap::IdStats> captureStats;
    const QHash<quint64, McpFrameTap::IdStats> *stats = nullptr;
    const bool live = source == "live";
    quint64 frameCount = 0;
    if (live)
    {
        stats = &tap->idStats();
        for (const auto &st : *stats) frameCount += st.count;
    }
    else
    {
        const QVector<CommFrame> *frames = model->getListReference();
        for (const CommFrame &f : *frames)
            McpFrameTap::updateStats(captureStats[McpFrameTap::statsKey(f)], f, 0);
        frameCount = frames->size();
        stats = &captureStats;
    }

    QVector<const McpFrameTap::IdStats *> rows;
    for (const auto &st : *stats)
    {
        if (filter && !filter(st.last)) continue;
        if (changingOnly && st.changedMask == 0) continue;
        rows.append(&st);
    }

    std::sort(rows.begin(), rows.end(), [&sort](const McpFrameTap::IdStats *a, const McpFrameTap::IdStats *b) {
        if (sort == "count" && a->count != b->count) return a->count > b->count;
        if (sort == "recent" && a->lastHostMs != b->lastHostMs) return a->lastHostMs > b->lastHostMs;
        if (a->last.getBus() != b->last.getBus()) return a->last.getBus() < b->last.getBus();
        return a->last.frameId() < b->last.frameId();
    });

    const qint64 now = tap->hostMs();
    QStringList out;
    out << QString("source=%1 ids=%2 frames=%3%4%5")
               .arg(source).arg(rows.size()).arg(frameCount)
               .arg(live ? QString(" fps=%1").arg(qRound(tap->framesPerSecond())) : QString())
               .arg(rows.size() > limit ? QString(" (showing first %1)").arg(limit) : QString());
    out << "Each line: bus id [len] n=count period=avg ms between frames"
           + QString(live ? " ago=ms since last seen" : "")
           + " chg=per byte, X if it has changed . if constant  data=last payload  then the DBC message name if known";

    for (int i = 0; i < rows.size() && i < limit; i++)
    {
        const McpFrameTap::IdStats &st = *rows[i];
        const CommFrame &f = st.last;
        const QString len = st.minLen == st.maxLen ? QString::number(st.maxLen)
                                                  : QString("%1-%2").arg(st.minLen).arg(st.maxLen);
        QString line = QString("b%1 %2 [%3] n=%4").arg(f.getBus()).arg(McpFrameTap::formatId(f)).arg(len).arg(st.count);
        if (st.count > 1)
            line += QString(" period=%1").arg((st.lastUs - st.firstUs) / 1000.0 / (st.count - 1), 0, 'f', 1);
        if (live) line += QString(" ago=%1").arg(now - st.lastHostMs);
        if (st.maxLen > 0)
        {
            QString chg;
            for (int b = 0; b < st.maxLen && b < 64; b++) chg += (st.changedMask & (1ull << b)) ? 'X' : '.';
            line += " chg=" + chg;
        }
        line += " data=" + McpFrameTap::formatData(f.payload());
        line += McpFrameTap::formatFlags(f);
        const QString name = dbcName(f);
        if (!name.isEmpty()) line += "  " + name;
        out << line;
    }

    if (rows.isEmpty())
        out << (live ? "No live frames yet. Is a device connected and is traffic on the bus? (get_status)"
                     : "No frames in the main window.");

    if (live && args.value("reset").toBool(false))
    {
        tap->resetStats();
        out << "(live statistics reset)";
    }
    return McpToolResult::ok(out.join('\n'));
}

// ---------------------------------------------------------------- get_frames

McpToolResult getFrames(McpFrameTap *tap, CommFrameModel *model, const QJsonObject &args)
{
    const QString source = args.value("source").toString("live");
    const int limit = qBound(1, args.value("limit").toInt(DefaultFrameLimit), MaxFrameLimit);

    std::function<bool(const CommFrame &)> filter;
    QString err;
    if (!makeFilter(args, &filter, &err)) return McpToolResult::error(err);

    QStringList out;
    if (source == "live")
    {
        quint64 next = 0, missed = 0;
        QVector<McpFrameTap::Entry> entries;
        if (args.contains("since_seq"))
            entries = tap->framesSince((quint64)args.value("since_seq").toInteger(), limit, filter, &next, &missed);
        else
            entries = tap->latestFrames(limit, filter, &next);

        out << QString("source=live returned=%1 next_since_seq=%2%3 (buffer holds seq %4..%5)")
                   .arg(entries.size()).arg(next)
                   .arg(missed ? QString(" missed=%1").arg(missed) : QString())
                   .arg(tap->oldestSeq()).arg(tap->nextSeq() == 0 ? 0 : tap->nextSeq() - 1);
        for (const McpFrameTap::Entry &e : entries)
            out << QString("#%1 t=%2 %3").arg(e.seq).arg(frameTime(e.frame), McpFrameTap::formatFrame(e.frame));
        if (entries.isEmpty() && tap->totalFrames() == 0)
            out << "No live frames yet. Is a device connected and is traffic on the bus? (get_status)";
    }
    else
    {
        const QVector<CommFrame> *frames = model->getListReference();
        const int total = frames->size();
        QVector<int> picked;
        int next = total;
        if (args.contains("offset"))
        {
            int i = qMax(0, args.value("offset").toInt());
            for (; i < total && picked.size() < limit; i++)
                if (!filter || filter(frames->at(i))) picked.append(i);
            next = i;
        }
        else
        {
            for (int i = total - 1; i >= 0 && picked.size() < limit; i--)
                if (!filter || filter(frames->at(i))) picked.append(i);
            std::reverse(picked.begin(), picked.end());
        }
        out << QString("source=capture total=%1 returned=%2 next_offset=%3")
                   .arg(total).arg(picked.size()).arg(next);
        for (int i : picked)
            out << QString("@%1 t=%2 %3").arg(i).arg(frameTime(frames->at(i)), McpFrameTap::formatFrame(frames->at(i)));
    }
    return McpToolResult::ok(out.join('\n'));
}

} // namespace

QString mcpServerInstructions()
{
    return "SavvyCAN is a CAN bus capture and reverse engineering tool that is running on the user's computer. "
           "Start with get_status (connections, capture state, DBC files, and agent_access: read-only or control), "
           "then get_id_summary for a cheap overview of the traffic, and get_frames for raw frames. "
           "With DBC files loaded, get_signal_values shows decoded values and decode_frame checks a guess. "
           "To find what a button or pedal does: get_id_summary with reset, ask the user to act, then "
           "get_id_summary with changing_only, or wait_for_frame with changed=true. "
           "Tools that change SavvyCAN (filters, clearing, markers, loading and saving files) only work when "
           "the user has allowed control in Preferences; files are limited to one folder (list_files). "
           "Sending frames (send_frame, start_periodic, uds_request) needs a separate permission, only on the buses "
           "and at the rate the user allowed, and the user may have to confirm each send; get_status shows this under "
           "agent_transmit. Sending can move real hardware: only send what the user asked for. "
           "IDs and data bytes are hexadecimal; t= times are frame times in seconds.";
}

void registerMcpObserveTools(McpDispatcher &dispatcher, McpFrameTap *tap, CommFrameModel *model, McpHost *host,
                             McpTransmitter *tx)
{
    dispatcher.registerTool(McpTool{
        "get_status",
        "SavvyCAN status",
        "Connections and their buses (speed, CAN FD, listen-only), what the main window holds "
        "(frame counts, filters, interpret and overwrite modes, capture on or suspended, log file, markers), "
        "live traffic rate, the loaded DBC files, whether agents may change SavvyCAN (agent_access), and whether "
        "and where they may send frames, with the periodic sends running (agent_transmit). "
        "Call this first.",
        QJsonObject{{"type", "object"}, {"properties", QJsonObject()}, {"additionalProperties", false}},
        true,
        [&dispatcher, tap, model, host, tx](const QJsonObject &) { return getStatus(&dispatcher, tap, model, host, tx); }
    });

    QJsonObject summaryProps = busAndIdsProps();
    summaryProps.insert("source", QJsonObject{
        {"type", "string"}, {"enum", QJsonArray{"live", "capture"}},
        {"description", "live (default): frames received since SavvyCAN started or the last reset. "
                        "capture: every frame in the main window, including a loaded log file."}});
    summaryProps.insert("sort", QJsonObject{
        {"type", "string"}, {"enum", QJsonArray{"id", "count", "recent"}},
        {"description", "Order of the lines. Default id."}});
    summaryProps.insert("changing_only", QJsonObject{
        {"type", "boolean"}, {"description", "Only IDs whose data has changed at least once."}});
    summaryProps.insert("limit", QJsonObject{
        {"type", "integer"}, {"minimum", 1}, {"maximum", 5000},
        {"description", QString("Most lines to return. Default %1.").arg(DefaultSummaryLimit)}});
    summaryProps.insert("reset", QJsonObject{
        {"type", "boolean"},
        {"description", "live only: clear the statistics after reading them, so the next call shows only "
                        "what happens from now on (e.g. reset, ask the user to press a button, call again "
                        "with changing_only)."}});

    dispatcher.registerTool(McpTool{
        "get_id_summary",
        "Per-ID traffic summary",
        "One line per frame ID: count, average period, which data bytes change, last data and the DBC "
        "message name. The cheapest way to see what is on the bus.",
        QJsonObject{{"type", "object"}, {"properties", summaryProps}, {"additionalProperties", false}},
        true,
        [tap, model](const QJsonObject &args) { return getIdSummary(tap, model, args); }
    });

    QJsonObject frameProps = busAndIdsProps();
    frameProps.insert("source", QJsonObject{
        {"type", "string"}, {"enum", QJsonArray{"live", "capture"}},
        {"description", "live (default): recently received frames, addressed by sequence number. "
                        "capture: frames in the main window (including a loaded log file), addressed by index."}});
    frameProps.insert("since_seq", QJsonObject{
        {"type", "integer"}, {"minimum", 0},
        {"description", "live only: return frames from this sequence number on. Pass next_since_seq from "
                        "the previous call to read new traffic without gaps. Omit to get the newest frames."}});
    frameProps.insert("offset", QJsonObject{
        {"type", "integer"}, {"minimum", 0},
        {"description", "capture only: index of the first frame to return. Omit to get the last frames."}});
    frameProps.insert("limit", QJsonObject{
        {"type", "integer"}, {"minimum", 1}, {"maximum", MaxFrameLimit},
        {"description", QString("Most frames to return. Default %1.").arg(DefaultFrameLimit)}});

    dispatcher.registerTool(McpTool{
        "get_frames",
        "Raw frames",
        "Raw frames, one per line: \"#seq t=seconds bBUS ID [LEN] DATA flags\" (live) or \"@index ...\" "
        "(capture). Flags: ext = 29-bit ID, fd = CAN FD, tx = sent by this computer, rtr, err. "
        "Filter by bus and IDs to keep the output small.",
        QJsonObject{{"type", "object"}, {"properties", frameProps}, {"additionalProperties", false}},
        true,
        [tap, model](const QJsonObject &args) { return getFrames(tap, model, args); }
    });
}
