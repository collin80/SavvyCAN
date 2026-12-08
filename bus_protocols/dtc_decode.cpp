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

static bool isJ1939(Kind kind)
{
    return kind == Kind::J1939Active || kind == Kind::J1939Previous;
}

static QString hexCode(quint32 code, int digits)
{
    return QString("%1").arg(code, digits > 0 ? digits : 6, 16, QChar('0')).toUpper();
}

QString Dtc::text() const
{
    if (kind == Kind::Broadcast) return hexCode(code, digits);
    if (kind == Kind::Uds)
        return obdCode(quint16(code >> 8)) + "-" + QString("%1").arg(code & 0xFF, 2, 16, QChar('0')).toUpper();
    if (isJ1939(kind)) return QString("SPN %1 FMI %2").arg(j1939Spn(code)).arg(j1939Fmi(code));
    return obdCode(quint16(code));
}

QString Dtc::baseText() const
{
    if (kind == Kind::Broadcast) return hexCode(code, digits);
    if (kind == Kind::Uds) return obdCode(quint16(code >> 8));
    if (isJ1939(kind)) return QString("SPN %1").arg(j1939Spn(code));
    return obdCode(quint16(code));
}

quint32 j1939Pgn(quint32 id)
{
    const quint32 dp = (id >> 24) & 0x1;
    const quint32 pf = (id >> 16) & 0xFF;
    const quint32 ps = (id >> 8) & 0xFF;
    //PDU1 (PF under 240): PS is a destination address, not part of the PGN
    return (dp << 16) | (pf << 8) | (pf >= 240 ? ps : 0);
}

QString sourceOf(Kind kind)
{
    switch (kind)
    {
    case Kind::Uds: return "uds";
    case Kind::Kwp: return "kwp";
    case Kind::J1939Active:
    case Kind::J1939Previous: return "j1939";
    case Kind::Broadcast: return "broadcast";
    default: return "obd";
    }
}

bool isActive(const Dtc &dtc)
{
    if (dtc.kind == Kind::Uds) return udsIsActive(dtc.status);
    if (dtc.kind == Kind::Kwp) return (dtc.status & 0x60) != 0; //stored, intermittent or present now
    return true;
}

static bool lampOn(quint8 lamps, int shift)
{
    return ((lamps >> shift) & 0x3) == 0x1;
}

bool warningLamp(const Dtc &dtc)
{
    if (dtc.kind == Kind::Uds || dtc.kind == Kind::Kwp) return dtc.status & 0x80;
    if (isJ1939(dtc.kind)) return lampOn(dtc.lamps, 6) || lampOn(dtc.lamps, 4);
    return false;
}

QString j1939LampText(quint8 lamps)
{
    QStringList words;
    if (lampOn(lamps, 6)) words << QObject::tr("MIL");
    if (lampOn(lamps, 4)) words << QObject::tr("red stop");
    if (lampOn(lamps, 2)) words << QObject::tr("amber warning");
    if (lampOn(lamps, 0)) words << QObject::tr("protect");
    return words.join(", ");
}

QString kwpStatusText(quint8 status)
{
    QStringList words;
    switch ((status >> 5) & 0x3)
    {
    case 0x3: words << QObject::tr("present now"); break;
    case 0x2: words << QObject::tr("intermittent"); break;
    case 0x1: words << QObject::tr("stored"); break;
    default: words << QObject::tr("not detected"); break;
    }
    if (status & 0x80) words << QObject::tr("warning lamp");
    return words.join(", ");
}

QString statusText(const Dtc &dtc)
{
    if (dtc.kind == Kind::Uds) return udsStatusText(dtc.status);
    if (dtc.kind == Kind::Kwp) return kwpStatusText(dtc.status);
    if (isJ1939(dtc.kind))
    {
        QStringList words;
        const QString lamps = j1939LampText(dtc.lamps);
        if (!lamps.isEmpty()) words << lamps;
        const int occurrences = dtc.status & 0x7F;
        if (occurrences > 0 && occurrences < 127)
            words << (occurrences == 1 ? QObject::tr("1 occurrence") : QObject::tr("%1 occurrences").arg(occurrences));
        return words.join(", ");
    }
    return QString();
}

