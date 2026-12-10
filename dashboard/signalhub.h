#ifndef SIGNALHUB_H
#define SIGNALHUB_H

#include <QElapsedTimer>
#include <QHash>
#include <QMultiHash>
#include <QObject>
#include <QPointF>
#include <QSet>
#include <QVector>
#include <functional>
#include <limits>
#include "can_structs.h"
#include "dashexpr.h"
#include "dashlayout.h"
#include "dtctracker.h"
#include "signalref.h"

//The dashboard's clock: frame times in the order the frames come, kept steady against bad timestamps. A received
//frame more than BackUs behind the clock or more than AheadUs ahead of it only moves the clock when the next received
//frame agrees with it: a playback started again, or the adapter's clock jumped. On its own it's a stray, like the
//garbled frames a misread serial stream gives, and the clock stays where it is. A sent frame never moves the clock
//that far: frames this computer sends are stamped by it, and stop matching the adapter's clock when that jumps.
class FrameClock
{
public:
    enum Step
    {
        Normal,     //the clock moved on to the frame's time, or stayed put for a frame a little behind
        Stray,      //far off, and not (yet) agreed on: the clock stayed where it was
        JumpedBack, //far behind, and the next frame agreed: the clock is there now
        JumpedAhead //far ahead, and the next frame agreed: the clock is there now
    };
    static constexpr qint64 BackUs = 1000000;        //further behind is a jump back or a stray
    static constexpr qint64 AheadUs = 5000000;       //further ahead is a jump ahead or a stray
    static constexpr qint64 AgreeAheadUs = 60000000; //a far-off frame agrees with the one before if this close after it
    static constexpr int AgreeFrames = 2;            //far-off received frames in a row that make a jump

    Step step(qint64 us, bool received);
    qint64 now() const { return clockUs; }
    bool isStarted() const { return started; }
    int pendingFrames() const { return pending; } //far-off received frames in a row so far
    void reset() { *this = FrameClock(); }

private:
    qint64 clockUs = 0;
    bool started = false;
    int pending = 0;
    qint64 pendingUs = 0;
};
//What a widget needs to know about a signal's definition, copied from the DBC each time the signals are
//looked up so widgets never hold DBC pointers.
struct SignalInfo
{
    QString unit;
    QString comment;
    double factor = 1.0;
    double bias = 0.0;
    double min = 0.0;           //the DBC's range; many files leave both at 0
    double max = 0.0;
    double bitsMin = 0.0;       //everything the signal's bits can hold, scaled (integer signals only)
    double bitsMax = 0.0;
    bool isFloat = false;       //single or double precision float signal
    bool isString = false;      //a STRING signal: only text
    bool hasValueTable = false; //integer values with names (VAL_)
    int bits = 0;               //the signal's size in bits (0 for derived signals)
    quint32 messageId = 0;
    int fileBus = -1;           //the bus the DBC file is attached to
    QString formula;            //a derived signal's
};

struct SignalValue
{
    bool found = false;     //the signal is in a loaded DBC file (a derived one: its formula and inputs are good)
    bool hasValue = false;  //decoded at least once since the frames were last cleared
    double value = 0.0;
    QString text;           //the value-table name, or a string signal's text; empty otherwise
    qint64 frameTimeUs = 0; //timestamp of the frame it came from
    qint64 updatedMs = 0;   //hub clock when it was decoded
    quint64 updates = 0;    //frames it was decoded from since the frames were last cleared or reloaded
    SignalInfo info;
};

//A message's payload as the hub last saw it (raw message subscriptions)
struct MessageState
{
    bool hasValue = false;  //a frame came since the frames were last cleared
    QByteArray payload;
    QByteArray previous;    //the payload before it; empty until a second frame
    int bus = -1;           //the latest frame's bus
    bool extended = false;  //29-bit ID
    qint64 frameTimeUs = 0;
    qint64 updatedMs = 0;   //hub clock when it came
    quint64 frames = 0;     //since the frames were last cleared or reloaded
    double periodUs = 0.0;  //average gap between frames over the time kept, at the latest frame (kept once it stops)
};

//How often a message comes, over a time window ending at the newest frame (or the moment reviewed)
struct MessageRate
{
    int frames = 0;          //in the window
    double perSecond = 0.0;
    double periodMs = 0.0;   //average gap; 0 with fewer than two frames
    double jitterMs = 0.0;   //standard deviation of the gaps
    double longestGapMs = 0.0; //including the time since the last frame
};

//A DBC signal laid over a message's payload, for the raw message widget
struct MessageLayoutSignal
{
    QString name;
    QVector<int> bits; //payload bits it uses (bit 0 is byte 0's lowest), most significant first
};

