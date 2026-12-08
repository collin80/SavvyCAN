#include "kvasercanlib.h"

#include "canconmanager.h"

#include <QDateTime>
#include <QDebug>
#include <QLibrary>
#include <QMap>
#include <QRecursiveMutex>
#include <QSettings>
#include <algorithm>
#include <cstdint>

/***********************************/
/****    the CANlib library     ****/
/***********************************/

// The parts of Kvaser's canlib.h / canstat.h this class uses. They are written out here rather than
// included so that SavvyCAN builds without the Kvaser SDK; the values are part of CANlib's stable ABI.
namespace {

#if defined(Q_OS_WIN) && !defined(Q_OS_WIN64)
#define KV_CALL __stdcall
#else
#define KV_CALL
#endif

const int canOK = 0;
const int canERR_NOMSG = -2;

const unsigned int canMSG_RTR = 0x0001;
const unsigned int canMSG_EXT = 0x0004;
const unsigned int canMSG_ERROR_FRAME = 0x0020;
const unsigned int canMSG_TXACK = 0x0040;
const unsigned int canFDMSG_FDF = 0x010000;
const unsigned int canFDMSG_BRS = 0x020000;
const unsigned int canFDMSG_ESI = 0x040000;

const int canOPEN_ACCEPT_VIRTUAL = 0x0020;
const int canOPEN_CAN_FD = 0x0400;

const unsigned int canDRIVER_SILENT = 1;
const unsigned int canDRIVER_NORMAL = 4;

const unsigned int canIOCTL_SET_TIMER_SCALE = 6;
const unsigned int canIOCTL_SET_BUSON_TIME_AUTO_RESET = 30;

const int canCHANNELDATA_CHANNEL_CAP = 1;
const int canCHANNELDATA_CARD_NUMBER = 5;
const int canCHANNELDATA_CHAN_NO_ON_CARD = 6;
const int canCHANNELDATA_CARD_SERIAL_NO = 7;
const int canCHANNELDATA_DEVDESCR_ASCII = 26;

const quint32 canCHANNEL_CAP_VIRTUAL = 0x00010000;
const quint32 canCHANNEL_CAP_CAN_FD = 0x00080000;
const quint32 canCHANNEL_CAP_SILENT_MODE = 0x00200000;

const long canBITRATE_1M = -1;
const long canBITRATE_500K = -2;
const long canBITRATE_250K = -3;
const long canBITRATE_125K = -4;
const long canBITRATE_100K = -5;
const long canBITRATE_62K = -6;
const long canBITRATE_50K = -7;
const long canBITRATE_83K = -8;
const long canBITRATE_10K = -9;
const long canFD_BITRATE_500K_80P = -1000;
const long canFD_BITRATE_1M_80P = -1001;
const long canFD_BITRATE_2M_80P = -1002;
const long canFD_BITRATE_4M_80P = -1003;
const long canFD_BITRATE_8M_60P = -1004;

struct Canlib {
    typedef void (KV_CALL *InitializeLibrary)(void);
    typedef int (KV_CALL *GetNumberOfChannels)(int *);
    typedef int (KV_CALL *EnumHardwareEx)(int *);
    typedef int (KV_CALL *GetChannelData)(int, int, void *, size_t);
    typedef int (KV_CALL *OpenChannel)(int, int);
    typedef int (KV_CALL *Close)(int);
    typedef int (KV_CALL *SetBusParams)(int, long, unsigned int, unsigned int, unsigned int, unsigned int, unsigned int);
    typedef int (KV_CALL *SetBusParamsFd)(int, long, unsigned int, unsigned int, unsigned int);
    typedef int (KV_CALL *SetBusOutputControl)(int, unsigned int);
    typedef int (KV_CALL *BusOn)(int);
    typedef int (KV_CALL *BusOff)(int);
    typedef int (KV_CALL *Read)(int, long *, void *, unsigned int *, unsigned int *, unsigned long *);
    typedef int (KV_CALL *Write)(int, long, void *, unsigned int, unsigned int);
    typedef int (KV_CALL *IoCtl)(int, unsigned int, void *, unsigned int);
    typedef int (KV_CALL *ReadTimer64)(int, int64_t *);

