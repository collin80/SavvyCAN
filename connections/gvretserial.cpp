#include <QObject>
#include <QDebug>
#include <QCanBusFrame>
#include <QSerialPortInfo>
#include <QSettings>
#include <QStringBuilder>
#include <QtNetwork>

#include "gvretserial.h"
#include "canconmanager.h"

GVRetSerial::GVRetSerial(QString portName, bool useTcp) :
    CANConnection(portName, "gvret", CANCon::GVRET_SERIAL, 0, 0, false, 0, 3, 4000, true),
    mTimer(this), /*NB: set this as parent of timer to manage it from working thread */
    useTcp(useTcp)
{
    sendDebug("GVRetSerial()");

    serial = nullptr;
    tcpClient = nullptr;
    udpClient = nullptr;
    rx_state = IDLE;
    rx_step = 0;
    validationCounter = 10; //how many times we can miss validation before we die
    espSerialMode = true;
    deviceHasFDSetup = false;
    fdReplyBuses = 0;
    fdReplyFlags = 0;
    fdReplyRate = 0;

    readSettings();
}

QString GVRetSerial::getLabelKey()
{
    //TCP/UDP: the "port" is a host address, not a USB device - fall back to it
    if (useTcp) return getPort();
    //for a USB adapter, key the label on the serial number so it follows the hardware
    //across USB sockets / COM-port renumbering. Fall back to the port if none is reported.
    const QString sn = QSerialPortInfo(getPort()).serialNumber();
    return sn.isEmpty() ? getPort() : sn;
}


GVRetSerial::~GVRetSerial()
{
    stop();
    sendDebug("~GVRetSerial()");
}

void GVRetSerial::sendDebug(const QString debugText)
{
    qDebug() << debugText;
    debugOutput(debugText);
}

void GVRetSerial::sendToSerial(const QByteArray &bytes)
{
    if (serial == nullptr && tcpClient == nullptr && udpClient == nullptr)
    {
        sendDebug("Attempt to write to serial port when it has not been initialized!");
        return;
    }

    if (serial && !serial->isOpen())
    {
        sendDebug("Attempt to write to serial port when it is not open!");
        return;
    }

    if (tcpClient && !tcpClient->isOpen())
    {
        sendDebug("Attempt to write to TCP/IP port when it is not open!");
        return;
    }

    if (udpClient && !udpClient->isOpen())
    {
        sendDebug("Attempt to write to UDP Socket when it is not open!");
        return;
    }

    QString buildDebug;
    buildDebug = "Write to serial -> ";
    foreach (int byt, bytes) {
        byt = (unsigned char)byt;
        buildDebug = buildDebug % QString::number(byt, 16) % " ";
    }
    sendDebug(buildDebug);

    if (serial) serial->write(bytes);
    if (tcpClient) tcpClient->write(bytes);
    if (udpClient) udpClient->write(bytes);
}

void GVRetSerial::piStarted()
{    
    connectDevice();
}


void GVRetSerial::piSuspend(bool pSuspend)
{
    /* update capSuspended */
    setCapSuspended(pSuspend);

    /* flush queue if we are suspended */
    if(isCapSuspended())
        getQueue().flush();
}


void GVRetSerial::piStop()
{
    mTimer.stop();
    disconnectDevice();
}


bool GVRetSerial::piGetBusSettings(int pBusIdx, CANBus& pBus)
{
    return getBusConfig(pBusIdx, pBus);
}


