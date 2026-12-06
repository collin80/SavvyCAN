#ifndef GVRETSERIAL_H
#define GVRETSERIAL_H

#include <QSerialPort>
#include <QCanBusDevice>
#include <QThread>
#include <QTimer>
#include <QTcpSocket>
#include <QUdpSocket>
#include "canconnection.h"
#include "gvretclock.h"


namespace SERIALSTATE {

enum STATE
{
    IDLE,
    GET_COMMAND,
    BUILD_CAN_FRAME,
    TIME_SYNC,
    GET_DIG_INPUTS,
    GET_ANALOG_INPUTS,
    SET_DIG_OUTPUTS,
    SETUP_CANBUS,
    GET_CANBUS_PARAMS,
    GET_DEVICE_INFO,
    SET_SINGLEWIRE_MODE,
    GET_NUM_BUSES,
    GET_EXT_BUSES,
    BUILD_FD_FRAME,
    GET_FD_SETTINGS
};

}

using namespace SERIALSTATE;
class GVRetSerial : public CANConnection
{
    Q_OBJECT

public:
    GVRetSerial(QString portName, bool useTcp);
    virtual ~GVRetSerial();

    //over serial, key the device label on the USB serial number (not the COM/tty port)
    QString getLabelKey() override;

protected:

    virtual void piStarted();
    virtual void piStop();
    virtual void piSetBusSettings(int pBusIdx, CANBus pBus);
    virtual bool piGetBusSettings(int pBusIdx, CANBus& pBus);
    virtual void piSuspend(bool pSuspend);
    virtual bool piSendFrame(const CommFrame&) ;

    void disconnectDevice();

public slots:
    void debugInput(QByteArray bytes);

private slots:
    void connectDevice();
    void connectionTimeout();
    void readSerialData();
    void serialError(QSerialPort::SerialPortError err);
    void deviceConnected();
    void handleTick();

private:
    void readSettings();
    void procRXChar(unsigned char);
    void emitBuiltFrame(CommFrame::FrameType frameType);
    void sendCommValidation();
    qint64 hostTimeUs() const;                //host time, carrying on across Reset Timestamps
    qint64 frameTimeUs(quint32 deviceUs);     //a frame's time from the device's timestamp
    void sendToSerial(const QByteArray &bytes);
    void sendDebug(const QString debugText);

protected:
    QTimer             mTimer;

    bool doValidation;
    int validationCounter;
    bool continuousTimeSync;
    bool useTcp;
    bool espSerialMode; //special serial mode for ESP32 based boards - no flow control and much slower serial baud speed
    QSerialPort *serial;
    QTcpSocket *tcpClient;
    QUdpSocket *udpClient;
    STATE rx_state;
    int rx_step;
    CommFrame buildFrame;
    qint64 buildTimestamp;
    quint32 buildId;
    QByteArray buildData;
    int can0Baud, can1Baud, swcanBaud, lin1Baud, lin2Baud;
    bool can0Enabled, can1Enabled, swcanEnabled, lin1Enabled, lin2Enabled;
    bool can0ListenOnly, can1ListenOnly, swcanListenOnly;
    int deviceBuildNum;
    int deviceSingleWireMode;
    bool deviceHasFDSetup; //device answered GET_FD (22), so it also understands SETUP_FD (21)
    int fdReplyBuses;
    quint8 fdReplyFlags;
    quint32 fdReplyRate;
    uint32_t buildTimeBasis;
    GvretClock deviceClock; //the device's timestamps in host time: wraps, jumps and garbled ones taken care of
};

#endif // GVRETSERIAL_H
