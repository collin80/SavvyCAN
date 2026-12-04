#include "mcptools.h"

#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonObject>
#include <QPointer>
#include <QStringList>
#include <QTimer>
#include <memory>

#include "mcpdispatcher.h"
#include "mcpframematch.h"
#include "mcpframetap.h"

/*
 * wait_for_frame: held open until matching frames arrive or the time runs out, so an agent can say
 * "press the brake now" and see the frame that answers, without polling.
 */

namespace {

constexpr int DefaultTimeoutMs = 10000;
constexpr int MaxTimeoutMs = 120000;
constexpr int MaxCount = 100;

struct WaitState
{
    McpFrameMatch match;
    quint64 cursor = 0;
    quint64 missed = 0;
    int count = 1;
    QVector<McpFrameTap::Entry> found;
    QElapsedTimer elapsed;
    QPointer<QObject> context;  //owns the timer and the connection to the tap; deleted when done
    McpToolReply reply;
    bool finished = false;
};

QString frameLine(const McpFrameTap::Entry &e)
{
    return QString("#%1 t=%2 %3").arg(e.seq)
        .arg(QString::number(McpFrameTap::frameUs(e.frame) / 1000000.0, 'f', 6), McpFrameTap::formatFrame(e.frame));
}

void finish(const std::shared_ptr<WaitState> &st, bool timedOut)
{
    if (st->finished) return;
    st->finished = true;
    if (st->context) st->context->deleteLater();

    QStringList out;
    out << QString("%1 matched=%2 of %3 waited_ms=%4 next_since_seq=%5%6")
               .arg(timedOut ? "timed_out" : "found").arg(st->found.size()).arg(st->count)
               .arg(st->elapsed.elapsed()).arg(st->cursor)
               .arg(st->missed ? QString(" missed=%1").arg(st->missed) : QString());
    out << "waiting for: " + st->match.describe();
    for (const McpFrameTap::Entry &e : std::as_const(st->found)) out << frameLine(e);
    if (timedOut && st->found.isEmpty())
        out << "Nothing matched before the timeout. Check get_id_summary for what is on the bus.";
    st->reply(McpToolResult::ok(out.join('\n')));
}

void scan(McpFrameTap *tap, const std::shared_ptr<WaitState> &st)
{
    if (st->finished) return;
    WaitState *raw = st.get();
    quint64 next = st->cursor, missed = 0;
    const QVector<McpFrameTap::Entry> got = tap->framesSince(
        st->cursor, st->count - int(st->found.size()),
        [raw](const CommFrame &f) { return raw->match.matches(f); }, &next, &missed);
    st->cursor = next;
    st->missed += missed;
    st->found += got;
    if (st->found.size() >= st->count) finish(st, false);
}

std::function<void()> waitForFrame(McpFrameTap *tap, const QJsonObject &args, McpToolReply reply)
{
    auto st = std::make_shared<WaitState>();
    st->reply = reply;
    st->elapsed.start();

    QString error;
    if (!st->match.parse(args, &error))
    {
        reply(McpToolResult::error(error));
        return nullptr;
    }
    st->count = args.value("count").toInt(1);
    const int timeoutMs = args.value("timeout_ms").toInt(DefaultTimeoutMs);

    if (args.contains("since_seq"))
    {
        st->cursor = static_cast<quint64>(args.value("since_seq").toInteger());
    }
    else
    {
        //only what arrives from now on; for "changed", compared against what each ID carries now
        st->cursor = tap->nextSeq();
        if (st->match.wantsChange())
            for (const McpFrameTap::IdStats &s : tap->idStats()) st->match.setBaseline(s.last);
    }

    //frames already in the buffer (since_seq in the past)
    scan(tap, st);
    if (st->finished) return nullptr;

    auto *ctx = new QObject(tap);
    st->context = ctx;
    QObject::connect(tap, &McpFrameTap::framesAdded, ctx, [tap, st]() { scan(tap, st); });
    QTimer::singleShot(timeoutMs, ctx, [st]() { finish(st, true); });

    return [st]() {
        //cancelled: no reply
        st->finished = true;
        if (st->context) st->context->deleteLater();
    };
}

} // namespace

void registerMcpWaitTools(McpDispatcher &dispatcher, McpFrameTap *tap)
{
    McpTool tool;
    tool.name = "wait_for_frame";
    tool.title = "Wait for a frame";
    tool.description =
        "Waits until live frames that match arrive, then returns them (or what it found when the timeout "
        "runs out). Use it to catch the reaction to something: ask the user to press a button, then wait "
        "with changed=true on the IDs you suspect, or with no IDs to see which frame changes first. "
        "Only frames that arrive after the call count, unless since_seq is given.";
    tool.inputSchema = QJsonObject{
        {"type", "object"},
        {"properties", QJsonObject{
             {"ids", QJsonObject{{"type", "array"}, {"items", QJsonObject{{"type", QJsonArray{"integer", "string"}}}},
                                 {"description", "Frame IDs to wait for: numbers or hex strings such as \"0x7E8\". Omit for any ID."}}},
             {"id_mask", QJsonObject{{"type", QJsonArray{"integer", "string"}},
                                     {"description", "Compare only these ID bits, e.g. \"0x7F8\" with ids [\"0x7E8\"] matches 7E8-7EF."}}},
             {"bus", QJsonObject{{"type", "integer"}, {"minimum", 0}, {"description", "Only this bus."}}},
             {"data", QJsonObject{{"type", "string"},
                                  {"description", "Data pattern: hex bytes, ? or x for any nibble, e.g. \"?? 41 0C\" or \"02 4? xx 01\". "
                                                  "Bytes past the pattern are not checked."}}},
             {"changed", QJsonObject{{"type", "boolean"},
                                     {"description", "Only frames whose data differs from the previous frame of the same ID. "
                                                     "With data, only changes to data that fits the pattern."}}},
             {"count", QJsonObject{{"type", "integer"}, {"minimum", 1}, {"maximum", MaxCount},
                                   {"description", "How many matching frames to collect before returning. Default 1."}}},
             {"timeout_ms", QJsonObject{{"type", "integer"}, {"minimum", 1}, {"maximum", MaxTimeoutMs},
                                        {"description", QString("Longest wait in milliseconds. Default %1.").arg(DefaultTimeoutMs)}}},
             {"since_seq", QJsonObject{{"type", "integer"}, {"minimum", 0},
                                       {"description", "Also look at frames already received from this sequence number on "
                                                       "(next_since_seq from get_frames or an earlier wait)."}}}}},
        {"additionalProperties", false}};
    tool.readOnly = true;
    tool.asyncHandler = [tap](const QJsonObject &args, McpToolReply reply) { return waitForFrame(tap, args, reply); };
    dispatcher.registerTool(tool);
}