    InitializeLibrary initializeLibrary = nullptr;
    GetNumberOfChannels getNumberOfChannels = nullptr;
    EnumHardwareEx enumHardwareEx = nullptr;   // optional (newer CANlib): look again for hardware
    GetChannelData getChannelData = nullptr;
    OpenChannel openChannel = nullptr;
    Close close = nullptr;
    SetBusParams setBusParams = nullptr;
    SetBusParamsFd setBusParamsFd = nullptr;   // optional: without it there is no CAN FD
    SetBusOutputControl setBusOutputControl = nullptr;
    BusOn busOn = nullptr;
    BusOff busOff = nullptr;
    Read read = nullptr;
    Write write = nullptr;
    IoCtl ioCtl = nullptr;
    ReadTimer64 readTimer64 = nullptr;         // optional: without it frames are stamped on arrival

    bool tried = false;
    bool ok = false;
    int openHandles = 0;   // channels open in all connections; CANlib can't re-enumerate while > 0
    QLibrary lib;
};

Canlib gLib;
QRecursiveMutex gLibMutex; // guards loading, enumeration and opening / closing channels

// Call with gLibMutex held.
bool loadCanlib()
{
    if (gLib.tried) return gLib.ok;
    gLib.tried = true;

#ifdef Q_OS_WIN
    gLib.lib.setFileName(QStringLiteral("canlib32")); // this name on 64 bit Windows too
#else
    gLib.lib.setFileNameAndVersion(QStringLiteral("canlib"), 1);
#endif
    if (!gLib.lib.load()) {
        qDebug() << "Kvaser CANlib not found:" << gLib.lib.errorString();
        return false;
    }

    bool all = true;
    auto need = [&all](const char *name) {
        QFunctionPointer p = gLib.lib.resolve(name);
        if (!p) { all = false; qWarning() << "Kvaser CANlib has no" << name; }
        return p;
    };
    gLib.initializeLibrary = reinterpret_cast<Canlib::InitializeLibrary>(need("canInitializeLibrary"));
    gLib.getNumberOfChannels = reinterpret_cast<Canlib::GetNumberOfChannels>(need("canGetNumberOfChannels"));
    gLib.getChannelData = reinterpret_cast<Canlib::GetChannelData>(need("canGetChannelData"));
    gLib.openChannel = reinterpret_cast<Canlib::OpenChannel>(need("canOpenChannel"));
    gLib.close = reinterpret_cast<Canlib::Close>(need("canClose"));
    gLib.setBusParams = reinterpret_cast<Canlib::SetBusParams>(need("canSetBusParams"));
    gLib.setBusOutputControl = reinterpret_cast<Canlib::SetBusOutputControl>(need("canSetBusOutputControl"));
    gLib.busOn = reinterpret_cast<Canlib::BusOn>(need("canBusOn"));
    gLib.busOff = reinterpret_cast<Canlib::BusOff>(need("canBusOff"));
    gLib.read = reinterpret_cast<Canlib::Read>(need("canRead"));
    gLib.write = reinterpret_cast<Canlib::Write>(need("canWrite"));
    gLib.ioCtl = reinterpret_cast<Canlib::IoCtl>(need("canIoCtl"));
    gLib.enumHardwareEx = reinterpret_cast<Canlib::EnumHardwareEx>(gLib.lib.resolve("canEnumHardwareEx"));
    gLib.setBusParamsFd = reinterpret_cast<Canlib::SetBusParamsFd>(gLib.lib.resolve("canSetBusParamsFd"));
    gLib.readTimer64 = reinterpret_cast<Canlib::ReadTimer64>(gLib.lib.resolve("kvReadTimer64"));
    if (!all) return false;

    gLib.initializeLibrary();
    gLib.ok = true;
    return true;
}

QString busKey(const QString &port, int busIdx, const char *name)
{
    return QStringLiteral("Kvaser/%1/bus%2/%3").arg(port).arg(busIdx).arg(QLatin1String(name));
}

// How many buses a connection to this device has: what is plugged in now, else what it had last time.
int busCountFor(const QString &port)
{
    const QList<KvaserCanlib::DeviceInfo> devs = KvaserCanlib::availableDevices();
    for (const KvaserCanlib::DeviceInfo &d : devs)
        if (d.port == port && !d.channels.isEmpty()) return d.channels.size();
    QSettings settings;
    return qBound(1, settings.value(QStringLiteral("Kvaser/%1/numBuses").arg(port), 1).toInt(), 64);
}

} // namespace


