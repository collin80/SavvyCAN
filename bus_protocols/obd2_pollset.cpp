#include "obd2_pollset.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QSet>
#include <QStringList>
#include <cmath>

namespace OBD2PollSet
{

namespace
{
    QString tr(const char *text) { return QCoreApplication::translate("OBD2PollSet", text); }

    //a number, or a hex string with or without 0x; "all" or nothing is 0 when allowAll
    bool readHex(const QJsonValue &value, quint32 max, bool allowAll, quint32 *out)
    {
        if (value.isUndefined() || value.isNull())
        {
            *out = 0;
            return allowAll;
        }
        if (value.isDouble())
        {
            const double d = value.toDouble();
            if (d < 0 || d > max || std::floor(d) != d) return false;
            *out = quint32(d);
            return true;
        }
        if (!value.isString()) return false;
        QString text = value.toString().trimmed();
        if (allowAll && (text.isEmpty() || text.compare("all", Qt::CaseInsensitive) == 0))
        {
            *out = 0;
            return true;
        }
        if (text.startsWith("0x", Qt::CaseInsensitive)) text = text.mid(2);
        bool ok = false;
        const qulonglong n = text.toULongLong(&ok, 16);
        if (!ok || text.isEmpty() || n > max) return false;
        *out = quint32(n);
        return true;
    }

    int readInt(const QJsonValue &value, int fallback)
    {
        if (value.isDouble()) return int(value.toDouble());
        if (value.isString())
        {
            bool ok = false;
            const int n = value.toString().trimmed().toInt(&ok);
            if (ok) return n;
        }
        return fallback;
    }

    QString text(const QJsonValue &value)
    {
        return value.isString() ? value.toString() : value.toVariant().toString();
    }