void GVRetSerial::piSetBusSettings(int pBusIdx, CANBus bus)
{
    /* sanity checks */
    if( (pBusIdx < 0) || pBusIdx >= getNumBuses())
        return;

    /* copy bus config */
    setBusConfig(pBusIdx, bus);

    qDebug() << "About to update bus " << pBusIdx << " on GVRET";
    if (pBusIdx == 0)
    {
        can0Baud = bus.getSpeed();
        can0Baud |= 0x80000000;
        if (bus.isActive())
        {
            can0Baud |= 0x40000000;
            can0Enabled = true;
        }
        else can0Enabled = false;

        if (bus.isListenOnly())
        {
            can0Baud |= 0x20000000;
            can0ListenOnly = true;
        }
        else can0ListenOnly = false;
    }
    else if (pBusIdx == 1)
    {
        can1Baud = bus.getSpeed();
        can1Baud |= 0x80000000;
        if (bus.isActive())
        {
            can1Baud |= 0x40000000;
            can1Enabled = true;
        }
        else can1Enabled = false;

        if (bus.isListenOnly())
        {
            can1Baud |= 0x20000000;
            can1ListenOnly = true;
        }
        else can1ListenOnly = false;

        if (bus.isSingleWire())
        {
            can1Baud |= 0x10000000;
            deviceSingleWireMode = 1;
        }
        else deviceSingleWireMode = 0;
    }
    else if (pBusIdx == 2)
    {
        swcanBaud = bus.getSpeed();
        swcanBaud |= 0x80000000;
        if (bus.isActive())
        {
            swcanBaud |= 0x40000000;
            swcanEnabled = true;
        }
        else swcanEnabled = false;

        if (bus.isListenOnly())
        {
            swcanBaud |= 0x20000000;
            swcanListenOnly = true;
        }
        else swcanListenOnly = false;

    }

    if (pBusIdx < 2) {
        /* update baud rates */
        QByteArray buffer;
        sendDebug("Got signal to update bauds. 1: " + QString::number((can0Baud & 0xFFFFFFF)) + " 2: " + QString::number((can1Baud & 0xFFFFFFF)));
        //append() rather than buffer[n] = ...: indexing past the end of an empty QByteArray
        //writes to read-only shared storage under Qt 6 and crashes
        buffer.append((char)0xF1); //start of a command over serial
        buffer.append((char)5); //setup canbus
        buffer.append((char)(can0Baud & 0xFF)); //four bytes of ID LSB first
        buffer.append((char)(can0Baud >> 8));
        buffer.append((char)(can0Baud >> 16));
        buffer.append((char)(can0Baud >> 24));
        buffer.append((char)(can1Baud & 0xFF)); //four bytes of ID LSB first
        buffer.append((char)(can1Baud >> 8));
        buffer.append((char)(can1Baud >> 16));
        buffer.append((char)(can1Baud >> 24));
        buffer.append((char)0);
        sendToSerial(buffer);
    }
    else
    {
        /* update baud rates */
        QByteArray buffer;
        sendDebug("Got signal to update extended bus speeds SWCAN: " + QString::number(swcanBaud) + " LIN1: " + QString::number(lin1Baud) + " LIN2: " + QString::number(lin2Baud));
        buffer.append((char)0xF1); //start of a command over serial
        buffer.append((char)14); //setup extended buses
        buffer.append((char)(swcanBaud & 0xFF)); //four bytes of ID LSB first
        buffer.append((char)(swcanBaud >> 8));
        buffer.append((char)(swcanBaud >> 16));
        buffer.append((char)(swcanBaud >> 24));
        buffer.append((char)(lin1Baud & 0xFF)); //four bytes of ID LSB first
        buffer.append((char)(lin1Baud >> 8));
        buffer.append((char)(lin1Baud >> 16));
        buffer.append((char)(lin1Baud >> 24));
        buffer.append((char)(lin2Baud & 0xFF)); //four bytes of ID LSB first
        buffer.append((char)(lin2Baud >> 8));
        buffer.append((char)(lin2Baud >> 16));
        buffer.append((char)(lin2Baud >> 24));
        buffer.append((char)0);
        sendToSerial(buffer);
    }

    /* CAN FD mode and data rate. Only sent to devices that answered GET_FD: an older device would read
       the bytes after an opcode it doesn't know as further commands. */
    if (deviceHasFDSetup && bus.isCanFDCapable())
    {
        QByteArray buffer;
        quint32 dataRate = (quint32)bus.getDataRate();
        sendDebug("Setting CAN FD on bus " + QString::number(pBusIdx) + ": " + (bus.isCanFD() ? "on" : "off") +
                  ", data rate " + QString::number(dataRate));
        //SETUP_FD (21): bus, flags (bit 1 = FD mode on), data rate[4] LSB first (0 = keep the current rate)
        buffer.append((char)0xF1);
        buffer.append((char)21);
        buffer.append((char)pBusIdx);
        buffer.append((char)(bus.isCanFD() ? 0x02 : 0x00));
        buffer.append((char)(dataRate & 0xFF));
        buffer.append((char)(dataRate >> 8));
        buffer.append((char)(dataRate >> 16));
        buffer.append((char)(dataRate >> 24));
        sendToSerial(buffer);
    }
}


bool GVRetSerial::piSendFrame(const CommFrame& frame)
{
    QByteArray buffer;
    int c;
    quint32 ID;

    //qDebug() << "Sending out GVRET frame with id " << frame.ID << " on bus " << frame.bus;

    if (serial == nullptr && tcpClient == nullptr && udpClient == nullptr) return false;
    if (serial && !serial->isOpen()) return false;
    if (tcpClient && !tcpClient->isOpen()) return false;
    if (udpClient && !udpClient->isOpen()) return false;
    //if (!isConnected) return false;

    // Doesn't make sense to send an error frame
    // to an adapter
    if (frame.frameId() & 0x20000000) {
        return true;
    }
    ID = frame.frameId();
    if (frame.hasExtendedFrameFormat()) ID |= 1u << 31;

    const bool isFD = frame.hasFlexibleDataRateFormat();
    int len = frame.payload().length();

    buffer.append((char)0xF1); //start of a command over serial
    if (isFD)
    {
        //CAN FD frame, opcode 20: id[4] (bit 31 = extended), bus, length (bits 0-6) with BRS in bit 7,
        //data[length], trailing byte. Same layout as opcode 0 below; the length byte matches the one in
        //the opcode 20 frames GVRET devices send to us.
        if (len > 64) len = 64;
        buffer.append((char)20);
    }
    else
    {
        //classic frame, opcode 0. A longer payload isn't a valid classic frame and would throw the
        //device's parser out of step (it would read the extra bytes as commands).
        if (len > 8) len = 8;
        buffer.append((char)0); //command ID for sending a CANBUS frame
    }
    buffer.append((char)(ID & 0xFF)); //four bytes of ID LSB first
    buffer.append((char)(ID >> 8));
    buffer.append((char)(ID >> 16));
    buffer.append((char)(ID >> 24));
    buffer.append( (char)((frame.getBus()) & 3) );
    buffer.append( (char)(len | ((isFD && frame.hasBitrateSwitch()) ? 0x80 : 0)) );
    for (c = 0; c < len; c++)
    {
        buffer.append(frame.payload()[c]);
    }
    buffer.append((char)0);

    sendToSerial(buffer);

    return true;
}



