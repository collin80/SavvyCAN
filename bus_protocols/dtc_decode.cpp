#include "dtc_decode.h"
#include <QObject>
#include <QStringList>

namespace DtcDecode
{
QString obdCode(quint16 raw)
{
    static const char letters[] = {'P', 'C', 'B', 'U'};
    return QString("%1%2%3").arg(QChar(letters[(raw >> 14) & 0x3])).arg((raw >> 12) & 0x3)
        .arg(raw & 0xFFF, 3, 16, QChar('0')).toUpper();
}

QString Dtc::text() const
{
    if (kind == Kind::Uds)
        return obdCode(quint16(code >> 8)) + "-" + QString("%1").arg(code & 0xFF, 2, 16, QChar('0')).toUpper();
    return obdCode(quint16(code));
}

QString Dtc::baseText() const
{
    return kind == Kind::Uds ? obdCode(quint16(code >> 8)) : obdCode(quint16(code));
}

QString kindName(Kind kind)
{
    switch (kind)
    {
    case Kind::ObdStored: return QObject::tr("stored");
    case Kind::ObdPending: return QObject::tr("pending");
    case Kind::ObdPermanent: return QObject::tr("permanent");
    case Kind::Uds: return QObject::tr("UDS");
    }
    return QString();
}

QString udsStatusText(quint8 status)
{
    QStringList words;
    if (status & TestFailed) words << QObject::tr("failing now");
    if (status & Pending) words << QObject::tr("pending");
    if (status & Confirmed) words << QObject::tr("confirmed");
    if (status & WarningLamp) words << QObject::tr("warning lamp");
    if (words.isEmpty() && (status & FailedSinceClear)) words << QObject::tr("failed since cleared");
    if (words.isEmpty() && status) words << QObject::tr("status 0x%1").arg(status, 2, 16, QChar('0'));
    return words.join(", ");
}

bool udsIsActive(quint8 status)
{
    return status & (TestFailed | Pending | Confirmed);
}

static bool decodeObd(const QByteArray &p, Kind kind, Reply *out)
{
    const int size = p.size();
    int start;
    if (size >= 2 && quint8(p[1]) * 2 == size - 2) start = 2; //on CAN: a count, then the codes
    else if ((size - 1) % 2 == 0) start = 1;                  //no count (some ECUs, and older buses)
    else return false;
    out->kind = kind;
    out->dtcs.clear();
    for (int i = start; i + 1 < size; i += 2)
    {
        const quint16 raw = quint16((quint8(p[i]) << 8) | quint8(p[i + 1]));
        if (raw == 0) continue; //padding
        Dtc dtc;
        dtc.kind = kind;
        dtc.code = raw;
        out->dtcs.append(dtc);
    }
    return true;
}

static bool decodeUds(const QByteArray &p, Reply *out)
{
    //59 02 <status availability mask> then 4-byte records: 3-byte DTC and its status
    if (p.size() < 3 || quint8(p[1]) != 0x02 || (p.size() - 3) % 4 != 0) return false;
    out->kind = Kind::Uds;
    out->dtcs.clear();
    for (int i = 3; i + 3 < p.size(); i += 4)
    {
        Dtc dtc;
        dtc.kind = Kind::Uds;
        dtc.code = (quint32(quint8(p[i])) << 16) | (quint32(quint8(p[i + 1])) << 8) | quint8(p[i + 2]);
        dtc.status = quint8(p[i + 3]);
        if (dtc.code == 0) continue;
        out->dtcs.append(dtc);
    }
    return true;
}

bool decode(const QByteArray &payload, Reply *out)
{
    if (payload.isEmpty() || !out) return false;
    switch (quint8(payload[0]))
    {
    case 0x43: return decodeObd(payload, Kind::ObdStored, out);
    case 0x47: return decodeObd(payload, Kind::ObdPending, out);
    case 0x4A: return decodeObd(payload, Kind::ObdPermanent, out);
    case 0x59: return decodeUds(payload, out);
    default: return false;
    }
}
}

bool IsoTpListener::feed(int bus, quint32 id, const QByteArray &d, QByteArray *message)
{
    const int o = extended ? 1 : 0;
    if (d.size() <= o) return false;
    const quint64 key = (quint64(quint32(bus)) << 32) | id;
    const quint8 pci = quint8(d[o]);
    switch (pci >> 4)
    {
    case 0: //single frame
    {
        int length = pci & 0x0F;
        int start = o + 1;
        if (length == 0 && d.size() > o + 1) //CAN FD: the length in the next byte
        {
            length = quint8(d[o + 1]);
            start = o + 2;
        }
        pending.remove(key);
        if (length == 0 || start + length > d.size()) return false;
        *message = d.mid(start, length);
        return true;
    }
    case 1: //first frame
    {
        if (d.size() < o + 2) return false;
        int length = ((pci & 0x0F) << 8) | quint8(d[o + 1]);
        int start = o + 2;
        if (length == 0) //over 4095 bytes: a 32-bit length follows
        {
            if (d.size() < o + 6) return false;
            length = int((quint32(quint8(d[o + 2])) << 24) | (quint32(quint8(d[o + 3])) << 16)
                         | (quint32(quint8(d[o + 4])) << 8) | quint8(d[o + 5]));
            start = o + 6;
        }
        if (length <= 0 || length > (1 << 20)) return false;
        Partial part;
        part.length = length;
        part.data = d.mid(start, length);
        part.nextSeq = 1;
        pending.insert(key, part);
        return false;
    }
    case 2: //consecutive frame
    {
        auto it = pending.find(key);
        if (it == pending.end()) return false;
        if ((pci & 0x0F) != it->nextSeq)
        {
            pending.erase(it); //a frame missed: this message can't be put together
            return false;
        }
        it->data.append(d.mid(o + 1, it->length - it->data.size()));
        it->nextSeq = (it->nextSeq + 1) & 0x0F;
        if (it->data.size() < it->length) return false;
        *message = it->data;
        pending.erase(it);
        return true;
    }
    default: //flow control, or not ISO-TP
        return false;
    }
}
