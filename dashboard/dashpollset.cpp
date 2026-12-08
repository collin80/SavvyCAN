#include "dashpollset.h"
#include "dbc/dbchandler.h"

#include <QCoreApplication>
#include <algorithm>
#include <QMap>
#include <QRegularExpression>

namespace DashPollSet
{

namespace
{
    QString tr(const char *text) { return QCoreApplication::translate("DashPollSet", text); }

    const QRegularExpression &messagePattern()
    {
        static const QRegularExpression re("^OBD2_ECU_([0-9A-F]{3}|[0-9A-F]{8})$", QRegularExpression::CaseInsensitiveOption);
        return re;
    }
}

bool isObdMessage(const QString &messageName)
{
    return messagePattern().match(messageName).hasMatch();
}

bool pidOf(const SignalRef &ref, const DBCHandler *handler, Pid *out)
{
    if (ref.derived) return false;
    const QRegularExpressionMatch message = messagePattern().match(ref.message);
    if (!message.hasMatch()) return false;
    static const QRegularExpression signalPattern("^PID_([0-9A-F]{2})_(.+)$", QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch signal = signalPattern.match(ref.signal);
    if (!signal.hasMatch() || signal.captured(2).compare("SupportedPids", Qt::CaseInsensitive) == 0) return false;
    Pid pid;
    pid.ecu = message.captured(1).toUInt(nullptr, 16);
    pid.pid = quint8(signal.captured(1).toUInt(nullptr, 16));
    pid.bus = ref.bus;
    if (pid.bus < 0 && handler)
        if (DBCFile *file = const_cast<DBCHandler *>(handler)->getFileByName(ref.file)) pid.bus = file->getAssocBus();
    pid.bus = qMax(0, pid.bus);
    *out = pid;
    return true;
}

bool showsDtcs(const DashLayout &layout)
{
    for (const DashPage &page : layout.pages)
        for (const DashWidgetConfig &w : page.widgets)
            if (w.type == "dtclist" || (w.type == "eventlog" && w.showDtcEvents())) return true;
    for (const DashTrigger &t : layout.triggers)
        if (t.onDtc) return true;
    return false;
}

Result fromLayout(const DashLayout &layout, const DBCHandler *handler)
{
    QList<SignalRef> refs = layout.allSignals();
    for (const DerivedSignal &d : layout.derived)
        for (const DerivedInput &input : d.inputs) refs.append(input.ref);
    for (const DashTrigger &t : layout.triggers)
        for (const DerivedInput &input : t.inputs) refs.append(input.ref);

    //grouped by bus and addressing: one poller polls one bus
    QMap<QPair<int, bool>, QList<Pid>> groups;
    for (const SignalRef &ref : refs)
    {
        Pid pid;
        if (!pidOf(ref, handler, &pid)) continue;
        QList<Pid> &group = groups[qMakePair(pid.bus, pid.ecu > 0x7FF)];
        if (!group.contains(pid)) group.append(pid);
    }

    Result result;
    if (groups.isEmpty()) return result;
    auto best = groups.constBegin();
    for (auto it = groups.constBegin(); it != groups.constEnd(); ++it)
        if (it.value().size() > best.value().size()) best = it;
    for (auto it = groups.constBegin(); it != groups.constEnd(); ++it)
    {
        if (it == best) continue;
        const QString where = it.key().first == best.key().first
                                  ? tr("%1 addressing").arg(it.key().second ? "29-bit" : "11-bit")
                                  : tr("bus %1").arg(it.key().first);
        result.leftOut << (it.value().size() == 1 ? tr("1 PID on %1 left out: one poller, one bus.").arg(where)
                                                  : tr("%1 PIDs on %2 left out: one poller, one bus.")
                                                        .arg(it.value().size()).arg(where));
    }
    result.pids = best.value();
    result.set.bus = best.key().first;
    result.set.addressing29 = best.key().second;
    for (const Pid &pid : result.pids) result.set.items.append({pid.ecu, pid.pid, 0});
    if (showsDtcs(layout)) result.set.dtcIntervalMs = DtcIntervalMs;
    return result;
}

bool isPolled(const Pid &pid, const PollerStatus &poller)
{
    if (!poller.exists || !poller.running || poller.bus != pid.bus || poller.addressing29 != (pid.ecu > 0x7FF))
        return false;
    for (const PollerStatus::Item &item : poller.items)
        if (item.pid == pid.pid && (item.ecuReplyId == pid.ecu || item.ecuReplyId == 0)) return true;
    return false;
}

QJsonObject mergedInto(const QJsonObject &own, const OBD2PollSet::PollSet &ownSet, const OBD2PollSet::PollSet &add)
{
    QJsonObject out = own;
    const QJsonObject written = OBD2PollSet::merged(ownSet, add).toJson();
    for (auto it = written.constBegin(); it != written.constEnd(); ++it) out[it.key()] = it.value();
    return out;
}

QJsonObject joined(const QJsonObject &own, const QJsonObject &pasted, QString *note)
{
    if (note) note->clear();
    OBD2PollSet::PollSet ownSet, pastedSet;
    if (pasted.isEmpty() || !OBD2PollSet::PollSet::fromJson(pasted, &pastedSet) || pastedSet.isEmpty()) return own;
    if (own.isEmpty()) return pasted;
    if (!OBD2PollSet::PollSet::fromJson(own, &ownSet) || ownSet.isEmpty())
    {
        //nothing to poll in the dashboard's (perhaps only "onOpen"): the pasted one, with the dashboard's other keys
        QJsonObject out = own;
        for (auto it = pasted.constBegin(); it != pasted.constEnd(); ++it)
            if (!out.contains(it.key()) || it.key() != "onOpen") out[it.key()] = it.value();
        return out;
    }
    if (!OBD2PollSet::sameBus(ownSet, pastedSet))
    {
        if (note)
            *note = tr("Add as pages: the dashboard's OBD-II poll set (%1) is kept, and the pasted one (%2) left out: "
                       "one poller, one bus.").arg(ownSet.describe(), pastedSet.describe());
        return own;
    }
    const OBD2PollSet::PollSet both = OBD2PollSet::merged(ownSet, pastedSet);
    if (both == ownSet)
    {
        if (note) *note = tr("Add as pages: the dashboard's OBD-II poll set already has what the pasted one polls.");
        return own;
    }
    if (note) *note = tr("Add as pages: the pasted OBD-II poll set joins the dashboard's: %1.").arg(both.describe());
    return mergedInto(own, ownSet, pastedSet);
}

QList<MissingDbc> missingDbcs(const DashLayout &layout, const DBCHandler *handler)
{
    QList<SignalRef> refs = layout.allSignals();
    for (const DerivedSignal &d : layout.derived)
        for (const DerivedInput &input : d.inputs) refs.append(input.ref);
    for (const DashTrigger &t : layout.triggers)
        for (const DerivedInput &input : t.inputs) refs.append(input.ref);

    QList<MissingDbc> out;
    for (const SignalRef &ref : refs)
    {
        if (ref.derived || ref.file.isEmpty()) continue;
        const QRegularExpressionMatch message = messagePattern().match(ref.message);
        if (!message.hasMatch()) continue;
        if (handler && const_cast<DBCHandler *>(handler)->getFileByName(ref.file)) continue;
        MissingDbc *entry = nullptr;
        for (MissingDbc &m : out)
            if (m.file.compare(ref.file, Qt::CaseInsensitive) == 0) entry = &m;
        if (!entry)
        {
            out.append(MissingDbc());
            entry = &out.last();
            entry->file = ref.file;
        }
        if (entry->bus < 0 && ref.bus >= 0) entry->bus = ref.bus;
        const quint32 ecu = message.captured(1).toUInt(nullptr, 16);
        if (!entry->ecus.contains(ecu)) entry->ecus.append(ecu);
    }
    for (MissingDbc &m : out) std::sort(m.ecus.begin(), m.ecus.end());
    return out;
}

QString pidText(const Pid &pid)
{
    return tr("PID %1 from %2").arg(QString::number(pid.pid, 16).toUpper().rightJustified(2, '0'),
                                    OBD2PollSet::hexId(pid.ecu));
}

}