/****************************************************************/

void GVRetSerial::readSettings()
{
    QSettings settings;

    if (settings.value("Main/ValidateComm", true).toBool())
    {
        doValidation = true;
    }
    else doValidation = false;
}


void GVRetSerial::connectDevice()
{
    QSettings settings;

    /* disconnect device */
    if(serial)
        disconnectDevice();
    if(tcpClient)
        disconnectDevice();
    if (udpClient)
        disconnectDevice();

    /* open new device */

    if (useTcp)
    {
        // /*
        sendDebug("TCP Connection to a GVRET device");
        tcpClient = new QTcpSocket();
        tcpClient->connectToHost(getPort(), 23);
        connect(tcpClient, &QTcpSocket::readyRead, this, &GVRetSerial::readSerialData);
        connect(tcpClient, &QTcpSocket::connected, this, &GVRetSerial::deviceConnected);
        sendDebug("Created TCP Socket");
        // */
        /*
        qDebug() << "UDP Connection to a GVRET device";
        udpClient = new QUdpSocket();
        udpClient->connectToHost(getPort(), 17222);
        connect(udpClient, &QUdpSocket::readyRead, this, &GVRetSerial::readSerialData);
        //connect(udpClient, &QUdpSocket::connected, this, &GVRetSerial::tcpConnected);
        debugOutput("Created UDP Socket");
        tcpConnected();
        */
    }
    else {
        sendDebug("Serial connection to a GVRET device");
        // A listed port is opened through its info; a path that is not listed (e.g. a link to the
        // device) is opened by name, so it does not end in "device not found"
        const QSerialPortInfo portInfo(getPort());
        serial = portInfo.isNull() ? new QSerialPort(getPort()) : new QSerialPort(portInfo);
        if(!serial) {
            sendDebug("can't open serial port " + getPort());
            return;
        }
        sendDebug("Created Serial Port Object");

        /* connect reading event */
        connect(serial, &QSerialPort::readyRead, this, &GVRetSerial::readSerialData);
        connect(serial, &QSerialPort::errorOccurred, this, &GVRetSerial::serialError);

        /* configure */
        serial->setBaudRate(1000000); //most GVRET devices ignore baud, ESP32 needs it set explicitly to the proper value
        serial->setDataBits(serial->Data8);

        if (espSerialMode)
        {
            sendDebug("Trying ESP32 Serial Mode");
            serial->setFlowControl(serial->NoFlowControl);
            if (!serial->open(QIODevice::ReadWrite))
            {
                //sendDebug("Error returned during port opening: " + serial->errorString());
            }
            else
            {
                serial->setDataTerminalReady(false); //ESP32 uses these for bootloader selection and reset so turn them off
                serial->setRequestToSend(false);                
                QTimer::singleShot(3000, this, &GVRetSerial::deviceConnected); //give ESP32 some time as it could have rebooted
            }
        }
        else
        {            
            sendDebug("Trying Standard Serial Mode");
            serial->setFlowControl(serial->HardwareControl); //Most GVRET style devices use hardware flow control
            if (!serial->open(QIODevice::ReadWrite))
            {
                //sendDebug("Error returned during port opening: " + serial->errorString());
            }
            else
            {
                //serial->setDataTerminalReady(true); //Seemingly these two lines used to be needed
                //serial->setRequestToSend(true);     //But, really both ends should automatically handle these
                deviceConnected();
            }
        }
    }
}

