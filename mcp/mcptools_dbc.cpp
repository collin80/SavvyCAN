#include "mcptools.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStringList>
#include <algorithm>

#include "canframemodel.h"
#include "dbc/dbchandler.h"
#include "mcpdispatcher.h"
#include "mcpframetap.h"

/*
 * DBC tools: what the loaded DBC files define, and decoding frames with them.
 */

namespace {

constexpr int DefaultMessageLimit = 200;
constexpr int DefaultValueLimit = 100;

QString hexId(quint32 id, bool extended)
{
    return QString("%1").arg(id, extended ? 8 : 3, 16, QLatin1Char('0')).toUpper();
}

QString valTypeName(DBC_SIG_VAL_TYPE t)
{
    switch (t)
    {
    case SIGNED_INT: return "signed";
    case SP_FLOAT: return "float32";
    case DP_FLOAT: return "float64";
    case STRING: return "string";
    default: return "unsigned";
    }
}

QString num(double d)
{
    return QString::number(d, 'g', 10);
}

//File that defines msg, so the agent can tell two files apart
DBCFile *fileOf(DBC_MESSAGE *msg)
{
    DBCHandler *dbc = DBCHandler::getReference();
    for (int i = 0; i < dbc->getFileCount(); i++)
    {
        DBCFile *f = dbc->getFileByIdx(i);
        if (f && f->messageHandler && f->messageHandler->getMsgsAsList().contains(msg)) return f;
    }
    return nullptr;
}

//"message" may be a name, an ID number, or a hex string. With a bus, only files for that bus count.
DBC_MESSAGE *findMessageArg(const QJsonValue &v, bool hasBus, int bus, QString *error)
{
    DBCHandler *dbc = DBCHandler::getReference();
    if (!dbc || dbc->getFileCount() == 0)
    {
        *error = "No DBC file is loaded. Load one with load_dbc, or in SavvyCAN's DBC File Manager.";
        return nullptr;
    }

    auto byId = [&](quint32 id) -> DBC_MESSAGE * {
        CommFrame f;
        f.setFrameId(id);
        f.setBus(bus);
        return hasBus ? dbc->findMessage(f) : dbc->findMessage(id);
    };

    quint32 id;
    if (v.isDouble())
    {
        if (McpFrameTap::parseId(v, &id))
            if (DBC_MESSAGE *m = byId(id)) return m;
        *error = "No message with that ID in the loaded DBC files" + QString(hasBus ? " for that bus" : "");
        return nullptr;
    }

    const QString s = v.toString().trimmed();
    if (!s.startsWith("0x", Qt::CaseInsensitive))
    {
        for (int i = 0; i < dbc->getFileCount(); i++)
        {
            DBCFile *f = dbc->getFileByIdx(i);
            if (!f || (hasBus && f->getAssocBus() != -1 && f->getAssocBus() != bus)) continue;
            if (DBC_MESSAGE *m = f->messageHandler->findMsgByName(s)) return m;
        }
    }
    if (McpFrameTap::parseId(QJsonValue(s), &id))
        if (DBC_MESSAGE *m = byId(id)) return m;

    *error = QString("No message called or numbered %1 in the loaded DBC files%2. list_dbc_messages shows what there is.")
                 .arg(s, hasBus ? " for that bus" : "");
    return nullptr;
}

QString multiplexText(DBC_SIGNAL *sig)
{
    QString out;
    if (sig->isMultiplexor) out = "multiplexor";
    if (sig->isMultiplexed)
    {
        if (!out.isEmpty()) out += ", ";
        out += "when " + (sig->multiplexParent ? sig->multiplexParent->name : QString("mux")) + " = "
               + sig->multiplexDbcString(DBC_SIGNAL::MuxStringFormat_UI);
    }
    return out;
}

//One decoded signal: "name = 12.5 km/h", "name = 3 (Drive)". False if the frame does not carry it.
bool decodeSignal(DBC_SIGNAL *sig, const CommFrame &frame, QString *line)
{
    if (!sig->isSignalInMessage(frame)) return false;

    if (sig->valType == STRING)
    {
        QString text;
        if (!sig->processAsText(frame, text, false, false)) return false;
        *line = sig->name + " = \"" + text + "\"";
        return true;
    }

    double value;
    if (!sig->processAsDouble(frame, value))
    {
        *line = sig->name + " = (frame too short)";
        return true;
    }
    QString text = sig->name + " = " + num(value);
    if (!sig->unitName.trimmed().isEmpty()) text += " " + sig->unitName.trimmed();
    QString label;
    if (sig->getValueString(static_cast<int64_t>(value), label)) text += " (" + label + ")";
    *line = text;
    return true;
}

QStringList decodeFrameLines(DBC_MESSAGE *msg, const CommFrame &frame, const QSet<QString> &onlySignals)
{
    QStringList lines;
    QList<DBC_SIGNAL *> sigs = msg->sigHandler->getSignalsAsList();
    std::sort(sigs.begin(), sigs.end(), [](DBC_SIGNAL *a, DBC_SIGNAL *b) { return a->startBit < b->startBit; });
    for (DBC_SIGNAL *sig : sigs)
    {
        if (!onlySignals.isEmpty() && !onlySignals.contains(sig->name.toLower())) continue;
        QString line;
        if (decodeSignal(sig, frame, &line)) lines << "  " + line;
    }
    return lines;
}

// ---------------------------------------------------------------- list_dbc_messages

McpToolResult listDbcMessages(const QJsonObject &args)
{
    DBCHandler *dbc = DBCHandler::getReference();
    if (!dbc || dbc->getFileCount() == 0)
        return McpToolResult::ok("No DBC file is loaded.");

    const QString nameFilter = args.value("name").toString().trimmed();
    const bool hasBus = args.contains("bus");
    const int bus = args.value("bus").toInt();
    const int limit = args.value("limit").toInt(DefaultMessageLimit);

    QStringList lines;
    int total = 0;
    for (int i = 0; i < dbc->getFileCount(); i++)
    {
        DBCFile *f = dbc->getFileByIdx(i);
        if (!f || !f->messageHandler) continue;
        if (hasBus && f->getAssocBus() != -1 && f->getAssocBus() != bus) continue;

        QList<DBC_MESSAGE *> msgs = f->messageHandler->getMsgsAsList();
        std::sort(msgs.begin(), msgs.end(), [](DBC_MESSAGE *a, DBC_MESSAGE *b) { return a->ID < b->ID; });
        QStringList fileLines;
        for (DBC_MESSAGE *m : msgs)
        {
            if (!nameFilter.isEmpty() && !m->name.contains(nameFilter, Qt::CaseInsensitive)) continue;
            total++;
            if (lines.size() + fileLines.size() >= limit) continue;
            QString line = QString("%1 [%2] %3 signals=%4").arg(hexId(m->ID, m->extendedID)).arg(m->len)
                               .arg(m->name).arg(m->sigHandler ? m->sigHandler->getCount() : 0);
            if (m->sender && !m->sender->name.isEmpty() && m->sender->name != "Vector__XXX")
                line += " from=" + m->sender->name;
            if (m->canFD) line += " fd";
            fileLines << line;
        }
        if (!fileLines.isEmpty())
        {
            lines << QString("file=%1 bus=%2").arg(f->getFilename(),
                                                  f->getAssocBus() == -1 ? QString("all") : QString::number(f->getAssocBus()));
            lines << fileLines;
        }
    }

    QStringList out;
    out << QString("messages=%1%2").arg(total).arg(total > limit ? QString(" (showing first %1)").arg(limit) : QString());
    out << "Each line: ID [length] name signals=count, then the sending node if known";
    out << lines;
    if (total == 0) out << "No messages match.";
    return McpToolResult::ok(out.join('\n'));
}

// ---------------------------------------------------------------- list_dbc_signals

McpToolResult listDbcSignals(const QJsonObject &args)
{
    QString error;
    DBC_MESSAGE *msg = findMessageArg(args.value("message"), args.contains("bus"), args.value("bus").toInt(), &error);
    if (!msg) return McpToolResult::error(error);

    QStringList out;
    DBCFile *file = fileOf(msg);
    out << QString("%1 %2 [%3]%4%5").arg(msg->name, hexId(msg->ID, msg->extendedID)).arg(msg->len)
               .arg(file ? " file=" + file->getFilename() : QString())
               .arg(msg->comment.trimmed().isEmpty() ? QString() : "  // " + msg->comment.trimmed());
    out << "Each signal: name start bit|length, byte order, type, value = raw * factor + offset, unit, range; "
           "then multiplexing, value names and comment";

    QList<DBC_SIGNAL *> sigs = msg->sigHandler->getSignalsAsList();
    std::sort(sigs.begin(), sigs.end(), [](DBC_SIGNAL *a, DBC_SIGNAL *b) { return a->startBit < b->startBit; });
    for (DBC_SIGNAL *sig : sigs)
    {
        QString line = QString("%1 %2|%3 %4 %5").arg(sig->name).arg(sig->startBit).arg(sig->signalSize)
                           .arg(sig->intelByteOrder ? "intel" : "motorola", valTypeName(sig->valType));
        if (sig->factor != 1.0) line += " factor=" + num(sig->factor);
        if (sig->bias != 0.0) line += " offset=" + num(sig->bias);
        if (!sig->unitName.trimmed().isEmpty()) line += " unit=" + sig->unitName.trimmed();
        if (sig->min != 0.0 || sig->max != 0.0) line += QString(" range=%1..%2").arg(num(sig->min), num(sig->max));
        const QString mux = multiplexText(sig);
        if (!mux.isEmpty()) line += " " + mux;
        if (!sig->valList.isEmpty())
        {
            QStringList vals;
            for (const DBC_VAL_ENUM_ENTRY &v : std::as_const(sig->valList))
            {
                if (vals.size() >= 32) { vals << "..."; break; }
                vals << QString("%1=%2").arg(v.value).arg(v.descript);
            }
            line += " values={" + vals.join(", ") + "}";
        }
        if (!sig->comment.trimmed().isEmpty()) line += "  // " + sig->comment.trimmed().replace('\n', ' ');
        out << line;
    }
    if (sigs.isEmpty()) out << "(no signals)";
    return McpToolResult::ok(out.join('\n'));
}

// ---------------------------------------------------------------- decode_frame

McpToolResult decodeFrame(const QJsonObject &args)
{
    quint32 id;
    if (!McpFrameTap::parseId(args.value("id"), &id))
        return McpToolResult::error("Could not read id. Use a number or a hex string like \"0x7E8\".");

    QString hex = args.value("data").toString();
    hex.remove(' ').remove(',').remove(':');
    if (hex.startsWith("0x", Qt::CaseInsensitive)) hex = hex.mid(2);
    const QByteArray data = QByteArray::fromHex(hex.toLatin1()); //skips non-hex characters: check them first
    static const QRegularExpression hexOnly("^[0-9A-Fa-f]*$");
    if (hex.size() % 2 != 0 || !hexOnly.match(hex).hasMatch())
        return McpToolResult::error("Could not read data. Give hex bytes such as \"02 41 0C 1A F8\".");
    if (data.size() > 64) return McpToolResult::error("data is longer than 64 bytes");

    CommFrame frame;
    frame.setFrameId(id);
    frame.setExtendedFrameFormat(args.value("extended").toBool(id > 0x7FF));
    frame.setBus(args.value("bus").toInt(0));
    frame.setPayload(data);

    DBCHandler *dbc = DBCHandler::getReference();
    if (!dbc || dbc->getFileCount() == 0)
        return McpToolResult::error("No DBC file is loaded. Load one with load_dbc, or in SavvyCAN's DBC File Manager.");
    DBC_MESSAGE *msg = args.contains("bus") ? dbc->findMessage(frame) : dbc->findMessage(id);
    if (!msg) return McpToolResult::error(QString("ID %1 is not in the loaded DBC files%2")
                                              .arg(hexId(id, frame.hasExtendedFrameFormat()),
                                                   args.contains("bus") ? " for that bus" : ""));

    QStringList out;
    out << QString("%1 %2 [%3] %4").arg(msg->name, hexId(id, frame.hasExtendedFrameFormat())).arg(data.size())
               .arg(McpFrameTap::formatData(data));
    if (data.size() < static_cast<int>(msg->len))
        out << QString("(the DBC says %1 bytes; signals past the data are not decoded)").arg(msg->len);
    out << decodeFrameLines(msg, frame, {});
    return McpToolResult::ok(out.join('\n'));
}

// ---------------------------------------------------------------- get_signal_values

McpToolResult getSignalValues(McpFrameTap *tap, CommFrameModel *model, const QJsonObject &args)
{
    DBCHandler *dbc = DBCHandler::getReference();
    if (!dbc || dbc->getFileCount() == 0)
        return McpToolResult::error("No DBC file is loaded. Load one with load_dbc, or in SavvyCAN's DBC File Manager.");

    const QString source = args.value("source").toString("live");
    const bool hasBus = args.contains("bus");
    const int bus = args.value("bus").toInt();
    const int limit = args.value("limit").toInt(DefaultValueLimit);

    //which messages
    QSet<DBC_MESSAGE *> wanted;
    for (const QJsonValue &v : args.value("messages").toArray())
    {
        QString error;
        DBC_MESSAGE *m = findMessageArg(v, hasBus, bus, &error);
        if (!m) return McpToolResult::error(error);
        wanted.insert(m);
    }
    QSet<QString> onlySignals;
    for (const QJsonValue &v : args.value("signals").toArray()) onlySignals.insert(v.toString().toLower());

    //the newest frame of each bus/ID
    QHash<quint64, CommFrame> newest;
    qint64 nowMs = tap->hostMs();
    QHash<quint64, qint64> agoMs;
    if (source == "live")
    {
        for (auto it = tap->idStats().constBegin(); it != tap->idStats().constEnd(); ++it)
        {
            newest.insert(it.key(), it->last);
            agoMs.insert(it.key(), nowMs - it->lastHostMs);
        }
    }
    else
    {
        for (const CommFrame &f : *model->getListReference()) newest.insert(McpFrameTap::statsKey(f), f);
    }

    struct Row { CommFrame frame; DBC_MESSAGE *msg; quint64 key; };
    QVector<Row> rows;
    for (auto it = newest.constBegin(); it != newest.constEnd(); ++it)
    {
        const CommFrame &f = it.value();
        if (hasBus && f.getBus() != bus) continue;
        if (!f.isDataFrame()) continue;
        DBC_MESSAGE *m = dbc->findMessage(f);
        if (!m) continue;
        if (!wanted.isEmpty() && !wanted.contains(m)) continue;
        rows.append({f, m, it.key()});
    }
    std::sort(rows.begin(), rows.end(), [](const Row &a, const Row &b) {
        if (a.frame.getBus() != b.frame.getBus()) return a.frame.getBus() < b.frame.getBus();
        return a.frame.frameId() < b.frame.frameId();
    });

    QStringList out;
    out << QString("source=%1 messages=%2%3").arg(source).arg(rows.size())
               .arg(rows.size() > limit ? QString(" (showing first %1)").arg(limit) : QString());
    out << "Each message: bus ID name, data of its newest frame" + QString(source == "live" ? " and ms since it came" : "")
           + ", then one decoded signal per line. A multiplexed message shows the signals its newest frame carries.";
    for (int i = 0; i < rows.size() && i < limit; i++)
    {
        const Row &r = rows[i];
        QString head = QString("b%1 %2 %3 data=%4").arg(r.frame.getBus())
                           .arg(McpFrameTap::formatId(r.frame), r.msg->name, McpFrameTap::formatData(r.frame.payload()));
        if (source == "live") head += QString(" ago=%1").arg(agoMs.value(r.key));
        out << head;
        out << decodeFrameLines(r.msg, r.frame, onlySignals);
    }
    if (rows.isEmpty())
    {
        if (!wanted.isEmpty())
            out << (source == "live" ? "None of those messages has been received yet."
                                     : "None of those messages is in the main window.");
        else
            out << (source == "live" ? "No received frame matches a message in the loaded DBC files."
                                     : "No frame in the main window matches a message in the loaded DBC files.");
    }
    return McpToolResult::ok(out.join('\n'));
}

} // namespace

