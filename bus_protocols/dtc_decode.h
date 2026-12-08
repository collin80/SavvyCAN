#ifndef DTC_DECODE_H
#define DTC_DECODE_H

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QString>
#include <QVector>

//Diagnostic trouble codes (DTCs) from diagnostic replies, with no GUI so the dashboard and the OBD-II Poller can
//share it. Reads OBD-II Mode 03/07/0A replies, UDS ReadDTCInformation (19 02) replies, KWP2000 ReadDTCsByStatus
//(18) replies and J1939 DM1/DM2 broadcasts.
namespace DtcDecode
{
    enum class Kind
    {
        ObdStored,     //Mode 03 (reply 43)
        ObdPending,    //Mode 07 (reply 47)
        ObdPermanent,  //Mode 0A (reply 4A)
        Uds,           //ReadDTCInformation, report by status mask (reply 59 02)
        Kwp,           //KWP2000 ReadDTCsByStatus (reply 58)
        J1939Active,   //J1939 DM1, active codes (PGN 65226), broadcast
        J1939Previous, //J1939 DM2, previously active codes (PGN 65227)
        Broadcast      //a code an ECU broadcasts in a message of its own, one at a time (DTC Settings says which)
    };

    struct Dtc
    {
        Kind kind = Kind::ObdStored;
        //OBD-II and KWP2000: 2 bytes; UDS: 3 bytes (2-byte code and the failure type byte); J1939: SPN << 5 | FMI;
        //broadcast: the code bytes as one number
        quint32 code = 0;
        quint8 status = 0;    //UDS and KWP2000 status byte; J1939 occurrence count; 0 for OBD-II
        quint8 lamps = 0;     //J1939: the reply's lamp status byte (MIL, red stop, amber warning, protect)
        quint8 digits = 0;    //broadcast: hex digits the code is written with (two for each of its bytes)
        QString text() const; //"P0301", "P0301-1C" for UDS, "SPN 110 FMI 0" for J1939, "C10987" for broadcast
        QString baseText() const; //without the failure type: "P0301", "SPN 110"
        bool operator==(const Dtc &o) const { return kind == o.kind && code == o.code && status == o.status; }
    };

    struct Reply
    {
        Kind kind = Kind::ObdStored;
        QList<Dtc> dtcs;   //empty: the ECU says it has none
    };

    //a complete diagnostic reply (ISO-TP already put together), from its service byte on. False for anything
    //that isn't a DTC reply, or is cut short.
    bool decode(const QByteArray &payload, Reply *out);
    //a J1939 DM1 or DM2 message (one frame, or put together from the transport protocol): two lamp bytes, then
    //4-byte SPN/FMI/occurrence records. False when shorter than one record.
    bool decodeJ1939(const QByteArray &data, bool previous, Reply *out);

    //J1939: the parameter group number in a 29-bit ID, and the parts of a code
    quint32 j1939Pgn(quint32 id);
    constexpr quint32 PgnDm1 = 0xFECA, PgnDm2 = 0xFECB, PgnTpCm = 0xEC00, PgnTpDt = 0xEB00;
    inline quint32 j1939Spn(quint32 code) { return code >> 5; }
    inline int j1939Fmi(quint32 code) { return int(code & 0x1F); }

    //the kind of source a kind belongs to, for filters: "obd", "uds", "kwp", "j1939", "broadcast"
    QString sourceOf(Kind kind);
    //a code counts as present while in the latest reply of its kind and (UDS, KWP2000) its status says so
    bool isActive(const Dtc &dtc);
    //the ECU asks for the warning lamp (UDS and KWP2000 bit 7; J1939 MIL or red stop lamp on)
    bool warningLamp(const Dtc &dtc);
    //the status in words for any kind: UDS and KWP2000 status bits, J1939 lamps and occurrences; empty for OBD-II
    QString statusText(const Dtc &dtc);
    QString kwpStatusText(quint8 status);
    QString j1939LampText(quint8 lamps); //"MIL, amber warning"; empty when all off

    //the 2-byte OBD-II code as written: the top two bits pick P, C, B or U
    QString obdCode(quint16 raw);
    //UDS status bits as words ("confirmed, warning lamp"); empty for 0
    QString udsStatusText(quint8 status);
    QString kindName(Kind kind); //"stored", "pending", "permanent", "UDS"

    //UDS status bits (ISO 14229-1)
    enum UdsStatusBit : quint8
    {
        TestFailed = 0x01,
        TestFailedThisCycle = 0x02,
        Pending = 0x04,
        Confirmed = 0x08,
        NotCompletedSinceClear = 0x10,
        FailedSinceClear = 0x20,
        NotCompletedThisCycle = 0x40,
        WarningLamp = 0x80
    };
    //a UDS code counts as present while the ECU says it is failing, pending or confirmed
    bool udsIsActive(quint8 status);
}

//Puts J1939 multi-packet messages back together, broadcast (TP.BAM) or to one address (TP.RTS/CTS), from the
//connection management (PGN 0xEC00) and data transfer (0xEB00) frames. It only listens.
class J1939TransportListener
{
public:
    void reset() { sessions.clear(); }
    //a frame with a 29-bit ID; returns true with the message's PGN, sender and data when this frame completes one
    bool feed(int bus, quint32 id, const QByteArray &data, quint32 *pgn, quint8 *source, QByteArray *message);

private:
    struct Session
    {
        quint32 pgn = 0;
        int size = 0;
        int packets = 0;
        int next = 1;
        QByteArray data;
    };
    QHash<quint64, Session> sessions; //(bus, source, destination) -> message being built
};

//Puts ISO-TP messages back together from frames on one bus and ID, without ever sending flow control: it only
//listens, so the tester that asked has to send it. Single frames, first and consecutive frames (CAN FD lengths
//included); flow control frames are skipped. Out-of-order frames drop the message being built.
class IsoTpListener
{
public:
    void setExtendedAddressing(bool on) { extended = on; } //the first data byte is an address byte
    void reset() { pending.clear(); }
    //a frame's data; returns true and the message when this frame completes one
    bool feed(int bus, quint32 id, const QByteArray &data, QByteArray *message);

private:
    struct Partial
    {
        QByteArray data;
        int length = 0;
        quint8 nextSeq = 1;
    };
    bool extended = false;
    QHash<quint64, Partial> pending; //(bus, id) -> message being built
};

#endif // DTC_DECODE_H