//A trigger acting: what the window shows and does
struct TriggerHit
{
    int index = -1;     //in the trigger list
    QString name;
    qint64 timeUs = 0;  //frame time
    QString text;       //the alert's text
    QString severity;   //info, warning, alarm
    QString detail;     //what made it act: the DTC, or the formula's values
};

//Something the dashboard's controls did, for the event log: a frame sent, armed or disarmed
struct ControlEvent
{
    qint64 timeUs = 0;  //the newest frame's time when it happened
    QString text;
    QString severity;   //"sent", or "info" for arming and disarming
    quint32 id = 0;     //the frame's ID for "sent"
};

//Decodes frames for the signals a dashboard shows and keeps each one's latest value. One per Dashboard
//window. Signals are looked up by name at the start of every batch of frames, so a DBC that was removed,
//reloaded or edited in between can never leave a stale pointer behind.
//
//Derived signals are worked out here too, every time one of their inputs gets a new value. The hub decodes
//their inputs itself, whether or not a widget shows them.
class SignalHub : public QObject
{
    Q_OBJECT
public:
    explicit SignalHub(DBCHandler *handler, QObject *parent = nullptr);

    //widgets add the signals they show; counted, so two widgets can show the same signal
    void addSignal(const SignalRef &ref);
    void removeSignal(const SignalRef &ref);
    void clearSignals();
    QList<SignalRef> signalRefs() const; //what the widgets show (not the inputs only derived signals use)

    //the dashboard's derived signals; widgets show them by SignalRef::derivedSignal(name)
    void setDerivedSignals(const QList<DerivedSignal> &list);
    QList<DerivedSignal> derivedSignals() const;

    //triggers: worked out on frames as they arrive (never on a reload or review), each acting through triggerFired()
    void setTriggers(const QList<DashTrigger> &list);
    QList<DashTrigger> triggerList() const;
    QString triggerProblem(int index) const; //why it can't work (bad formula, signal not found); empty if fine
    const QList<TriggerHit> &triggerHits() const { return hits; } //the last MaxHits, oldest first
    void clearTriggerHits() { hits.clear(); }
    //what the controls did (DashSender adds them): the last MaxHits, oldest first
    void addControlEvent(const QString &text, const QString &severity, quint32 id = 0);
    const QList<ControlEvent> &controlEvents() const { return controlLog; }
    static constexpr int MaxHits = 1000;
    static bool dtcMatches(const QString &patterns, const DtcEntry &entry); //"P03*, U0100": empty matches all

    //raw message subscriptions: a message by ID and bus, whether or not a DBC describes it. Counted like signals;
    //windowMs is how far back its frame times are kept for messageRate() (the longest asked for wins).
    void addMessage(const MessageRef &ref, int windowMs = DefaultMessageWindowMs);
    void removeMessage(const MessageRef &ref, int windowMs = DefaultMessageWindowMs);
    QList<MessageRef> messageRefs() const;
    MessageState message(const MessageRef &ref) const;
    //how long ago a payload bit (bit 0 is byte 0's lowest) last changed: live, by the hub clock; otherwise by frame
    //time before the newest frame or the moment reviewed. -1 if it hasn't changed since the frames were cleared.
    qint64 bitAgeMs(const MessageRef &ref, int bit) const;
    MessageRate messageRate(const MessageRef &ref, int windowMs) const;
    //no frame for more than periods times its period: expectedMs, or else the average it came at. Measured in
    //frame time, so it needs other traffic to notice (a quiet bus shows as stale instead).
    bool isMessageMissing(const MessageRef &ref, int periods, int expectedMs = 0) const;
    qint64 messageGapUs(const MessageRef &ref) const; //newest frame time since its last frame; -1 if none yet
    bool isMessageStale(const MessageRef &ref, int staleMs) const; //as isStale() for signals
    static constexpr int DefaultMessageWindowMs = 10000;
    //the message's name in the loaded DBC files (the first file that has it on the message's bus); empty if none
    QString messageName(const MessageRef &ref) const;
    QString messageTitle(const MessageRef &ref) const; //"Name (0x123)", or the ID alone
    //its DBC signals over the payload, sorted by where they start; multiplexed ones only when the latest frame
    //carries them
    QList<MessageLayoutSignal> messageLayout(const MessageRef &ref) const;
    //a signal's payload bits as the DBC numbers them (Intel counts up from the start bit, Motorola down from it
    //through each byte into the next); most significant first
    static QVector<int> signalBits(int startBit, int size, bool intel);

    SignalValue value(const SignalRef &ref) const;
    bool isStale(const SignalRef &ref, int staleMs) const;
    QList<SignalRef> missingSignals() const; //shown by a widget, and not in any loaded DBC file (or a bad formula)
    QString problem(const SignalRef &ref) const; //why it can't have a value (not in the DBC files, bad formula); empty if fine
    QString valueName(const SignalRef &ref, qint64 rawValue) const; //the DBC value table's name for it; empty if none

