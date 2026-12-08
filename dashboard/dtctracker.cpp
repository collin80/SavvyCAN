#include "dtctracker.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QObject>
#include <QRegularExpression>
#include <QStringList>
#include <algorithm>

// ---------- settings ----------

bool DtcSettings::isReplyId(quint32 id, bool extendedFrame) const
{
    if (obd11Bit && !extendedFrame && id >= 0x7E8 && id <= 0x7EF) return true;
    if (obd29Bit && extendedFrame && (id & 0x1FFFFF00U) == 0x18DAF100U) return true;
    for (const auto &range : extraIds)
        if (id >= range.first && id <= range.second) return true;
    return false;
}

bool DtcSettings::usesExtendedAddressing(quint32 id, bool extendedFrame) const
{
    if (!extendedAddressing) return false;
    //only the extra IDs: OBD-II replies never use it
    if (obd11Bit && !extendedFrame && id >= 0x7E8 && id <= 0x7EF) return false;
    if (obd29Bit && extendedFrame && (id & 0x1FFFFF00U) == 0x18DAF100U) return false;
    return true;
}

QString DtcSettings::extraIdsText() const
{
    QStringList parts;
    for (const auto &range : extraIds)
    {
        QString from = "0x" + QString::number(range.first, 16).toUpper();
        parts << (range.first == range.second ? from : from + "-0x" + QString::number(range.second, 16).toUpper());
    }
    return parts.join(", ");
}

bool DtcSettings::parseExtraIds(const QString &text, QList<QPair<quint32, quint32>> *out, QString *error)
{
    QList<QPair<quint32, quint32>> ranges;
    auto number = [](QString s, quint32 *v) {
        s = s.trimmed();
        bool ok = false;
        if (s.startsWith("0x", Qt::CaseInsensitive)) *v = s.mid(2).toUInt(&ok, 16);
        else *v = s.toUInt(&ok, 16); //IDs are written in hex
        return ok && *v <= 0x1FFFFFFFU;
    };
    for (const QString &part : text.split(QRegularExpression("[,;\\s]+"), Qt::SkipEmptyParts))
    {
        const QStringList ends = part.split('-');
        quint32 from = 0, to = 0;
        if (ends.size() > 2 || !number(ends.first(), &from) || !number(ends.last(), &to))
        {
            if (error) *error = QObject::tr("\"%1\" isn't an ID or a range of IDs (write 0x7A8 or 0x7A8-0x7AF)").arg(part);
            return false;
        }
        if (to < from) std::swap(from, to);
        ranges.append({from, to});
    }
    *out = ranges;
    return true;
}

QString DtcSettings::descriptionsPath(const QString &file, const QString &dashboardFile)
{
    if (file.isEmpty() || dashboardFile.isEmpty() || QFileInfo(file).isAbsolute()) return file;
    return QFileInfo(dashboardFile).absoluteDir().filePath(file);
}

QString DtcSettings::broadcastsText() const
{
    QStringList parts;
    for (const DtcBroadcast &b : broadcasts)
    {
        QString text = b.name + " = 0x" + QString("%1").arg(b.id, b.extended ? 8 : 3, 16, QChar('0')).toUpper();
        if (b.bus >= 0) text += " @" + QString::number(b.bus);
        if (b.firstByte != 0 || b.bytes != 3) text += QString(" bytes %1-%2").arg(b.firstByte).arg(b.firstByte + b.bytes - 1);
        if (b.none != 0) text += " none 0x" + QString::number(b.none, 16).toUpper();
        parts << text;
    }
    return parts.join("; ");
}