QString kindName(Kind kind)
{
    switch (kind)
    {
    case Kind::ObdStored: return QObject::tr("stored");
    case Kind::ObdPending: return QObject::tr("pending");
    case Kind::ObdPermanent: return QObject::tr("permanent");
    case Kind::Uds: return QObject::tr("UDS");
    case Kind::Kwp: return QObject::tr("KWP2000");
    case Kind::J1939Active: return QObject::tr("active (DM1)");
    case Kind::J1939Previous: return QObject::tr("previously active (DM2)");
    case Kind::Broadcast: return QObject::tr("broadcast");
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

static bool decodeKwp(const QByteArray &p, Reply *out)
{
    //58 <number of DTCs> then 3-byte records: 2-byte code and its status
    if (p.size() < 2 || (p.size() - 2) % 3 != 0) return false;
    out->kind = Kind::Kwp;
    out->dtcs.clear();
    for (int i = 2; i + 2 < p.size(); i += 3)
    {
        Dtc dtc;
        dtc.kind = Kind::Kwp;
        dtc.code = quint16((quint8(p[i]) << 8) | quint8(p[i + 1]));
        dtc.status = quint8(p[i + 2]);
        if (dtc.code == 0) continue; //padding
        out->dtcs.append(dtc);
    }
    return true;
}

bool decodeJ1939(const QByteArray &d, bool previous, Reply *out)
{
    if (!out || d.size() < 6) return false;
    out->kind = previous ? Kind::J1939Previous : Kind::J1939Active;
    out->dtcs.clear();
    const quint8 lamps = quint8(d[0]);
    for (int i = 2; i + 3 < d.size(); i += 4)
    {
        const quint32 spn = quint32(quint8(d[i])) | (quint32(quint8(d[i + 1])) << 8) | (quint32(quint8(d[i + 2]) >> 5) << 16);
        const int fmi = quint8(d[i + 2]) & 0x1F;
        //no code: all zeros (an ECU with nothing to report) or all ones (padding)
        if ((spn == 0 && fmi == 0) || spn == 0x7FFFF) continue;
        Dtc dtc;
        dtc.kind = out->kind;
        dtc.code = (spn << 5) | quint32(fmi);
        dtc.status = quint8(d[i + 3]) & 0x7F;
        dtc.lamps = lamps;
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
    case 0x58: return decodeKwp(payload, out);
    default: return false;
    }
}
}

bool J1939TransportListener::feed(int bus, quint32 id, const QByteArray &d, quint32 *pgn, quint8 *source, QByteArray *message)
{
    const quint32 group = DtcDecode::j1939Pgn(id);
    if (group != DtcDecode::PgnTpCm && group != DtcDecode::PgnTpDt) return false;
    const quint8 sa = quint8(id & 0xFF);
    const quint8 da = quint8((id >> 8) & 0xFF);
    const quint64 key = (quint64(quint32(bus)) << 16) | (quint64(sa) << 8) | da;
    if (group == DtcDecode::PgnTpCm)
    {
        if (d.size() < 8) return false;
        const quint8 control = quint8(d[0]);
        if (control == 32 || control == 16) //broadcast announce, or request to send
        {
            Session s;
            s.size = quint8(d[1]) | (quint8(d[2]) << 8);
            s.packets = quint8(d[3]);
            s.pgn = quint32(quint8(d[5])) | (quint32(quint8(d[6])) << 8) | (quint32(quint8(d[7])) << 16);
            if (s.size < 9 || s.packets < 1 || s.packets * 7 < s.size) return false;
            sessions.insert(key, s);
        }
        else if (control == 255) sessions.remove(key); //abort
        return false;
    }
    auto it = sessions.find(key);
    if (it == sessions.end() || d.size() < 2) return false;
    if (quint8(d[0]) != it->next)
    {
        sessions.erase(it); //a packet missed
        return false;
    }
    it->data.append(d.mid(1, 7));
    it->next++;
    if (it->next <= it->packets) return false;
    *pgn = it->pgn;
    *source = sa;
    *message = it->data.left(it->size);
    sessions.erase(it);
    return true;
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
