#include "mcpframematch.h"

#include <QJsonArray>
#include <QStringList>

#include "mcpframetap.h"

bool McpFrameMatch::parseDataPattern(const QString &pattern, QByteArray *value, QByteArray *mask, QString *error)
{
    QString digits;
    for (const QChar c : pattern)
    {
        if (c.isSpace() || c == ',' || c == ':' || c == '-') continue;
        digits += c;
    }
    if (digits.startsWith("0x", Qt::CaseInsensitive)) digits = digits.mid(2);
    if (digits.size() % 2 != 0)
    {
        *error = "data pattern needs two hex digits (or ?) per byte";
        return false;
    }
    if (digits.size() / 2 > 64)
    {
        *error = "data pattern is longer than 64 bytes";
        return false;
    }

    value->clear();
    mask->clear();
    for (int i = 0; i < digits.size(); i += 2)
    {
        quint8 v = 0, m = 0;
        for (int n = 0; n < 2; n++)
        {
            const QChar c = digits.at(i + n).toLower();
            const int shift = n == 0 ? 4 : 0;
            if (c == '?' || c == 'x') continue;
            bool ok = false;
            const int d = QString(c).toInt(&ok, 16);
            if (!ok)
            {
                *error = QString("'%1' in the data pattern is not a hex digit or ?").arg(digits.at(i + n));
                return false;
            }
            v |= quint8(d << shift);
            m |= quint8(0xF << shift);
        }
        value->append(char(v));
        mask->append(char(m));
    }
    return true;
}

bool McpFrameMatch::parse(const QJsonObject &args, QString *error)
{
    mHasBus = args.contains("bus");
    mBus = args.value("bus").toInt();

    mIds.clear();
    for (const QJsonValue &v : args.value("ids").toArray())
    {
        quint32 id;
        if (!McpFrameTap::parseId(v, &id))
        {
            *error = "Could not read an ID in ids. Use numbers or hex strings like \"0x7E8\".";
            return false;
        }
        mIds.append(id);
    }

    mIdMask = 0x1FFFFFFF;
    if (args.contains("id_mask"))
    {
        if (mIds.isEmpty())
        {
            *error = "id_mask needs ids to compare against";
            return false;
        }
        if (!McpFrameTap::parseId(args.value("id_mask"), &mIdMask))
        {
            *error = "Could not read id_mask. Use a number or a hex string like \"0x7F0\".";
            return false;
        }
    }

    mDataValue.clear();
    mDataMask.clear();
    mDataText = args.value("data").toString().trimmed();
    if (!mDataText.isEmpty() && !parseDataPattern(mDataText, &mDataValue, &mDataMask, error)) return false;

    mChanged = args.value("changed").toBool(false);
    mBaseline.clear();
    return true;
}

quint64 McpFrameMatch::key(const CommFrame &frame)
{
    return McpFrameTap::statsKey(frame);
}

void McpFrameMatch::setBaseline(const CommFrame &frame)
{
    mBaseline.insert(key(frame), frame.payload());
}

bool McpFrameMatch::matchesIgnoringChange(const CommFrame &frame) const
{
    if (mHasBus && frame.getBus() != mBus) return false;
    if (!mIds.isEmpty())
    {
        bool idOk = false;
        for (quint32 id : mIds)
            if ((frame.frameId() & mIdMask) == (id & mIdMask)) { idOk = true; break; }
        if (!idOk) return false;
    }
    if (!mDataMask.isEmpty())
    {
        const QByteArray data = frame.payload();
        for (int i = 0; i < mDataMask.size(); i++)
        {
            const quint8 m = quint8(mDataMask.at(i));
            if (m == 0) continue;
            if (i >= data.size()) return false; //the pattern checks a byte the frame does not have
            if ((quint8(data.at(i)) & m) != (quint8(mDataValue.at(i)) & m)) return false;
        }
    }
    return true;
}

bool McpFrameMatch::matches(const CommFrame &frame)
{
    if (!mChanged) return matchesIgnoringChange(frame);

    //"changed" looks at every frame of a wanted ID, so the data pattern describes what it changed to
    if (mHasBus && frame.getBus() != mBus) return false;
    if (!mIds.isEmpty())
    {
        bool idOk = false;
        for (quint32 id : mIds)
            if ((frame.frameId() & mIdMask) == (id & mIdMask)) { idOk = true; break; }
        if (!idOk) return false;
    }
    const quint64 k = key(frame);
    const QByteArray data = frame.payload();
    auto it = mBaseline.find(k);
    if (it == mBaseline.end())
    {
        //first sight of this ID: what it changes from
        mBaseline.insert(k, data);
        return false;
    }
    if (it.value() == data) return false;
    it.value() = data;
    return matchesIgnoringChange(frame);
}

QString McpFrameMatch::describe() const
{
    QStringList parts;
    if (mHasBus) parts << QString("bus %1").arg(mBus);
    if (!mIds.isEmpty())
    {
        QStringList ids;
        for (quint32 id : mIds) ids << QString::number(id, 16).toUpper();
        parts << (mIds.size() == 1 ? "ID " : "IDs ") + ids.join(',');
        if (mIdMask != 0x1FFFFFFF) parts << "mask " + QString::number(mIdMask, 16).toUpper();
    }
    if (!mDataText.isEmpty()) parts << "data " + mDataText;
    if (mChanged) parts << "data changed";
    return parts.isEmpty() ? QString("any frame") : parts.join(", ");
}
