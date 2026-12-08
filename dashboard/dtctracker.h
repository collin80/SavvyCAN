#ifndef DTCTRACKER_H
#define DTCTRACKER_H

#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QPair>
#include <QSet>
#include <QString>
#include <algorithm>
#include "bus_protocols/dtc_decode.h"
#include "can_structs.h"
#include "pollerlink.h"

//A message in which an ECU broadcasts its trouble code, with no request and no protocol: some of its bytes,
//read as one number, are the code, and one value means "no code". An ECU with several codes sends them in turn.
struct DtcBroadcast
{
    QString name;         //shown as the ECU
    quint32 id = 0;
    bool extended = true; //a 29-bit ID
    int bus = -1;         //-1: any
    int firstByte = 0;
    int bytes = 3;        //1 to 4, the most significant first
    quint32 none = 0;     //the value that means no code
    bool operator==(const DtcBroadcast &o) const
    {
        return name == o.name && id == o.id && extended == o.extended && bus == o.bus && firstByte == o.firstByte
            && bytes == o.bytes && none == o.none;
    }
};

//Where the dashboard looks for diagnostic replies, saved in the .sdash file ("dtc")
struct DtcSettings
{
    bool obd11Bit = true;            //0x7E8-0x7EF
    bool obd29Bit = true;            //0x18DAF1xx
    QList<QPair<quint32, quint32>> extraIds; //more reply IDs, as ranges (both ends included), for manufacturer ECUs
    bool extendedAddressing = false; //on the extra IDs: the first data byte is an address byte
    bool j1939 = true;               //J1939 DM1 and DM2 (29-bit IDs, any sender), single frames and transport
    QString descriptionsFile;        //CSV of code,description[,ecu]; empty for none
    QList<DtcBroadcast> broadcasts;  //messages that carry a trouble code as they are

    bool isReplyId(quint32 id, bool extendedFrame) const;
    bool usesExtendedAddressing(quint32 id, bool extendedFrame) const;
    QString extraIdsText() const; //"0x7A8-0x7AF, 0x6F1"
    //reads what extraIdsText() writes; false with a message for anything else
    static bool parseExtraIds(const QString &text, QList<QPair<quint32, quint32>> *out, QString *error);
    //"EMS = 0x18AAFAF1 @0; BMS 1 = 0x18AA2701 @0 bytes 0-2 none 0": name = ID, then optionally @bus, the code's
    //bytes (first-last, counted from 0) and the value that means no code; entries apart by ; or new lines
    QString broadcastsText() const;
    static bool parseBroadcasts(const QString &text, QList<DtcBroadcast> *out, QString *error);
    const DtcBroadcast *broadcastFor(int bus, quint32 id, bool extendedFrame) const;

    //the descriptions file as a path to open: one written without a folder (or with a relative one) is looked
    //for beside the dashboard file, so a dashboard and its descriptions can be kept and passed on together
    static QString descriptionsPath(const QString &file, const QString &dashboardFile);

    QJsonObject toJson() const;
    static DtcSettings fromJson(const QJsonObject &obj);
    bool operator==(const DtcSettings &o) const
    {
        return obd11Bit == o.obd11Bit && obd29Bit == o.obd29Bit && extraIds == o.extraIds
            && extendedAddressing == o.extendedAddressing && descriptionsFile == o.descriptionsFile && j1939 == o.j1939
            && broadcasts == o.broadcasts;
    }
};

//Code descriptions from a CSV the user supplies: code,description[,ecu]. A header line, blank lines and lines
//starting with # are skipped; fields can be in double quotes. Codes as P0301, P0301-1C, or SPN 110 FMI 0 and
//SPN 110 for J1939, or a broadcast code in hex with all its digits (C10987). An ECU (reply ID, as 0x7E8 or 7E8,
//a J1939 source address, or the ID of a broadcast message) makes the description that ECU's only.
class DtcDescriptions
{
public:
    bool load(const QString &path, QString *error);
    bool parse(const QString &text, QString *error);
    void clear() { byCode.clear(); }
    int count() const;
    //the full code first (P0301-1C), then the code without the failure type (P0301); this ECU's, then anyone's
    QString lookup(const DtcDecode::Dtc &dtc, quint32 ecu) const;

private:
    struct Item
    {
        qint64 ecu = -1; //-1: any
        QString text;
    };
    QString find(const QString &code, quint32 ecu) const;
    QHash<QString, QList<Item>> byCode;
};

