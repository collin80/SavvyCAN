#include "signalhub.h"
#include "dbc/dbchandler.h"
#include <QRegularExpression>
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

// ---------- signals ----------

void SignalHub::addSignal(const SignalRef &ref)
{
    if (!ref.isValid()) return;
    bool isNew = !entries.contains(ref);
    entries[ref].users++;
    if (!isNew) return; //already decoded, perhaps as a derived signal's input
    if (ref.derived) syncInputs();
    resolve();
}

void SignalHub::removeSignal(const SignalRef &ref)
{
    auto it = entries.find(ref);
    if (it == entries.end() || it->users <= 0) return;
    if (--it->users > 0) return;
    if (it->inputUsers > 0) return; //a derived signal still needs it
    entries.erase(it);
    if (ref.derived) syncInputs();
    resolve();
}

void SignalHub::clearSignals()
{
    entries.clear();
    dependents.clear();
    resolve();
}

QList<SignalRef> SignalHub::signalRefs() const
{
    QList<SignalRef> list;
    for (auto it = entries.constBegin(); it != entries.constEnd(); ++it)
        if (it->users > 0) list.append(it.key());
    return list;
}

void SignalHub::setDerivedSignals(const QList<DerivedSignal> &list)
{
    derived.clear();
    for (const DerivedSignal &def : list)
    {
        if (def.name.isEmpty()) continue;
        Derived d;
        d.def = def;
        QString error;
        if (!d.expr.parse(def.expression, &error)) d.error = error;
        else
        {
            for (const QString &name : d.expr.variables())
            {
                auto input = std::find_if(def.inputs.cbegin(), def.inputs.cend(),
                                          [&](const DerivedInput &in) { return in.name == name; });
                if (input == def.inputs.cend())
                {
                    d.error = tr("\"%1\" isn't tied to a signal").arg(name);
                    d.inputs.clear();
                    break;
                }
                d.inputs.append(input->ref);
            }
        }
        derived.insert(def.name, d);
    }
    //derived signals using others: each worked out after those it uses, and none going round in a loop
    QList<DerivedSignal> working;
    QStringList names = derived.keys();
    std::sort(names.begin(), names.end());
    for (const QString &name : std::as_const(names))
    {
        Derived &d = derived[name];
        if (!d.error.isEmpty()) continue;
        DerivedSignal uses = d.def;
        uses.inputs.clear();
        for (const SignalRef &in : std::as_const(d.inputs))
        {
            if (in.derived && !derived.contains(in.signal))
            {
                d.error = tr("there's no derived signal called \"%1\"").arg(in.signal);
                break;
            }
            uses.inputs.append({QString(), in});
        }
        if (d.error.isEmpty()) working.append(uses);
    }
    QList<QStringList> loops;
    derivedOrder = DerivedSignal::evaluationOrder(working, &loops);
    for (const QStringList &loop : std::as_const(loops))
        for (const QString &name : loop)
            derived[name].error = loop.size() == 1 ? tr("its formula uses itself")
                                                   : tr("it uses itself, going round %1").arg(loop.join(", "));
    derivedRank.clear();
    for (int i = 0; i < derivedOrder.size(); i++) derivedRank.insert(derivedOrder[i], i);
    syncInputs();
    resolve();
}

QList<DerivedSignal> SignalHub::derivedSignals() const
{
    QList<DerivedSignal> list;
    for (const Derived &d : derived) list.append(d.def);
    std::sort(list.begin(), list.end(), [](const DerivedSignal &a, const DerivedSignal &b) {
        return a.name.compare(b.name, Qt::CaseInsensitive) < 0;
    });
    return list;
}

void SignalHub::syncInputs()
{
    QHash<SignalRef, int> count;
    QHash<SignalRef, int> historyNeeded;
    dependents.clear();
    //every working formula trigger's inputs (first, so a derived signal only a trigger uses is worked out too)
    triggerDeps.clear();
    for (int t = 0; t < triggers.size(); t++)
    {
        const TriggerState &s = triggers[t];
        if (!s.def.enabled || !s.def.onFormula() || !s.error.isEmpty()) continue;
        QSet<SignalRef> seen;
        for (const SignalRef &in : s.inputs)
        {
            if (seen.contains(in)) continue;
            seen.insert(in);
            count[in]++;
            triggerDeps.insert(in, t);
        }
    }
    //what every derived signal on show needs: its inputs decoded, with as much history as it keeps. A derived
    //signal used by another is needed too, keeping as much as its users: so users first, in reverse derivedOrder
    for (qsizetype k = derivedOrder.size() - 1; k >= 0; k--)
    {
        const QString &name = derivedOrder[k];
        auto d = derived.constFind(name);
        const SignalRef ref = d->def.ref();
        auto e = entries.constFind(ref);
        if ((e == entries.constEnd() || e->users <= 0) && count.value(ref) <= 0) continue;
        int keeps = historyNeeded.value(ref);
        if (e != entries.constEnd())
            for (int request : e->historyRequests) keeps = std::max(keeps, request);
        QSet<SignalRef> seen;
        for (const SignalRef &in : d->inputs)
        {
            if (seen.contains(in)) continue;
            seen.insert(in);
            count[in]++;
            historyNeeded[in] = std::max(historyNeeded.value(in), keeps);
            dependents.insert(in, name);
        }
    }
    for (auto c = count.constBegin(); c != count.constEnd(); ++c)
        if (!entries.contains(c.key())) entries.insert(c.key(), Entry());
    for (auto it = entries.begin(); it != entries.end();)
    {
        it->inputUsers = count.value(it.key());
        it->inputHistoryMs = historyNeeded.value(it.key());
        updateHistoryMs(*it);
        if (it->users <= 0 && it->inputUsers <= 0) it = entries.erase(it);
        else ++it;
    }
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
        if (it->users > 0 && !it->value.found) missing.append(it.key());
    }
    return missing;
}

