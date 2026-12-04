#include "mcptools.h"

#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonObject>
#include <QPointer>
#include <QRegularExpression>
#include <QSet>
#include <QStringList>
#include <QTimer>
#include <memory>

#include "bus_protocols/isotp_handler.h"
#include "bus_protocols/uds_handler.h"
#include "canframemodel.h"
#include "connections/canconmanager.h"
#include "connections/canconnection.h"
#include "mcpdispatcher.h"
#include "mcpframetap.h"
#include "mcphost.h"
#include "mcptransmit.h"

/*
 * Transmit tools: send_frame, start_periodic, stop_periodic, uds_request. Each frame goes through
 * McpTransmitter, which holds the user's limits (buses, rate). When the user asked to confirm each
 * transmit, the tool asks in SavvyCAN first and answers once the user has.
 */

namespace {

constexpr int DefaultUdsTimeoutMs = 2000;
constexpr int MaxUdsTimeoutMs = 30000;
constexpr int UdsPendingExtraMs = 5000;  //added each time the ECU answers "response pending" (NRC 78)
constexpr int MaxUdsTotalMs = 60000;

using Starter = std::function<std::function<void()>(McpToolReply)>;

//Why a bus cannot send: it does not exist, or it is listen-only or off.
QString busProblem(int bus)
{
    CANConManager *mgr = CANConManager::getInstance();
    int base = 0;
    for (CANConnection *c : mgr->getConnections())
    {
        if (bus < base + c->getNumBuses())
        {
            if (c->getStatus() != CANCon::CONNECTED)
                return QString("The connection for bus %1 (%2) is not connected. It may be reconnecting: SavvyCAN "
                               "reconnects a connection that has seen no traffic for 5 s. Try again in a moment.")
                    .arg(bus).arg(c->getPort());
            CANBus settings;
            if (c->getBusSettings(bus - base, settings))
            {
                if (!settings.isActive()) return QString("Bus %1 is not enabled in its connection's settings.").arg(bus);
                if (settings.isListenOnly()) return QString("Bus %1 is listen-only, so it cannot send.").arg(bus);
            }
            return QString();
        }
        base += c->getNumBuses();
    }
    return base == 0 ? QString("There is no connection to send on. Add one in the Connection window.")
                     : QString("There is no bus %1; the connections have buses 0 to %2.").arg(bus).arg(base - 1);
}

bool parseData(const QJsonValue &v, QByteArray *data, QString *error)
{
    QString hex = v.toString();
    hex.remove(' ').remove(',').remove(':');
    if (hex.startsWith("0x", Qt::CaseInsensitive)) hex = hex.mid(2);
    *data = QByteArray::fromHex(hex.toLatin1()); //skips characters that are not hex digits: check them first
    static const QRegularExpression hexOnly("^[0-9A-Fa-f]*$");
    if (hex.size() % 2 != 0 || !hexOnly.match(hex).hasMatch())
    {
        *error = "Could not read data. Give hex bytes such as \"02 10 03\".";
        return false;
    }
    return true;
}

//The frame described by bus, id, data, extended, fd and brs.
bool frameFromArgs(const QJsonObject &args, CommFrame *frame, QString *error)
{
    quint32 id;
    if (!McpFrameTap::parseId(args.value("id"), &id) || id > 0x1FFFFFFF)
    {
        *error = "Could not read id. Use a number or a hex string like \"0x7E0\", at most 1FFFFFFF.";
        return false;
    }
    QByteArray data;
    if (!parseData(args.value("data"), &data, error)) return false;

    frame->setFrameType(CommFrame::CANDataFrame);
    frame->setBus(args.value("bus").toInt());
    frame->setFrameId(id);
    frame->setExtendedFrameFormat(args.value("extended").toBool(id > 0x7FF));
    frame->setPayload(data);
    if (args.value("fd").toBool(false) || data.size() > 8) frame->setFlexibleDataRateFormat(true);
    if (args.value("brs").toBool(false)) frame->setBitrateSwitch(true);
    return true;
}

QString idText(quint32 id, bool ext)
{
    return QString::number(id, 16).toUpper().rightJustified(ext ? 8 : 3, '0');
}

//Runs start at once, or after the user agrees in SavvyCAN when they asked to confirm each transmit.
std::function<void()> confirmThen(McpHost *host, McpTransmitter *tx, const QString &what, const Starter &start,
                                  const McpToolReply &reply)
{
    if (!tx->confirm() || !host) return start(reply);

    struct State
    {
        std::function<void()> withdraw;
        std::function<void()> stopWork;
        bool cancelled = false;
        bool answered = false;
    };
    auto st = std::make_shared<State>();
    auto withdraw = host->mcpConfirmTransmit(what, [st, start, reply](bool ok) {
        if (st->cancelled) return;
        st->answered = true;
        st->withdraw = nullptr;
        if (!ok)
        {
            reply(McpToolResult::error("The user did not allow this in SavvyCAN (declined, or did not answer in time). "
                                       "Nothing was sent."));
            return;
        }
        st->stopWork = start(reply);
    });
    if (!st->answered) st->withdraw = withdraw; //not answered at once
    return [st]() {
        st->cancelled = true;
        if (st->withdraw) st->withdraw();
        if (st->stopWork) st->stopWork();
    };
}

QJsonObject frameProps()
{
    return QJsonObject{
        {"bus", QJsonObject{{"type", "integer"}, {"minimum", 0}, {"description", "Bus to send on (as shown in SavvyCAN, starting at 0)."}}},
        {"id", QJsonObject{{"type", QJsonArray{"integer", "string"}}, {"description", "Frame ID, a number or a hex string such as \"0x7E0\"."}}},
        {"data", QJsonObject{{"type", "string"}, {"description", "Data bytes in hex, e.g. \"02 10 03\". Empty for no data."}}},
        {"extended", QJsonObject{{"type", "boolean"}, {"description", "29-bit ID. Default: true when the ID is above 7FF."}}},
        {"fd", QJsonObject{{"type", "boolean"}, {"description", "CAN FD frame (up to 64 bytes). Default: true when data is longer than 8 bytes."}}},
        {"brs", QJsonObject{{"type", "boolean"}, {"description", "CAN FD bit rate switch."}}}};
}

QJsonObject schemaWith(QJsonObject props, const QJsonArray &required)
{
    return QJsonObject{{"type", "object"}, {"properties", props}, {"required", required}, {"additionalProperties", false}};
}

// ---------------------------------------------------------------- send_frame

std::function<void()> sendFrame(McpHost *host, McpTransmitter *tx, McpFrameTap *tap, const QJsonObject &args,
                                const McpToolReply &reply)
{
    CommFrame frame;
    QString error;
    if (!frameFromArgs(args, &frame, &error) || !(error = tx->checkFrame(frame)).isEmpty())
    {
        reply(McpToolResult::error(error));
        return nullptr;
    }
    const QString text = McpFrameTap::formatFrame(frame);
    return confirmThen(host, tx, QString("send one frame:\n%1").arg(text), [tx, tap, frame, text](McpToolReply r) {
        const quint64 seq = tap->nextSeq();
        QString err;
        if (!tx->send(frame, &err)) r(McpToolResult::error(err));
        else r(McpToolResult::ok(QString("Sent %1\nnext_since_seq=%2: pass it to wait_for_frame or get_frames to see what "
                                         "answers.").arg(text).arg(seq)));
        return std::function<void()>();
    }, reply);
}

// ---------------------------------------------------------------- start_periodic / stop_periodic

std::function<void()> startPeriodic(McpHost *host, McpTransmitter *tx, const QJsonObject &args, const McpToolReply &reply)
{
    CommFrame frame;
    QString error;
    if (!frameFromArgs(args, &frame, &error) || !(error = tx->checkFrame(frame)).isEmpty())
    {
        reply(McpToolResult::error(error));
        return nullptr;
    }
    const int interval = args.value("interval_ms").toInt();
    const int count = args.value("count").toInt(0);
    if (interval < McpTransmitter::MinIntervalMs || 1000.0 / interval > tx->maxPerSecond())
    {
        reply(McpToolResult::error(interval < McpTransmitter::MinIntervalMs
                                       ? QString("interval_ms must be at least %1.").arg(McpTransmitter::MinIntervalMs)
                                       : QString("Every %1 ms is more than the %2 frames per second agents may send.")
                                             .arg(interval).arg(tx->maxPerSecond())));
        return nullptr;
    }
    const QString text = McpFrameTap::formatFrame(frame);
    const QString how = QString("every %1 ms%2").arg(interval)
                            .arg(count > 0 ? QString(", %1 times").arg(count) : QString(" until stopped"));
    return confirmThen(host, tx, QString("send a frame %1:\n%2").arg(how, text),
                       [tx, frame, interval, count, text, how](McpToolReply r) {
        QString err;
        const int id = tx->startPeriodic(frame, interval, count, &err);
        if (id < 0) r(McpToolResult::error(err));
        else if (count == 1) r(McpToolResult::ok(QString("Sent %1 once.").arg(text)));
        else r(McpToolResult::ok(QString("Periodic send %1 started: %2 %3. Stop it with stop_periodic id=%1; "
                                         "get_status lists what is running.").arg(id).arg(text, how)));
        return std::function<void()>();
    }, reply);
}

McpToolResult stopPeriodic(McpTransmitter *tx, const QJsonObject &args)
{
    if (args.value("all").toBool(false))
    {
        const int n = tx->stopAll();
        return McpToolResult::ok(n ? QString("Stopped %1 periodic sends.").arg(n) : QString("No periodic sends were running."));
    }
    if (!args.contains("id")) return McpToolResult::error("Give the id start_periodic returned, or all=true.");
    const int id = args.value("id").toInt();
    for (const McpTransmitter::Periodic &p : tx->periodic())
    {
        if (p.id != id) continue;
        tx->stopPeriodic(id);
        return McpToolResult::ok(QString("Stopped periodic send %1 (%2) after %3 frames%4.")
                                     .arg(id).arg(McpFrameTap::formatFrame(p.frame)).arg(p.sent)
                                     .arg(p.skipped ? QString(", %1 skipped (last: %2)").arg(p.skipped).arg(p.lastSkip) : QString()));
    }
    const QString ended = tx->endReason(id);
    if (!ended.isEmpty()) return McpToolResult::ok(QString("Periodic send %1 had already ended. %2").arg(id).arg(ended));
    return McpToolResult::error(QString("There is no periodic send %1.").arg(id));
}

// ---------------------------------------------------------------- uds_request

struct UdsState
{
    QPointer<QObject> context;   //owns the handlers and timer; deleted when done
    UDS_HANDLER *uds = nullptr;  //for service and NRC names; owns the ISO-TP handler
    ISOTP_HANDLER *iso = nullptr;
    QTimer *timer = nullptr;
    McpToolReply reply;
    bool finished = false;
    bool allResponses = false;
    int service = 0;
    QString header;
    QStringList lines;
    int finalResponses = 0;
    QString sendError;
    QElapsedTimer elapsed;
    bool suppressHint = false;
};

QString asciiOf(const QByteArray &bytes)
{
    int printable = 0;
    QString s;
    for (char c : bytes)
    {
        const bool p = c >= 0x20 && c < 0x7F;
        if (p) printable++;
        s += p ? QChar(c) : QChar('.');
    }
    return (bytes.size() >= 4 && printable * 4 >= bytes.size() * 3) ? s : QString();
}

void finishUds(const std::shared_ptr<UdsState> &st, bool timedOut)
{
    if (st->finished) return;
    st->finished = true;
    if (st->iso) st->iso->setReception(false);
    if (st->context) st->context->deleteLater();

    QStringList out{st->header};
    out << st->lines;
    if (!st->sendError.isEmpty())
    {
        out << "Sending stopped: " + st->sendError;
        st->reply(McpToolResult::error(out.join('\n')));
        return;
    }
    if (st->finalResponses == 0)
    {
        out << QString("No answer within %1 ms.").arg(st->elapsed.elapsed());
        if (st->suppressHint)
            out << "(The sub-function has bit 7 set, which asks the ECU not to send a positive answer.)";
        st->reply(McpToolResult::error(out.join('\n')));
        return;
    }
    if (timedOut && st->allResponses) out << QString("(collected for %1 ms)").arg(st->elapsed.elapsed());
    st->reply(McpToolResult::ok(out.join('\n')));
}

void gotIsoMessage(const std::shared_ptr<UdsState> &st, const ISOTP_MESSAGE &msg)
{
    if (st->finished) return;
    const QByteArray p = msg.payload();
    if (p.isEmpty()) return;
    const quint8 first = quint8(p[0]);
    const QString from = QString("%1 after %2 ms").arg(idText(msg.frameId(), msg.hasExtendedFrameFormat()))
                             .arg(st->elapsed.elapsed());

    if (first == quint8(st->service + 0x40))
    {
        QString line = QString("Positive from %1: %2").arg(from, McpFrameTap::formatData(p));
        if (p.size() > 32) line += QString(" (%1 bytes)").arg(p.size());
        const QString ascii = asciiOf(p.mid(1));
        if (!ascii.isEmpty()) line += "\n  ascii: " + ascii;
        st->lines << line;
        st->finalResponses++;
    }
    else if (first == 0x7F && p.size() >= 3 && quint8(p[1]) == st->service)
    {
        const int nrc = quint8(p[2]);
        const QString name = st->uds->getNegativeResponseShort(nrc);
        const QString desc = st->uds->getNegativeResponseLong(nrc);
        if (nrc == 0x78) //busy: the answer is still coming
        {
            st->lines << QString("Pending from %1: 7F %2 78 (response pending)")
                             .arg(from, QString::number(st->service, 16).toUpper().rightJustified(2, '0'));
            const qint64 left = MaxUdsTotalMs - st->elapsed.elapsed();
            if (left > 0) st->timer->start(int(qMin<qint64>(UdsPendingExtraMs, left)));
            return;
        }
        st->lines << QString("Negative from %1: %2, NRC %3 %4%5").arg(from, McpFrameTap::formatData(p))
                         .arg(QString::number(nrc, 16).toUpper().rightJustified(2, '0'))
                         .arg(name.isEmpty() ? QString("(unknown)") : name)
                         .arg(desc.isEmpty() ? QString() : " - " + desc);
        st->finalResponses++;
    }
    else
    {
        return; //something else from that ID, not an answer to this request
    }
    if (!st->allResponses) finishUds(st, false);
}

//The usual response ID for a request ID: 7E0-7E7 answer on +8; 29-bit 18DA<target><source> on
//18DA<source><target>. A functional request (7DF, 18DB33xx) is answered by several ECUs.
bool defaultResponse(quint32 tx, bool ext, quint32 *rx, quint32 *mask, bool *functional)
{
    *functional = false;
    *mask = ext ? 0x1FFFFFFF : 0x7FF;
    if (!ext)
    {
        if (tx == 0x7DF) { *rx = 0x7E8; *mask = 0x7F8; *functional = true; return true; }
        if (tx >= 0x7E0 && tx <= 0x7E7) { *rx = tx + 8; return true; }
        return false;
    }
    if ((tx & 0xFFFF0000) == 0x18DA0000)
    {
        *rx = 0x18DA0000 | ((tx & 0xFF) << 8) | ((tx >> 8) & 0xFF);
        return true;
    }
    if ((tx & 0xFFFF0000) == 0x18DB0000)
    {
        *rx = 0x18DA0000 | ((tx & 0xFF) << 8);
        *mask = 0x1FFFFF00;
        *functional = true;
        return true;
    }
    return false;
}

std::function<void()> udsRequest(McpHost *host, McpTransmitter *tx, CommFrameModel *model, const QJsonObject &args,
                                 const McpToolReply &reply)
{
    const int bus = args.value("bus").toInt();
    quint32 txId, rxId, mask = 0;
    if (!McpFrameTap::parseId(args.value("tx_id"), &txId) || txId > 0x1FFFFFFF)
    {
        reply(McpToolResult::error("Could not read tx_id. Use a number or a hex string like \"0x7E0\"."));
        return nullptr;
    }
    const bool ext = txId > 0x7FF;
    bool functional = false;
    if (args.contains("rx_id"))
    {
        if (!McpFrameTap::parseId(args.value("rx_id"), &rxId) || rxId > 0x1FFFFFFF)
        {
            reply(McpToolResult::error("Could not read rx_id."));
            return nullptr;
        }
        mask = rxId > 0x7FF ? 0x1FFFFFFF : 0x7FF;
    }
    else if (!defaultResponse(txId, ext, &rxId, &mask, &functional))
    {
        reply(McpToolResult::error(QString("No usual response ID for %1; give rx_id.").arg(idText(txId, ext))));
        return nullptr;
    }

    QByteArray request;
    QString error;
    if (!parseData(args.value("request"), &request, &error))
    {
        reply(McpToolResult::error(error.replace("\"02 10 03\"", "\"22 F1 90\"")));
        return nullptr;
    }
    if (request.isEmpty() || request.size() > 4095)
    {
        reply(McpToolResult::error("request must be 1 to 4095 bytes: the service byte, then its parameters."));
        return nullptr;
    }

    CommFrame probe;
    probe.setBus(bus);
    probe.setFrameId(txId);
    probe.setExtendedFrameFormat(ext);
    error = tx->checkFrame(probe);
    if (!error.isEmpty())
    {
        reply(McpToolResult::error(error));
        return nullptr;
    }

    const int timeoutMs = args.value("timeout_ms").toInt(DefaultUdsTimeoutMs);
    const bool all = args.value("all_responses").toBool(functional);
    const QString what = QString("send a diagnostic (UDS) request on bus %1 to %2:\n%3")
                             .arg(bus).arg(idText(txId, ext), McpFrameTap::formatData(request));

    return confirmThen(host, tx, what, [=](McpToolReply r) -> std::function<void()> {
        auto st = std::make_shared<UdsState>();
        std::weak_ptr<UdsState> weak = st;
        st->reply = r;
        st->allResponses = all;
        st->service = quint8(request[0]);
        //only services with a sub-function have the "suppress positive response" bit
        static const QSet<int> withSubFunction{0x10, 0x11, 0x27, 0x28, 0x2C, 0x31, 0x3E, 0x83, 0x85, 0x86, 0x87};
        st->suppressHint = request.size() >= 2 && withSubFunction.contains(st->service) && (quint8(request[1]) & 0x80);

        auto *ctx = new QObject(tx);
        st->context = ctx;
        st->iso = new ISOTP_HANDLER(*model->getListReference(),
            [tx, weak](const CommFrame &f) {
                auto s = weak.lock();
                QString err;
                if (!tx->send(f, &err) && s && s->sendError.isEmpty()) s->sendError = err;
            },
            []() { return CANConManager::getInstance()->getNumBuses(); },
            [](ISOTP_HANDLER *h) -> QMetaObject::Connection {
                return QObject::connect(CANConManager::getInstance(), &CANConManager::framesReceived, h,
                                        [h](void *, const QVector<CommFrame> &frames) { h->rapidFrames(frames); });
            });
        st->uds = new UDS_HANDLER(st->iso, nullptr, nullptr);
        st->uds->setParent(ctx); //deletes the ISO-TP handler with it
        st->iso->addFilter(bus, rxId & mask, mask);
        st->iso->setFlowCtrl(true);
        st->iso->setReception(true);
        QObject::connect(st->iso, &ISOTP_HANDLER::newISOMessage, ctx, [weak](ISOTP_MESSAGE msg) {
            if (auto s = weak.lock()) gotIsoMessage(s, msg);
        });

        const QString service = st->uds->getServiceShortDesc(st->service);
        st->header = QString("Request b%1 %2 -> %3%4: %5%6").arg(bus).arg(idText(txId, ext))
                         .arg(idText(rxId & mask, rxId > 0x7FF)).arg(mask == 0x7FF || mask == 0x1FFFFFFF ? "" : " (any ECU)")
                         .arg(McpFrameTap::formatData(request)).arg(service.isEmpty() ? QString() : " (" + service + ")");

        st->timer = new QTimer(ctx);
        st->timer->setSingleShot(true);
        QObject::connect(st->timer, &QTimer::timeout, ctx, [st]() { finishUds(st, true); }); //holds st alive
        st->timer->start(timeoutMs);
        st->elapsed.start();

        st->iso->sendISOTPFrame(bus, int(txId), request);
        if (!st->sendError.isEmpty()) finishUds(st, false);
        if (st->finished) return nullptr;

        return [weak]() {
            auto s = weak.lock();
            if (!s) return;
            s->finished = true; //cancelled: no reply
            if (s->iso) s->iso->setReception(false);
            if (s->context) s->context->deleteLater();
        };
    }, reply);
}

} // namespace

