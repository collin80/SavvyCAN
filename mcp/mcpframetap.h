#ifndef MCPFRAMETAP_H
#define MCPFRAMETAP_H

#include <QElapsedTimer>
#include <QHash>
#include <QJsonValue>
#include <QObject>
#include <QVector>
#include <functional>

#include "can_structs.h"

/*
 * Keeps its own record of live traffic for agents, independent of the main window's filters,
 * sorting, overwrite mode and buffer trimming:
 *  - a ring buffer of the most recent frames, each with a sequence number that never repeats, so
 *    an agent can poll "everything since seq N" and know if it missed some
 *  - per-ID statistics (count, period, which bytes have changed, last frame)
 */
class McpFrameTap : public QObject
{
    Q_OBJECT

public:
    struct Entry
    {
        quint64 seq = 0;
        CommFrame frame;
    };

    struct IdStats
    {
        CommFrame last;
        quint64 count = 0;
        qint64 firstUs = 0;      //frame timestamps (device clock)
        qint64 lastUs = 0;
        qint64 lastHostMs = 0;   //when it last arrived, by this computer's clock
        quint64 changedMask = 0; //bit n set = payload byte n has changed at least once
        int minLen = 0;
        int maxLen = 0;
    };

    explicit McpFrameTap(int capacity = 100000, QObject *parent = nullptr);

    void addFrames(const QVector<CommFrame> &frames);

    quint64 nextSeq() const { return mNextSeq; }      //seq the next frame will get
    quint64 oldestSeq() const;                        //oldest seq still held
    quint64 totalFrames() const { return mNextSeq; }
    int capacity() const { return mRing.size(); }

    //Frames with seq >= since that pass the filter, at most limit of them. nextCursor is what to
    //pass as since next time; missed is how many frames were already gone from the buffer.
    QVector<Entry> framesSince(quint64 since, int limit, const std::function<bool(const CommFrame &)> &filter,
                               quint64 *nextCursor, quint64 *missed) const;
    //The newest limit frames that pass the filter, oldest first.
    QVector<Entry> latestFrames(int limit, const std::function<bool(const CommFrame &)> &filter,
                                quint64 *nextCursor) const;

    const QHash<quint64, IdStats> &idStats() const { return mStats; }
    void resetStats();
    qint64 hostMs() const { return mClock.elapsed(); }
    double framesPerSecond() const;

    //helpers shared with the tools
    static void updateStats(IdStats &st, const CommFrame &f, qint64 hostMs);
    static quint64 statsKey(const CommFrame &frame);
    static qint64 frameUs(const CommFrame &frame);
    static QString formatId(const CommFrame &frame);
    static QString formatData(const QByteArray &data);
    static QString formatFrame(const CommFrame &frame);  //"b0 7E8 [8] 02 41 0C ..."
    static QString formatFlags(const CommFrame &frame);  //" ext fd tx" etc, empty for a plain received frame
    //Accept 2024, "0x7E8" or "7E8" (strings are hex).
    static bool parseId(const QJsonValue &v, quint32 *id);

signals:
    //New frames are in the buffer (for tools that wait for traffic).
    void framesAdded();

private:
    QVector<Entry> mRing;
    int mHead = 0;   //index of the oldest entry
    int mCount = 0;
    quint64 mNextSeq = 0;
    QHash<quint64, IdStats> mStats;
    QElapsedTimer mClock;
    struct RateSample { qint64 ms; int frames; };
    QVector<RateSample> mRate; //recent batches, for frames per second
};

#endif // MCPFRAMETAP_H
