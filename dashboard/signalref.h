#ifndef SIGNALREF_H
#define SIGNALREF_H

#include <QHash>
#include <QJsonObject>
#include <QString>

class DBCHandler;
class DBCFile;
class DBC_MESSAGE;
class DBC_SIGNAL;

//A DBC signal named the way a dashboard file stores it: by file, message and signal name, never by pointer.
//DBC_SIGNAL pointers die when a DBC is removed, reloaded or edited, so they're looked up again each time
//they're needed (see resolveSignal).
//
//Or a derived signal: one the dashboard works out from others with a formula, named by signal alone.
struct SignalRef
{
    QString file;    //DBC file name with its extension, as the DBC Manager lists it
    QString message; //message name (matched without regard to case, as DBCMessageHandler does)
    QString signal;  //signal name (exact); a derived signal's name
    int bus = -1;    //-1: the bus the DBC file is attached to; 0 and up: only frames from that bus
    bool derived = false; //defined in the dashboard file, not in a DBC (file, message and bus unused)

    static SignalRef derivedSignal(const QString &name);
    bool isValid() const
    {
        return derived ? !signal.isEmpty() : (!file.isEmpty() && !message.isEmpty() && !signal.isEmpty());
    }
    QString displayName() const; //"Signal" for titles
    QString fullName() const;    //"file / message / signal" plus the bus when one is set; "Derived / name"

    QJsonObject toJson() const;
    static SignalRef fromJson(const QJsonObject &obj);

    bool operator==(const SignalRef &other) const;
    bool operator!=(const SignalRef &other) const { return !(*this == other); }
};

size_t qHash(const SignalRef &ref, size_t seed = 0);

//A message by ID and bus, for widgets that look at the payload itself (raw message, message rate) whether or not
//a DBC describes it.
struct MessageRef
{
    quint32 id = 0;
    int bus = -1;     //-1: any bus
    bool set = false; //an ID has been chosen (0 is a real ID)

    static MessageRef of(quint32 id, int bus = -1);
    bool isValid() const { return set; }
    QString idText() const;   //"0x123", or "0x18FEF100" for 29-bit IDs
    QString fullName() const; //"0x123", plus the bus when one is set
    bool matches(quint32 frameId, int frameBus) const { return set && id == frameId && (bus < 0 || bus == frameBus); }

    QJsonObject toJson() const;
    static MessageRef fromJson(const QJsonObject &obj); //not set without an "id"

    bool operator==(const MessageRef &o) const { return set == o.set && (!set || (id == o.id && bus == o.bus)); }
    bool operator!=(const MessageRef &o) const { return !(*this == o); }
};

size_t qHash(const MessageRef &ref, size_t seed = 0);

struct ResolvedSignal
{
    DBCFile *file = nullptr;
    DBC_MESSAGE *message = nullptr;
    DBC_SIGNAL *signal = nullptr;
    bool ok() const { return signal != nullptr; }
};

//Look a signal up in the loaded DBC files. The pointers are only good until control goes back to the event
//loop, since the DBC Manager and editors can change the files at any time after that.
ResolvedSignal resolveSignal(const SignalRef &ref, DBCHandler *handler);

#endif // SIGNALREF_H