bool DtcSettings::parseBroadcasts(const QString &text, QList<DtcBroadcast> *out, QString *error)
{
    static const QRegularExpression entry(
        "^(.+?)\\s*=\\s*(?:0x)?([0-9a-f]{1,8})"                 //name = ID
        "(?:\\s*@\\s*(\\d{1,2}))?"                              //@bus
        "(?:\\s+bytes\\s*(\\d)(?:\\s*-\\s*(\\d))?)?"          //bytes first-last
        "(?:\\s+none\\s*(?:0x)?([0-9a-f]{1,8}))?$",             //none value
        QRegularExpression::CaseInsensitiveOption);
    QList<DtcBroadcast> list;
    for (const QString &raw : text.split(QRegularExpression("[;\\n]+"), Qt::SkipEmptyParts))
    {
        const QString part = raw.trimmed();
        if (part.isEmpty()) continue;
        const QRegularExpressionMatch m = entry.match(part);
        DtcBroadcast b;
        bool ok = m.hasMatch();
        if (ok)
        {
            b.name = m.captured(1).trimmed();
            b.id = m.captured(2).toUInt(&ok, 16);
            //29-bit when it doesn't fit in 11 bits, or is written with more digits than an 11-bit ID has
            b.extended = b.id > 0x7FF || m.captured(2).size() > 3;
            ok = ok && b.id <= 0x1FFFFFFFU && !b.name.isEmpty();
            if (!m.captured(3).isEmpty()) b.bus = m.captured(3).toInt();
            if (!m.captured(4).isEmpty())
            {
                b.firstByte = m.captured(4).toInt();
                const int last = m.captured(5).isEmpty() ? b.firstByte : m.captured(5).toInt();
                b.bytes = last - b.firstByte + 1;
                ok = ok && b.bytes >= 1 && b.bytes <= 4 && last <= 7;
            }
            if (!m.captured(6).isEmpty()) b.none = m.captured(6).toUInt(nullptr, 16);
        }
        if (!ok)
        {
            if (error) *error = QObject::tr("\"%1\" isn't a broadcast code message (write EMS = 0x18AAFAF1, with "
                                            "@0 for a bus and bytes 0-2 for where the code is, if needed)").arg(part);
            return false;
        }
        list.append(b);
    }
    *out = list;
    return true;
}

const DtcBroadcast *DtcSettings::broadcastFor(int bus, quint32 id, bool extendedFrame) const
{
    for (const DtcBroadcast &b : broadcasts)
        if (b.id == id && b.extended == extendedFrame && (b.bus < 0 || b.bus == bus)) return &b;
    return nullptr;
}

QJsonObject DtcSettings::toJson() const
{
    QJsonObject obj;
    obj["obd11Bit"] = obd11Bit;
    obj["obd29Bit"] = obd29Bit;
    if (!extraIds.isEmpty()) obj["extraIds"] = extraIdsText();
    if (extendedAddressing) obj["extendedAddressing"] = true;
    if (!descriptionsFile.isEmpty()) obj["descriptions"] = descriptionsFile;
    if (!j1939) obj["j1939"] = false;
    if (!broadcasts.isEmpty()) obj["broadcast"] = broadcastsText();
    return obj;
}

DtcSettings DtcSettings::fromJson(const QJsonObject &obj)
{
    DtcSettings s;
    s.obd11Bit = obj.value("obd11Bit").toBool(true);
    s.obd29Bit = obj.value("obd29Bit").toBool(true);
    parseExtraIds(obj.value("extraIds").toString(), &s.extraIds, nullptr);
    s.extendedAddressing = obj.value("extendedAddressing").toBool(false);
    s.descriptionsFile = obj.value("descriptions").toString();
    s.j1939 = obj.value("j1939").toBool(true);
    parseBroadcasts(obj.value("broadcast").toString(), &s.broadcasts, nullptr);
    return s;
}

// ---------- descriptions ----------

static QStringList csvFields(const QString &line)
{
    QStringList fields;
    QString field;
    bool quoted = false;
    for (int i = 0; i < line.size(); i++)
    {
        const QChar c = line[i];
        if (quoted)
        {
            if (c == '"' && i + 1 < line.size() && line[i + 1] == '"') { field += '"'; i++; }
            else if (c == '"') quoted = false;
            else field += c;
        }
        else if (c == '"') quoted = true;
        else if (c == ',') { fields << field.trimmed(); field.clear(); }
        else field += c;
    }
    fields << field.trimmed();
    return fields;
}

bool DtcDescriptions::load(const QString &path, QString *error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        if (error) *error = file.errorString();
        return false;
    }
    return parse(QString::fromUtf8(file.readAll()), error);
}

