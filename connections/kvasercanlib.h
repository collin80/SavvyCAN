#ifndef KVASERCANLIB_H
#define KVASERCANLIB_H

#include "canconnection.h"

#include <QList>
#include <QString>
#include <QTimer>
#include <QVector>

/*
 * Kvaser interfaces through Kvaser's own CANlib driver library (canlib32.dll on Windows, libcanlib.so
 * on Linux), loaded at run time - SavvyCAN needs no Kvaser SDK to build, and the connection type is
 * simply unavailable where the Kvaser drivers aren't installed.
 *
 * One connection is one Kvaser device, and every CAN channel of that device is a bus of the
 * connection (a USBcan Light 4xHS is four buses). Each bus has its own speed, listen-only, CAN FD and
 * data rate settings, kept per device serial number in QSettings.
 *
 * CAN FD and listen-only depend on the hardware: CANlib reports per channel whether it can do them,
 * and a bus asked for a mode its channel doesn't have is left off the bus rather than started in
 * another mode (a channel that can't listen silently would otherwise acknowledge frames).
 *
 * The port name of a connection is the device's serial number ("virtual" for Kvaser's virtual CAN
 * driver, which is CAN FD capable and useful for trying things without hardware).
 */
class KvaserCanlib : public CANConnection
{
    Q_OBJECT

public:
    struct DeviceInfo {
        QString port;         // what a connection is created with: the serial number, or "virtual"
        QString description;  // e.g. "Kvaser USBcan Light 4xHS"
        QVector<int> channels;// CANlib channel numbers, ordered by channel number on the device
        bool isVirtual = false;
        bool canFd = false;       // every channel can do CAN FD
        bool listenOnly = false;  // every channel has a silent mode
    };

    KvaserCanlib(QString portName, int busSpeed, bool canFd, int dataRate, bool listenOnly, bool active);
    virtual ~KvaserCanlib();

    // The Kvaser driver library is installed and has what this class needs.
    static bool isAvailable();
    // The devices CANlib knows now. Looks afresh for hardware unless a connection has a channel open
    // (CANlib can't look again while one is).
    static QList<DeviceInfo> availableDevices();

    // The CANlib bus parameters to offer the interface for a speed, in the order to try them.
    struct BusParams { long freq = 0; unsigned int tseg1 = 0, tseg2 = 0, sjw = 0; };
    static QList<BusParams> classicParams(int speed);  // candidates to try in order
    static QList<BusParams> fdParams(int speed);       // nominal or data phase of a CAN FD bus

protected:
    void piStarted() override;
    void piStop() override;
    void piSetBusSettings(int pBusIdx, CANBus pBus) override;
    bool piGetBusSettings(int pBusIdx, CANBus& pBus) override;
    void piSuspend(bool pSuspend) override;
    bool piSendFrame(const CommFrame&) override;

private slots:
    void readFrames();
    void tryConnect();

private:
    bool findDevice(DeviceInfo &dev);
    bool openBus(int busIdx);
    void closeBus(int busIdx);
    void closeAll();
    void deviceLost();
    void loadBusSettings(int busIdx, bool isNew);
    void saveBusSettings(int busIdx);
    void sendStatus();
    void warn(const QString &msg);

    QTimer *mReadTimer = nullptr;   // drains the receive queues
    QTimer *mRetryTimer = nullptr;  // looks for the device while it is absent
    QVector<int> mChannels;         // CANlib channel number per bus
    QVector<int> mHandles;          // CANlib handle per bus, -1 = not open
    QVector<bool> mBusIsFd;         // the bus was opened in CAN FD mode
    bool mDeviceFd = false;
    bool mDeviceListenOnly = false;
    bool mDeviceKnown = false;      // the device has been seen, so the two flags above are its answer
};

#endif // KVASERCANLIB_H
