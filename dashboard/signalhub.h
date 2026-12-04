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
#include "can_structs.h"
#include "dashexpr.h"
#include "dashlayout.h"
#include "dtctracker.h"
#include "signalref.h"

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
    static constexpr int MaxHits = 1000;
    static bool dtcMatches(const QString &patterns, const DtcEntry &entry); //"P03*, U0100": empty matches all

    SignalValue value(const SignalRef &ref) const;
    bool isStale(const SignalRef &ref, int staleMs) const;
    QList<SignalRef> missingSignals() const; //shown by a widget, and not in any loaded DBC file (or a bad formula)
    QString problem(const SignalRef &ref) const; //why it can't have a value (not in the DBC files, bad formula); empty if fine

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

    //DTCs seen in diagnostic replies (it works only while a widget uses it: DtcTracker::addUser)
    DtcTracker &dtcTracker() { return dtc; }
    const DtcTracker &dtcTracker() const { return dtc; }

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
    //moves "now" on to a frame's time; true when time jumped back by more than BackJumpUs
    static bool advanceClock(qint64 &now, qint64 frameUs);
    void clearHistories();
    static constexpr qint64 BackJumpUs = 1000000;
    int maxHistoryMs() const;
    static void updateHistoryMs(Entry &entry);
    qint64 now() const;
    static qint64 frameTimeUs(const CommFrame &frame);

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
    void evaluateTrigger(int index, qint64 frameUs);
    void stepTrigger(int index, bool isTrue, qint64 frameUs, const QString &detail);
    void checkDtcTriggers(qint64 frameUs);
    void resetTriggerStates();
    qint64 historyFromUs(int ms) const; //the oldest a history of ms keeps
    qint64 historyToUs(int ms) const;   //the newest

    DBCHandler *dbcHandler;
    QHash<SignalRef, Entry> entries;
    QHash<QString, Derived> derived;
    QMultiHash<SignalRef, QString> dependents; //input -> the derived signals shown that use it
    QVector<TriggerState> triggers;
    QMultiHash<SignalRef, int> triggerDeps; //input -> triggers using it
    QList<TriggerHit> hits;
    bool dtcForTriggers = false; //a DTC trigger keeps the tracker working

    //rebuilt by resolve(); the pointers in it are only used inside one call
    QVector<Route> routes;
    QMultiHash<quint32, int> exactRoutes; //frame ID -> route, for files matching IDs exactly
    QVector<int> otherRoutes;             //J1939 and GMLAN files: their own matching decides

    qint64 newestFrameUs = 0;
    bool live = false;      //values came in frame by frame (capture or playback), not from a list loaded at once
    bool reviewing = false; //showing a moment in the list (newestFrameUs is that moment)
    QElapsedTimer elapsed;
    std::function<qint64()> msClock;
    DtcTracker dtc;
};

#endif // SIGNALHUB_H
