#ifndef OBD2_POLLSET_H
#define OBD2_POLLSET_H

#include <QJsonObject>
#include <QList>
#include <QString>

/*
 * An OBD-II poll set: what the OBD-II Poller asks for. The same keys as a .obd file (without its "format" and
 * "version"), and as the "obd2" object of a dashboard (.sdash) file:
 *
 *   {"bus": 1, "addressing": "11-bit", "maxRequestRate": 20,
 *    "items": [{"ecu": "0x7E8", "pid": "0x0C", "intervalMs": 0}],
 *    "dtcIntervalMs": 5000,
 *    "udsEcus": [{"name": "BCM", "request": "0x7E2", "reply": "0x7EA"}],
 *    "udsStatusMask": "0xFF"}
 *
 * Plain data and pure functions, so the poller window and the dashboard (which know nothing of each other) can both
 * use them, and so can the tests. A poll set only names PIDs (Mode 01), the DTC interval and UDS ECUs: it can't name
 * a service, so it can't make the poller send anything outside its allowlist.
 */
namespace OBD2PollSet
{
    struct Item
    {
        quint32 ecu = 0; //reply ID; 0: all ECUs (a functional request)
        quint8 pid = 0;
        int intervalMs = 0; //0: as often as the others and the rate limit allow (the fastest)
        bool operator==(const Item &o) const { return ecu == o.ecu && pid == o.pid && intervalMs == o.intervalMs; }
    };

    struct UdsEcu
    {
        QString name;
        quint32 request = 0;
        quint32 reply = 0;
        bool operator==(const UdsEcu &o) const { return name == o.name && request == o.request && reply == o.reply; }
    };

    struct PollSet
    {
        int bus = 0;
        bool addressing29 = false;
        int maxRequestRate = 0; //0: not given (the poller keeps its own)
        QList<Item> items;
        int dtcIntervalMs = 0;  //0: DTCs not read while polling
        QList<UdsEcu> udsEcus;
        int udsStatusMask = 0xFF;

        bool isEmpty() const { return items.isEmpty() && dtcIntervalMs <= 0 && udsEcus.isEmpty(); }
        QJsonObject toJson() const;
        //Reads a poll set forgivingly, for files written by hand or by an AI: IDs and PIDs as hex strings with or
        //without 0x, or as numbers; an item without "ecu" asks all ECUs; the status mask with or without 0x.
        //False, with a message, for a PID or ID that can't be read; nothing else is checked here.
        static bool fromJson(const QJsonObject &json, PollSet *out, QString *error = nullptr);
        //"5 PIDs from 0x7E8 and DTCs every 5 s on bus 1"
        QString describe() const;
        bool operator==(const PollSet &o) const;
        bool operator!=(const PollSet &o) const { return !(*this == o); }
    };

    //True when polling `running` already asks for everything `wanted` does, as often: the same bus and addressing,
    //every item (one for all ECUs covers a single ECU), DTCs at least as often, every UDS ECU (by reply ID).
    bool covers(const PollSet &running, const PollSet &wanted);
    //What "Add to Current Poll" gives: a's bus, addressing and rate, with b's items, DTC interval and UDS ECUs added
    //(the shorter interval wins; UDS ECUs by reply ID). Only for the same bus and addressing.
    PollSet merged(const PollSet &a, const PollSet &b);
    bool sameBus(const PollSet &a, const PollSet &b);
    QString hexId(quint32 id); //"0x7E8", "0x18DAF110"
}

#endif // OBD2_POLLSET_H