void GVRetSerial::deviceConnected()
{
    sendDebug("Connecting to GVRET Device!");
    QByteArray output;
    output.append((char)0xE7); //this puts the device into binary comm mode
    output.append((char)0xE7);

    output.append((char)0xF1);
    output.append((char)0x0C); //get number of actually implemented buses. Not implemented except on M2RET
    mNumBuses = 2; //the proper number if C/12 is not implemented

    output.append((char)0xF1); //signal we want to issue a command
    output.append((char)0x06); //request canbus stats from the board

    output.append((char)0xF1); //another command to the GVRET
    output.append((char)0x07); //request device information

    //request CAN FD settings. Devices without GET_FD (22) take the 0xF1 of the next command as an unknown
    //opcode and carry on with the one after it, so this is safe to send to them.
    deviceHasFDSetup = false;
    output.append((char)0xF1);
    output.append((char)22);
    /*output.append((char)0xF1);
    output.append((char)0x08); //setting singlewire mode
    if (settings.value("Main/SingleWireMode", false).toBool())
    {
        output.append((char)0x10); //signal that we do want single wire mode
    }
    else
    {
        output.append((char)0xFF); //signal we don't want single wire mode
    }*/

    output.append((char)0xF1); //and another command
    output.append((char)0x01); //Time Sync - Not implemented until 333 but we can try

    output.append((char)0xF1); //yet another command
    output.append((char)0x09); //comm validation command

    deviceClock.reset(); //the device may have started again: its time sync reply (or first frame) sets it
    deviceClock.askForSync(hostTimeUs()); //only this reply is taken: any later one is misread frame data

    sendToSerial(output);

    if(doValidation) {
        QTimer::singleShot(5000, this, &GVRetSerial::connectionTimeout);
    }
    else {
        setStatus(CANCon::CONNECTED);
        CANConStatus stats;
        stats.conStatus = getStatus();
        stats.numHardwareBuses = mNumBuses;
        emit status(stats);
    }
}

void GVRetSerial::disconnectDevice() {
    if (serial != nullptr)
    {
        if (serial->isOpen())
        {
            //serial->clear();
            serial->close();

        }
        serial->disconnect(); //disconnect all signals
        delete serial;
        serial = nullptr;
    }
    if (tcpClient != nullptr)
    {
        if (tcpClient->isOpen())
        {
            tcpClient->close();
        }
        tcpClient->disconnect();
        delete tcpClient;
        tcpClient = nullptr;
    }
    if (udpClient != nullptr)
    {
        if (udpClient->isOpen())
        {
            udpClient->close();
        }
        udpClient->disconnect();
        delete udpClient;
        udpClient = nullptr;
    }

    setStatus(CANCon::NOT_CONNECTED);
    CANConStatus stats;
    stats.conStatus = getStatus();
    stats.numHardwareBuses = mNumBuses;
    emit status(stats);
}

void GVRetSerial::serialError(QSerialPort::SerialPortError err)
{
    QString errMessage;
    bool killConnection = false;
    switch (err)
    {
    case QSerialPort::NoError:
        return;
    case QSerialPort::DeviceNotFoundError:
        errMessage = "Device not found error on serial";
        killConnection = true;
        piStop();
        break;
    case QSerialPort::PermissionError:
        errMessage =  "Permission error on serial port";
        killConnection = true;
        piStop();
        break;
    case QSerialPort::OpenError:
        errMessage =  "Open error on serial port";
        killConnection = true;
        piStop();
        break;
#if QT_VERSION <= QT_VERSION_CHECK( 6, 0, 0 )
    case QSerialPort::ParityError:
        errMessage = "Parity error on serial port";
        break;
    case QSerialPort::FramingError:
        errMessage = "Framing error on serial port";
        break;
    case QSerialPort::BreakConditionError:
        errMessage = "Break error on serial port";
        break;
#endif
    case QSerialPort::WriteError:
        errMessage = "Write error on serial port";
        piStop();
        break;
    case QSerialPort::ReadError:
        errMessage = "Read error on serial port";
        piStop();
        break;
    case QSerialPort::ResourceError:
        errMessage = "Serial port seems to have disappeared.";
        killConnection = true;
        piStop();
        break;
    case QSerialPort::UnsupportedOperationError:
        errMessage = "Unsupported operation on serial port";
        killConnection = true;
        break;
    case QSerialPort::UnknownError:
        errMessage = "Beats me what happened to the serial port.";
        killConnection = true;
        piStop();
        break;
    case QSerialPort::TimeoutError:
        errMessage = "Timeout error on serial port";
        killConnection = true;
        break;
    case QSerialPort::NotOpenError:
        errMessage = "The serial port isn't open";
        killConnection = true;
        piStop();
        break;
    }
    /*
    if (serial)
    {
        serial->clearError();
        serial->flush();
        serial->close();
    }*/
    if (errMessage.length() > 1)
    {
        sendDebug(errMessage);
    }
    if (killConnection)
    {
        qDebug() << "Shooting the serial object in the head. It deserves it.";
        disconnectDevice();
    }
}


void GVRetSerial::connectionTimeout()
{
    //one second after trying to connect are we actually connected?
    if (CANCon::NOT_CONNECTED==getStatus()) //no?
    {
        //then emit the the failure signal and see if anyone cares
        sendDebug("Failed to connect to GVRET at that com port");

        //toggle the serial mode and try again
        espSerialMode = !espSerialMode;
        disconnectDevice();
        connectDevice();
    }
    else
    {
        /* start timer */
        connect(&mTimer, &QTimer::timeout, this, &GVRetSerial::handleTick);
        mTimer.setInterval(250); //tick four times per second
        mTimer.setSingleShot(false); //keep ticking
        mTimer.start();
    }
}