/***********************************/
/****    static functions       ****/
/***********************************/

bool KvaserCanlib::isAvailable()
{
    QMutexLocker locker(&gLibMutex);
    return loadCanlib();
}

QList<KvaserCanlib::DeviceInfo> KvaserCanlib::availableDevices()
{
    QList<DeviceInfo> out;
    QMutexLocker locker(&gLibMutex);
    if (!loadCanlib()) return out;

    int count = 0;
    int st = -1;
    if (gLib.enumHardwareEx && gLib.openHandles == 0) st = gLib.enumHardwareEx(&count);
    if (st != canOK) st = gLib.getNumberOfChannels(&count);
    if (st != canOK) return out;

    QMap<int, int> orderOnCard; // CANlib channel -> channel number on its device
    for (int ch = 0; ch < count; ch++) {
        quint32 cap = 0;
        if (gLib.getChannelData(ch, canCHANNELDATA_CHANNEL_CAP, &cap, sizeof(cap)) != canOK) continue;
        quint64 serial = 0;
        gLib.getChannelData(ch, canCHANNELDATA_CARD_SERIAL_NO, &serial, sizeof(serial));
        quint32 cardNumber = 0;
        gLib.getChannelData(ch, canCHANNELDATA_CARD_NUMBER, &cardNumber, sizeof(cardNumber));
        quint32 onCard = 0;
        gLib.getChannelData(ch, canCHANNELDATA_CHAN_NO_ON_CARD, &onCard, sizeof(onCard));
        char descr[128] = {0};
        gLib.getChannelData(ch, canCHANNELDATA_DEVDESCR_ASCII, descr, sizeof(descr) - 1);
        const QString description = QString::fromLatin1(descr).trimmed();

        const bool isVirtual = cap & canCHANNEL_CAP_VIRTUAL;
        QString port;
        if (isVirtual) port = QStringLiteral("virtual");
        else if (serial != 0) port = QString::number(serial);
        else port = QStringLiteral("card%1").arg(cardNumber); // a device that reports no serial number

        DeviceInfo *dev = nullptr;
        for (DeviceInfo &d : out)
            if (d.port == port) { dev = &d; break; }
        if (!dev) {
            DeviceInfo d;
            d.port = port;
            d.description = description.isEmpty() ? QStringLiteral("Kvaser device") : description;
            d.isVirtual = isVirtual;
            d.canFd = true;       // cleared below by any channel that can't
            d.listenOnly = true;
            out.append(d);
            dev = &out.last();
        }
        dev->channels.append(ch);
        orderOnCard.insert(ch, int(onCard));
        if (!(cap & canCHANNEL_CAP_CAN_FD) || !gLib.setBusParamsFd) dev->canFd = false;
        if (!(cap & canCHANNEL_CAP_SILENT_MODE)) dev->listenOnly = false;
    }

    for (DeviceInfo &d : out)
        std::stable_sort(d.channels.begin(), d.channels.end(), [&orderOnCard](int a, int b) {
            return orderOnCard.value(a) < orderOnCard.value(b);
        });
    return out;
}

