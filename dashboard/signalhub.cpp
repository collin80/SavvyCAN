#include "signalhub.h"
#include "dbc/dbchandler.h"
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

bool SignalHub::decodeRoute(const Route &route, const CommFrame &frame)
{
    if (route.bus >= 0 && frame.getBus() != route.bus) return false;
    DBC_SIGNAL *sig = route.resolved.signal;
    if (!sig->isSignalInMessage(frame)) return false; //a multiplexed signal this frame doesn't carry

    double value = 0.0;
    QString text;
    if (sig->valType == STRING)
    {
        const QByteArray payload = frame.flexRayDecodePayload();
        int startByte = sig->startBit / 8;
        int bytes = sig->signalSize / 8;
        if (startByte < 0 || bytes <= 0 || startByte + bytes > payload.size()) return false;
        text = QString::fromLatin1(payload.mid(startByte, bytes));
    }
    else
    {
        if (!sig->processAsDouble(frame, value)) return false;
        if (!sig->valList.isEmpty()) sig->getValueString(int64_t(value), text);
    }

    auto it = entries.find(route.ref);
    if (it == entries.end()) return false;
    SignalValue &v = it->value;
    v.hasValue = true;
    v.value = value;
    v.text = text;
    v.frameTimeUs = frameTimeUs(frame);
    v.updatedMs = now();
    v.updates++;
    return true;
}

bool SignalHub::decode(const CommFrame &frame, const QSet<SignalRef> *onlyThese)
{
    bool any = false;
    auto tryRoute = [&](int idx) {
        const Route &route = routes[idx];
        if (onlyThese && !onlyThese->contains(route.ref)) return;
        if (decodeRoute(route, frame)) any = true;
    };

    for (auto it = exactRoutes.constFind(frame.frameId()); it != exactRoutes.constEnd() && it.key() == frame.frameId(); ++it)
        tryRoute(it.value());

    for (int idx : otherRoutes)
    {
        //the file's own J1939 / GMLAN matching decides whether this frame is the message
        const Route &route = routes[idx];
        if (route.resolved.file->messageHandler->findMsgByID(frame.frameId()) != route.resolved.message) continue;
        tryRoute(idx);
    }
    return any;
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
        newestFrameUs = std::max(newestFrameUs, frameTimeUs(frame));
        if (routes.isEmpty()) continue;
        if (decode(frame, nullptr)) any = true;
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

    for (const CommFrame &frame : frames) newestFrameUs = std::max(newestFrameUs, frameTimeUs(frame));

    QSet<SignalRef> needed;
    for (const Route &route : routes) needed.insert(route.ref);

    bool any = false;
    for (int i = frames.count() - 1; i >= 0 && !needed.isEmpty(); i--)
    {
        const CommFrame &frame = frames.at(i);
        if (!decode(frame, &needed)) continue;
        any = true;
        //drop the signals that now have a value, so an older frame can't overwrite them
        for (auto it = needed.begin(); it != needed.end();)
        {
            if (entries.value(*it).value.hasValue) it = needed.erase(it);
            else ++it;
        }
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