void GVRetSerial::readSerialData()
{
    QByteArray data;
    unsigned char c;
    QString debugBuild;

    if (serial) data = serial->readAll();
    if (tcpClient) data = tcpClient->readAll();
    if (udpClient) data = udpClient->readAll();

    sendDebug("Got data from serial. Len = " % QString::number(data.length()));
    for (int i = 0; i < data.length(); i++)
    {
        c = data.at(i);
        //qDebug() << c << "    " << QString::number(c, 16) << "     " << QString(c);
        debugBuild = debugBuild % QString::number(c, 16).rightJustified(2,'0') % " ";
        procRXChar(c);
    }
    debugOutput(debugBuild);
    //qDebug() << debugBuild;
}

//Debugging data sent from connection window. Inject it into Comm traffic.
void GVRetSerial::debugInput(QByteArray bytes) {
   sendToSerial(bytes);
}

//Hand a fully received frame (buildFrame/buildData) to the capture queue
void GVRetSerial::emitBuiltFrame(CommFrame::FrameType frameType)
{
    //a corrupt bus byte must not land the frame on another connection's buses
    if (buildFrame.getBus() >= getNumBuses())
    {
        qDebug() << "GVRET frame on invalid bus" << (int)buildFrame.getBus() << "dropped";
        return;
    }

    buildFrame.setReceived(true);
    buildFrame.setPayload(buildData);
    buildFrame.setFrameType(frameType);
    //buildFrame is reused, so set the FD flag both ways (clearing it also clears BRS)
    buildFrame.setFlexibleDataRateFormat(frameType == CommFrame::FrameType::CANFDDataFrame);
    if (isCapSuspended()) return;

    /* get frame from queue */
    CommFrame* frame_p = getQueue().get();
    if (frame_p)
    {
        /* copy frame */
        *frame_p = buildFrame;
        checkTargettedFrame(buildFrame);
        /* enqueue frame */
        getQueue().queue();
    }
    else
        qDebug() << "can't get a frame, ERROR";
}