bool DtcDescriptions::parse(const QString &text, QString *error)
{
    QHash<QString, QList<Item>> loaded;
    static const QRegularExpression codePattern("^[PCBU][0-3][0-9A-F]{3}(-[0-9A-F]{2})?$");
    static const QRegularExpression spnPattern("^SPN\\s*(\\d{1,6})(?:\\s*FMI\\s*(\\d{1,2}))?$"); //J1939
    static const QRegularExpression hexPattern("^(?:0X)?([0-9A-F]{2,8})$"); //a broadcast code, all its digits
    int lineNo = 0;
    for (const QString &raw : text.split('\n'))
    {
        lineNo++;
        const QString line = raw.trimmed();
        if (line.isEmpty() || line.startsWith('#')) continue;
        const QStringList f = csvFields(line);
        QString code = f.value(0).trimmed().toUpper();
        const QRegularExpressionMatch spn = spnPattern.match(code);
        if (spn.hasMatch()) //written as the list shows it: "SPN 110 FMI 0", or "SPN 110" for any FMI
        {
            code = "SPN " + QString::number(spn.captured(1).toUInt());
            if (!spn.captured(2).isEmpty()) code += " FMI " + QString::number(spn.captured(2).toUInt());
        }
        else if (codePattern.match(code).hasMatch()) {}
        else if (const QRegularExpressionMatch hex = hexPattern.match(code); hex.hasMatch()) code = hex.captured(1);
        else
        {
            if (loaded.isEmpty() && lineNo <= 1) continue; //a header line
            if (error) *error = QObject::tr("Line %1: \"%2\" isn't a code like P0301, P0301-1C, SPN 110 FMI 0 or C10987").arg(lineNo).arg(f.value(0));
            return false;
        }
        Item item;
        item.text = f.value(1);
        const QString ecu = f.value(2);
        if (!ecu.isEmpty())
        {
            bool ok = false;
            quint32 id = ecu.startsWith("0x", Qt::CaseInsensitive) ? ecu.mid(2).toUInt(&ok, 16) : ecu.toUInt(&ok, 16);
            if (!ok)
            {
                if (error) *error = QObject::tr("Line %1: \"%2\" isn't an ECU reply ID").arg(lineNo).arg(ecu);
                return false;
            }
            item.ecu = id;
        }
        loaded[code].append(item);
    }
    byCode = loaded;
    return true;
}

int DtcDescriptions::count() const
{
    int n = 0;
    for (const auto &items : byCode) n += items.size();
    return n;
}

QString DtcDescriptions::find(const QString &code, quint32 ecu) const
{
    auto it = byCode.constFind(code);
    if (it == byCode.constEnd()) return QString();
    for (const Item &item : *it)
        if (item.ecu == qint64(ecu)) return item.text;
    for (const Item &item : *it)
        if (item.ecu < 0) return item.text;
    return QString();
}

QString DtcDescriptions::lookup(const DtcDecode::Dtc &dtc, quint32 ecu) const
{
    if (byCode.isEmpty()) return QString();
    QString text = find(dtc.text(), ecu);
    if (text.isEmpty() && dtc.baseText() != dtc.text()) text = find(dtc.baseText(), ecu);
    return text;
}

QString DtcEntry::ecuText() const
{
    if (!ecuName.isEmpty()) return ecuName;
    if (DtcDecode::sourceOf(dtc.kind) == "j1939") return "SA 0x" + QString("%1").arg(ecu & 0xFF, 2, 16, QChar('0')).toUpper();
    return "0x" + QString::number(ecu, 16).toUpper();
}

// ---------- tracker ----------

bool DtcTracker::isLinkedReplyId(int bus, quint32 id, bool extendedFrame) const
{
    if (!pollerState.exists || bus != pollerState.bus) return false;
    for (const PollerStatus::UdsEcu &ecu : pollerState.udsEcus)
        if (ecu.replyId == id && (ecu.replyId > 0x7FF) == extendedFrame) return true;
    return false;
}

void DtcTracker::setSettings(const DtcSettings &s)
{
    config = s;
    addressed.setExtendedAddressing(true);
    clear();
}

void DtcTracker::clear()
{
    table.clear();
    eventList.clear();
    appearedNow.clear();
    plain.reset();
    addressed.reset();
    j1939Transport.reset();
    lastDm1Us.clear();
    broadcastState.clear();
    newestUs = 0;
    replies = 0;
}