    //0 (the fastest) is shorter than any other interval
    int shorter(int a, int b)
    {
        if (a == 0 || b == 0) return 0;
        return qMin(a, b);
    }
}

QString hexId(quint32 id)
{
    return "0x" + QString::number(id, 16).toUpper().rightJustified(id > 0x7FF ? 8 : 3, '0');
}

QJsonObject PollSet::toJson() const
{
    QJsonObject json;
    json["bus"] = bus;
    json["addressing"] = addressing29 ? "29-bit" : "11-bit";
    if (maxRequestRate > 0) json["maxRequestRate"] = maxRequestRate;
    QJsonArray list;
    for (const Item &item : items)
    {
        QJsonObject o;
        o["ecu"] = item.ecu == 0 ? QString("all") : hexId(item.ecu);
        o["pid"] = "0x" + QString::number(item.pid, 16).toUpper().rightJustified(2, '0');
        o["intervalMs"] = item.intervalMs;
        list.append(o);
    }
    json["items"] = list;
    json["dtcIntervalMs"] = dtcIntervalMs;
    QJsonArray uds;
    for (const UdsEcu &ecu : udsEcus)
    {
        QJsonObject o;
        o["name"] = ecu.name;
        o["request"] = hexId(ecu.request);
        o["reply"] = hexId(ecu.reply);
        uds.append(o);
    }
    if (!uds.isEmpty()) json["udsEcus"] = uds;
    json["udsStatusMask"] = "0x" + QString::number(udsStatusMask & 0xFF, 16).toUpper().rightJustified(2, '0');
    return json;
}

bool PollSet::fromJson(const QJsonObject &json, PollSet *out, QString *error)
{
    auto fail = [error](const QString &message) {
        if (error) *error = message;
        return false;
    };
    PollSet set;
    set.bus = qMax(0, readInt(json.value("bus"), 0));
    set.addressing29 = text(json.value("addressing")).contains("29");
    set.maxRequestRate = qMax(0, readInt(json.value("maxRequestRate"), 0));
    for (const QJsonValue &value : json.value("items").toArray())
    {
        const QJsonObject o = value.toObject();
        quint32 ecu = 0, pid = 0;
        if (!readHex(o.value("ecu"), 0x1FFFFFFF, true, &ecu) || !readHex(o.value("pid"), 0xFF, false, &pid))
            return fail(tr("A PID in the poll set can't be read: %1 %2").arg(text(o.value("ecu")), text(o.value("pid"))));
        set.items.append({ecu, quint8(pid), qMax(0, readInt(o.value("intervalMs"), 0))});
    }
    set.dtcIntervalMs = qMax(0, readInt(json.value("dtcIntervalMs"), 0));
    for (const QJsonValue &value : json.value("udsEcus").toArray())
    {
        const QJsonObject o = value.toObject();
        UdsEcu ecu;
        ecu.name = o.value("name").toString();
        quint32 request = 0, reply = 0;
        if (!readHex(o.value("request"), 0x1FFFFFFF, false, &request) || !readHex(o.value("reply"), 0x1FFFFFFF, false, &reply))
            return fail(tr("A UDS ECU in the poll set can't be read: %1 %2 %3")
                            .arg(ecu.name, text(o.value("request")), text(o.value("reply"))));
        ecu.request = request;
        ecu.reply = reply;
        set.udsEcus.append(ecu);
    }
    quint32 mask = 0xFF;
    if (json.contains("udsStatusMask") && !readHex(json.value("udsStatusMask"), 0xFF, false, &mask))
        return fail(tr("The UDS status mask in the poll set can't be read: %1").arg(text(json.value("udsStatusMask"))));
    set.udsStatusMask = int(mask);
    *out = set;
    return true;
}

QString PollSet::describe() const
{
    QStringList parts;
    if (!items.isEmpty())
    {
        QSet<quint32> ecus;
        for (const Item &item : items) ecus.insert(item.ecu);
        QString from;
        if (ecus.size() > 1) from = tr("from %1 ECUs").arg(ecus.size());
        else if (*ecus.constBegin() == 0) from = tr("from all ECUs");
        else from = tr("from %1").arg(hexId(*ecus.constBegin()));
        parts << (items.size() == 1 ? tr("1 PID %1").arg(from) : tr("%1 PIDs %2").arg(items.size()).arg(from));
    }
    if (dtcIntervalMs > 0)
    {
        const double seconds = dtcIntervalMs / 1000.0;
        parts << tr("DTCs every %1 s").arg(seconds, 0, 'g', 3);
    }
    if (!udsEcus.isEmpty())
    {
        QStringList names;
        for (const UdsEcu &ecu : udsEcus) names << (ecu.name.isEmpty() ? hexId(ecu.reply) : ecu.name);
        parts << tr("UDS codes from %1").arg(names.join(", "));
    }
    QString what;
    if (parts.isEmpty()) what = tr("nothing");
    else if (parts.size() == 1) what = parts.first();
    else what = tr("%1 and %2").arg(QStringList(parts.mid(0, parts.size() - 1)).join(", "), parts.last());
    return tr("%1 on bus %2").arg(what).arg(bus) + (addressing29 ? tr(" (29-bit)") : QString());
}

bool PollSet::operator==(const PollSet &o) const
{
    return bus == o.bus && addressing29 == o.addressing29 && maxRequestRate == o.maxRequestRate && items == o.items
        && dtcIntervalMs == o.dtcIntervalMs && udsEcus == o.udsEcus && udsStatusMask == o.udsStatusMask;
}

bool sameBus(const PollSet &a, const PollSet &b)
{
    return a.bus == b.bus && a.addressing29 == b.addressing29;
}

bool covers(const PollSet &running, const PollSet &wanted)
{
    if (!sameBus(running, wanted)) return false;
    for (const Item &want : wanted.items)
    {
        bool found = false;
        for (const Item &have : running.items)
        {
            if (have.pid != want.pid || (have.ecu != want.ecu && have.ecu != 0)) continue;
            if (shorter(have.intervalMs, want.intervalMs) == have.intervalMs) found = true;
        }
        if (!found) return false;
    }
    if (wanted.dtcIntervalMs > 0 && (running.dtcIntervalMs <= 0 || running.dtcIntervalMs > wanted.dtcIntervalMs))
        return false;
    for (const UdsEcu &want : wanted.udsEcus)
    {
        bool found = false;
        for (const UdsEcu &have : running.udsEcus) found = found || have.reply == want.reply;
        if (!found) return false;
    }
    return true;
}

PollSet merged(const PollSet &a, const PollSet &b)
{
    PollSet out = a;
    if (out.maxRequestRate <= 0) out.maxRequestRate = b.maxRequestRate;
    for (const Item &add : b.items)
    {
        bool found = false;
        for (Item &have : out.items)
        {
            if (have.ecu != add.ecu || have.pid != add.pid) continue;
            have.intervalMs = shorter(have.intervalMs, add.intervalMs);
            found = true;
        }
        if (!found) out.items.append(add);
    }
    if (b.dtcIntervalMs > 0)
        out.dtcIntervalMs = out.dtcIntervalMs > 0 ? qMin(out.dtcIntervalMs, b.dtcIntervalMs) : b.dtcIntervalMs;
    for (const UdsEcu &add : b.udsEcus)
    {
        bool found = false;
        for (const UdsEcu &have : out.udsEcus) found = found || have.reply == add.reply;
        if (!found) out.udsEcus.append(add);
    }
    return out;
}

}