void GVRetSerial::procRXChar(unsigned char c)
{
    CANConStatus stats;
    int oldBuses;
    QByteArray output;

    switch (rx_state)
    {
    case IDLE:
        if (c == 0xF1) rx_state = GET_COMMAND;
        break;
    case GET_COMMAND:
        switch (c)
        {
        case 0: //receiving a can frame
            rx_state = BUILD_CAN_FRAME;
            rx_step = 0;
            break;
        case 1: //time sync
            if (deviceClock.awaitingSync(hostTimeUs()))
            {
                rx_state = TIME_SYNC;
                rx_step = 0;
            }
            else //not asked for: F1 01 inside frame data after a garbled stretch. Look for the next F1 from here
            {
                qDebug() << "GVRET: ignoring a time sync reply that wasn't asked for";
                rx_state = IDLE;
            }
            break;
        case 2: //process a return reply for digital input states.
            rx_state = GET_DIG_INPUTS;
            rx_step = 0;
            break;
        case 3: //process a return reply for analog inputs
            rx_state = GET_ANALOG_INPUTS;
            break;
        case 4: //we set digital outputs we don't accept replies so nothing here.
            rx_state = IDLE;
            break;
        case 5: //we set canbus specs we don't accept replies.
            rx_state = IDLE;
            break;
        case 6: //get canbus parameters from GVRET
            rx_state = GET_CANBUS_PARAMS;
            rx_step = 0;
            break;
        case 7: //get device info
            rx_state = GET_DEVICE_INFO;
            rx_step = 0;
            break;
        case 9:
            validationCounter = 10;
            qDebug() << "Got validated";
            rx_state = IDLE;
            break;
        case 12:
            rx_state = GET_NUM_BUSES;
            qDebug() << "Got num buses reply";
            rx_step = 0;
            break;
        case 13:
            rx_state = GET_EXT_BUSES;
            qDebug() << "Got extended buses info reply";
            rx_step = 0;
            break;
        case 20:
            rx_state = BUILD_FD_FRAME;
            rx_step = 0;
            break;
        case 22:
            rx_state = GET_FD_SETTINGS;
            rx_step = 0;
            qDebug() << "Got FD settings reply";
            break;
        }
        break;
    case BUILD_CAN_FRAME:
        switch (rx_step)
        {
        case 0:
            buildTimestamp = c;
            break;
        case 1:
            buildTimestamp |= (uint)(c << 8);
            break;
        case 2:
            buildTimestamp |= (uint)c << 16;
            break;
        case 3:
            buildTimestamp |= (uint)c << 24;

            if (useSystemTime)
            {
                buildFrame.setTimeStamp(CommFrame::TimeStamp::fromMicroSeconds(QDateTime::currentMSecsSinceEpoch() * 1000ul));
            } else {
                buildFrame.setTimeStamp(CommFrame::TimeStamp(0, frameTimeUs(quint32(buildTimestamp))));
            }
            break;
        case 4:
            buildId = c;
            break;
        case 5:
            buildId |= c << 8;
            break;
        case 6:
            buildId |= c << 16;
            break;
        case 7:
            buildId |= c << 24;
            if ((buildId & 1 << 31) == 1u << 31)
            {
                buildId &= 0x7FFFFFFF;
                buildFrame.setExtendedFrameFormat(true);
            }
            else buildFrame.setExtendedFrameFormat(false);
            buildFrame.setFrameId(buildId);
            break;
        case 8:
            buildData.resize(c & 0xF);
            buildFrame.setBus((c & 0xF0) >> 4);
            if (buildData.isEmpty()) //no data bytes follow, so the frame is complete now
            {
                rx_state = IDLE;
                rx_step = 0;
                emitBuiltFrame(CommFrame::FrameType::CANDataFrame);
            }
            break;
        default:
            if (rx_step < buildData.length() + 9)
            {
                buildData[rx_step - 9] = c;
                if (rx_step == buildData.length() + 8) //it's the last data byte so immediately process the frame
                {
                    rx_state = IDLE;
                    rx_step = 0;
                    emitBuiltFrame(CommFrame::FrameType::CANDataFrame);
                }
            }
            else //should never get here! But, just in case, reset the comm
            {
                rx_state = IDLE;
                rx_step = 0;
            }
            break;
        }
        rx_step++;
        break;
    case BUILD_FD_FRAME:
        switch (rx_step)
        {
        case 0:
            buildTimestamp = c;
            break;
        case 1:
            buildTimestamp |= (uint)(c << 8);
            break;
        case 2:
            buildTimestamp |= (uint)c << 16;
            break;
        case 3:
            buildTimestamp |= (uint)c << 24;

            if (useSystemTime)
            {
                buildFrame.setTimeStamp(CommFrame::TimeStamp::fromMicroSeconds(QDateTime::currentMSecsSinceEpoch() * 1000ul));
            } else {
                buildFrame.setTimeStamp(CommFrame::TimeStamp(0, frameTimeUs(quint32(buildTimestamp))));
            }
            break;
        case 4:
            buildId = c;
            break;
        case 5:
            buildId |= c << 8;
            break;
        case 6:
            buildId |= c << 16;
            break;
        case 7:
            buildId |= c << 24;
            if ((buildId & 1 << 31) == 1u << 31)
            {
                buildId &= 0x7FFFFFFF;
                buildFrame.setExtendedFrameFormat(true);
            }
            else buildFrame.setExtendedFrameFormat(false);
            buildFrame.setFrameId(buildId);
            break;
        case 8:
            //bits 0-6 = payload length (0-64), bit 7 = bit rate switch
            //(the old 0x3F mask turned a 64 byte frame into an empty one)
            if ((c & 0x7F) > 64) //not a valid FD length, drop it and resync on the next 0xF1
            {
                rx_state = IDLE;
                rx_step = 0;
                break;
            }
            buildData.resize(c & 0x7F);
            buildFrame.setBitrateSwitch((c & 0x80) != 0);
            break;
        case 9:
            buildFrame.setBus(c);
            break;
        default:
            //data bytes occupy steps 10 .. length + 9, then one trailing byte completes the frame
            if (rx_step < buildData.length() + 10)
            {
                buildData[rx_step - 10] = c;
            }
            else
            {
                rx_state = IDLE;
                rx_step = 0;
                emitBuiltFrame(CommFrame::FrameType::CANFDDataFrame);
            }
            break;
        }
        rx_step++;
        break;
    case TIME_SYNC: //gives a pretty good base guess for the proper timestamp. Can be refined when traffic starts to flow (if wanted)
        switch (rx_step)
        {
        case 0:
            buildTimeBasis = c;
            break;
        case 1:
            buildTimeBasis += ((uint32_t)c << 8);
            break;
        case 2:
            buildTimeBasis += ((uint32_t)c << 16);
            break;
        case 3:
            buildTimeBasis += ((uint32_t)c << 24);
            qDebug() << "GVRET firmware reports timestamp of " << buildTimeBasis;
            if (!deviceClock.syncReply(buildTimeBasis, hostTimeUs()))
                qDebug() << "GVRET: time sync reply came too late, ignored";
            rx_state = IDLE;
            break;
        }
        rx_step++;
        break;

    case GET_ANALOG_INPUTS: //get 9 bytes - 2 per analog input plus checksum
        switch (rx_step)
        {
        case 0:
            break;
        }
        rx_step++;
        break;
    case GET_DIG_INPUTS: //get two bytes. One for digital in status and one for checksum.
        switch (rx_step)
        {
        case 0:
            break;
        case 1:
            rx_state = IDLE;
            break;
        }
        rx_step++;
        break;
    case GET_CANBUS_PARAMS:
        switch (rx_step)
        {
        case 0:
            can0Enabled = (c & 0xF);
            can0ListenOnly = (c >> 4);
            break;
        case 1:
            can0Baud = c;
            break;
        case 2:
            can0Baud |= c << 8;
            break;
        case 3:
            can0Baud |= c << 16;
            break;
        case 4:
            can0Baud |= c << 24;
            break;
        case 5:
            can1Enabled = (c & 0xF);
            can1ListenOnly = (c >> 4);
            deviceSingleWireMode = (c >> 6);
            break;
        case 6:
            can1Baud = c;
            break;
        case 7:
            can1Baud |= c << 8;
            break;
        case 8:
            can1Baud |= c << 16;
            break;
        case 9:
            can1Baud |= c << 24;
            rx_state = IDLE;
            qDebug() << "Baud 0 = " << can0Baud;
            qDebug() << "Baud 1 = " << can1Baud;
            mBusData[0].mBus.setSpeed(can0Baud);
            mBusData[0].mBus.setActive(can0Enabled);
            mBusData[0].mConfigured = true;
            if (mBusData.count() > 1)
            {
                mBusData[1].mBus.setSpeed(can1Baud);
                mBusData[1].mBus.setActive(can1Enabled);
                mBusData[1].mConfigured = true;
            }

            can0Baud |= 0x80000000;
            if (can0Enabled) can0Baud |= 0x40000000;
            if (can0ListenOnly) can0Baud |= 0x20000000;

            can1Baud |= 0x80000000;
            if (can1Enabled) can1Baud |= 0x40000000;
            if (can1ListenOnly) can1Baud |= 0x20000000;
            if (deviceSingleWireMode > 0) can1Baud |= 0x10000000;

            setStatus(CANCon::CONNECTED);
            stats.conStatus = getStatus();
            stats.numHardwareBuses = mNumBuses;
            emit status(stats);

            // int can0Status = 0x78; //updating everything we can update
            // int can1Status = 0x78;
            // if (can0Enabled) can0Status +=1;
            // if (can0ListenOnly) can0Status += 4;
            // if (can1Enabled) can1Status += 1;
            // if (deviceSingleWireMode > 0) can1Status += 2;
            // if (can1ListenOnly) can1Status += 4;
            //emit busStatus(busBase, can0Baud & 0xFFFFF, can0Status);
            //emit busStatus(busBase + 1, can1Baud & 0xFFFFF, can1Status);
            break;
        }
        rx_step++;
        break;
    case GET_DEVICE_INFO:
        switch (rx_step)
        {
        case 0:
            deviceBuildNum = c;
            break;
        case 1:
            deviceBuildNum |= c << 8;
            break;
        case 2:
            break; //don't care about eeprom version
        case 3:
            break; //don't care about file type
        case 4:
            break; //don't care about whether it auto logs or not
        case 5:
            deviceSingleWireMode = c;
            rx_state = IDLE;
            qDebug() << "build num: " << deviceBuildNum;
            qDebug() << "single wire can: " << deviceSingleWireMode;
            emit deviceInfo(deviceBuildNum, deviceSingleWireMode);
            break;
        }
        rx_step++;
        break;
    case SET_DIG_OUTPUTS:
        rx_state = IDLE;
        break;
    case SETUP_CANBUS:
        rx_state = IDLE;
        break;
    case SET_SINGLEWIRE_MODE:
        rx_state = IDLE;
        break;
    case GET_NUM_BUSES:
        oldBuses = mNumBuses;
        mNumBuses = c;
        rx_state = IDLE;
        qDebug() << "Get number of buses = " << mNumBuses;
        stats.conStatus = getStatus();
        stats.numHardwareBuses = mNumBuses;
        mBusData.resize(mNumBuses);
        if (mNumBuses > oldBuses)
        {
            for (int i = oldBuses; i < mNumBuses; i++)
            {
                mBusData[i].mConfigured = true;
                mBusData[i].mBus = mBusData[0].mBus;
            }
        }

        output.append((unsigned char)0xF1); //start a new command
        output.append((unsigned char)13); //get extended buses
        sendToSerial(output);

        emit status(stats);
        break;
    case GET_FD_SETTINGS:
        //GET_FD (22) reply: number of buses, then per bus: flags (bit 0 = bus can do CAN FD,
        //bit 1 = FD mode on), data rate[4] LSB first
        if (rx_step == 0)
        {
            fdReplyBuses = c;
            if (fdReplyBuses == 0 || fdReplyBuses > 16) //nothing to read, or not a valid reply
            {
                rx_state = IDLE;
                break;
            }
        }
        else
        {
            const int busIdx = (rx_step - 1) / 5;
            switch ((rx_step - 1) % 5)
            {
            case 0:
                fdReplyFlags = c;
                break;
            case 1:
                fdReplyRate = c;
                break;
            case 2:
                fdReplyRate |= (quint32)c << 8;
                break;
            case 3:
                fdReplyRate |= (quint32)c << 16;
                break;
            case 4:
                fdReplyRate |= (quint32)c << 24;
                qDebug() << "Bus" << busIdx << "FD capable" << (fdReplyFlags & 1) << "FD on" << ((fdReplyFlags >> 1) & 1)
                         << "data rate" << fdReplyRate;
                if (busIdx < mBusData.count())
                {
                    mBusData[busIdx].mBus.setCanFDCapable(fdReplyFlags & 0x01);
                    mBusData[busIdx].mBus.setCanFD((fdReplyFlags & 0x03) == 0x03);
                    if (fdReplyRate > 0) mBusData[busIdx].mBus.setDataRate(fdReplyRate);
                }
                if (busIdx == fdReplyBuses - 1)
                {
                    rx_state = IDLE;
                    deviceHasFDSetup = true;
                    stats.conStatus = getStatus();
                    stats.numHardwareBuses = mNumBuses;
                    emit status(stats);
                }
                break;
            }
        }
        rx_step++;
        break;
    case GET_EXT_BUSES:
        switch (rx_step)
        {
        case 0:
            swcanEnabled = (c & 0xF);
            swcanListenOnly = (c >> 4);
            break;
        case 1:
            swcanBaud = c;
            break;
        case 2:
            swcanBaud |= c << 8;
            break;
        case 3:
            swcanBaud |= c << 16;
            break;
        case 4:
            swcanBaud |= c << 24;
            break;
        case 5:
            lin1Enabled = (c & 0xF);
            break;
        case 6:
            lin1Baud = c;
            break;
        case 7:
            lin1Baud |= c << 8;
            break;
        case 8:
            lin1Baud |= c << 16;
            break;
        case 9:
            lin1Baud |= c << 24;
            break;
        case 10:
            lin2Enabled = (c & 0xF);
            break;
        case 11:
            lin2Baud = c;
            break;
        case 12:
            lin2Baud |= c << 8;
            break;
        case 13:
            lin2Baud |= c << 16;
            break;
        case 14:
            lin2Baud |= c << 24;
            rx_state = IDLE;
            qDebug() << "SWCAN Baud = " << swcanBaud;
            qDebug() << "LIN1 Baud = " << lin1Baud;
            qDebug() << "LIN2 Baud = " << lin2Baud;
            if (getNumBuses() > 2)
            {
                mBusData[2].mBus.setSpeed(swcanBaud);
                mBusData[2].mBus.setActive(swcanEnabled);
            }

            setStatus(CANCon::CONNECTED);
            stats.conStatus = getStatus();
            stats.numHardwareBuses = mNumBuses;
            emit status(stats);
            break;
        }
        rx_step++;
        break;
    }
}

