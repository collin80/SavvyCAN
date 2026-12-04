#ifndef SIGNALHUB_H
#define SIGNALHUB_H

#include <QElapsedTimer>
#include <QHash>
#include <QMultiHash>
#include <QObject>
#include <QSet>
#include <QVector>
#include <functional>
#include "can_structs.h"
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
};

struct SignalValue
{
    bool found = false;     //the signal is in a loaded DBC file
    bool hasValue = false;  //decoded at least once since the frames were last cleared
    double value = 0.0;
    QString text;           //the value-table name, or a string signal's text; empty otherwise
    qint64 frameTimeUs = 0; //timestamp of the frame it came from
    qint64 updatedMs = 0;   //hub clock when it was decoded
    quint64 updates = 0;    //frames it was decoded from since the frames were last cleared or reloaded
    SignalInfo info;
};

//Decodes frames for the signals a dashboard shows and keeps each one's latest value. One per Dashboard
//window. Signals are looked up by name at the start of every batch of frames, so a DBC that was removed,
//reloaded or edited in between can never leave a stale pointer behind.
class SignalHub : public QObject
{
    Q_OBJECT
public:
    explicit SignalHub(DBCHandler *handler, QObject *parent = nullptr);

    //widgets add the signals they show; counted, so two widgets can show the same signal
    void addSignal(const SignalRef &ref);
    void removeSignal(const SignalRef &ref);
    void clearSignals();
    QList<SignalRef> signalRefs() const { return entries.keys(); }

    SignalValue value(const SignalRef &ref) const;
    bool isStale(const SignalRef &ref, int staleMs) const;
    QList<SignalRef> missingSignals() const; //not in any loaded DBC file

    //MainWindow::framesUpdated: a count of new frames at the end of the list, -1 all cleared, -2 all replaced
    void framesUpdated(const QVector<CommFrame> &frames, int numFrames);
    //decode frames [from, to) in order, as they arrive
    void processFrames(const QVector<CommFrame> &frames, int from, int to);
    //the whole list changed: start again from the newest frames, walking back only until every signal has a value
    void reloadFromFrames(const QVector<CommFrame> &frames);
    void clearValues();

    //look every signal up again; emits signalsResolved() when which ones are missing changed
    void resolve();

    void setClock(std::function<qint64()> clock) { msClock = std::move(clock); } //for tests

signals:
    void valuesChanged();
    void signalsResolved();

private:
    struct Entry
    {
        int users = 0;
        SignalValue value;
    };
    struct Route
    {
        SignalRef ref;
        ResolvedSignal resolved;
        int bus = -1; //-1: any bus
    };

    bool decode(const CommFrame &frame, const QSet<SignalRef> *onlyThese);
    bool decodeRoute(const Route &route, const CommFrame &frame);
    qint64 now() const;
    static qint64 frameTimeUs(const CommFrame &frame);

    DBCHandler *dbcHandler;
    QHash<SignalRef, Entry> entries;

    //rebuilt by resolve(); the pointers in it are only used inside one call
    QVector<Route> routes;
    QMultiHash<quint32, int> exactRoutes; //frame ID -> route, for files matching IDs exactly
    QVector<int> otherRoutes;             //J1939 and GMLAN files: their own matching decides

    qint64 newestFrameUs = 0;
    bool live = false; //values came in frame by frame (capture or playback), not from a list loaded at once
    QElapsedTimer elapsed;
    std::function<qint64()> msClock;
};

#endif // SIGNALHUB_H
