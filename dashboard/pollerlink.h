#ifndef POLLERLINK_H
#define POLLERLINK_H

#include <QJsonObject>
#include <QList>
#include <QString>
#include <functional>
#include "bus_protocols/obd2_pollset.h"

//What the OBD-II Poller is doing, as the dashboard sees it (docs/dashboard-poller-plan.md). Plain values, so the
//dashboard needs nothing from re/ and the poller window nothing from the dashboard: Obd2Window::linkState() fills
//one in, MainWindow hands it to DashboardWindow::pollerChanged(). The dashboard only reads it; it never sends.
struct PollerStatus
{
    struct Item
    {
        quint32 ecuReplyId = 0; //0: all ECUs (a functional request)
        quint8 pid = 0;
        int intervalMs = 0;
        bool operator==(const Item &o) const
        {
            return ecuReplyId == o.ecuReplyId && pid == o.pid && intervalMs == o.intervalMs;
        }
    };
    struct UdsEcu
    {
        QString name;
        quint32 requestId = 0;
        quint32 replyId = 0; //over 0x7FF: a 29-bit ID
        bool operator==(const UdsEcu &o) const
        {
            return name == o.name && requestId == o.requestId && replyId == o.replyId;
        }
    };

    bool exists = false;      //the poller window has been made; everything below is meaningless while false
    bool running = false;
    int bus = 0;
    bool addressing29 = false; //29-bit OBD-II (0x18DB33F1, replies 0x18DAF1xx) instead of 11-bit (0x7DF, 0x7E8-0x7EF)
    QList<Item> items;         //the PIDs ticked
    QList<quint32> ecus;       //OBD-II ECUs found by discovery (reply IDs)
    int dtcIntervalMs = 0;     //"Read DTCs while polling": 0 when off
    QList<UdsEcu> udsEcus;     //listed in the DTCs tab, read with 19 02
    quint8 udsStatusMask = 0xFF;
    QString startedBy;         //the .sdash that started the poll; empty when the user did
    QString problem;           //why nothing can be sent (no bus, listen-only); empty when it can
    QString dtcStatus;         //the poller's DTC status line: what the last read found, or why it couldn't read

    //what it asks for codes, while polling or with Read DTCs Now
    bool readsObdDtcs() const { return exists && dtcIntervalMs > 0; }
    bool readsUdsDtcs() const { return exists && !udsEcus.isEmpty(); }

    //what it polls, to compare with a dashboard's poll set (OBD2PollSet::covers)
    OBD2PollSet::PollSet pollSet() const
    {
        OBD2PollSet::PollSet set;
        set.bus = bus;
        set.addressing29 = addressing29;
        for (const Item &item : items) set.items.append({item.ecuReplyId, item.pid, item.intervalMs});
        set.dtcIntervalMs = dtcIntervalMs;
        for (const UdsEcu &ecu : udsEcus) set.udsEcus.append({ecu.name, ecu.requestId, ecu.replyId});
        set.udsStatusMask = udsStatusMask;
        return set;
    }

    bool operator==(const PollerStatus &o) const
    {
        return exists == o.exists && running == o.running && bus == o.bus && addressing29 == o.addressing29
            && items == o.items && ecus == o.ecus && dtcIntervalMs == o.dtcIntervalMs && udsEcus == o.udsEcus
            && udsStatusMask == o.udsStatusMask && startedBy == o.startedBy && problem == o.problem
            && dtcStatus == o.dtcStatus;
    }
    bool operator!=(const PollerStatus &o) const { return !(*this == o); }
};

//What the dashboard may ask of the OBD-II Poller. MainWindow sets the functions; each opens the poller window if
//needed and returns what the poller does, in words. The poller does any sending, with its own allowlist.
struct PollerLink
{
    std::function<QString()> readDtcsNow;
    //"Read DTCs while polling" on or off; on starts the poll (for that .sdash) if it isn't running
    std::function<QString(bool on, int seconds, const QString &dashboardPath)> setDtcPolling;
    bool isSet() const { return bool(readDtcsNow) && bool(setDtcPolling); }

    //phase 9c: the dashboard's own poll set (the .sdash "obd2" object)
    enum class Use
    {
        Load,    //into the poller, not started; the poller window shows
        Start,   //load and start, for dashboardPath
        Add,     //join the running poll (OBD2PollSet::merged), which dashboardPath then owns
        Replace, //stop, load and start, for dashboardPath
    };
    std::function<QString(const QJsonObject &obd2, Use use, const QString &dashboardPath)> usePollSet;
    //stop polling: with a path, only a poll that dashboard started (and the user hasn't taken over); empty: any poll
    std::function<QString(const QString &dashboardPath)> stopPolling;
    std::function<void()> showPoller;
    std::function<QJsonObject()> currentPollSet; //what the poller has now, as an "obd2" object (From Poller)
    std::function<void(const QString &from, const QString &to)> renameOwner; //the dashboard was saved under a new name
    //Phase 9f: the poller's Make DBC for the ECUs given, written to path, loaded and attached to bus. Writes a file
    //and sends nothing. The empty text on success, else why not.
    std::function<QString(const QString &path, int bus, const QList<quint32> &ecus)> makeDbc;
    bool hasPollSetLink() const { return bool(usePollSet) && bool(stopPolling); }
};

#endif // POLLERLINK_H