/*
  Frames this computer sends are stamped with the time since the time basis (CANConManager::getElapsedUs()), and
  received frames have to be on the same clock. The device stamps them with its own 32-bit microsecond counter, which
  wraps every 71.6 minutes and on some devices jumps; deviceClock turns it into host time. Host time here is the time
  basis plus the time since it, which carries on across Reset Timestamps (both move on together).
*/
qint64 GVRetSerial::hostTimeUs() const
{
    CANConManager *manager = CANConManager::getInstance();
    return qint64(manager->getTimeBasis()) + qint64(manager->getElapsedUs());
}

qint64 GVRetSerial::frameTimeUs(quint32 deviceUs)
{
    const qint64 basisUs = qint64(CANConManager::getInstance()->getTimeBasis());
    return deviceClock.stamp(deviceUs, hostTimeUs()) - basisUs;
}

void GVRetSerial::handleTick()
{
    //qDebug() << "Tick!";

    if( CANCon::CONNECTED == getStatus() )
    {
        if (doValidation) validationCounter--;
        //qDebug() << validationCounter;
        if (validationCounter == 0 && doValidation)
        {
            if (serial == nullptr && tcpClient == nullptr) return;
            if ( (serial && serial->isOpen()) || (tcpClient && tcpClient->isOpen()) || (udpClient && udpClient->isOpen())) //if it's still false we have a problem...
            {
                sendDebug("Comm validation failed.");

                setStatus(CANCon::NOT_CONNECTED);
                //emit status(getStatus());

                disconnectDevice(); //start by stopping everything.
                //Then wait 500ms and restart the connection automatically
                //QTimer::singleShot(500, this, &GVRetSerial::connectDevice);
                return;
            }
        }
        else if (doValidation)
        {
            //qDebug()  << "Comm connection validated";
        }
    }
    if (doValidation && serial && serial->isOpen()) sendCommValidation();
    if (doValidation && tcpClient && tcpClient->isOpen()) sendCommValidation();
    if (doValidation && udpClient && udpClient->isOpen()) sendCommValidation();
}


void GVRetSerial::sendCommValidation()
{
    QByteArray output;

    output.append((unsigned char)0xF1); //another command to the GVRET
    output.append((unsigned char)0x09); //request a reply to get validation

    sendToSerial(output);
}