void registerMcpTransmitTools(McpDispatcher &dispatcher, McpHost *host, McpTransmitter *tx, McpFrameTap *tap,
                              CommFrameModel *model)
{
    tx->setBusCheck(busProblem);
    tx->setSendFunction([](const CommFrame &f) { return CANConManager::getInstance()->sendFrame(f); });

    McpTool send;
    send.name = "send_frame";
    send.title = "Send a frame";
    send.description =
        "Sends one CAN or CAN FD frame on a bus. Only works when the user has allowed agents to send, on the buses they "
        "allowed, within their rate limit; they may have to confirm it in SavvyCAN first. The reply gives next_since_seq: "
        "pass it to wait_for_frame (since_seq) to catch the answer without missing it.";
    send.inputSchema = schemaWith(frameProps(), QJsonArray{"bus", "id", "data"});
    send.readOnly = false;
    send.transmit = true;
    send.asyncHandler = [host, tx, tap](const QJsonObject &args, McpToolReply reply) {
        return sendFrame(host, tx, tap, args, reply);
    };
    dispatcher.registerTool(send);

    QJsonObject periodicProps = frameProps();
    periodicProps.insert("interval_ms", QJsonObject{{"type", "integer"}, {"minimum", McpTransmitter::MinIntervalMs},
                                                    {"maximum", 3600000}, {"description", "Time between frames in milliseconds."}});
    periodicProps.insert("count", QJsonObject{{"type", "integer"}, {"minimum", 0},
                                              {"description", "How many frames to send. Default 0: until stop_periodic."}});
    McpTool start;
    start.name = "start_periodic";
    start.title = "Send a frame periodically";
    start.description =
        "Sends a frame again and again at a fixed interval (the first one at once), e.g. to keep a module awake or "
        "replay a heartbeat. Returns an id for stop_periodic; get_status lists the running ones. Every periodic send "
        "stops when the user turns agent sending off.";
    start.inputSchema = schemaWith(periodicProps, QJsonArray{"bus", "id", "data", "interval_ms"});
    start.readOnly = false;
    start.transmit = true;
    start.asyncHandler = [host, tx](const QJsonObject &args, McpToolReply reply) {
        return startPeriodic(host, tx, args, reply);
    };
    dispatcher.registerTool(start);

    McpTool stop;
    stop.name = "stop_periodic";
    stop.title = "Stop a periodic send";
    stop.description = "Stops a periodic send by the id start_periodic returned, or all of them with all=true.";
    stop.inputSchema = schemaWith(QJsonObject{
        {"id", QJsonObject{{"type", "integer"}, {"minimum", 1}}},
        {"all", QJsonObject{{"type", "boolean"}, {"description", "Stop every periodic send."}}}}, QJsonArray());
    stop.readOnly = false;
    stop.transmit = true;
    stop.handler = [tx](const QJsonObject &args) { return stopPeriodic(tx, args); };
    dispatcher.registerTool(stop);

    McpTool uds;
    uds.name = "uds_request";
    uds.title = "UDS diagnostic request";
    uds.description =
        "Sends a diagnostic request over ISO-TP (UDS, or OBD-II modes 01-0A) and returns the decoded answer: positive "
        "response bytes, or the negative response code with its meaning. Waits through \"response pending\" (NRC 78). "
        "Examples: \"22 F1 90\" reads the VIN, \"10 03\" opens the extended session, \"3E 00\" is tester present, "
        "\"01 0C\" with tx_id 7DF asks every ECU for engine RPM. Same permissions and limits as send_frame. "
        "Some services change the ECU (writes, resets, routines, flashing): only send those when the user asked.";
    uds.inputSchema = schemaWith(QJsonObject{
        {"bus", QJsonObject{{"type", "integer"}, {"minimum", 0}, {"description", "Bus to send on."}}},
        {"tx_id", QJsonObject{{"type", QJsonArray{"integer", "string"}},
                              {"description", "ID the request is sent on, e.g. \"0x7E0\", \"0x7DF\" (all ECUs), \"0x18DA10F1\"."}}},
        {"rx_id", QJsonObject{{"type", QJsonArray{"integer", "string"}},
                              {"description", "ID the answer comes on. Default: tx_id+8 for 7E0-7E7, any of 7E8-7EF for 7DF, "
                                              "the swapped addresses for 18DAxxxx."}}},
        {"request", QJsonObject{{"type", "string"}, {"description", "Service byte and parameters in hex, e.g. \"22 F1 90\"."}}},
        {"timeout_ms", QJsonObject{{"type", "integer"}, {"minimum", 10}, {"maximum", MaxUdsTimeoutMs},
                                   {"description", QString("How long to wait for the answer. Default %1.").arg(DefaultUdsTimeoutMs)}}},
        {"all_responses", QJsonObject{{"type", "boolean"},
                                      {"description", "Collect answers until the timeout instead of returning at the first. "
                                                      "Default: true for a functional request (7DF, 18DB33xx)."}}}},
        QJsonArray{"bus", "tx_id", "request"});
    uds.readOnly = false;
    uds.transmit = true;
    uds.asyncHandler = [host, tx, model](const QJsonObject &args, McpToolReply reply) {
        return udsRequest(host, tx, model, args, reply);
    };
    dispatcher.registerTool(uds);
}
