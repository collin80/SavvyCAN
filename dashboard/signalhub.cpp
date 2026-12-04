#include "signalhub.h"
#include "dbc/dbchandler.h"
#include <algorithm>
#include <cmath>

SignalHub::SignalHub(DBCHandler *handler, QObject *parent)
    : QObject(parent), dbcHandler(handler)
{
    elapsed.start();
}

qint64 SignalHub::now() const
{
    return msClock ? msClock() : elapsed.elapsed();
}

qint64 SignalHub::frameTimeUs(const CommFrame &frame)
{
    return frame.timeStamp().seconds() * 1000000 + frame.timeStamp().microSeconds();
}

void SignalHub::addSignal(const SignalRef &ref)
{
    if (!ref.isValid()) return;
    bool isNew = !entries.contains(ref);
    entries[ref].users++;
    if (isNew) resolve();
}

void SignalHub::removeSignal(const SignalRef &ref)
{
    auto it = entries.find(ref);
    if (it == entries.end()) return;
    if (--it->users <= 0)
    {
        entries.erase(it);
        resolve();
    }
}

void SignalHub::clearSignals()
{
    entries.clear();
    resolve();
}

SignalValue SignalHub::value(const SignalRef &ref) const
{
    return entries.value(ref).value;
}

bool SignalHub::isStale(const SignalRef &ref, int staleMs) const
{
    if (staleMs <= 0) return false;
    auto it = entries.constFind(ref);
    if (it == entries.constEnd() || !it->value.hasValue) return false;
    //older than the newest frame by more than the timeout: the signal stopped while the bus carried on
    if (newestFrameUs - it->value.frameTimeUs > qint64(staleMs) * 1000) return true;
    //coming in live and nothing new for a while: the whole bus may have gone quiet. A loaded log stays put,
    //so its values don't all go grey a moment after loading.
    if (live && now() - it->value.updatedMs > staleMs) return true;
    return false;
}

QList<SignalRef> SignalHub::missingSignals() const
{
    QList<SignalRef> missing;
    for (auto it = entries.constBegin(); it != entries.constEnd(); ++it)
    {
        if (!it->value.found) missing.append(it.key());
    }
    return missing;
}

void SignalHub::resolve()
{
    routes.clear();
    exactRoutes.clear();
    otherRoutes.clear();
    bool changed = false;

    for (auto it = entries.begin(); it != entries.end(); ++it)
    {
        ResolvedSignal resolved = resolveSignal(it.key(), dbcHandler);
        SignalValue &v = it->value;
        if (v.found != resolved.ok()) changed = true;
        v.found = resolved.ok();
        if (!resolved.ok()) continue;

        DBC_SIGNAL *sig = resolved.signal;
        SignalInfo info;
        info.unit = sig->unitName;
        info.comment = sig->comment;
        info.factor = sig->factor;
        info.bias = sig->bias;
        info.min = sig->min;
        info.max = sig->max;
        info.isFloat = sig->valType == SP_FLOAT || sig->valType == DP_FLOAT;
        info.isString = sig->valType == STRING;
        info.hasValueTable = !sig->valList.isEmpty();
        if (sig->valType == UNSIGNED_INT || sig->valType == SIGNED_INT)
        {
            int bits = std::clamp(sig->signalSize, 1, 52);
            double rawMin = 0.0, rawMax = std::ldexp(1.0, bits) - 1.0;
            if (sig->valType == SIGNED_INT)
            {
                rawMin = -std::ldexp(1.0, bits - 1);
                rawMax = std::ldexp(1.0, bits - 1) - 1.0;
            }
            double a = rawMin * sig->factor + sig->bias;
            double b = rawMax * sig->factor + sig->bias;
            info.bitsMin = std::min(a, b);
            info.bitsMax = std::max(a, b);
        }
        info.messageId = resolved.message->ID;
        info.fileBus = resolved.file->getAssocBus();
        v.info = info;

        Route route;
        route.ref = it.key();
        route.resolved = resolved;
        route.bus = it.key().bus >= 0 ? it.key().bus : resolved.file->getAssocBus();
        routes.append(route);
        int idx = routes.count() - 1;
        if (resolved.file->messageHandler->getMatchingCriteria() == EXACT) exactRoutes.insert(resolved.message->ID, idx);
        else otherRoutes.append(idx);
    }

    if (changed) emit signalsResolved();
}