bool DtcTracker::feedJ1939(const CommFrame &frame, qint64 frameUs, bool *handled)
{
    *handled = false;
    if (!config.j1939 || !frame.hasExtendedFrameFormat()) return false;
    const quint32 id = frame.frameId();
    const quint32 pgn = DtcDecode::j1939Pgn(id);
    QByteArray data;
    quint32 messagePgn = pgn;
    quint8 source = quint8(id & 0xFF);
    if (pgn == DtcDecode::PgnTpCm || pgn == DtcDecode::PgnTpDt)
    {
        *handled = true;
        if (!j1939Transport.feed(frame.getBus(), id, frame.payload(), &messagePgn, &source, &data)) return false;
    }
    else if (pgn == DtcDecode::PgnDm1 || pgn == DtcDecode::PgnDm2)
    {
        *handled = true;
        data = frame.payload();
    }
    else return false;
    if (messagePgn != DtcDecode::PgnDm1 && messagePgn != DtcDecode::PgnDm2) return false;
    DtcDecode::Reply reply;
    if (!DtcDecode::decodeJ1939(data, messagePgn == DtcDecode::PgnDm2, &reply)) return false;
    if (messagePgn == DtcDecode::PgnDm1) lastDm1Us.insert((quint64(quint32(frame.getBus())) << 8) | source, frameUs);
    apply(frame.getBus(), source, reply, frameUs, id);
    return true;
}

void DtcTracker::broadcastGone(DtcEntry &e, qint64 frameUs)
{
    e.present = false;
    e.missedTurns = 0;
    DtcEvent event{frameUs, e, false, false};
    event.entry.description = descriptions.lookup(e.dtc, e.ecu);
    addEvent(event);
}

//A message that carries one trouble code as it is. An ECU with several codes sends them in turn, so a code stays
//present while the ECU keeps coming back to it, and goes when the ECU says "no code", has been round its other
//codes twice without it, or has sent one other code alone for BroadcastAloneUs.
bool DtcTracker::feedBroadcast(const CommFrame &frame, qint64 frameUs, bool *handled)
{
    *handled = false;
    if (config.broadcasts.isEmpty()) return false;
    const int bus = frame.getBus();
    const quint32 id = frame.frameId();
    const DtcBroadcast *source = config.broadcastFor(bus, id, frame.hasExtendedFrameFormat());
    if (!source) return false;
    *handled = true;
    const QByteArray data = frame.payload();
    if (data.size() < source->firstByte + source->bytes) return false;
    quint32 code = 0;
    for (int i = 0; i < source->bytes; i++) code = (code << 8) | quint8(data[source->firstByte + i]);

    BroadcastState &state = broadcastState[(quint64(quint32(bus)) << 32) | id];
    const bool newTurn = !state.seen || state.code != code;
    if (newTurn)
    {
        state.seen = true;
        state.code = code;
        state.sinceUs = frameUs;
        replies++;
    }
    appearedNow.clear();
    bool changed = newTurn;
    const bool none = code == source->none;
    auto sameEcu = [&](const DtcEntry &e) {
        return e.bus == bus && e.ecu == id && e.dtc.kind == DtcDecode::Kind::Broadcast;
    };

    if (!none)
    {
        Key key{bus, id, DtcDecode::Kind::Broadcast, code};
        auto it = table.find(key);
        const bool firstTime = it == table.end();
        if (firstTime)
        {
            DtcEntry entry;
            entry.dtc.kind = DtcDecode::Kind::Broadcast;
            entry.dtc.code = code;
            entry.dtc.digits = quint8(source->bytes * 2);
            entry.ecu = id;
            entry.ecuName = source->name;
            entry.bus = bus;
            entry.firstUs = frameUs;
            it = table.insert(key, entry);
        }
        it->lastUs = frameUs;
        it->frameId = id;
        it->missedTurns = 0;
        if (newTurn) it->count++; //times the ECU came to it, not frames
        if (!it->present)
        {
            it->present = true;
            DtcEvent event{frameUs, *it, true, firstTime};
            event.entry.description = descriptions.lookup(it->dtc, id);
            appearedNow.append(event);
            addEvent(event);
            changed = true;
        }
    }

    int present = 0;
    for (const DtcEntry &e : table)
        if (sameEcu(e) && e.present) present++;
    for (DtcEntry &e : table)
    {
        if (!sameEcu(e) || !e.present || (!none && e.dtc.code == code)) continue;
        bool gone = none;
        if (!gone && newTurn) gone = ++e.missedTurns >= 2 * present;
        if (!gone && !newTurn) gone = frameUs - state.sinceUs > BroadcastAloneUs;
        if (!gone) continue;
        broadcastGone(e, frameUs);
        changed = true;
    }

    //"last seen" moves on while a code stays: say so about once a second
    if (!changed && !none && frameUs - state.reportedUs >= 1000000) changed = true;
    if (changed) state.reportedUs = frameUs;
    return changed;
}