QList<KvaserCanlib::BusParams> KvaserCanlib::classicParams(int speed)
{
    QList<BusParams> out;
    auto add = [&out](long freq, unsigned int tseg1, unsigned int tseg2) {
        BusParams p; p.freq = freq; p.tseg1 = tseg1; p.tseg2 = tseg2; p.sjw = tseg1 || tseg2 ? 1 : 0;
        out.append(p);
    };
    switch (speed) {
    case 1000000: add(canBITRATE_1M, 0, 0); break;
    case 500000:  add(canBITRATE_500K, 0, 0); break;
    case 250000:  add(canBITRATE_250K, 0, 0); break;
    case 125000:  add(canBITRATE_125K, 0, 0); break;
    case 100000:  add(canBITRATE_100K, 0, 0); break;
    case 83333:   add(canBITRATE_83K, 0, 0); break;
    case 62500:   add(canBITRATE_62K, 0, 0); break;
    case 50000:   add(canBITRATE_50K, 0, 0); break;
    case 10000:   add(canBITRATE_10K, 0, 0); break;
    default: break;
    }
    if (speed <= 0) return out;
    // Any other speed (and a fallback for the ones above): CANlib works out the prescaler and refuses
    // a bit time its clock can't make, so offer a few. 16 quanta first, sample point 87.5 % then 75 %.
    add(speed, 13, 2);
    add(speed, 11, 4);
    add(speed, 16, 3);
    add(speed, 6, 1);
    add(speed, 5, 2);
    add(speed, 8, 1);
    return out;
}

QList<KvaserCanlib::BusParams> KvaserCanlib::fdParams(int speed)
{
    QList<BusParams> out;
    auto add = [&out](long freq, unsigned int quanta) {
        BusParams p; p.freq = freq;
        if (quanta) { // sample point 80 %
            p.tseg2 = qMax(1u, (quanta + 2) / 5);
            p.tseg1 = quanta - 1 - p.tseg2;
            p.sjw = p.tseg2;
        }
        out.append(p);
    };
    switch (speed) {
    case 500000:  add(canFD_BITRATE_500K_80P, 0); break;
    case 1000000: add(canFD_BITRATE_1M_80P, 0); break;
    case 2000000: add(canFD_BITRATE_2M_80P, 0); break;
    case 4000000: add(canFD_BITRATE_4M_80P, 0); break;
    case 8000000: add(canFD_BITRATE_8M_60P, 0); break;
    default: break;
    }
    if (speed <= 0) return out;
    for (unsigned int quanta : {80u, 40u, 20u, 16u, 10u, 8u, 5u}) add(speed, quanta);
    return out;
}


/***********************************/
/****    class definition       ****/
/***********************************/

KvaserCanlib::KvaserCanlib(QString portName, int busSpeed, bool canFd, int dataRate, bool listenOnly, bool active) :
    CANConnection(portName, "CANlib", CANCon::KVASER, 0, busSpeed, canFd, dataRate,
                  busCountFor(portName), 8000, true, listenOnly, active)
{
    // Runs in the caller's thread: only data is set up here, CANlib channels are opened in piStarted().
    mHandles.fill(-1, mNumBuses);
    mBusIsFd.fill(false, mNumBuses);

    DeviceInfo dev;
    if (findDevice(dev)) {
        mDeviceFd = dev.canFd;
        mDeviceListenOnly = dev.listenOnly;
        mDeviceKnown = true;
    }
    // Bus 0 has the settings the connection was created with. The other buses have their own, saved
    // per device; one never set up stays off the bus until the user enables it, so that connecting
    // to a multi channel interface doesn't start every channel at a speed chosen for the first.
    for (int i = 0; i < mNumBuses; i++) {
        if (i > 0) loadBusSettings(i, true);
        mBusData[i].mBus.setCanFDCapable(mDeviceFd);
        mBusData[i].mBus.setListenOnlyUnavailable(mDeviceKnown && !mDeviceListenOnly);
        mBusData[i].mConfigured = true;
    }
}

