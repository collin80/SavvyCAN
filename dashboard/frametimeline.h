#ifndef FRAMETIMELINE_H
#define FRAMETIMELINE_H

#include <QVector>
#include "can_structs.h"
#include "signalhub.h" //FrameClock

//The frame list laid out along a steady timeline, for the dashboard's time scrubber. Each frame gets a position
//that only moves forward with the dashboard's FrameClock: a stray timestamp adds nothing, and a jump of the
//adapter's clock (or the log playing again from the start) adds nothing either, so neither stretches the slider.
//A gap longer than FrameClock::AheadUs is taken out too. Positions are kept per frame (8 bytes each), so a slider
//position finds its frame with a binary search.
//sync() keeps up with the list as frames come in, and as the oldest roll off when the list is full (frames added
//live carry capture numbers one apart, which say how many went). Anything else rebuilds it.
class FrameTimeline
{
public:
    //bring the timeline up to date with the list; returns how many frames rolled off its front since last time
    //(0 when nothing did, or when it was rebuilt)
    int sync(const QVector<CommFrame> &frames);
    void clear(); //the list was cleared or replaced: rebuilt on the next sync()

    int count() const { return int(positions.count()); }
    qint64 lengthUs() const { return positions.isEmpty() ? 0 : positions.last() - positions.first(); }
    //the position of frame i (0 = the oldest frame in the list), from the oldest frame's
    qint64 positionUs(int i) const;
    //how many frames, from the oldest, are at or before position posUs: the end of a review there (at least 1
    //while the list has frames)
    int endAt(qint64 posUs) const;
    int rebuilds() const { return rebuildCount; } //for tests: times sync() started again from the whole list

private:
    void append(const QVector<CommFrame> &frames, int from);

    QVector<qint64> positions; //per frame, from the first frame ever indexed (the front is dropped as frames roll off)
    FrameClock clock;
    qint64 clockUs = 0;        //the clock after the last frame indexed
    quint64 firstOrder = 0;    //capture numbers of the oldest and newest frames indexed
    quint64 lastOrder = 0;
    int rebuildCount = 0;
};

#endif // FRAMETIMELINE_H