bool DtcTracker::isStale(const DtcEntry &e) const
{
    if (e.dtc.kind != DtcDecode::Kind::J1939Active || !e.present) return false;
    const qint64 last = lastDm1Us.value((quint64(quint32(e.bus)) << 8) | (e.ecu & 0xFF), e.lastUs);
    return newestUs - last > StaleUs;
}

bool DtcTracker::feed(const CommFrame &frame, qint64 frameUs)
{
    newestUs = frameUs; //frames come in order; after a jump back the hub reads them again from there
    bool broadcast = false;
    const bool listChanged = feedBroadcast(frame, frameUs, &broadcast);
    if (broadcast) return listChanged;
    bool j1939 = false;
    const bool changed = feedJ1939(frame, frameUs, &j1939);
    if (j1939) return changed;
    const quint32 id = frame.frameId();
    const bool ext = frame.hasExtendedFrameFormat();
    const bool linked = isLinkedReplyId(frame.getBus(), id, ext);
    if (!linked && !config.isReplyId(id, ext)) return false;
    QByteArray message;
    //the poller's UDS ECUs use normal addressing, whatever DTC Settings says about the extra IDs
    IsoTpListener &listener = !linked && config.usesExtendedAddressing(id, ext) ? addressed : plain;
    if (!listener.feed(frame.getBus(), id, frame.payload(), &message)) return false;
    DtcDecode::Reply reply;
    if (!DtcDecode::decode(message, &reply)) return false;
    apply(frame.getBus(), id, reply, frameUs, id);
    return true;
}

void DtcTracker::apply(int bus, quint32 ecu, const DtcDecode::Reply &reply, qint64 frameUs, quint32 frameId)
{
    replies++;
    appearedNow.clear();
    //the latest reply of a kind from an ECU says what's present now
    QSet<quint32> wasPresent;
    for (DtcEntry &e : table)
    {
        if (e.bus != bus || e.ecu != ecu || e.dtc.kind != reply.kind) continue;
        if (e.present) wasPresent.insert(e.dtc.code);
        e.present = false;
    }
    QSet<quint32> isPresent;
    for (const DtcDecode::Dtc &dtc : reply.dtcs)
    {
        Key key{bus, ecu, dtc.kind, dtc.code};
        auto it = table.find(key);
        const bool firstTime = it == table.end();
        if (firstTime)
        {
            DtcEntry entry;
            entry.dtc = dtc;
            entry.ecu = ecu;
            entry.bus = bus;
            entry.firstUs = frameUs;
            it = table.insert(key, entry);
        }
        it->dtc.status = dtc.status;
        it->lastUs = frameUs;
        it->count++;
        it->dtc.lamps = dtc.lamps;
        it->frameId = frameId;
        it->present = DtcDecode::isActive(dtc);
        if (it->present) isPresent.insert(dtc.code);
        if (it->present && !wasPresent.contains(dtc.code))
        {
            DtcEvent event{frameUs, *it, true, firstTime};
            event.entry.description = descriptions.lookup(it->dtc, ecu);
            appearedNow.append(event);
            addEvent(event);
        }
    }
    //and what's gone since the last one
    for (const DtcEntry &e : table)
    {
        if (e.bus != bus || e.ecu != ecu || e.dtc.kind != reply.kind) continue;
        if (wasPresent.contains(e.dtc.code) && !isPresent.contains(e.dtc.code))
        {
            DtcEvent event{frameUs, e, false, false};
            event.entry.description = descriptions.lookup(e.dtc, ecu);
            addEvent(event);
        }
    }
}

void DtcTracker::addEvent(const DtcEvent &event)
{
    eventList.append(event);
    if (eventList.size() > MaxEvents) eventList.remove(0, eventList.size() - MaxEvents);
}

QList<DtcEntry> DtcTracker::entries() const
{
    QList<DtcEntry> list;
    list.reserve(table.size());
    for (const DtcEntry &e : table)
    {
        DtcEntry copy = e;
        copy.description = descriptions.lookup(e.dtc, e.ecu);
        copy.stale = isStale(e);
        list.append(copy);
    }
    std::sort(list.begin(), list.end(), [](const DtcEntry &a, const DtcEntry &b) {
        if (a.firstUs != b.firstUs) return a.firstUs < b.firstUs;
        if (a.ecu != b.ecu) return a.ecu < b.ecu;
        return a.dtc.code < b.dtc.code;
    });
    return list;
}

int DtcTracker::presentCount() const
{
    int n = 0;
    for (const DtcEntry &e : table) n += e.present ? 1 : 0;
    return n;
}
