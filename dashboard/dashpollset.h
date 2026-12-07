#ifndef DASHPOLLSET_H
#define DASHPOLLSET_H

#include <QStringList>
#include "dashlayout.h"
#include "pollerlink.h"
#include "bus_protocols/obd2_pollset.h"

class DBCHandler;

//Which OBD-II PIDs a dashboard shows, worked out from its signals' names: a DBC made by the OBD-II Poller's Make DBC
//names messages OBD2_ECU_7E8 (OBD2_ECU_18DAF110 for 29-bit) and signals PID_0C_EngineSpeed. The names are enough, so
//it works when the DBC file isn't loaded. Phase 9d (docs/dashboard-poller-plan.md 9.1).
namespace DashPollSet
{
    struct Pid
    {
        int bus = 0;
        quint32 ecu = 0; //the reply ID from the message name
        quint8 pid = 0;
        bool operator==(const Pid &o) const { return bus == o.bus && ecu == o.ecu && pid == o.pid; }
    };

    //True when ref is an OBD-II PID signal (not a supported-PIDs bitmap, which discovery asks for). The bus is the
    //reference's, or the bus its DBC file is attached to (0 when neither is known).
    bool pidOf(const SignalRef &ref, const DBCHandler *handler, Pid *out);
    //"OBD2_ECU_7E8": a message of a DBC made by the poller
    bool isObdMessage(const QString &messageName);

    struct Result
    {
        OBD2PollSet::PollSet set; //one item per ECU and PID, interval 0; DTCs every 5 s when the layout shows codes
        QList<Pid> pids;          //every PID on the bus and addressing chosen
        QStringList leftOut;      //"PIDs on bus 2 left out: one poller, one bus."
        bool hasPids() const { return !set.items.isEmpty(); }
    };
    //Every signal the layout uses (widgets, derived signals' and triggers' inputs). PIDs on more than one bus or
    //addressing: the one with the most is kept and the others reported.
    Result fromLayout(const DashLayout &layout, const DBCHandler *handler);
    //Whether the layout shows trouble codes: a DTC list, an event log of DTC events, or a DTC trigger
    bool showsDtcs(const DashLayout &layout);
    //Whether the poller, as it is now, asks for that PID
    bool isPolled(const Pid &pid, const PollerStatus &poller);
    QString pidText(const Pid &pid); //"PID 0C from 0x7E8"

    //own (an "obd2" object, read as ownSet) with add merged in: keys toJson() doesn't write, such as onOpen and keys
    //this version doesn't know, stay as own has them
    QJsonObject mergedInto(const QJsonObject &own, const OBD2PollSet::PollSet &ownSet, const OBD2PollSet::PollSet &add);
    //Paste Layout, Add as pages: the dashboard's poll set with the pasted one joined. Merged when both are on the
    //same bus and addressing, else the dashboard's is kept and the pasted one left out. note: what happened, for the
    //paste report (empty when there's nothing to say). Never starts anything.
    QJsonObject joined(const QJsonObject &own, const QJsonObject &pasted, QString *note = nullptr);

    //Phase 9f: an OBD DBC file the layout's signals name (OBD2_ECU_ messages) that isn't loaded
    struct MissingDbc
    {
        QString file;         //the file name the signals give, such as OBD2_bus0.dbc
        int bus = -1;         //the bus a signal names, -1 when they leave it to the file
        QList<quint32> ecus;  //the ECUs (reply IDs) its messages are named for, in order
        bool operator==(const MissingDbc &o) const { return file == o.file && bus == o.bus && ecus == o.ecus; }
    };
    //every signal the layout uses (widgets, derived signals' and triggers' inputs), by file in the order first named
    QList<MissingDbc> missingDbcs(const DashLayout &layout, const DBCHandler *handler);

    static constexpr int DtcIntervalMs = 5000;
}

#endif // DASHPOLLSET_H