QString SignalHub::problem(const SignalRef &ref) const
{
    auto it = entries.constFind(ref);
    if (!ref.derived)
    {
        if (it != entries.constEnd() && it->value.found) return QString();
        return tr("Not in any loaded DBC file");
    }
    auto d = derived.constFind(ref.signal);
    if (d == derived.constEnd()) return tr("This dashboard has no derived signal called \"%1\"").arg(ref.signal);
    if (!d->error.isEmpty()) return d->error;
    for (int k = 0; k < d->inputs.size(); k++)
    {
        auto in = entries.constFind(d->inputs[k]);
        const QString name = d->expr.variables().value(k);
        if ((in == entries.constEnd() || !in->value.found) && d->inputs[k].derived)
            return tr("%1, a derived signal, doesn't work: %2").arg(name, problem(d->inputs[k]));
        if (in == entries.constEnd() || !in->value.found)
            return tr("%1 isn't in the loaded DBC files (%2)").arg(name, d->inputs[k].fullName());
        if (in->value.info.isString) return tr("%1 is a text signal, not a number").arg(name);
    }
    return QString();
}

QString SignalHub::valueName(const SignalRef &ref, qint64 rawValue) const
{
    ResolvedSignal resolved = resolveSignal(ref, dbcHandler);
    if (!resolved.ok()) return QString();
    for (const DBC_VAL_ENUM_ENTRY &entry : resolved.signal->valList)
        if (entry.value == rawValue) return entry.descript;
    return QString();
}