bool SignalHub::decodeRoute(const Route &route, const CommFrame &frame, double *value, QString *text)
{
    if (route.bus >= 0 && frame.getBus() != route.bus) return false;
    DBC_SIGNAL *sig = route.resolved.signal;
    if (!sig->isSignalInMessage(frame)) return false; //a multiplexed signal this frame doesn't carry

    *value = 0.0;
    text->clear();
    if (sig->valType == STRING)
    {
        const QByteArray payload = frame.flexRayDecodePayload();
        int startByte = sig->startBit / 8;
        int bytes = sig->signalSize / 8;
        if (startByte < 0 || bytes <= 0 || startByte + bytes > payload.size()) return false;
        *text = QString::fromLatin1(payload.mid(startByte, bytes));
        return true;
    }
    if (!sig->processAsDouble(frame, *value)) return false;
    if (!sig->valList.isEmpty()) sig->getValueString(int64_t(*value), *text);
    return true;
}

void SignalHub::decode(const CommFrame &frame, const std::function<void(const Route &, double, const QString &)> &found)
{
    double value;
    QString text;
    for (auto it = exactRoutes.constFind(frame.frameId()); it != exactRoutes.constEnd() && it.key() == frame.frameId(); ++it)
    {
        const Route &route = routes[it.value()];
        if (decodeRoute(route, frame, &value, &text)) found(route, value, text);
    }
    for (int idx : otherRoutes)
    {
        //the file's own J1939 / GMLAN matching decides whether this frame is the message
        const Route &route = routes[idx];
        if (route.resolved.file->messageHandler->findMsgByID(frame.frameId()) != route.resolved.message) continue;
        if (decodeRoute(route, frame, &value, &text)) found(route, value, text);
    }
}

void SignalHub::store(Entry &entry, double value, const QString &text, qint64 frameUs)
{
    SignalValue &v = entry.value;
    v.hasValue = true;
    v.value = value;
    v.text = text;
    v.frameTimeUs = frameUs;
    v.updatedMs = now();
    v.updates++;
}

void SignalHub::appendHistory(Entry &entry, double value, qint64 frameUs)
{
    if (entry.historyMs <= 0 || entry.value.info.isString) return;
    entry.history.append(QPointF(double(frameUs) / 1e6, value));
    //drop what's older than the window, measured from the newest frame of any signal
    const double oldest = double(newestFrameUs) / 1e6 - entry.historyMs / 1000.0;
    while (entry.historyStart < entry.history.size() && entry.history[entry.historyStart].x() < oldest)
        entry.historyStart++;
    if (entry.historyStart > 1024 && entry.historyStart * 2 > entry.history.size())
    {
        entry.history.remove(0, entry.historyStart);
        entry.historyStart = 0;
    }
}

bool SignalHub::advanceClock(qint64 &now, qint64 frameUs)
{
    if (frameUs > now)
    {
        now = frameUs;
        return false;
    }
    if (frameUs < now - BackJumpUs)
    {
        now = frameUs; //time went backwards: a playback started again, or one was played into a loaded log
        return true;
    }
    return false; //a little behind, as frames from another bus can be: "now" stays where it is
}

void SignalHub::clearHistories()
{
    for (Entry &e : entries)
    {
        e.history.clear();
        e.historyStart = 0;
    }
}

void SignalHub::requestHistory(const SignalRef &ref, int ms)
{
    auto it = entries.find(ref);
    if (it == entries.end() || ms <= 0) return;
    it->historyRequests.append(ms);
    it->historyMs = *std::max_element(it->historyRequests.cbegin(), it->historyRequests.cend());
}

void SignalHub::releaseHistory(const SignalRef &ref, int ms)
{
    auto it = entries.find(ref);
    if (it == entries.end()) return;
    it->historyRequests.removeOne(ms);
    it->historyMs = it->historyRequests.isEmpty()
                        ? 0 : *std::max_element(it->historyRequests.cbegin(), it->historyRequests.cend());
    if (it->historyMs == 0)
    {
        it->history.clear();
        it->historyStart = 0;
    }
}

int SignalHub::historyMs(const SignalRef &ref) const
{
    return entries.value(ref).historyMs;
}