    //MainWindow::framesUpdated: a count of new frames at the end of the list, -1 all cleared, -2 all replaced
    void framesUpdated(const QVector<CommFrame> &frames, int numFrames);
    //decode frames [from, to) in order, as they arrive. offsetUs is taken off each timestamp: frames straight
    //from the connections carry their own time, the frame list the time since the capture started.
    void processFrames(const QVector<CommFrame> &frames, int from, int to, qint64 offsetUs = 0);
    //the whole list changed: start again from the newest frames, walking back only until every signal has a value
    void reloadFromFrames(const QVector<CommFrame> &frames);
    //log review: the values at a moment in the list (each signal's last value at or before it), and graphs'
    //history around it. Ends with the next reloadFromFrames() or new frames.
    void reviewFrames(const QVector<CommFrame> &frames, qint64 atUs);
    //the same, at the first end frames of the list (the time scrubber picks frames by position, not timestamp).
    //atUs is the moment graphs centre on; AtLastFrame takes it from the clock at the last of those frames
    static constexpr qint64 AtLastFrame = std::numeric_limits<qint64>::min();
    void reviewFramesTo(const QVector<CommFrame> &frames, int end, qint64 atUs = AtLastFrame);
    //where a review at atUs ends: the first frame past it, so in a list that plays the same log twice the first time
    static int reviewEnd(const QVector<CommFrame> &frames, qint64 atUs);
    static qint64 frameTimeUs(const CommFrame &frame); //a frame's timestamp, as the hub reads it
    bool isReviewing() const { return reviewing; }
    void clearValues();

    //look every signal up again; emits signalsResolved() when which ones are missing changed
    void resolve();

    //graphs ask for the last ms milliseconds of a signal's values (counted, like addSignal; the longest wins).
    //The history only fills from frames that arrive afterwards or from the next reloadFromFrames().
    void requestHistory(const SignalRef &ref, int ms);
    void releaseHistory(const SignalRef &ref, int ms);
    //(frame time in seconds, value), oldest first: the requested time up to the newest frame, or when reviewing,
    //the requested time centred on the moment reviewed
    QVector<QPointF> history(const SignalRef &ref) const;
    int historyMs(const SignalRef &ref) const;
    //the newest frame's time; when reviewing, the moment reviewed
    qint64 newestFrameTimeUs() const { return newestFrameUs; }
    //a hub time as the frame time it came from. They differ after the adapter's clock jumped ahead during a capture:
    //the hub takes the jump out so that graphs, rates and triggers carry on. Use it for times that leave the
    //dashboard (log review, the frame list, log notes, snapshot files).
    qint64 realTimeUs(qint64 hubUs) const;

    //DTCs seen in diagnostic replies (it works only while a widget uses it: DtcTracker::addUser)
    DtcTracker &dtcTracker() { return dtc; }
    const DtcTracker &dtcTracker() const { return dtc; }
    //OBD-II PID signals the OBD-II Poller doesn't ask for while it could, with why (DashboardWindow sets them);
    //widgets showing one say "not polled" instead of "stale"
    void setNotPolled(const QHash<SignalRef, QString> &reasons) { notPolled = reasons; }
    QString notPolledReason(const SignalRef &ref) const { return notPolled.value(ref); }
    const QHash<SignalRef, QString> &notPolledReasons() const { return notPolled; }

    void setClock(std::function<qint64()> clock) { msClock = std::move(clock); } //for tests

signals:
    void valuesChanged();
    void signalsResolved();
    void triggerFired(const TriggerHit &hit);

private:
    struct Entry
    {
        int users = 0;                //widgets showing it
        int inputUsers = 0;           //derived signals working it out from it
        SignalValue value;
        QList<int> historyRequests;
        int inputHistoryMs = 0;       //the longest history a derived signal using it keeps
        int historyMs = 0;            //the longest of both
        QVector<QPointF> history;     //points before historyStart are old and waiting to be dropped
        int historyStart = 0;
    };
    struct MessageEntry
    {
        int users = 0;
        QList<int> windows;           //asked for by each user
        int windowMs = 0;             //the longest
        MessageState state;
        QVector<qint64> changedUs;    //per payload bit: frame time it last changed (NeverUs: not since cleared)
        QVector<qint64> changedMs;    //hub clock then, for frames that came live; 0 otherwise
        QVector<qint64> times;        //frame times; before timesStart old and waiting to be dropped
        int timesStart = 0;
        CommFrame lastFrame;          //for multiplexed signals in messageLayout()
        bool hasFirst = false;        //firstUs is set
        qint64 firstUs = 0;           //the first frame since cleared or the clock jumped back
    };
    static constexpr qint64 NeverUs = std::numeric_limits<qint64>::min();
    //raw messages a frame is for; true when any. nowUs: "now" for dropping old frame times.
    bool feedMessages(const CommFrame &frame, qint64 frameUs, qint64 nowUs, bool liveFrame);
    void updateMessage(MessageEntry &entry, const CommFrame &frame, qint64 frameUs, qint64 nowUs, bool liveFrame);
    void messagesClockJumped();
    //raw messages from frames [0, end) in order, as they would have come live
    void replayMessages(const QVector<CommFrame> &frames, int end);
    void clearMessageValues();

