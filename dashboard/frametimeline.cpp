#include "frametimeline.h"

#include <algorithm>

void FrameTimeline::clear()
{
    positions.clear();
    clock.reset();
    clockUs = 0;
    firstOrder = lastOrder = 0;
}

int FrameTimeline::sync(const QVector<CommFrame> &frames)
{
    const int indexed = count();
    if (frames.isEmpty())
    {
        clear();
        return 0;
    }
    if (indexed > 0)
    {
        const quint64 first = frames.first().getCaptureOrder();
        //frames that rolled off the front: live frames are numbered one apart, so the oldest one's number says how many
        const quint64 gone = first - firstOrder;
        if (first >= firstOrder && gone <= quint64(indexed))
        {
            const int removed = int(gone);
            const int kept = indexed - removed;
            //the newest frame indexed is still where it should be: the rest are new frames after it
            if (kept <= frames.count() && (kept == 0 || frames.at(kept - 1).getCaptureOrder() == lastOrder))
            {
                if (removed > 0)
                {
                    positions.remove(0, removed);
                    firstOrder = first;
                }
                if (kept == 0) //all of them rolled off: start again from the first frame left
                {
                    clear();
                    append(frames, 0);
                    return removed;
                }
                append(frames, kept);
                return removed;
            }
        }
    }
    //first time, or the list changed some other way: index it all again
    if (indexed > 0) rebuildCount++;
    clear();
    append(frames, 0);
    return 0;
}

void FrameTimeline::append(const QVector<CommFrame> &frames, int from)
{
    if (from >= frames.count()) return;
    if (positions.isEmpty()) firstOrder = frames.at(from).getCaptureOrder();
    positions.reserve(frames.count());
    qint64 at = positions.isEmpty() ? 0 : positions.last();
    for (int i = from; i < frames.count(); i++)
    {
        const CommFrame &frame = frames.at(i);
        const bool started = clock.isStarted();
        if (clock.step(SignalHub::frameTimeUs(frame), frame.isReceived()) == FrameClock::Normal && started)
            at += std::max<qint64>(0, clock.now() - clockUs);
        clockUs = clock.now(); //a jump or a stray adds nothing: the clock carries on from where it is now
        positions.append(at);
    }
    lastOrder = frames.last().getCaptureOrder();
}

qint64 FrameTimeline::positionUs(int i) const
{
    if (positions.isEmpty()) return 0;
    i = std::clamp(i, 0, count() - 1);
    return positions.at(i) - positions.first();
}

int FrameTimeline::endAt(qint64 posUs) const
{
    if (positions.isEmpty()) return 0;
    const qint64 at = positions.first() + posUs;
    const int end = int(std::upper_bound(positions.begin(), positions.end(), at) - positions.begin());
    return std::max(1, end);
}
