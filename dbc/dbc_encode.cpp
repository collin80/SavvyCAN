#include "dbc_encode.h"

#include <QCoreApplication>
#include <cfloat>
#include <cmath>
#include <cstring>

#include "dbc_classes.h"
#include "dbchandler.h"

namespace
{
    const int MAX_PAYLOAD_BYTES = 256; //the decoder reads up to bit 2047 (CAN FD 64 bytes, FlexRay 254)
    const int MAX_MUX_DEPTH = 16;      //multiplexors above a signal; more means a loop in the DBC

    QString tr(const char *text)
    {
        return QCoreApplication::translate("DbcEncode", text);
    }

    void setText(QString *out, const QString &text)
    {
        if (out) *out = text;
    }

    quint64 maskFor(int bits)
    {
        return bits >= 64 ? ~0ULL : ((1ULL << bits) - 1);
    }

    QString number(double value)
    {
        return QString::number(value, 'g', 12);
    }

    //The physical range a signal's bits hold, low to high (a negative factor swaps the ends)
    void physicalRange(const DBC_SIGNAL &sig, double rawLow, double rawHigh, double &low, double &high)
    {
        low = rawLow * sig.factor + sig.bias;
        high = rawHigh * sig.factor + sig.bias;
        if (low > high) std::swap(low, high);
    }

    //A raw integer (a value table entry, a start value or a multiplexor value) as the signal's bits
    bool fitRawInteger(const DBC_SIGNAL &sig, qint64 value, quint64 &raw)
    {
        const int bits = sig.signalSize;
        if (bits < 1 || bits > 64) return false;
        if (sig.valType == SIGNED_INT)
        {
            if (bits < 64)
            {
                const qint64 low = -(qint64(1) << (bits - 1));
                const qint64 high = (qint64(1) << (bits - 1)) - 1;
                if (value < low || value > high) return false;
            }
            raw = quint64(value) & maskFor(bits);
            return true;
        }
        if (value < 0) return false;
        if (bits < 64 && quint64(value) > maskFor(bits)) return false;
        raw = quint64(value);
        return true;
    }

    bool growTo(QByteArray &data, int bytes, QString *error)
    {
        if (bytes > MAX_PAYLOAD_BYTES)
        {
            setText(error, tr("The signal ends past byte %1, the most a frame can hold.").arg(MAX_PAYLOAD_BYTES));
            return false;
        }
        if (data.size() < bytes) data.append(QByteArray(bytes - data.size(), '\0'));
        return true;
    }

    //Writes raw bits for the signal, growing the payload to reach its last byte
    bool place(const DBC_SIGNAL &sig, quint64 raw, QByteArray &data, QString *error)
    {
        const int bits = DbcEncode::bitsUsed(sig);
        if (bits < 1 || bits > 64)
        {
            setText(error, tr("%1 is %2 bits long: only 1 to 64 can be encoded.").arg(sig.name).arg(bits));
            return false;
        }
        if (sig.startBit < 0)
        {
            setText(error, tr("%1 starts at bit %2.").arg(sig.name).arg(sig.startBit));
            return false;
        }
        if (!growTo(data, DbcEncode::lastByte(sig.startBit, bits, sig.intelByteOrder) + 1, error)) return false;
        return DbcEncode::writeBits(data, sig.startBit, bits, sig.intelByteOrder, raw);
    }
}