    struct Route
    {
        SignalRef ref;
        ResolvedSignal resolved;
        int bus = -1; //-1: any bus
    };
    struct Derived
    {
        DerivedSignal def;
        DashExpression expr;
        QString error;             //the formula doesn't parse, or a name in it isn't tied to a signal
        QVector<SignalRef> inputs; //in the order of expr.variables()
    };

    //calls found(route, value, text) for every subscribed signal the frame carries
    void decode(const CommFrame &frame, const std::function<void(const Route &, double, const QString &)> &found);
    static bool decodeRoute(const Route &route, const CommFrame &frame, double *value, QString *text);
    void store(Entry &entry, double value, const QString &text, qint64 frameUs);
    void appendHistory(Entry &entry, double value, qint64 frameUs);
    //one frame of a batch at hub time us: raw messages, DTCs, signals, derived signals and triggers
    void processFrame(const CommFrame &frame, qint64 us, bool &any);
    void flushStrays(bool &any); //held far-off frames that turned out strays: processed as now
    void clearHistories();
    int maxHistoryMs() const;
    static void updateHistoryMs(Entry &entry);
    qint64 now() const;

    //latest values from frames [0, end) walking back from end; history from [sinceJump, historyEnd), each signal
    //keeping the points within its own time of newestFrameUs (before it, or centred on it when reviewing).
    //True when any signal got a value.
    bool walkBack(const QVector<CommFrame> &frames, int end, int historyEnd, int sinceJump);
    void syncInputs(); //derived signals' inputs into entries, counted, with the history they need
    bool evaluateDerived(const QString &name, qint64 frameUs, bool withHistory);
    void rebuildDerived(); //after a reload: latest values and history from the inputs'
    struct TriggerState
    {
        DashTrigger def;
        DashExpression expr;
        QString error;
        QVector<SignalRef> inputs; //in the order of expr.variables()
        bool wasTrue = false;      //at the last check
        qint64 trueSinceUs = 0;
        bool actedThisTime = false; //since it last became true
        bool hasActed = false;
        qint64 lastActedUs = 0;
    };
    void checkMissingTriggers(qint64 frameUs);
    QList<MessageRef> triggerMessages; //added to the raw messages for "message missing" triggers
    void evaluateTrigger(int index, qint64 frameUs);
    void stepTrigger(int index, bool isTrue, qint64 frameUs, const QString &detail);
    void checkDtcTriggers(qint64 frameUs);
    void resetTriggerStates();
    qint64 historyFromUs(int ms) const; //the oldest a history of ms keeps
    qint64 historyToUs(int ms) const;   //the newest

    DBCHandler *dbcHandler;
    QHash<SignalRef, Entry> entries;
    QHash<MessageRef, MessageEntry> messages;
    QHash<QString, Derived> derived;
    QMultiHash<SignalRef, QString> dependents; //input -> the derived signals shown that use it
    QVector<TriggerState> triggers;
    QMultiHash<SignalRef, int> triggerDeps; //input -> triggers using it
    QList<TriggerHit> hits;
    QList<ControlEvent> controlLog;
    bool dtcForTriggers = false; //a DTC trigger keeps the tracker working

    //rebuilt by resolve(); the pointers in it are only used inside one call
    QVector<Route> routes;
    QMultiHash<quint32, int> exactRoutes; //frame ID -> route, for files matching IDs exactly
    QVector<int> otherRoutes;             //J1939 and GMLAN files: their own matching decides

    qint64 newestFrameUs = 0; //hub time: frame time less skewUs
    FrameClock clock;         //frames coming in, in frame time
    qint64 skewUs = 0;        //how far the adapter's clock has jumped ahead of the time that really passed
    QVector<QPair<qint64, qint64>> skews; //(hub time from which, skewUs from then on), for realTimeUs()
    QVector<CommFrame> pendingFrames;     //far-off frames not agreed on yet: taken again if they start a playback
    qint64 lastFrameMs = -1;              //now() at the last received frame the clock accepted
    qint64 lastRxUs = 0;                  //and that frame's time
    void resetClock();
    bool live = false;      //values came in frame by frame (capture or playback), not from a list loaded at once
    bool reviewing = false; //showing a moment in the list (newestFrameUs is that moment)
    QElapsedTimer elapsed;
    std::function<qint64()> msClock;
    DtcTracker dtc;
    QHash<SignalRef, QString> notPolled;
};

#endif // SIGNALHUB_H