void SignalHub::resolve()
{
    routes.clear();
    exactRoutes.clear();
    otherRoutes.clear();
    bool changed = false;

    for (auto it = entries.begin(); it != entries.end(); ++it)
    {
        if (it.key().derived) continue;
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
        info.bits = sig->signalSize;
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

    //derived signals, now their inputs are looked up: each after the derived signals it uses
    QVector<SignalRef> derivedKeys;
    for (auto it = entries.constBegin(); it != entries.constEnd(); ++it)
        if (it.key().derived) derivedKeys.append(it.key());
    std::sort(derivedKeys.begin(), derivedKeys.end(), [this](const SignalRef &a, const SignalRef &b) {
        return derivedRank.value(a.signal, -1) < derivedRank.value(b.signal, -1);
    });
    for (const SignalRef &key : std::as_const(derivedKeys))
    {
        auto it = entries.find(key);
        SignalValue &v = it->value;
        auto d = derived.constFind(it.key().signal);
        bool ok = d != derived.constEnd() && d->error.isEmpty();
        SignalInfo info;
        if (d != derived.constEnd())
        {
            info.unit = d->def.unit;
            info.formula = d->def.expression;
            info.factor = 0.01; //two decimal places unless the widget says otherwise
            if (d->def.hasRange)
            {
                info.min = d->def.min;
                info.max = d->def.max;
            }
            for (const SignalRef &in : d->inputs)
            {
                auto input = entries.constFind(in);
                if (input == entries.constEnd() || !input->value.found || input->value.info.isString)
                {
                    ok = false;
                    continue;
                }
                if (info.messageId == 0) info.messageId = input->value.info.messageId;
            }
        }
        if (v.found != ok) changed = true;
        v.found = ok;
        v.info = info;
    }

    if (changed) emit signalsResolved();
}

// ---------- decoding ----------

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

bool SignalHub::evaluateDerived(const QString &name, qint64 frameUs, bool withHistory)
{
    auto d = derived.constFind(name);
    if (d == derived.constEnd() || !d->error.isEmpty()) return false;
    auto e = entries.find(d->def.ref());
    if (e == entries.end()) return false;
    QVector<double> values;
    values.reserve(d->inputs.size());
    for (const SignalRef &in : d->inputs)
    {
        auto input = entries.constFind(in);
        if (input == entries.constEnd() || !input->value.hasValue || input->value.info.isString) return false;
        values.append(input->value.value);
    }
    const double result = d->expr.evaluate(values);
    if (!std::isfinite(result)) return false; //0/0, or dividing by an input that's 0: keep the last value
    store(*e, result, QString(), frameUs);
    if (withHistory) appendHistory(*e, result, frameUs);
    return true;
}

void SignalHub::evaluateChanged(const QVector<QString> &changed, qint64 us, QVector<int> &changedTriggers)
{
    QSet<QString> pending(changed.cbegin(), changed.cend());
    for (const QString &name : std::as_const(derivedOrder))
    {
        if (!pending.remove(name)) continue;
        if (evaluateDerived(name, us, true))
        {
            //a new value: the derived signals and triggers using it are worked out next
            const SignalRef ref = SignalRef::derivedSignal(name);
            for (auto dep = dependents.constFind(ref); dep != dependents.constEnd() && dep.key() == ref; ++dep)
                pending.insert(dep.value());
            for (auto dep = triggerDeps.constFind(ref); dep != triggerDeps.constEnd() && dep.key() == ref; ++dep)
                if (!changedTriggers.contains(dep.value())) changedTriggers.append(dep.value());
        }
        if (pending.isEmpty()) break;
    }
}

void SignalHub::rebuildDerived()
{
    //in derivedOrder, so a derived signal another one uses has its value and history first
    for (const QString &name : std::as_const(derivedOrder))
    {
        auto d = derived.constFind(name);
        auto e = entries.find(d->def.ref());
        if (e == entries.end() || (e->users <= 0 && e->inputUsers <= 0) || d->inputs.isEmpty()) continue;

        //the latest value, from the inputs' latest
        QVector<double> values;
        qint64 latest = 0;
        bool all = true;
        for (const SignalRef &in : d->inputs)
        {
            auto input = entries.constFind(in);
            if (input == entries.constEnd() || !input->value.hasValue || input->value.info.isString)
            {
                all = false;
                break;
            }
            values.append(input->value.value);
            latest = std::max(latest, input->value.frameTimeUs);
        }
        if (all)
        {
            const double result = d->expr.evaluate(values);
            if (std::isfinite(result))
            {
                store(*e, result, QString(), latest);
                e->value.updates = 1;
            }
        }

        //history: every time an input changed, once all of them have a value
        e->history.clear();
        e->historyStart = 0;
        if (e->historyMs <= 0) continue;
        struct Event
        {
            double x;
            int input;
            double value;
        };
        QVector<Event> events;
        for (int k = 0; k < d->inputs.size(); k++)
        {
            auto input = entries.constFind(d->inputs[k]);
            if (input == entries.constEnd()) continue;
            for (int i = input->historyStart; i < input->history.size(); i++)
                events.append({input->history[i].x(), k, input->history[i].y()});
        }
        std::stable_sort(events.begin(), events.end(), [](const Event &a, const Event &b) { return a.x < b.x; });
        QVector<double> held(d->inputs.size(), 0.0);
        QVector<bool> have(d->inputs.size(), false);
        int haveCount = 0;
        const double fromS = double(historyFromUs(e->historyMs)) / 1e6;
        const double toS = double(historyToUs(e->historyMs)) / 1e6;
        for (int j = 0; j < events.size();)
        {
            const double x = events[j].x;
            for (; j < events.size() && events[j].x == x; j++)
            {
                const Event &ev = events[j];
                held[ev.input] = ev.value;
                if (!have[ev.input])
                {
                    have[ev.input] = true;
                    haveCount++;
                }
            }
            if (haveCount < d->inputs.size() || x < fromS || x > toS) continue;
            const double result = d->expr.evaluate(held);
            if (std::isfinite(result)) e->history.append(QPointF(x, result));
        }
    }
}

// ---------- history ----------

qint64 SignalHub::historyFromUs(int ms) const
{
    return reviewing ? newestFrameUs - qint64(ms) * 500 : newestFrameUs - qint64(ms) * 1000;
}

qint64 SignalHub::historyToUs(int ms) const
{
    return reviewing ? newestFrameUs + qint64(ms) * 500 : newestFrameUs;
}

void SignalHub::appendHistory(Entry &entry, double value, qint64 frameUs)
{
    if (entry.historyMs <= 0 || entry.value.info.isString) return;
    entry.history.append(QPointF(double(frameUs) / 1e6, value));
    //drop what's older than the window, measured from the newest frame of any signal
    const double oldest = double(historyFromUs(entry.historyMs)) / 1e6;
    while (entry.historyStart < entry.history.size() && entry.history[entry.historyStart].x() < oldest)
        entry.historyStart++;
    if (entry.historyStart > 1024 && entry.historyStart * 2 > entry.history.size())
    {
        entry.history.remove(0, entry.historyStart);
        entry.historyStart = 0;
    }
}

FrameClock::Step FrameClock::step(qint64 us, bool received)
{
    if (!started)
    {
        started = true;
        clockUs = us;
        return Normal;
    }
    if (us >= clockUs - BackUs && us <= clockUs + AheadUs)
    {
        //on, or a little behind as frames from another bus can be ("now" stays where it is)
        if (us > clockUs) clockUs = us;
        if (received) pending = 0;
        return Normal;
    }
    if (!received) return Stray; //stamped by this computer, whose clock no longer matches the adapter's
    if (pending > 0 && us >= pendingUs - BackUs && us <= pendingUs + AgreeAheadUs) pending++;
    else pending = 1;
    pendingUs = us;
    if (pending < AgreeFrames) return Stray;
    pending = 0;
    const bool back = us < clockUs;
    clockUs = us;
    return back ? JumpedBack : JumpedAhead;
}

qint64 SignalHub::realTimeUs(qint64 hubUs) const
{
    for (int i = int(skews.size()) - 1; i >= 0; i--)
        if (hubUs >= skews[i].first) return hubUs + skews[i].second;
    return hubUs;
}

void SignalHub::resetClock()
{
    clock.reset();
    skewUs = 0;
    skews.clear();
    pendingFrames.clear();
    lastFrameMs = -1;
    lastRxUs = 0;
}

void SignalHub::clearHistories()
{
    for (Entry &e : entries)
    {
        e.history.clear();
        e.historyStart = 0;
    }
}

void SignalHub::updateHistoryMs(Entry &entry)
{
    int ms = entry.inputHistoryMs;
    for (int request : entry.historyRequests) ms = std::max(ms, request);
    entry.historyMs = ms;
    if (ms == 0)
    {
        entry.history.clear();
        entry.historyStart = 0;
    }
}

void SignalHub::requestHistory(const SignalRef &ref, int ms)
{
    auto it = entries.find(ref);
    if (it == entries.end() || ms <= 0) return;
    it->historyRequests.append(ms);
    updateHistoryMs(*it);
    if (ref.derived) syncInputs(); //its inputs keep as much
}

void SignalHub::releaseHistory(const SignalRef &ref, int ms)
{
    auto it = entries.find(ref);
    if (it == entries.end()) return;
    it->historyRequests.removeOne(ms);
    updateHistoryMs(*it);
    if (ref.derived) syncInputs();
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
    const double oldest = double(historyFromUs(it->historyMs)) / 1e6;
    int start = it->historyStart;
    while (start < it->history.size() && it->history[start].x() < oldest) start++;
    return it->history.mid(start);
}

// ---------- raw messages ----------

void SignalHub::addMessage(const MessageRef &ref, int windowMs)
{
    if (!ref.isValid()) return;
    MessageEntry &e = messages[ref];
    e.users++;
    windowMs = std::max(windowMs, 1000);
    e.windows.append(windowMs);
    e.windowMs = std::max(e.windowMs, windowMs);
}

void SignalHub::removeMessage(const MessageRef &ref, int windowMs)
{
    auto it = messages.find(ref);
    if (it == messages.end() || it->users <= 0) return;
    if (--it->users <= 0)
    {
        messages.erase(it);
        return;
    }
    it->windows.removeOne(std::max(windowMs, 1000));
    it->windowMs = 0;
    for (int w : it->windows) it->windowMs = std::max(it->windowMs, w);
}

QList<MessageRef> SignalHub::messageRefs() const
{
    return messages.keys();
}

MessageState SignalHub::message(const MessageRef &ref) const
{
    return messages.value(ref).state;
}

qint64 SignalHub::bitAgeMs(const MessageRef &ref, int bit) const
{
    auto it = messages.constFind(ref);
    if (it == messages.constEnd() || bit < 0 || bit >= it->changedUs.size()) return -1;
    if (it->changedUs[bit] == NeverUs) return -1;
    if (live && it->changedMs[bit] > 0) return std::max<qint64>(0, now() - it->changedMs[bit]);
    return std::max<qint64>(0, (newestFrameUs - it->changedUs[bit]) / 1000);
}

MessageRate SignalHub::messageRate(const MessageRef &ref, int windowMs) const
{
    MessageRate rate;
    auto it = messages.constFind(ref);
    if (it == messages.constEnd() || !it->state.hasValue) return rate;
    const qint64 toUs = newestFrameUs;
    const qint64 fromUs = toUs - qint64(std::max(windowMs, 1)) * 1000;
    qint64 last = 0;
    bool haveLast = false;
    double sum = 0.0, sumSq = 0.0;
    int gaps = 0;
    for (int i = it->timesStart; i < it->times.size(); i++)
    {
        const qint64 t = it->times[i];
        if (t < fromUs || t > toUs) continue;
        rate.frames++;
        if (haveLast)
        {
            const double gap = double(t - last) / 1000.0;
            sum += gap;
            sumSq += gap * gap;
            gaps++;
            rate.longestGapMs = std::max(rate.longestGapMs, gap);
        }
        last = t;
        haveLast = true;
    }
    //the time since the last frame counts as a gap too, so a message that stops shows it
    const qint64 lastUs = haveLast ? last : it->state.frameTimeUs;
    rate.longestGapMs = std::max(rate.longestGapMs, double(std::max<qint64>(0, toUs - lastUs)) / 1000.0);
    if (gaps > 0)
    {
        rate.periodMs = sum / gaps;
        rate.jitterMs = std::sqrt(std::max(0.0, sumSq / gaps - rate.periodMs * rate.periodMs));
    }
    //per second: frames over the whole window once it's full; until then the gaps since the first frame, over the
    //time since it (so a steady 10 Hz shows 10 from the second frame on, and falls once frames stop)
    if (it->hasFirst && it->firstUs > fromUs)
    {
        const double span = double(toUs - it->firstUs) / 1e6;
        if (span > 0.0) rate.perSecond = std::max(0, rate.frames - 1) / span;
    }
    else rate.perSecond = rate.frames / (double(toUs - fromUs) / 1e6);
    return rate;
}

qint64 SignalHub::messageGapUs(const MessageRef &ref) const
{
    auto it = messages.constFind(ref);
    if (it == messages.constEnd() || !it->state.hasValue) return -1;
    return std::max<qint64>(0, newestFrameUs - it->state.frameTimeUs);
}

bool SignalHub::isMessageMissing(const MessageRef &ref, int periods, int expectedMs) const
{
    auto it = messages.constFind(ref);
    if (it == messages.constEnd() || !it->state.hasValue) return false;
    const double periodUs = expectedMs > 0 ? expectedMs * 1000.0 : it->state.periodUs;
    if (periodUs <= 0.0) return false; //one frame so far: no period to judge by
    return double(newestFrameUs - it->state.frameTimeUs) > std::max(periods, 1) * periodUs;
}

bool SignalHub::isMessageStale(const MessageRef &ref, int staleMs) const
{
    if (staleMs <= 0) return false;
    auto it = messages.constFind(ref);
    if (it == messages.constEnd() || !it->state.hasValue) return false;
    if (newestFrameUs - it->state.frameTimeUs > qint64(staleMs) * 1000) return true;
    if (live && now() - it->state.updatedMs > staleMs) return true;
    return false;
}

namespace {
DBC_MESSAGE *findDbcMessage(DBCHandler *handler, const MessageRef &ref, DBCFile **fileOut = nullptr)
{
    if (!handler || !ref.isValid()) return nullptr;
    for (int i = 0; i < handler->getFileCount(); i++)
    {
        DBCFile *file = handler->getFileByIdx(i);
        if (!file || !file->messageHandler) continue;
        const int fileBus = file->getAssocBus();
        if (ref.bus >= 0 && fileBus >= 0 && fileBus != ref.bus) continue;
        DBC_MESSAGE *msg = file->messageHandler->findMsgByID(ref.id);
        if (!msg) continue;
        if (fileOut) *fileOut = file;
        return msg;
    }
    return nullptr;
}
}

QString SignalHub::messageName(const MessageRef &ref) const
{
    DBC_MESSAGE *msg = findDbcMessage(dbcHandler, ref);
    return msg ? msg->name : QString();
}

QString SignalHub::messageTitle(const MessageRef &ref) const
{
    if (!ref.isValid()) return QString();
    const QString name = messageName(ref);
    return name.isEmpty() ? ref.fullName() : QString("%1 (%2)").arg(name, ref.fullName());
}

QVector<int> SignalHub::signalBits(int startBit, int size, bool intel)
{
    QVector<int> bits;
    if (size <= 0 || startBit < 0) return bits;
    size = std::min(size, 64);
    bits.reserve(size);
    if (intel)
    {
        for (int i = size - 1; i >= 0; i--) bits.append(startBit + i);
        return bits;
    }
    int bit = startBit;
    for (int i = 0; i < size; i++)
    {
        bits.append(bit);
        if (bit % 8 == 0) bit += 15;
        else bit--;
    }
    return bits;
}

QList<MessageLayoutSignal> SignalHub::messageLayout(const MessageRef &ref) const
{
    QList<MessageLayoutSignal> list;
    DBC_MESSAGE *msg = findDbcMessage(dbcHandler, ref);
    if (!msg || !msg->sigHandler) return list;
    auto it = messages.constFind(ref);
    const bool haveFrame = it != messages.constEnd() && it->state.hasValue;
    //FlexRay DBC files put the cycle count in front of the payload
    const int shift = haveFrame && it->lastFrame.isFlexRay() ? 8 : 0;
    for (DBC_SIGNAL *sig : msg->sigHandler->getSignalsAsList())
    {
        if (!sig) continue;
        if (sig->isMultiplexed && (!haveFrame || !sig->isSignalInMessage(it->lastFrame))) continue;
        MessageLayoutSignal s;
        s.name = sig->name;
        for (int bit : signalBits(sig->startBit, sig->signalSize, sig->intelByteOrder))
            if (bit - shift >= 0) s.bits.append(bit - shift);
        if (!s.bits.isEmpty()) list.append(s);
    }
    std::sort(list.begin(), list.end(), [](const MessageLayoutSignal &a, const MessageLayoutSignal &b) {
        return *std::min_element(a.bits.cbegin(), a.bits.cend()) < *std::min_element(b.bits.cbegin(), b.bits.cend());
    });
    return list;
}

bool SignalHub::feedMessages(const CommFrame &frame, qint64 frameUs, qint64 nowUs, bool liveFrame)
{
    if (messages.isEmpty() || !frame.isDataFrame()) return false;
    bool any = false;
    auto exact = messages.find(MessageRef::of(frame.frameId(), frame.getBus()));
    if (exact != messages.end())
    {
        updateMessage(*exact, frame, frameUs, nowUs, liveFrame);
        any = true;
    }
    auto anyBus = messages.find(MessageRef::of(frame.frameId(), -1));
    if (anyBus != messages.end())
    {
        updateMessage(*anyBus, frame, frameUs, nowUs, liveFrame);
        any = true;
    }
    return any;
}

void SignalHub::updateMessage(MessageEntry &e, const CommFrame &frame, qint64 frameUs, qint64 nowUs, bool liveFrame)
{
    MessageState &m = e.state;
    const QByteArray payload = frame.payload();
    const int bits = int(std::max(payload.size(), m.payload.size())) * 8;
    if (e.changedUs.size() < bits)
    {
        e.changedUs.resize(bits, NeverUs);
        e.changedMs.resize(bits, 0);
    }
    if (m.hasValue)
    {
        const qint64 ms = liveFrame ? std::max<qint64>(1, now()) : 0;
        for (int byte = 0; byte * 8 < bits; byte++)
        {
            const quint8 was = byte < m.payload.size() ? quint8(m.payload[byte]) : 0;
            const quint8 is = byte < payload.size() ? quint8(payload[byte]) : 0;
            quint8 diff = was ^ is;
            for (int b = 0; diff; b++, diff >>= 1)
            {
                if (!(diff & 1)) continue;
                e.changedUs[byte * 8 + b] = frameUs;
                e.changedMs[byte * 8 + b] = ms;
            }
        }
        m.previous = m.payload;
    }
    m.payload = payload;
    e.lastFrame = frame;
    m.hasValue = true;
    m.bus = frame.getBus();
    m.extended = frame.hasExtendedFrameFormat();
    m.frameTimeUs = frameUs;
    m.updatedMs = now();
    m.frames++;
    if (!e.hasFirst)
    {
        e.hasFirst = true;
        e.firstUs = frameUs;
    }

    e.times.append(frameUs);
    const qint64 oldest = nowUs - qint64(std::max(e.windowMs, 1000)) * 1000;
    while (e.timesStart < e.times.size() && e.times[e.timesStart] < oldest) e.timesStart++;
    if (e.timesStart > 1024 && e.timesStart * 2 > e.times.size())
    {
        e.times.remove(0, e.timesStart);
        e.timesStart = 0;
    }
    const int kept = int(e.times.size()) - e.timesStart;
    if (kept >= 2) m.periodUs = double(e.times.last() - e.times[e.timesStart]) / (kept - 1);
}

void SignalHub::messagesClockJumped()
{
    //a playback started again: frame times and change times start again, the payload stays as it was
    for (MessageEntry &e : messages)
    {
        e.times.clear();
        e.timesStart = 0;
        e.hasFirst = false;
        e.changedUs.fill(NeverUs);
        e.changedMs.fill(0);
    }
}

void SignalHub::replayMessages(const QVector<CommFrame> &frames, int end)
{
    if (messages.isEmpty()) return;
    FrameClock clock;
    int held = -1; //a far-off frame, until the next received one says what it was (as processFrames does)
    end = std::min(end, int(frames.count()));
    for (int i = 0; i < end; i++)
    {
        const CommFrame &frame = frames.at(i);
        const qint64 us = frameTimeUs(frame);
        const bool received = frame.isReceived();
        const FrameClock::Step step = clock.step(us, received);
        if (step == FrameClock::Stray && !received)
        {
            feedMessages(frame, clock.now(), clock.now(), false);
            continue;
        }
        if (held >= 0 && (step == FrameClock::Normal ? received : step == FrameClock::Stray))
        {
            feedMessages(frames.at(held), clock.now(), clock.now(), false); //a stray: taken as now
            held = -1;
        }
        if (step == FrameClock::Stray)
        {
            held = i;
            continue;
        }
        if (step == FrameClock::JumpedBack) messagesClockJumped();
        if (held >= 0) feedMessages(frames.at(held), std::min(frameTimeUs(frames.at(held)), clock.now()), clock.now(), false);
        held = -1;
        feedMessages(frame, us, clock.now(), false);
    }
}

void SignalHub::clearMessageValues()
{
    for (MessageEntry &e : messages)
    {
        e.state = MessageState();
        e.lastFrame = CommFrame();
        e.changedUs.clear();
        e.changedMs.clear();
        e.times.clear();
        e.timesStart = 0;
        e.hasFirst = false;
        e.firstUs = 0;
    }
}

// ---------- frames ----------

void SignalHub::processFrames(const QVector<CommFrame> &frames, int from, int to, qint64 offsetUs)
{
    resolve();
    reviewing = false; //new frames: back to live
    from = std::max(0, from);
    to = std::min(int(frames.count()), to);
    if (from >= to) return;

    bool any = false;
    for (int i = from; i < to; i++)
    {
        const CommFrame &frame = frames.at(i);
        const qint64 us = frameTimeUs(frame) - offsetUs;
        const bool received = frame.isReceived();
        switch (clock.step(us, received))
        {
        case FrameClock::Normal:
            if (received)
            {
                flushStrays(any); //the far-off frame before it was a stray after all
                lastFrameMs = now();
                lastRxUs = us;
            }
            newestFrameUs = clock.now() - skewUs;
            processFrame(frame, us - skewUs, any);
            break;
        case FrameClock::Stray:
            if (received)
            {
                //held until the next received frame says whether it's a stray or the start of a jump
                if (clock.pendingFrames() == 1) flushStrays(any);
                pendingFrames.append(frame);
            }
            else processFrame(frame, newestFrameUs, any); //its values count, its time doesn't: it's taken as now
            break;
        case FrameClock::JumpedBack:
            //a playback started again: so do the graphs, raw messages' times and the triggers' hold and cooldown
            //times, from the frame that began it
            skewUs = 0;
            skews.clear();
            newestFrameUs = clock.now();
            clearHistories();
            messagesClockJumped();
            resetTriggerStates();
            for (const CommFrame &p : std::as_const(pendingFrames))
                processFrame(p, std::min(frameTimeUs(p) - offsetUs, newestFrameUs), any);
            pendingFrames.clear();
            processFrame(frame, us, any);
            lastFrameMs = now();
            lastRxUs = us;
            break;
        case FrameClock::JumpedAhead:
        {
            //ahead by as much time as really passed (a gap in a log, a quiet bus), or by more: the adapter's clock
            //jumped, and what's more is taken out of frame times from here on, so graphs, rates and "missing"
            //carry on instead of seeing a gap that never was
            //(measured from the last received frame: sent ones may be stamped by another clock)
            const qint64 jumpUs = us - lastRxUs;
            const qint64 passedUs = lastFrameMs >= 0 ? std::max<qint64>(0, now() - lastFrameMs) * 1000 : jumpUs;
            if (jumpUs - passedUs > FrameClock::AheadUs)
            {
                skewUs += jumpUs - passedUs;
                skews.append({clock.now() - skewUs, skewUs});
            }
            newestFrameUs = clock.now() - skewUs;
            for (const CommFrame &p : std::as_const(pendingFrames))
                processFrame(p, std::min(frameTimeUs(p) - offsetUs - skewUs, newestFrameUs), any);
            pendingFrames.clear();
            processFrame(frame, us - skewUs, any);
            lastFrameMs = now();
            lastRxUs = us;
            break;
        }
        }
    }
    live = true;
    if (any) emit valuesChanged();
}

void SignalHub::flushStrays(bool &any)
{
    for (const CommFrame &p : std::as_const(pendingFrames)) processFrame(p, newestFrameUs, any);
    pendingFrames.clear();
}

void SignalHub::processFrame(const CommFrame &frame, qint64 us, bool &any)
{
    {
        if (feedMessages(frame, us, newestFrameUs, true)) any = true; //raw messages, whatever the DBC files say
        if (!triggerMessages.isEmpty()) checkMissingTriggers(us);
        if (dtc.isActive() && dtc.feed(frame, us)) //DTC replies, whatever signals there are
        {
            any = true;
            if (!dtc.appeared().isEmpty()) checkDtcTriggers(us);
        }
        if (routes.isEmpty()) return;
        QVector<QString> changedDerived;
        QVector<int> changedTriggers;
        decode(frame, [&](const Route &route, double value, const QString &text) {
            auto it = entries.find(route.ref);
            if (it == entries.end()) return;
            store(*it, value, text, us);
            appendHistory(*it, value, us);
            any = true;
            for (auto dep = triggerDeps.constFind(route.ref); dep != triggerDeps.constEnd() && dep.key() == route.ref; ++dep)
                if (!changedTriggers.contains(dep.value())) changedTriggers.append(dep.value());
            if (dependents.isEmpty()) return;
            for (auto dep = dependents.constFind(route.ref); dep != dependents.constEnd() && dep.key() == route.ref; ++dep)
                if (!changedDerived.contains(dep.value())) changedDerived.append(dep.value());
        });
        //once per frame, after all of its signals: two inputs in the same frame give one new value, not two
        if (!changedDerived.isEmpty()) evaluateChanged(changedDerived, us, changedTriggers);
        for (int t : changedTriggers) evaluateTrigger(t, us);
    }
}

bool SignalHub::walkBack(const QVector<CommFrame> &frames, int end, int historyEnd, int sinceJump)
{
    QSet<SignalRef> needed;
    for (const Route &route : routes) needed.insert(route.ref);
    const int longest = maxHistoryMs();
    const bool wantHistory = longest > 0;
    const qint64 fromUs = historyFromUs(longest), toUs = historyToUs(longest);
    QHash<SignalRef, QVector<QPointF>> backwards;

    bool any = false;
    for (int i = historyEnd - 1; i >= 0; i--)
    {
        const CommFrame &frame = frames.at(i);
        const qint64 us = frameTimeUs(frame);
        const bool forValue = i < end;
        const bool inHistory = wantHistory && i >= sinceJump && us >= fromUs && us <= toUs;
        if (!inHistory)
        {
            if (!forValue) continue;
            if (needed.isEmpty()) break;
        }
        decode(frame, [&](const Route &route, double value, const QString &text) {
            auto it = entries.find(route.ref);
            if (it == entries.end()) return;
            if (forValue && needed.remove(route.ref))
            {
                store(*it, value, text, us);
                it->value.updates = 1;
                any = true;
            }
            if (inHistory && it->historyMs > 0 && !it->value.info.isString
                && us >= historyFromUs(it->historyMs) && us <= historyToUs(it->historyMs))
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
    return any;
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
    FrameClock listClock;
    for (int i = 0; i < frames.count(); i++)
    {
        //a jump back starts with the first of the frames that agreed on it
        if (listClock.step(frameTimeUs(frames.at(i)), frames.at(i).isReceived()) == FrameClock::JumpedBack)
            sinceJump = std::max(0, i - FrameClock::AgreeFrames + 1);
    }
    newestFrameUs = listClock.now();
    clock = listClock; //frames that come next carry on from here

    //walk back from the newest frame until every signal has its latest value and graphs have their history
    bool any = walkBack(frames, frames.count(), frames.count(), sinceJump);
    if (!messages.isEmpty()) //raw messages: in order, as they would have come live
    {
        replayMessages(frames, frames.count());
        any = true;
    }
    if (dtc.isActive()) //DTCs: every reply since the clock last jumped back, in order
    {
        for (int i = sinceJump; i < frames.count(); i++) dtc.feed(frames.at(i), frameTimeUs(frames.at(i)));
        any = true;
    }
    rebuildDerived();
    if (any) emit valuesChanged();
}

void SignalHub::reviewFrames(const QVector<CommFrame> &frames, qint64 atUs)
{
    clearValues();
    resolve();
    live = false;
    reviewing = true;
    newestFrameUs = atUs;
    if (frames.isEmpty()) return;

    //the moment is where the list first goes past it, so in a list that plays the same log twice it's the first time
    int end = frames.count();
    for (int i = 0; i < frames.count(); i++)
    {
        if (frameTimeUs(frames.at(i)) > atUs)
        {
            end = i;
            break;
        }
    }
    FrameClock listClock;
    int sinceJump = 0;
    for (int i = 0; i < end; i++)
    {
        if (listClock.step(frameTimeUs(frames.at(i)), frames.at(i).isReceived()) == FrameClock::JumpedBack)
            sinceJump = std::max(0, i - FrameClock::AgreeFrames + 1);
    }
    //graphs also show what came after the moment, up to half their time, unless the clock jumps back first
    const qint64 toUs = historyToUs(maxHistoryMs());
    int historyEnd = end;
    while (historyEnd < frames.count())
    {
        const qint64 us = frameTimeUs(frames.at(historyEnd));
        if (us > toUs || listClock.step(us, frames.at(historyEnd).isReceived()) == FrameClock::JumpedBack) break;
        historyEnd++;
    }

    walkBack(frames, end, historyEnd, sinceJump);
    replayMessages(frames, end);
    if (dtc.isActive()) //DTCs as they stood at the moment
        for (int i = sinceJump; i < end; i++) dtc.feed(frames.at(i), frameTimeUs(frames.at(i)));
    rebuildDerived();
    emit valuesChanged();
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
    clearMessageValues();
    newestFrameUs = 0;
    resetClock();
    dtc.clear();
    live = false;
    reviewing = false;
    emit valuesChanged();
}

void SignalHub::framesUpdated(const QVector<CommFrame> &frames, int numFrames)
{
    if (numFrames == -1) //a new capture: the old one's trigger hits and states go too
    {
        clearValues();
        hits.clear();
        resetTriggerStates();
    }
    else if (numFrames == -2 || numFrames > frames.count()) reloadFromFrames(frames);
    else if (numFrames > 0) processFrames(frames, frames.count() - numFrames, frames.count());
}

// ---------- triggers ----------

void SignalHub::setTriggers(const QList<DashTrigger> &list)
{
    triggers.clear();
    for (const DashTrigger &def : list)
    {
        TriggerState s;
        s.def = def;
        if (def.onFormula())
        {
            QString error;
            if (!s.expr.parse(def.expression, &error)) s.error = error;
            else
            {
                for (const QString &name : s.expr.variables())
                {
                    auto input = std::find_if(def.inputs.cbegin(), def.inputs.cend(),
                                              [&](const DerivedInput &in) { return in.name == name; });
                    if (input == def.inputs.cend())
                    {
                        s.error = tr("\"%1\" isn't tied to a signal").arg(name);
                        s.inputs.clear();
                        break;
                    }
                    s.inputs.append(input->ref);
                }
                if (s.error.isEmpty() && s.inputs.isEmpty()) s.error = tr("the formula uses no signals");
            }
        }
        triggers.append(s);
    }
    //DTC triggers need the tracker working, whether or not a widget shows DTCs
    bool needsTracker = false;
    for (const TriggerState &s : triggers) needsTracker = needsTracker || (s.def.enabled && s.def.onDtc);
    if (needsTracker != dtcForTriggers)
    {
        dtcForTriggers = needsTracker;
        if (needsTracker) dtc.addUser();
        else dtc.removeUser();
    }
    //"message missing" triggers follow their messages like a raw message widget
    //(the new ones first, so a message kept by both keeps what it has seen)
    const QList<MessageRef> oldMessages = triggerMessages;
    triggerMessages.clear();
    for (const TriggerState &s : triggers)
    {
        if (!s.def.enabled || !s.def.onMissing || !s.def.missingMessage.isValid()) continue;
        addMessage(s.def.missingMessage);
        triggerMessages.append(s.def.missingMessage);
    }
    for (const MessageRef &ref : oldMessages) removeMessage(ref);
    syncInputs();
    resolve();
}

QList<DashTrigger> SignalHub::triggerList() const
{
    QList<DashTrigger> list;
    for (const TriggerState &s : triggers) list.append(s.def);
    return list;
}

QString SignalHub::triggerProblem(int index) const
{
    if (index < 0 || index >= triggers.size()) return QString();
    const TriggerState &s = triggers[index];
    if (!s.def.enabled || s.def.onDtc) return QString();
    if (s.def.onMissing)
        return s.def.missingMessage.isValid() ? QString() : tr("no message chosen");
    if (!s.error.isEmpty()) return s.error;
    for (int k = 0; k < s.inputs.size(); k++)
    {
        auto in = entries.constFind(s.inputs[k]);
        if (in == entries.constEnd() || !in->value.found)
            return tr("%1 isn't in the loaded DBC files (%2)").arg(s.expr.variables().value(k), s.inputs[k].fullName());
        if (in->value.info.isString) return tr("%1 is a text signal, not a number").arg(s.expr.variables().value(k));
    }
    return QString();
}

bool SignalHub::dtcMatches(const QString &patterns, const DtcEntry &entry)
{
    //patterns apart by commas or spaces; "SPN 110 FMI 0" (J1939) is one pattern, spaces and all
    static const QRegularExpression token("SPN\\s*[0-9*?]+(?:\\s*FMI\\s*[0-9*?]+)?|[^,;\\s]+",
                                          QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression spn("SPN\\s*", QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression fmi("\\s*FMI\\s*", QRegularExpression::CaseInsensitiveOption);
    QStringList list;
    for (auto it = token.globalMatch(patterns); it.hasNext();)
    {
        QString p = it.next().captured(0);
        if (p.startsWith("SPN", Qt::CaseInsensitive)) p = p.replace(spn, "SPN ").replace(fmi, " FMI ");
        list << p;
    }
    if (list.isEmpty()) return true;
    for (const QString &p : list)
    {
        const QRegularExpression re(QRegularExpression::wildcardToRegularExpression(p.trimmed()),
                                    QRegularExpression::CaseInsensitiveOption);
        if (re.match(entry.dtc.text()).hasMatch() || re.match(entry.dtc.baseText()).hasMatch()) return true;
    }
    return false;
}

void SignalHub::resetTriggerStates()
{
    for (TriggerState &s : triggers)
    {
        s.wasTrue = false;
        s.trueSinceUs = 0;
        s.actedThisTime = false;
        s.hasActed = false;
        s.lastActedUs = 0;
    }
}

void SignalHub::evaluateTrigger(int index, qint64 frameUs)
{
    if (index < 0 || index >= triggers.size()) return;
    TriggerState &s = triggers[index];
    if (!s.def.enabled || !s.def.onFormula() || !s.error.isEmpty()) return;
    QVector<double> values;
    values.reserve(s.inputs.size());
    QStringList parts;
    for (int k = 0; k < s.inputs.size(); k++)
    {
        auto input = entries.constFind(s.inputs[k]);
        if (input == entries.constEnd() || !input->value.hasValue || input->value.info.isString) return; //not yet
        values.append(input->value.value);
        parts << QString("%1 = %2").arg(s.expr.variables().value(k)).arg(input->value.value);
    }
    const double result = s.expr.evaluate(values);
    stepTrigger(index, std::isfinite(result) && result != 0.0, frameUs, parts.join(", "));
}

void SignalHub::stepTrigger(int index, bool isTrue, qint64 frameUs, const QString &detail)
{
    TriggerState &s = triggers[index];
    if (!isTrue)
    {
        s.wasTrue = false;
        s.actedThisTime = false;
        return;
    }
    if (!s.wasTrue)
    {
        s.wasTrue = true;
        s.trueSinceUs = frameUs;
        s.actedThisTime = false;
    }
    if (frameUs - s.trueSinceUs < qint64(s.def.holdMs) * 1000) return; //not true for long enough yet
    if (!s.def.whileTrue && s.actedThisTime) return;                   //once each time it becomes true
    //while true: at most once a second, however often its signals come
    const qint64 cooldownUs = qint64(s.def.whileTrue ? std::max(s.def.cooldownMs, 1000) : s.def.cooldownMs) * 1000;
    if (s.hasActed && frameUs - s.lastActedUs < cooldownUs) return;

    s.actedThisTime = true;
    s.hasActed = true;
    s.lastActedUs = frameUs;
    TriggerHit hit;
    hit.index = index;
    hit.name = s.def.name;
    hit.timeUs = frameUs;
    hit.text = s.def.alertText();
    hit.severity = s.def.severity;
    hit.detail = detail;
    hits.append(hit);
    if (hits.size() > MaxHits) hits.removeFirst();
    emit triggerFired(hit);
}

void SignalHub::checkDtcTriggers(qint64 frameUs)
{
    for (int t = 0; t < triggers.size(); t++)
    {
        TriggerState &s = triggers[t];
        if (!s.def.enabled || !s.def.onDtc) continue;
        for (const DtcEvent &event : dtc.appeared())
        {
            if (s.def.dtcNewOnly && !event.firstTime) continue;
            if (!dtcMatches(s.def.dtcPattern, event.entry)) continue;
            //each code appearing is an event of its own: it acts once, cooldown allowing
            s.wasTrue = false;
            s.actedThisTime = false;
            const QString detail = QString("%1 from %2%3").arg(event.entry.dtc.text(), event.entry.ecuText(),
                                       event.entry.description.isEmpty() ? QString() : ": " + event.entry.description);
            stepTrigger(t, true, frameUs, detail);
        }
    }
}

void SignalHub::checkMissingTriggers(qint64 frameUs)
{
    for (int t = 0; t < triggers.size(); t++)
    {
        const TriggerState &s = triggers[t];
        if (!s.def.enabled || !s.def.onMissing || !s.def.missingMessage.isValid()) continue;
        const MessageRef &ref = s.def.missingMessage;
        const bool missing = isMessageMissing(ref, s.def.missingPeriods, s.def.missingExpectedMs);
        QString detail;
        if (missing)
        {
            const MessageState m = message(ref);
            const double periodMs = s.def.missingExpectedMs > 0 ? s.def.missingExpectedMs : m.periodUs / 1000.0;
            detail = tr("%1: no frame for %2 ms (period %3 ms)").arg(ref.fullName())
                         .arg(qRound64(double(messageGapUs(ref)) / 1000.0)).arg(periodMs, 0, 'f', periodMs < 10 ? 1 : 0);
        }
        stepTrigger(t, missing, frameUs, detail);
    }
}

void SignalHub::addControlEvent(const QString &text, const QString &severity, quint32 id)
{
    ControlEvent event;
    event.timeUs = newestFrameUs;
    event.text = text;
    event.severity = severity;
    event.id = id;
    controlLog.append(event);
    if (controlLog.size() > MaxHits) controlLog.removeFirst();
}