KvaserCanlib::~KvaserCanlib()
{
    stop();
}

void KvaserCanlib::piStarted()
{
    if (!mReadTimer) {
        mReadTimer = new QTimer(this);
        mReadTimer->setTimerType(Qt::PreciseTimer);
        mReadTimer->setInterval(1);
        connect(mReadTimer, &QTimer::timeout, this, &KvaserCanlib::readFrames);
    }
    if (!mRetryTimer) {
        mRetryTimer = new QTimer(this);
        mRetryTimer->setInterval(2000);
        connect(mRetryTimer, &QTimer::timeout, this, &KvaserCanlib::tryConnect);
    }
    tryConnect();
}

void KvaserCanlib::piStop()
{
    if (mReadTimer) mReadTimer->stop();
    if (mRetryTimer) mRetryTimer->stop();
    closeAll();
    setStatus(CANCon::NOT_CONNECTED);
}

bool KvaserCanlib::piGetBusSettings(int pBusIdx, CANBus& pBus)
{
    return getBusConfig(pBusIdx, pBus);
}

void KvaserCanlib::piSetBusSettings(int pBusIdx, CANBus bus)
{
    if (pBusIdx < 0 || pBusIdx >= mNumBuses) return;

    bus.setCanFDCapable(mDeviceFd);
    bus.setListenOnlyUnavailable(mDeviceKnown && !mDeviceListenOnly);
    setBusConfig(pBusIdx, bus);
    saveBusSettings(pBusIdx);

    if (getStatus() != CANCon::CONNECTED) return; // applied when the device is found
    closeBus(pBusIdx);
    if (bus.isActive() && bus.getSpeed() > 0) openBus(pBusIdx);
}

void KvaserCanlib::piSuspend(bool pSuspend)
{
    setCapSuspended(pSuspend);
    if (isCapSuspended()) getQueue().flush();
}

bool KvaserCanlib::piSendFrame(const CommFrame& pFrame)
{
    const int busIdx = pFrame.getBus();
    if (busIdx < 0 || busIdx >= mHandles.size() || mHandles[busIdx] < 0) return false;

    QByteArray data = pFrame.payload();
    unsigned int flags = pFrame.hasExtendedFrameFormat() ? canMSG_EXT : 0x0002 /* canMSG_STD */;
    if (pFrame.frameType() == CommFrame::RemoteRequestFrame) {
        flags |= canMSG_RTR;
        if (data.size() > 8) data.truncate(8);
    } else if (pFrame.hasFlexibleDataRateFormat()) {
        if (!mBusIsFd[busIdx]) return false; // a CAN FD frame can't go out on a bus running classic CAN
        flags |= canFDMSG_FDF;
        if (pFrame.hasBitrateSwitch()) flags |= canFDMSG_BRS;
        if (data.size() > 64) return false;
    } else if (data.size() > 8) {
        return false;
    }

    return gLib.write(mHandles[busIdx], long(pFrame.frameId()), data.data(),
                      static_cast<unsigned int>(data.size()), flags) == canOK;
}


/***********************************/
/****    private methods        ****/
/***********************************/

void KvaserCanlib::warn(const QString &msg)
{
    qWarning().noquote() << "Kvaser" << getPort() << ":" << msg;
    emit debugOutput(QStringLiteral("Kvaser: ") + msg);
}

void KvaserCanlib::sendStatus()
{
    CANConStatus stats;
    stats.conStatus = getStatus();
    stats.numHardwareBuses = mNumBuses;
    emit status(stats);
}

bool KvaserCanlib::findDevice(DeviceInfo &dev)
{
    const QList<DeviceInfo> devs = availableDevices();
    for (const DeviceInfo &d : devs) {
        if (d.port == getPort() && !d.channels.isEmpty()) { dev = d; return true; }
    }
    return false;
}

