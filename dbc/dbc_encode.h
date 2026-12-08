#ifndef DBC_ENCODE_H
#define DBC_ENCODE_H

#include <QByteArray>
#include <QString>
#include <QVariant>

class DBC_SIGNAL;
class DBC_MESSAGE;

/*
 * Writes DBC signal values into a frame's payload: the inverse of DBC_SIGNAL::processAsDouble and
 * Utility::processIntegerSignal, so a value encoded then decoded comes back the same (to the signal's resolution).
 *
 * - Bit numbering is the decoder's: bit n is bit (n % 8) of byte (n / 8), bit 0 the least significant. An Intel
 *   signal's start bit is its least significant bit and it counts up. A Motorola signal's start bit is its most
 *   significant bit; it counts down within a byte and carries on at bit 7 of the next byte.
 * - Only the signal's bits change; every other bit of the payload is left as it was.
 * - raw = round((value - offset) / factor). A value the signal's bits can't hold is refused, never wrapped. A value
 *   outside the DBC's min/max is allowed (many DBCs have min/max wrong or 0/0) but reported as a warning.
 * - Single floats take 32 bits and double floats 64, whatever the signal size says, as in the decoder.
 * - Encoding a multiplexed signal also sets its multiplexor (and with extended multiplexing each multiplexor above
 *   that) to the lowest value that selects it.
 * - The payload grows with zeros to the message's DBC length (and to the signal's last byte), and never shrinks.
 * - String signals aren't encoded.
 *
 * Nothing here sends a frame.
 */
namespace DbcEncode
{
    //The last payload byte a signal uses (see the bit numbering above)
    int lastByte(int startBit, int bitLength, bool intelByteOrder);
    //The bits a signal takes in the payload: SP float 32, DP float 64, else its size
    int bitsUsed(const DBC_SIGNAL &sig);

    //Writes the low bitLength bits of raw at the signal's position. False (and data unchanged) if a bit would fall
    //past the end of data or the size isn't 1 to 64.
    bool writeBits(QByteArray &data, int startBit, int bitLength, bool intelByteOrder, quint64 raw);

    //The raw bits for a physical value: two's complement within the signal's size for signed signals, the IEEE 754
    //bits for floats. False with a reason when it can't be encoded; warning is set (else cleared) when the value is
    //outside the DBC's min/max.
    bool rawForValue(const DBC_SIGNAL &sig, double value, quint64 &raw, QString *error = nullptr,
                     QString *warning = nullptr);
    //The raw value a name in the signal's value table stands for ("On" -> 1). Names are matched ignoring case.
    bool rawForName(const DBC_SIGNAL &sig, const QString &name, quint64 &raw, QString *error = nullptr);

    //Puts raw bits in the payload at the signal's position, setting its multiplexors. False with a reason (and the
    //payload unchanged) when it can't.
    bool encodeRaw(const DBC_SIGNAL &sig, quint64 raw, QByteArray &payload, QString *error = nullptr);
    //rawForValue then encodeRaw
    bool encode(const DBC_SIGNAL &sig, double value, QByteArray &payload, QString *error = nullptr,
                QString *warning = nullptr);
    //rawForName then encodeRaw
    bool encodeName(const DBC_SIGNAL &sig, const QString &name, QByteArray &payload, QString *error = nullptr);

    //A payload of the message's length holding the start values (GenSigStartValue, a raw value) of its signals that
    //aren't multiplexed, and of its root multiplexor. A signal without its own GenSigStartValue takes fileDefault
    //when that is valid (the file's attribute default), else stays 0. startValues (if given) counts the signals given
    //a start value other than 0.
    QByteArray startPayload(const DBC_MESSAGE &msg, const QVariant &fileDefault = QVariant(), int *startValues = nullptr);
}

#endif // DBC_ENCODE_H