int SignalHub::maxHistoryMs() const
{
    int longest = 0;
    for (const Entry &e : entries) longest = std::max(longest, e.historyMs);
    return longest;
}

QVector<QPointF> SignalHub::history(const SignalRef &ref) const
{
    auto it = entries.constFind(ref);
    if (it == entries.constEnd() || it->historyMs <= 0) return {};
    const double oldest = double(newestFrameUs) / 1e6 - it->historyMs / 1000.0;
    int start = it->historyStart;
    while (start < it->history.size() && it->history[start].x() < oldest) start++;
    return it->history.mid(start);
}

void SignalHub::processFrames(const QVector<CommFrame> &frames, int from, int to)
{
    resolve();
    from = std::max(0, from);
    to = std::min(int(frames.count()), to);
    if (from >= to) return;

    bool any = false;
    for (int i = from; i < to; i++)
    {
        const CommFrame &frame = frames.at(i);
        const qint64 us = frameTimeUs(frame);
        if (advanceClock(newestFrameUs, us)) clearHistories(); //playback started again: so do the graphs
        if (routes.isEmpty()) continue;
        decode(frame, [&](const Route &route, double value, const QString &text) {
            auto it = entries.find(route.ref);
            if (it == entries.end()) return;
            store(*it, value, text, us);
            appendHistory(*it, value, us);
            any = true;
        });
    }
    live = true;
    if (any) emit valuesChanged();
}

void SignalHub::reloadFromFrames(const QVector<CommFrame> &frames)
{
    clearValues();
    resolve();
    live = false;
    if (frames.isEmpty()) return;

    //"now" is where the list ends, followed in list order as if the frames came in live: the last frame's time,
    //and graphs only go back as far as the last time the clock jumped backwards (a playback started again)
    int sinceJump = 0;
    for (int i = 0; i < frames.count(); i++)
        if (advanceClock(newestFrameUs, frameTimeUs(frames.at(i)))) sinceJump = i;

    //walk back from the newest frame until every signal has its latest value and graphs have their history
    QSet<SignalRef> needed;
    for (const Route &route : routes) needed.insert(route.ref);
    const qint64 historyFromUs = newestFrameUs - qint64(maxHistoryMs()) * 1000;
    const bool wantHistory = maxHistoryMs() > 0;
    QHash<SignalRef, QVector<QPointF>> backwards;

    bool any = false;
    for (int i = frames.count() - 1; i >= 0; i--)
    {
        const CommFrame &frame = frames.at(i);
        const qint64 us = frameTimeUs(frame);
        const bool inHistory = wantHistory && i >= sinceJump && us >= historyFromUs && us <= newestFrameUs;
        if (needed.isEmpty() && !inHistory) break;
        decode(frame, [&](const Route &route, double value, const QString &text) {
            auto it = entries.find(route.ref);
            if (it == entries.end()) return;
            if (needed.remove(route.ref))
            {
                store(*it, value, text, us);
                it->value.updates = 1;
                any = true;
            }
            if (inHistory && it->historyMs > 0 && !it->value.info.isString
                && us >= newestFrameUs - qint64(it->historyMs) * 1000)
                backwards[route.ref].append(QPointF(double(us) / 1e6, value));
        });
    }
    for (auto it = backwards.begin(); it != backwards.end(); ++it)
    {
        auto entry = entries.find(it.key());
        if (entry == entries.end()) continue;
        QVector<QPointF> points = it.value();
        std::reverse(points.begin(), points.end());
        entry->history = points;
        entry->historyStart = 0;
    }
    if (any) emit valuesChanged();
}

void SignalHub::clearValues()
{
    for (auto it = entries.begin(); it != entries.end(); ++it)
    {
        SignalValue &v = it->value;
        v.hasValue = false;
        v.value = 0.0;
        v.text.clear();
        v.frameTimeUs = 0;
        v.updatedMs = 0;
        v.updates = 0;
        it->history.clear();
        it->historyStart = 0;
    }
    newestFrameUs = 0;
    live = false;
    emit valuesChanged();
}

void SignalHub::framesUpdated(const QVector<CommFrame> &frames, int numFrames)
{
    if (numFrames == -1) clearValues();
    else if (numFrames == -2 || numFrames > frames.count()) reloadFromFrames(frames);
    else if (numFrames > 0) processFrames(frames, frames.count() - numFrames, frames.count());
}