void KvaserCanlib::loadBusSettings(int busIdx, bool isNew)
{
    QSettings settings;
    const QString port = getPort();
    CANBus &bus = mBusData[busIdx].mBus;
    if (!settings.contains(busKey(port, busIdx, "speed"))) {
        if (isNew) {
            bus = mBusData[0].mBus;   // a sensible starting point for when the user turns it on
            bus.setActive(false);
        }
        return;
    }
    bus.setSpeed(settings.value(busKey(port, busIdx, "speed"), 500000).toInt());
    bus.setActive(settings.value(busKey(port, busIdx, "active"), false).toBool());
    bus.setListenOnly(settings.value(busKey(port, busIdx, "listenOnly"), false).toBool());
    bus.setCanFD(settings.value(busKey(port, busIdx, "canFd"), false).toBool());
    bus.setDataRate(settings.value(busKey(port, busIdx, "dataRate"), 2000000).toInt());
}

void KvaserCanlib::saveBusSettings(int busIdx)
{
    QSettings settings;
    const QString port = getPort();
    const CANBus &bus = mBusData[busIdx].mBus;
    settings.setValue(busKey(port, busIdx, "speed"), bus.getSpeed());
    settings.setValue(busKey(port, busIdx, "active"), bus.isActive());
    settings.setValue(busKey(port, busIdx, "listenOnly"), bus.isListenOnly());
    settings.setValue(busKey(port, busIdx, "canFd"), bus.isCanFD());
    settings.setValue(busKey(port, busIdx, "dataRate"), bus.getDataRate());
}

// Find the device and put its enabled buses on the bus. Called when the connection starts and then
// every two seconds for as long as the device isn't there.
void KvaserCanlib::tryConnect()
{
    if (getStatus() == CANCon::CONNECTED) return;

    QMutexLocker locker(&gLibMutex); // the channel numbers found must still be right when opened
    DeviceInfo dev;
    if (!findDevice(dev)) {
        if (mRetryTimer && !mRetryTimer->isActive()) mRetryTimer->start();
        return;
    }
    if (mRetryTimer) mRetryTimer->stop();

    mChannels = dev.channels;
    mDeviceFd = dev.canFd;
    mDeviceListenOnly = dev.listenOnly;
    mDeviceKnown = true;

    const int oldBuses = mNumBuses;
    if (mChannels.size() != oldBuses) { // not the channel count remembered from last time
        mNumBuses = mChannels.size();
        mBusData.resize(mNumBuses);
        mHandles.resize(mNumBuses);
        mBusIsFd.resize(mNumBuses);
        for (int i = oldBuses; i < mNumBuses; i++) {
            mHandles[i] = -1;
            mBusIsFd[i] = false;
            loadBusSettings(i, true);
            mBusData[i].mConfigured = true;
        }
    }
    QSettings settings;
    settings.setValue(QStringLiteral("Kvaser/%1/numBuses").arg(getPort()), mNumBuses);

    for (int i = 0; i < mNumBuses; i++) {
        CANBus &bus = mBusData[i].mBus;
        bus.setCanFDCapable(mDeviceFd);
        bus.setListenOnlyUnavailable(!mDeviceListenOnly);
        if (bus.isActive() && bus.getSpeed() > 0) openBus(i);
    }

    setStatus(CANCon::CONNECTED);
    sendStatus();
    if (mReadTimer) mReadTimer->start();
}