namespace DbcEncode
{

int lastByte(int startBit, int bitLength, bool intelByteOrder)
{
    if (intelByteOrder) return (startBit + bitLength - 1) / 8;
    const int msb = (startBit / 8) * 8 + (7 - (startBit % 8)); //bits numbered from the top of byte 0
    return (msb + bitLength - 1) / 8;
}

int bitsUsed(const DBC_SIGNAL &sig)
{
    if (sig.valType == SP_FLOAT) return 32;
    if (sig.valType == DP_FLOAT) return 64;
    return sig.signalSize;
}

bool writeBits(QByteArray &data, int startBit, int bitLength, bool intelByteOrder, quint64 raw)
{
    if (bitLength < 1 || bitLength > 64 || startBit < 0) return false;
    if (lastByte(startBit, bitLength, intelByteOrder) >= data.size()) return false;

    //The same walk as Utility::processIntegerSignal, writing instead of reading
    int bit = startBit;
    for (int bitpos = 0; bitpos < bitLength; bitpos++)
    {
        const int valueBit = intelByteOrder ? bitpos : (bitLength - bitpos - 1);
        const char mask = char(1 << (bit % 8));
        if ((raw >> valueBit) & 1) data[bit / 8] = char(data[bit / 8] | mask);
        else data[bit / 8] = char(data[bit / 8] & ~mask);

        if (intelByteOrder) bit++;
        else if ((bit % 8) == 0) bit += 15;
        else bit--;
    }
    return true;
}

bool rawForValue(const DBC_SIGNAL &sig, double value, quint64 &raw, QString *error, QString *warning)
{
    setText(warning, QString());
    if (sig.valType == STRING)
    {
        setText(error, tr("%1 is a text signal, which can't be encoded.").arg(sig.name));
        return false;
    }
    if (!std::isfinite(value))
    {
        setText(error, tr("%1 isn't a number that can be sent.").arg(number(value)));
        return false;
    }
    if (sig.factor == 0.0 || !std::isfinite(sig.factor) || !std::isfinite(sig.bias))
    {
        setText(error, tr("%1 has a factor of 0, so no raw value gives %2.").arg(sig.name, number(value)));
        return false;
    }

    const double scaled = (value - sig.bias) / sig.factor;

    if (sig.valType == SP_FLOAT || sig.valType == DP_FLOAT)
    {
        if (!std::isfinite(scaled) || (sig.valType == SP_FLOAT && std::fabs(scaled) > FLT_MAX))
        {
            setText(error, tr("%1 is too large for %2, a %3 float.").arg(number(value), sig.name,
                    sig.valType == SP_FLOAT ? tr("32-bit") : tr("64-bit")));
            return false;
        }
        if (sig.valType == SP_FLOAT)
        {
            const float f = float(scaled);
            quint32 bits;
            std::memcpy(&bits, &f, sizeof(bits));
            raw = bits;
        }
        else
        {
            quint64 bits;
            std::memcpy(&bits, &scaled, sizeof(bits));
            raw = bits;
        }
    }
    else
    {
        const int bits = sig.signalSize;
        if (bits < 1 || bits > 64)
        {
            setText(error, tr("%1 is %2 bits long: only 1 to 64 can be encoded.").arg(sig.name).arg(bits));
            return false;
        }
        const bool isSigned = (sig.valType == SIGNED_INT);
        const double rawLow = isSigned ? -std::ldexp(1.0, bits - 1) : 0.0;
        const double rawLimit = isSigned ? std::ldexp(1.0, bits - 1) : std::ldexp(1.0, bits); //one past the top
        const double r = std::round(scaled);
        if (!std::isfinite(r) || r < rawLow || r >= rawLimit)
        {
            double low, high;
            physicalRange(sig, rawLow, rawLimit - 1.0, low, high);
            setText(error, tr("%1 is outside what %2 can hold in %3 bits (%4 to %5).")
                    .arg(number(value), sig.name).arg(bits).arg(number(low), number(high)));
            return false;
        }
        if (isSigned) raw = quint64(qint64(r)) & maskFor(bits);
        else if (r >= 9223372036854775808.0) raw = quint64(r - 9223372036854775808.0) | (1ULL << 63);
        else raw = quint64(qint64(r));
    }

    if (sig.min < sig.max && (value < sig.min || value > sig.max))
        setText(warning, tr("%1 is outside the DBC's range for %2 (%3 to %4).")
                .arg(number(value), sig.name, number(sig.min), number(sig.max)));
    return true;
}

bool rawForName(const DBC_SIGNAL &sig, const QString &name, quint64 &raw, QString *error)
{
    if (sig.valType != UNSIGNED_INT && sig.valType != SIGNED_INT)
    {
        setText(error, tr("%1 isn't an integer signal, so it has no value names.").arg(sig.name));
        return false;
    }
    const QString wanted = name.trimmed();
    for (const DBC_VAL_ENUM_ENTRY &entry : sig.valList)
    {
        if (entry.descript.trimmed().compare(wanted, Qt::CaseInsensitive) != 0) continue;
        if (!fitRawInteger(sig, entry.value, raw))
        {
            setText(error, tr("\"%1\" is raw value %2, which %3 can't hold in %4 bits.")
                    .arg(entry.descript).arg(entry.value).arg(sig.name).arg(sig.signalSize));
            return false;
        }
        return true;
    }
    setText(error, tr("%1 has no value named \"%2\".").arg(sig.name, wanted));
    return false;
}

bool encodeRaw(const DBC_SIGNAL &sig, quint64 raw, QByteArray &payload, QString *error)
{
    if (sig.valType == STRING)
    {
        setText(error, tr("%1 is a text signal, which can't be encoded.").arg(sig.name));
        return false;
    }

    QByteArray out = payload;
    if (sig.parentMessage && !growTo(out, int(qMin(sig.parentMessage->len, unsigned(MAX_PAYLOAD_BYTES))), error))
        return false;

    //Each multiplexor above the signal gets the lowest value that selects the one below it
    const DBC_SIGNAL *child = &sig;
    for (int depth = 0; child->isMultiplexed; depth++)
    {
        const DBC_SIGNAL *parent = child->multiplexParent;
        const QList<QPair<int, int>> &ranges = child->multiplexRanges();
        if (!parent || ranges.isEmpty())
        {
            setText(error, tr("%1 is multiplexed, but the DBC has no multiplexor for it.").arg(child->name));
            return false;
        }
        if (depth >= MAX_MUX_DEPTH)
        {
            setText(error, tr("The multiplexors above %1 go round in a loop.").arg(sig.name));
            return false;
        }
        int select = ranges.first().first;
        for (const QPair<int, int> &range : ranges) select = qMin(select, range.first);

        quint64 parentRaw;
        if (parent->valType == SP_FLOAT || parent->valType == DP_FLOAT || parent->valType == STRING
            || !fitRawInteger(*parent, select, parentRaw))
        {
            setText(error, tr("%1 can't hold %2, the value that selects %3.")
                    .arg(parent->name).arg(select).arg(child->name));
            return false;
        }
        if (!place(*parent, parentRaw, out, error)) return false;
        child = parent;
    }

    if (!place(sig, raw, out, error)) return false;
    payload = out;
    return true;
}

bool encode(const DBC_SIGNAL &sig, double value, QByteArray &payload, QString *error, QString *warning)
{
    quint64 raw;
    if (!rawForValue(sig, value, raw, error, warning)) return false;
    return encodeRaw(sig, raw, payload, error);
}

bool encodeName(const DBC_SIGNAL &sig, const QString &name, QByteArray &payload, QString *error)
{
    quint64 raw;
    if (!rawForName(sig, name, raw, error)) return false;
    return encodeRaw(sig, raw, payload, error);
}

QByteArray startPayload(const DBC_MESSAGE &msg, const QVariant &fileDefault, int *startValues)
{
    QByteArray payload(int(qMin(msg.len, unsigned(MAX_PAYLOAD_BYTES))), '\0');
    int set = 0;
    if (msg.sigHandler)
    {
        for (DBC_SIGNAL *sig : msg.sigHandler->getSignalsAsList())
        {
            if (!sig || sig->isMultiplexed || sig->valType == STRING) continue;
            const DBC_ATTRIBUTE_VALUE *own = sig->findAttrValByName("GenSigStartValue");
            const QVariant start = own ? own->value : fileDefault;
            bool ok = false;
            const double value = start.toDouble(&ok);
            if (!start.isValid() || !ok || !std::isfinite(value) || value == 0.0) continue;

            quint64 raw;
            if (sig->valType == SP_FLOAT || sig->valType == DP_FLOAT)
            {
                //a start value is raw: for a float signal that is the float itself
                if (!rawForValue(*sig, value * sig->factor + sig->bias, raw)) continue;
            }
            else if (!fitRawInteger(*sig, qint64(std::llround(value)), raw)) continue;

            QByteArray candidate = payload;
            if (!place(*sig, raw, candidate, nullptr)) continue;
            payload = candidate;
            set++;
        }
    }
    if (startValues) *startValues = set;
    return payload;
}

}