struct DtcEntry
{
    DtcDecode::Dtc dtc;   //its status is the latest one
    quint32 ecu = 0;      //the reply ID it came from; J1939: the sender's source address; broadcast: the message ID
    QString ecuName;      //broadcast: the name DTC Settings gives the message
    quint32 frameId = 0;  //the ID of the frame its latest reply ended in (J1939: the DM1/DM2 or transport frame)
    int bus = 0;
    qint64 firstUs = 0;   //frame time of the first reply with it
    qint64 lastUs = 0;
    int count = 0;        //replies it was in
    bool present = false; //in the latest reply of its kind from that ECU (UDS, KWP2000: and its status says so)
    bool stale = false;   //J1939 DM1: the ECU hasn't broadcast one for StaleUs, so nobody knows if it's still active
    int missedTurns = 0;  //broadcast: other codes the ECU has sent since this one
    QString description;
    QString ecuText() const; //"0x7E8", "SA 0x00" for a J1939 source address, or a broadcast message's name
};

//A code appearing in, or going from, an ECU's replies: for the event log and DTC triggers
struct DtcEvent
{
    qint64 timeUs = 0;
    DtcEntry entry;      //as it was then, with its description
    bool appeared = true; //false: it went (cleared)
    bool firstTime = false; //appeared, never seen before
};

//Every DTC seen in diagnostic replies on the bus, per ECU. It only listens: requests come from the OBD-II Poller,
//the UDS Scanner or a tester. Fed frames in order by the SignalHub (live, reload and review), and does nothing
//while no widget uses it.
class DtcTracker
{
public:
    DtcTracker() { addressed.setExtendedAddressing(true); }
    void setSettings(const DtcSettings &s);
    const DtcSettings &settings() const { return config; }
    void setDescriptions(const DtcDescriptions &d) { descriptions = d; }
    //What the OBD-II Poller is doing. The UDS ECUs listed in it are read too, on its bus (normal addressing), as
    //long as they're listed: not saved, and nothing already in the list changes.
    void setPoller(const PollerStatus &status) { pollerState = status; }
    const PollerStatus &poller() const { return pollerState; }
    bool isLinkedReplyId(int bus, quint32 id, bool extendedFrame) const;
    const DtcDescriptions &descriptionTable() const { return descriptions; }

    void addUser() { users++; }
    void removeUser() { users = std::max(0, users - 1); }
    bool isActive() const { return users > 0; }

    void clear();
    bool feed(const CommFrame &frame, qint64 frameUs); //true when the list changed

    QList<DtcEntry> entries() const; //first seen first, with descriptions
    int presentCount() const;
    int replyCount() const { return replies; } //DTC replies read since the last clear
    //codes appearing and going, oldest first (the last MaxEvents of them)
    const QVector<DtcEvent> &events() const { return eventList; }
    //what the last reply read made appear
    const QList<DtcEvent> &appeared() const { return appearedNow; }
    static constexpr int MaxEvents = 2000;
    static constexpr qint64 StaleUs = 3000000; //a DM1 comes every second while an ECU is on
    //broadcast: an ECU that has sent the same code for this long isn't taking turns, so its other codes are gone
    static constexpr qint64 BroadcastAloneUs = 5000000;

private:
    struct Key
    {
        int bus;
        quint32 ecu;
        DtcDecode::Kind kind;
        quint32 code;
        bool operator==(const Key &o) const { return bus == o.bus && ecu == o.ecu && kind == o.kind && code == o.code; }
    };
    friend size_t qHash(const Key &k, size_t seed) { return qHashMulti(seed, k.bus, k.ecu, int(k.kind), k.code); }

    void apply(int bus, quint32 ecu, const DtcDecode::Reply &reply, qint64 frameUs, quint32 frameId);
    bool feedJ1939(const CommFrame &frame, qint64 frameUs, bool *handled);
    bool feedBroadcast(const CommFrame &frame, qint64 frameUs, bool *handled);
    void broadcastGone(DtcEntry &e, qint64 frameUs);
    bool isStale(const DtcEntry &e) const;
    void addEvent(const DtcEvent &event);

    DtcSettings config;
    PollerStatus pollerState;
    DtcDescriptions descriptions;
    int users = 0;
    IsoTpListener plain;
    IsoTpListener addressed; //extended addressing
    J1939TransportListener j1939Transport;
    QHash<quint64, qint64> lastDm1Us; //(bus, source address) -> frame time of its latest DM1
    struct BroadcastState
    {
        bool seen = false;
        quint32 code = 0;      //what the message says now
        qint64 sinceUs = 0;    //and since when
        qint64 reportedUs = 0; //when the list was last said to have changed
    };
    QHash<quint64, BroadcastState> broadcastState; //(bus, message ID) -> what it is sending
    qint64 newestUs = 0;
    QHash<Key, DtcEntry> table;
    int replies = 0;
    QVector<DtcEvent> eventList;
    QList<DtcEvent> appearedNow;
};

#endif // DTCTRACKER_H