bool KvaserCanlib::openBus(int busIdx)
{
    if (busIdx < 0 || busIdx >= mChannels.size()) return false;
    QMutexLocker locker(&gLibMutex);
    if (!loadCanlib()) return false;
    closeBus(busIdx);

    const CANBus bus = mBusData[busIdx].mBus;
    // Never fall back to another mode than the one asked for: an interface that can't listen silently
    // acknowledges frames and sends error frames, which is exactly what listen-only is chosen to avoid.
    if (bus.isListenOnly() && !mDeviceListenOnly) {
        warn(tr("bus %1 not started: this interface has no listen-only mode. Untick Listen Only to use it.").arg(busIdx));
        return false;
    }
    if (bus.isCanFD() && !mDeviceFd) {
        warn(tr("bus %1 not started: this interface can't do CAN FD.").arg(busIdx));
        return false;
    }

    const bool fd = bus.isCanFD();
    const int hnd = gLib.openChannel(mChannels[busIdx], canOPEN_ACCEPT_VIRTUAL | (fd ? canOPEN_CAN_FD : 0));
    if (hnd < 0) {
        warn(tr("bus %1: can't open the channel (CANlib error %2). Is another program using it exclusively?").arg(busIdx).arg(hnd));
        return false;
    }

    int st = -1;
    const QList<BusParams> nominal = fd ? fdParams(bus.getSpeed()) : classicParams(bus.getSpeed());
    for (const BusParams &p : nominal) {
        st = gLib.setBusParams(hnd, p.freq, p.tseg1, p.tseg2, p.sjw, p.freq > 0 ? 1 : 0, 0);
        if (st == canOK) break;
    }
    if (st == canOK && fd) {
        st = -1;
        const QList<BusParams> dataPhase = fdParams(bus.getDataRate());
        for (const BusParams &p : dataPhase) {
            st = gLib.setBusParamsFd(hnd, p.freq, p.tseg1, p.tseg2, p.sjw);
            if (st == canOK) break;
        }
    }
    if (st != canOK) {
        warn(tr("bus %1: the interface refused %2 bit/s%3 (CANlib error %4).").arg(busIdx).arg(bus.getSpeed())
                 .arg(fd ? tr(" with data rate %1").arg(bus.getDataRate()) : QString()).arg(st));
        gLib.close(hnd);
        return false;
    }

    st = gLib.setBusOutputControl(hnd, bus.isListenOnly() ? canDRIVER_SILENT : canDRIVER_NORMAL);
    if (st != canOK && bus.isListenOnly()) {
        warn(tr("bus %1 not started: the interface refused listen-only mode (CANlib error %2).").arg(busIdx).arg(st));
        gLib.close(hnd);
        return false;
    }

    // Time stamps in microseconds, on a clock that doesn't start again at zero when going on bus.
    quint32 scale = 1;
    gLib.ioCtl(hnd, canIOCTL_SET_TIMER_SCALE, &scale, sizeof(scale));
    quint32 autoReset = 0;
    gLib.ioCtl(hnd, canIOCTL_SET_BUSON_TIME_AUTO_RESET, &autoReset, sizeof(autoReset));

    st = gLib.busOn(hnd);
    if (st != canOK) {
        warn(tr("bus %1: can't go on bus (CANlib error %2).").arg(busIdx).arg(st));
        gLib.close(hnd);
        return false;
    }

    mHandles[busIdx] = hnd;
    mBusIsFd[busIdx] = fd;
    gLib.openHandles++;
    return true;
}

void KvaserCanlib::closeBus(int busIdx)
{
    if (busIdx < 0 || busIdx >= mHandles.size() || mHandles[busIdx] < 0) return;
    QMutexLocker locker(&gLibMutex);
    gLib.busOff(mHandles[busIdx]);
    gLib.close(mHandles[busIdx]);
    mHandles[busIdx] = -1;
    mBusIsFd[busIdx] = false;
    if (gLib.openHandles > 0) gLib.openHandles--;
}

void KvaserCanlib::closeAll()
{
    for (int i = 0; i < mHandles.size(); i++) closeBus(i);
}

// A channel stopped answering (the interface was unplugged): let go of it and look for it again.
void KvaserCanlib::deviceLost()
{
    if (mReadTimer) mReadTimer->stop();
    closeAll();
    setStatus(CANCon::NOT_CONNECTED);
    sendStatus();
    if (mRetryTimer) mRetryTimer->start();
}

