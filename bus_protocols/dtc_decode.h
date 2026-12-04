#ifndef DTC_DECODE_H
#define DTC_DECODE_H

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QString>
#include <QVector>

//Diagnostic trouble codes (DTCs) from diagnostic replies, with no GUI so the dashboard and the OBD-II Poller can
//share it. Reads OBD-II Mode 03/07/0A replies and UDS ReadDTCInformation (19 02) replies. J1939 and KWP2000 come
//later.
namespace DtcDecode
{
    enum class Kind
    {
        ObdStored,     //Mode 03 (reply 43)
        ObdPending,    //Mode 07 (reply 47)
        ObdPermanent,  //Mode 0A (reply 4A)
        Uds            //ReadDTCInformation, report by status mask (reply 59 02)
    };

    struct Dtc
    {
        Kind kind = Kind::ObdStored;
        quint32 code = 0;     //OBD-II: 2 bytes; UDS: 3 bytes (2-byte code and the failure type byte)
        quint8 status = 0;    //UDS status byte; 0 for OBD-II
        QString text() const; //"P0301", or "P0301-1C" for UDS
        QString baseText() const; //"P0301" for both: the code without the failure type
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
