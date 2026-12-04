#include "mcpframetap.h"

#include <QtGlobal>
#include <algorithm>

static constexpr qint64 RateWindowMs = 2000;

McpFrameTap::McpFrameTap(int capacity, QObject *parent)
    : QObject(parent)
{
    mRing.resize(qMax(1, capacity));
    mClock.start();
}

quint64 McpFrameTap::oldestSeq() const
{
    return mCount ? mRing[mHead].seq : mNextSeq;
}

quint64 McpFrameTap::statsKey(const CommFrame &frame)
{
    //bus | extended | FlexRay | id: the same ID on two buses (or 11 vs 29 bit) is a different stream
    return (static_cast<quint64>(frame.getBus()) << 40)
         | (static_cast<quint64>(frame.isFlexRay() ? 1 : 0) << 33)
         | (static_cast<quint64>(frame.hasExtendedFrameFormat() ? 1 : 0) << 32)
         | static_cast<quint64>(frame.frameId());
}

qint64 McpFrameTap::frameUs(const CommFrame &frame)
{
    return frame.timeStamp().seconds() * 1000000 + frame.timeStamp().microSeconds();
}

void McpFrameTap::addFrames(const QVector<CommFrame> &frames)
{
    const qint64 now = mClock.elapsed();
    for (const CommFrame &f : frames)
    {
        //ring buffer
        int slot;
        if (mCount < mRing.size())
        {
            slot = (mHead + mCount) % mRing.size();
            mCount++;
        }
        else
        {
            slot = mHead;
            mHead = (mHead + 1) % mRing.size();
        }
        mRing[slot].seq = mNextSeq++;
        mRing[slot].frame = f;

        //per-ID statistics
        updateStats(mStats[statsKey(f)], f, now);
    }

    if (!frames.isEmpty()) mRate.append({now, (int)frames.size()});
    while (!mRate.isEmpty() && now - mRate.first().ms > RateWindowMs) mRate.removeFirst();
    if (!frames.isEmpty()) emit framesAdded();
}

void McpFrameTap::updateStats(IdStats &st, const CommFrame &f, qint64 hostMs)
{
    const QByteArray data = f.payload();
    const qint64 us = frameUs(f);
    if (st.count == 0)
    {
        st.firstUs = us;
        st.minLen = st.maxLen = data.size();
    }
    else
    {
        const QByteArray prev = st.last.payload();
        const int common = qMin(prev.size(), data.size());
        for (int i = 0; i < common && i < 64; i++)
            if (prev.at(i) != data.at(i)) st.changedMask |= (1ull << i);
        st.minLen = qMin(st.minLen, (int)data.size());
        st.maxLen = qMax(st.maxLen, (int)data.size());
    }
    st.count++;
    st.lastUs = us;
    st.lastHostMs = hostMs;
    st.last = f;
}

double McpFrameTap::framesPerSecond() const
{
    const qint64 now = mClock.elapsed();
    qint64 total = 0;
    for (const RateSample &s : mRate)
        if (now - s.ms <= RateWindowMs) total += s.frames;
    return total * 1000.0 / RateWindowMs;
}

void McpFrameTap::resetStats()
{
    mStats.clear();
}

QVector<McpFrameTap::Entry> McpFrameTap::framesSince(quint64 since, int limit,
                                                     const std::function<bool(const CommFrame &)> &filter,
                                                     quint64 *nextCursor, quint64 *missed) const
{
    QVector<Entry> out;
    const quint64 oldest = oldestSeq();
    if (missed) *missed = since < oldest ? oldest - since : 0;
    if (since < oldest) since = oldest;

    quint64 cursor = qMin(since, mNextSeq);
    const int startOffset = static_cast<int>(cursor - oldest);
    for (int off = startOffset; off < mCount; off++)
    {
        const Entry &e = mRing[(mHead + off) % mRing.size()];
        cursor = e.seq + 1;
        if (filter && !filter(e.frame)) continue;
        out.append(e);
        if (out.size() >= limit) break;
    }
    if (nextCursor) *nextCursor = cursor;
    return out;
}

QVector<McpFrameTap::Entry> McpFrameTap::latestFrames(int limit, const std::function<bool(const CommFrame &)> &filter,
                                                      quint64 *nextCursor) const
{
    QVector<Entry> out;
    for (int off = mCount - 1; off >= 0 && out.size() < limit; off--)
    {
        const Entry &e = mRing[(mHead + off) % mRing.size()];
        if (filter && !filter(e.frame)) continue;
        out.append(e);
    }
    std::reverse(out.begin(), out.end());
    if (nextCursor) *nextCursor = mNextSeq;
    return out;
}

QString McpFrameTap::formatId(const CommFrame &frame)
{
    const int width = frame.hasExtendedFrameFormat() ? 8 : 3;
    return QString("%1").arg(frame.frameId(), width, 16, QLatin1Char('0')).toUpper();
}

QString McpFrameTap::formatData(const QByteArray &data)
{
    return QString::fromLatin1(data.toHex(' ').toUpper());
}

QString McpFrameTap::formatFlags(const CommFrame &frame)
{
    QString flags;
    if (frame.hasExtendedFrameFormat()) flags += " ext";
    if (frame.hasFlexibleDataRateFormat()) flags += " fd";
    if (frame.isFlexRay()) flags += " flexray";
    if (frame.frameType() == CommFrame::RemoteRequestFrame) flags += " rtr";
    if (frame.frameType() == CommFrame::ErrorFrame) flags += " err";
    if (!frame.isReceived()) flags += " tx";
    return flags;
}

QString McpFrameTap::formatFrame(const CommFrame &frame)
{
    const QByteArray data = frame.payload();
    QString s = QString("b%1 %2 [%3]").arg(frame.getBus()).arg(formatId(frame)).arg(data.size());
    if (!data.isEmpty()) s += ' ' + formatData(data);
    return s + formatFlags(frame);
}

bool McpFrameTap::parseId(const QJsonValue &v, quint32 *id)
{
    if (v.isDouble())
    {
        const double d = v.toDouble();
        if (d < 0 || d > 0x1FFFFFFF || d != static_cast<double>(static_cast<qint64>(d))) return false;
        *id = static_cast<quint32>(d);
        return true;
    }
    if (v.isString())
    {
        QString s = v.toString().trimmed();
        if (s.startsWith("0x", Qt::CaseInsensitive)) s = s.mid(2);
        bool ok = false;
        const uint val = s.toUInt(&ok, 16);
        if (!ok || val > 0x1FFFFFFF) return false;
        *id = val;
        return true;
    }
    return false;
}