void KvaserCanlib::readFrames()
{
    if (getStatus() != CANCon::CONNECTED) return;

    const int maxPerBus = 2000; // per pass, so that one flooded bus can't starve the others
    QVector<CommFrame> frames;

    for (int busIdx = 0; busIdx < mHandles.size(); busIdx++) {
        const int hnd = mHandles[busIdx];
        if (hnd < 0) continue;

        // A frame's time is where "now" is on SavvyCAN's clock less the frame's age on the interface's
        // clock, so several buses (and several interfaces) line up without their clocks having to.
        bool haveNow = false;
        int64_t deviceNow = 0;
        qint64 savvyNow = 0;

        for (int n = 0; n < maxPerBus; n++) {
            long id = 0;
            unsigned char data[64];
            unsigned int dlc = 0;
            unsigned int flags = 0;
            unsigned long time = 0;
            const int st = gLib.read(hnd, &id, data, &dlc, &flags, &time);
            if (st == canERR_NOMSG) break;
            if (st != canOK) {
                warn(tr("bus %1: reading failed (CANlib error %2), the interface is gone.").arg(busIdx).arg(st));
                deviceLost();
                return;
            }
            if (flags & canMSG_TXACK) continue;   // our own frame; SavvyCAN lists what it sends itself
            if (isCapSuspended()) continue;

            if (!haveNow) {
                haveNow = true;
                savvyNow = useSystemTime ? QDateTime::currentMSecsSinceEpoch() * 1000
                                         : qint64(CANConManager::getInstance()->getElapsedUs());
                if (!gLib.readTimer64 || gLib.readTimer64(hnd, &deviceNow) != canOK) deviceNow = -1;
            }
            qint64 age = 0;
            if (deviceNow >= 0) {
                // canRead gives the low 32 bits of the clock on Windows (unsigned long), all of it elsewhere
                if (sizeof(unsigned long) == 4) age = qint64(quint32(quint32(deviceNow) - quint32(time)));
                else age = deviceNow - qint64(time);
                if (age < 0 || age > 10000000) age = 0; // not believable: stamp on arrival
            }

            const bool isError = flags & canMSG_ERROR_FRAME;
            const bool isFd = flags & canFDMSG_FDF;
            const bool isRemote = flags & canMSG_RTR;
            int len = int(dlc);
            if (isError) len = 0;
            else if (isFd) len = qMin(len, 64);
            else len = qMin(len, 8);

            CommFrame frame;
            frame.setBus(quint8(busIdx));
            frame.setReceived(true);
            frame.setExtendedFrameFormat(flags & canMSG_EXT);
            if (isError) {
                frame.setFrameType(CommFrame::ErrorFrame);
                frame.setFrameId(0x20000000u); // as the QtSerialBus connection shows error frames
                frame.setError(CommFrame::FrameErrors(CommFrame::BusError));
            } else if (isRemote) {
                frame.setFrameType(CommFrame::RemoteRequestFrame);
                frame.setFrameId(quint32(id));
                frame.setPayload(QByteArray(len, 0)); // no data: the size carries the DLC
            } else {
                frame.setFrameType(CommFrame::CANDataFrame);
                frame.setFrameId(quint32(id));
                frame.setPayload(QByteArray(reinterpret_cast<const char *>(data), len));
                if (isFd) {
                    frame.setFlexibleDataRateFormat(true);
                    frame.setBitrateSwitch(flags & canFDMSG_BRS);
                    frame.setErrorStateIndicator(flags & canFDMSG_ESI);
                }
            }
            frame.setTimeStamp(CommFrame::TimeStamp(0, qMax<qint64>(0, savvyNow - age)));
            frames.append(frame);
        }
    }

    if (frames.isEmpty()) return;
    // the buses were emptied one after the other: put what they gave in the order it happened
    std::stable_sort(frames.begin(), frames.end());

    for (CommFrame &frame : frames) {
        CommFrame *frame_p = getQueue().get();
        if (!frame_p) { qDebug() << "Kvaser: receive queue full, frame dropped"; continue; }
        *frame_p = frame;
        checkTargettedFrame(*frame_p);
        getQueue().queue();
    }
}
