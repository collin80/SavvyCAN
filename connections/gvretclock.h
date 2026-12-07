#ifndef GVRETCLOCK_H
#define GVRETCLOCK_H

#include <QtGlobal>
#include <cstdlib>

//Turns the 32-bit microsecond counter a GVRET device stamps its frames with into host time: the clock frames this
//computer sends are stamped by. The device's time is kept for every frame that fits, so frames keep the device's
//precision. It's checked against host time as each frame comes in:
// - the counter wraps every 71.6 minutes: the turn of it nearest host time is taken;
// - a frame a little ahead of host time (the device's clock runs a little fast) brings the device's time back to it;
// - a frame behind host time is kept as it is, up to BacklogUs (frames that waited in a buffer really are older).
//   When frames stay more than LagUs behind by the same amount for AgreeLagHostUs, the device's clock fell behind
//   (or jumped back a little), and its time is taken from host time again;
// - any other frame is off: a garbled timestamp, or the device's clock jumped or started again. It's stamped with
//   host time. When frames stay off by the same amount for AgreeHostUs, the device's clock really moved, and its
//   time is taken from host time again.
//A time sync reply is only taken within SyncReplyUs of asking for one. Any other is misread frame data: the GVRET
//binary protocol has no framing, so after a garbled stretch F1 01 inside a frame reads as a time sync reply.
class GvretClock
{
public:
    static constexpr qint64 WrapUs = qint64(1) << 32;   //the device's counter: 32 bits of microseconds
    static constexpr qint64 SlewUs = 100000;            //a frame this far ahead brings the device's time back
    static constexpr qint64 BacklogUs = 30000000;       //a frame this far behind is kept as it is
    static constexpr qint64 AgreeUs = 1000000;          //off frames agree when they are off by this close an amount
    static constexpr qint64 AgreeHostUs = 500000;       //off frames agreeing for this long move the device's time
    static constexpr qint64 LagUs = 1000000;            //frames further behind than this, agreeing...
    static constexpr qint64 AgreeLagHostUs = 5000000;   //...for this long, move the device's time too
    static constexpr int AgreeFrames = 3;               //and at least this many of them
    static constexpr qint64 SyncReplyUs = 2000000;      //a time sync reply is taken this long after asking for one

    //the device's time at host time hostUs, from its time sync reply
    void seed(quint32 deviceUs, qint64 hostUs)
    {
        offsetUs = hostUs - qint64(deviceUs);
        seeded = true;
        pending = 0;
    }

    //a frame's time in host time, for a frame stamped deviceUs that came in at host time hostUs
    qint64 stamp(quint32 deviceUs, qint64 hostUs)
    {
        if (!seeded) seed(deviceUs, hostUs); //no time sync reply (yet): the first frame gives it
        qint64 us = qint64(deviceUs) + offsetUs;
        const qint64 turns = floorDiv(hostUs - us + WrapUs / 2, WrapUs); //the counter's turn nearest host time
        us += turns * WrapUs;
        const qint64 offUs = us - hostUs;
        if (offUs > 0 && offUs <= SlewUs)
        {
            offsetUs += turns * WrapUs - offUs; //the device's clock is a little fast
            pending = 0;
            return hostUs;
        }
        if (offUs <= 0 && offUs >= -BacklogUs)
        {
            if (offUs >= -LagUs) pending = 0;
            else if (agree(offUs, hostUs, AgreeLagHostUs))
            {
                offsetUs += turns * WrapUs - offUs; //behind for a while: not a backlog
                resyncs++;
                return hostUs;
            }
            offsetUs += turns * WrapUs;
            return us;
        }
        //off: stamped with host time. The device's clock moved if frames stay off by the same amount
        if (agree(offUs, hostUs, AgreeHostUs))
        {
            offsetUs += turns * WrapUs - offUs;
            resyncs++;
        }
        return hostUs;
    }

    //a time sync request was sent at host time hostUs
    void askForSync(qint64 hostUs)
    {
        syncAsked = true;
        syncAskedUs = hostUs;
    }

    //true while a time sync reply coming in at host time hostUs would be taken
    bool awaitingSync(qint64 hostUs) const { return syncAsked && hostUs - syncAskedUs <= SyncReplyUs; }

    //a time sync reply: the device's time deviceUs, come in at host time hostUs. Taken (and true) only if one was asked
    //for and hasn't been answered; any other is misread frame data, and ignored
    bool syncReply(quint32 deviceUs, qint64 hostUs)
    {
        if (!awaitingSync(hostUs)) return false;
        syncAsked = false;
        seed(deviceUs, hostUs);
        return true;
    }

    bool isSeeded() const { return seeded; }
    int resyncCount() const { return resyncs; } //times the device's time was taken from host time again
    void reset() { *this = GvretClock(); }

private:
    static qint64 floorDiv(qint64 a, qint64 b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }

    //true when frames have been off by about offUs for at least needHostUs (and AgreeFrames of them)
    bool agree(qint64 offUs, qint64 hostUs, qint64 needHostUs)
    {
        //measured against the first of them, so a backlog that drains (each frame a little less behind) doesn't agree
        if (pending > 0 && std::llabs(offUs - pendingOffUs) <= AgreeUs) pending++;
        else
        {
            pending = 1;
            pendingSinceUs = hostUs;
            pendingOffUs = offUs;
        }
        if (pending < AgreeFrames || hostUs - pendingSinceUs < needHostUs) return false;
        pending = 0;
        return true;
    }

    qint64 offsetUs = 0; //host time less the device's
    bool seeded = false;
    int pending = 0;     //off frames in a row agreeing so far
    qint64 pendingOffUs = 0;
    qint64 pendingSinceUs = 0;
    int resyncs = 0;
    bool syncAsked = false;
    qint64 syncAskedUs = 0;
};

#endif // GVRETCLOCK_H