void registerMcpDbcTools(McpDispatcher &dispatcher, McpFrameTap *tap, CommFrameModel *model)
{
    const QJsonObject busProp{{"type", "integer"}, {"minimum", 0},
                              {"description", "Only DBC files that apply to this bus (files set to all buses always do)."}};
    const QJsonObject messageProp{{"type", QJsonArray{"integer", "string"}},
                                  {"description", "Message name, or its ID as a number or hex string such as \"0x3E9\"."}};

    dispatcher.registerTool(McpTool{
        "list_dbc_messages",
        "DBC messages",
        "The messages the loaded DBC files define: ID, length, name, number of signals and sender, grouped by file.",
        QJsonObject{{"type", "object"},
                    {"properties", QJsonObject{
                         {"name", QJsonObject{{"type", "string"}, {"description", "Only messages whose name contains this (any case)."}}},
                         {"bus", busProp},
                         {"limit", QJsonObject{{"type", "integer"}, {"minimum", 1}, {"maximum", 5000},
                                               {"description", QString("Most lines to return. Default %1.").arg(DefaultMessageLimit)}}}}},
                    {"additionalProperties", false}},
        true,
        [](const QJsonObject &args) { return listDbcMessages(args); }
    });

    dispatcher.registerTool(McpTool{
        "list_dbc_signals",
        "DBC signals of a message",
        "Every signal of one DBC message: start bit, length, byte order, type, factor, offset, unit, range, "
        "multiplexing, value names and comment.",
        QJsonObject{{"type", "object"},
                    {"properties", QJsonObject{{"message", messageProp}, {"bus", busProp}}},
                    {"required", QJsonArray{"message"}},
                    {"additionalProperties", false}},
        true,
        [](const QJsonObject &args) { return listDbcSignals(args); }
    });

    dispatcher.registerTool(McpTool{
        "decode_frame",
        "Decode a frame",
        "Decodes the given ID and data bytes with the loaded DBC files, one signal per line. The frame does "
        "not have to have been received: use it to check a guess.",
        QJsonObject{{"type", "object"},
                    {"properties", QJsonObject{
                         {"id", QJsonObject{{"type", QJsonArray{"integer", "string"}},
                                            {"description", "Frame ID, a number or a hex string such as \"0x3E9\"."}}},
                         {"data", QJsonObject{{"type", "string"}, {"description", "Data bytes in hex, e.g. \"02 41 0C 1A F8\"."}}},
                         {"bus", QJsonObject{{"type", "integer"}, {"minimum", 0},
                                             {"description", "Bus the frame is on, to pick the DBC for that bus. "
                                                             "Omit to use the first file that defines the ID."}}},
                         {"extended", QJsonObject{{"type", "boolean"},
                                                  {"description", "29-bit ID. Default: true when the ID is above 7FF."}}}}},
                    {"required", QJsonArray{"id", "data"}},
                    {"additionalProperties", false}},
        true,
        [](const QJsonObject &args) { return decodeFrame(args); }
    });

    dispatcher.registerTool(McpTool{
        "get_signal_values",
        "Current signal values",
        "Decodes the newest frame of each ID that the loaded DBC files know, so you see the current value "
        "of every signal. Narrow it with messages and signals.",
        QJsonObject{{"type", "object"},
                    {"properties", QJsonObject{
                         {"messages", QJsonObject{{"type", "array"}, {"items", messageProp},
                                                  {"description", "Only these messages (names or IDs)."}}},
                         {"signals", QJsonObject{{"type", "array"}, {"items", QJsonObject{{"type", "string"}}},
                                                 {"description", "Only these signals (names, any case)."}}},
                         {"bus", QJsonObject{{"type", "integer"}, {"minimum", 0}, {"description", "Only frames on this bus."}}},
                         {"source", QJsonObject{{"type", "string"}, {"enum", QJsonArray{"live", "capture"}},
                                                {"description", "live (default): the newest received frames. capture: "
                                                                "the last frame of each ID in the main window, including a loaded log."}}},
                         {"limit", QJsonObject{{"type", "integer"}, {"minimum", 1}, {"maximum", 2000},
                                               {"description", QString("Most messages to return. Default %1.").arg(DefaultValueLimit)}}}}},
                    {"additionalProperties", false}},
        true,
        [tap, model](const QJsonObject &args) { return getSignalValues(tap, model, args); }
    });
}
