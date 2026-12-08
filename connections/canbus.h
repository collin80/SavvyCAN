#ifndef CANBus_H
#define CANBus_H
#include <QDataStream>
#include "can_structs.h"

class CANBus
{
    int speed;
    int samplePoint = -1; //sample point in per-mille (0..1000); -1 = unset/driver default
    bool listenOnly;
    bool singleWire;
    bool active; //is this bus turned on?
    bool canFD;
    int dataRate;
    bool canFDCapable; //the device reported that this bus can do CAN FD (set by the driver, not saved)
    bool listenOnlyUnavailable = false; //the device reported that this bus has no listen-only mode (set by the driver, not saved)
    friend QDataStream& operator<<(QDataStream & pStream, const CANBus& pCanBus);
    friend QDataStream& operator>>(QDataStream & pStream, CANBus& pCanBus);
public:
    CANBus();

    bool operator==(const CANBus&) const;

    void setSpeed(int); // new speed
    void setSamplePoint(int); //sample point in per-mille (0..1000)
    void setListenOnly(bool); //bool for whether to only listen
    void setSingleWire(bool); //bool for whether to use single wire mode
    void setActive(bool); //whether this bus should be enabled or not.
    void setCanFD(bool); // enable or disable CANFD support
    void setDataRate(int newSpeed);
    void setCanFDCapable(bool);
    void setListenOnlyUnavailable(bool);
    int getSpeed() const;
    int getSamplePoint() const;
    int getDataRate() const;
    bool isListenOnly() const;
    bool isSingleWire() const;
    bool isActive() const;
    bool isCanFD() const;
    bool isCanFDCapable() const;
    bool isListenOnlyUnavailable() const;
};

QDataStream& operator<<(QDataStream & pStream, const CANBus& pCanBus);
QDataStream& operator>>(QDataStream & pStream, CANBus& pCanBus);

Q_DECLARE_METATYPE(CANBus);

struct BusData {
    CANBus             mBus;
    bool               mConfigured = {};
    QVector<CANFltObserver>    mTargettedFrames;
};

#endif // CANBus_H
