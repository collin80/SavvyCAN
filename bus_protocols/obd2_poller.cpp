#include "obd2_poller.h"

#include <QDebug>
#include <algorithm>

namespace
{
    const quint32 FUNCTIONAL_11BIT = 0x7DF;
    const quint32 REPLY_BASE_11BIT = 0x7E8;
    const quint32 REPLY_MASK_11BIT = 0x7F8;
    const quint32 FUNCTIONAL_29BIT = 0x18DB33F1;
    const quint32 PHYSICAL_29BIT = 0x18DA00F1;  //target address in bits 8-15
    const quint32 REPLY_BASE_29BIT = 0x18DAF100; //source address in bits 0-7
    const quint32 REPLY_MASK_29BIT = 0x1FFFFF00;

    const quint8 NEGATIVE_REPLY = 0x7F;
    const quint8 NRC_SERVICE_NOT_SUPPORTED = 0x11;
    const quint8 NRC_SUB_FUNCTION_NOT_SUPPORTED = 0x12;
    const quint8 NRC_REQUEST_OUT_OF_RANGE = 0x31;
    const quint8 NRC_RESPONSE_PENDING = 0x78;

    const int SERVICE_INTERVAL_MS = 2;
}

Obd2Poller::Obd2Poller(ISOTP_HANDLER *isotp, Clock clock, QObject *parent)
    : QObject(parent), isotp(isotp), clock(clock)
{
    qRegisterMetaType<Obd2Poller::State>();
    qRegisterMetaType<QList<OBD2::Value>>();
    elapsed.start();
    if (!this->clock) this->clock = [this]() { return elapsed.elapsed(); };

    timer.setParent(this); //so it moves to the poller's thread with it
    timer.setTimerType(Qt::PreciseTimer);
    timer.setInterval(SERVICE_INTERVAL_MS);
    connect(&timer, &QTimer::timeout, this, &Obd2Poller::service);

    isotpConnection = connect(isotp, &ISOTP_HANDLER::newISOMessage, this, &Obd2Poller::gotISOTPMessage);
    configureHandler();
}

Obd2Poller::~Obd2Poller()
{
    disconnect(isotpConnection);
    if (frameFilterHook)
        for (const Filter &f : registeredFilters) frameFilterHook(f.bus, f.id, f.mask, false);
}

void Obd2Poller::setFrameFilterHook(FrameFilterHook hook)
{
    if (frameFilterHook)
        for (const Filter &f : registeredFilters) frameFilterHook(f.bus, f.id, f.mask, false);
    registeredFilters.clear();
    frameFilterHook = hook;
    refreshFrameFilter();
}

//The replies the poller listens for: the OBD-II reply IDs, then each UDS ECU's reply ID
QList<Obd2Poller::Filter> Obd2Poller::replyFilters() const
{
    QList<Filter> list;
    if (addressMode == Addressing::Standard11Bit) list.append({busNum, REPLY_BASE_11BIT, REPLY_MASK_11BIT});
    else list.append({busNum, REPLY_BASE_29BIT, REPLY_MASK_29BIT});
    for (const UdsEcu &ecu : udsList)
        list.append({busNum, ecu.replyId, ecu.replyId > 0x7FF ? 0x1FFFFFFFu : 0x7FFu});
    return list;
}

//Registered again on every discovery, start and request too, since a connection opened after the poller was made
//wouldn't have it
void Obd2Poller::refreshFrameFilter()
{
    if (!frameFilterHook) return;
    for (const Filter &f : registeredFilters) frameFilterHook(f.bus, f.id, f.mask, false);
    registeredFilters = replyFilters();
    for (const Filter &f : registeredFilters) frameFilterHook(f.bus, f.id, f.mask, true);
}

void Obd2Poller::gotTargettedFrame(const CommFrame &frame)
{
    CommFrame global = frame;
    global.setBus(busNum); //the filter is only registered for this bus
    isotp->rapidFrames(QVector<CommFrame>{global});
}

Obd2Poller::State Obd2Poller::state() const
{
    State s;
    s.running = running;
    s.discovering = discovering;
    s.ecus = ecuList;
    s.udsRefused = udsRefused;
    s.stats = statistics;
    return s;
}

void Obd2Poller::publish()
{
    emit stateChanged(state());
}

void Obd2Poller::configureHandler()
{
    isotp->setReception(false);
    isotp->clearAllFilters();
    isotp->setProcessAll(false);
    isotp->setExtendedAddressing(false);
    for (const Filter &f : replyFilters()) isotp->addFilter(f.bus, f.id, f.mask);
    isotp->setFlowCtrl(true); //Mode 09 replies and replies with many DTCs span several frames
    isotp->setReception(true);
    refreshFrameFilter();
}

void Obd2Poller::reset()
{
    queue.clear();
    ecuList.clear();
    bitmapsAsked.clear();
    udsRefused.clear();
    outstanding = Outstanding();
    discovering = false;
}

void Obd2Poller::setBus(int bus)
{
    if (bus == busNum) return;
    busNum = bus;
    reset();
    configureHandler();
    publish();
}

void Obd2Poller::setAddressing(Addressing mode)
{
    if (mode == addressMode) return;
    addressMode = mode;
    reset();
    configureHandler();
    publish();
}

void Obd2Poller::setReplyTimeout(int ms)
{
    replyTimeoutMs = qMax(1, ms);
}

void Obd2Poller::setPendingTimeout(int ms)
{
    pendingTimeoutMs = qMax(1, ms);
}

void Obd2Poller::setMaxRequestRate(int perSecond)
{
    maxRequestRate = qBound(1, perSecond, 1000);
}

void Obd2Poller::setDtcInterval(int ms)
{
    dtcIntervalMs = qMax(0, ms);
    nextDtcDue = clock(); //the first round goes out at once
}

void Obd2Poller::queueDtcRequests()
{
    static const quint8 modes[] = {OBD2::SHOW_STORED_DTCS, OBD2::SHOW_PENDING_DTCS, OBD2::PERMANENT_DTCS};
    for (const Ecu &ecu : ecuList)
    {
        for (quint8 mode : modes)
        {
            if (ecu.unsupportedServices.contains(mode)) continue;
            //to each ECU on its own: a reply with many codes spans several frames, and flow control goes to one ECU
            const QByteArray payload(1, char(mode));
            bool queued = false;
            for (const Request &req : queue) queued = queued || (req.ecuReplyId == ecu.replyId && req.payload == payload);
            if (!queued) queue.append({ecu.replyId, payload, Kind::Dtc});
        }
    }
    //and the UDS ECUs listed, with ReadDTCInformation by status mask
    const QByteArray uds = QByteArray::fromRawData("\x19\x02", 2) + char(udsMask);
    for (const UdsEcu &ecu : udsList)
    {
        if (udsRefused.contains(ecu.replyId)) continue;
        bool queued = false;
        for (const Request &req : queue) queued = queued || (req.kind == Kind::UdsDtc && req.ecuReplyId == ecu.replyId);
        if (!queued) queue.append({ecu.replyId, uds, Kind::UdsDtc, ecu.requestId});
    }
}

bool Obd2Poller::readDtcs()
{
    if (ecuList.isEmpty() && udsList.isEmpty()) return false;
    queueDtcRequests();
    refreshFrameFilter();
    service();
    return true;
}

void Obd2Poller::setUdsEcus(const QList<UdsEcu> &list)
{
    udsList.clear();
    for (const UdsEcu &ecu : list)
    {
        //one ECU per reply ID, and never a request ID that is someone's reply ID (it would hear itself)
        if (ecu.replyId == 0 || ecu.requestId == 0 || ecu.requestId == ecu.replyId) continue;
        if (ecu.replyId > 0x1FFFFFFF || ecu.requestId > 0x1FFFFFFF) continue;
        bool taken = false;
        for (const UdsEcu &other : udsList) taken = taken || other.replyId == ecu.replyId;
        if (!taken) udsList.append(ecu);
    }
    udsRefused.clear();
    for (int i = queue.size() - 1; i >= 0; i--)
        if (queue[i].kind == Kind::UdsDtc) queue.removeAt(i); //for ECUs that may not be listed any more
    configureHandler();
    publish();
}

bool Obd2Poller::isUdsDtcRequest(const QByteArray &payload)
{
    return payload.size() == 3 && quint8(payload[0]) == 0x19 && quint8(payload[1]) == 0x02;
}

bool Obd2Poller::isUdsClearRequest(const QByteArray &payload)
{
    return payload.size() == 4 && quint8(payload[0]) == 0x14;
}

bool Obd2Poller::clearDtcs(quint32 ecuReplyId)
{
    if (ecuReplyId != 0 && !isReplyId(ecuReplyId)) return false;
    queue.prepend({ecuReplyId, QByteArray(1, char(OBD2::CLEAR_DTCS)), Kind::Clear}); //before anything else waiting
    refreshFrameFilter();
    service();
    return true;
}

bool Obd2Poller::clearUdsDtcs(quint32 udsReplyId, quint32 group)
{
    if (group > 0xFFFFFF) return false;
    for (const UdsEcu &ecu : udsList)
    {
        if (ecu.replyId != udsReplyId) continue;
        QByteArray payload(1, char(0x14));
        payload.append(char((group >> 16) & 0xFF)).append(char((group >> 8) & 0xFF)).append(char(group & 0xFF));
        queue.prepend({ecu.replyId, payload, Kind::UdsClear, ecu.requestId});
        refreshFrameFilter();
        service();
        return true;
    }
    return false;
}

bool Obd2Poller::isUdsReplyId(quint32 id) const
{
    for (const UdsEcu &ecu : udsList)
        if (ecu.replyId == id) return true;
    return false;
}

void Obd2Poller::setPollList(const QList<PollItem> &items)
{
    pollList = items;
    qint64 now = clock();
    nextDue = QVector<qint64>(pollList.size(), now);
    lastSent = QVector<quint64>(pollList.size(), 0);
}

bool Obd2Poller::isServiceAllowed(quint8 service)
{
    //Read-only OBD-II services only: current data (01), DTCs (03, 07, 0A) and vehicle information (09). Never clear
    //DTCs (04) or control devices (08). (The one UDS request, 19 02, is checked apart: isUdsDtcRequest.)
    return service == OBD2::SHOW_CURRENT_DATA || service == OBD2::SHOW_STORED_DTCS
        || service == OBD2::SHOW_PENDING_DTCS || service == OBD2::VEHICLE_INFO || service == OBD2::PERMANENT_DTCS;
}

quint32 Obd2Poller::functionalRequestId() const
{
    return (addressMode == Addressing::Standard11Bit) ? FUNCTIONAL_11BIT : FUNCTIONAL_29BIT;
}

quint32 Obd2Poller::requestIdFor(quint32 ecuReplyId) const
{
    if (ecuReplyId == 0) return functionalRequestId();
    if (addressMode == Addressing::Standard11Bit) return ecuReplyId - 8;
    return PHYSICAL_29BIT | ((ecuReplyId & 0xFF) << 8);
}

bool Obd2Poller::isReplyId(quint32 id) const
{
    if (addressMode == Addressing::Standard11Bit) return (id & REPLY_MASK_11BIT) == REPLY_BASE_11BIT;
    return (id & REPLY_MASK_29BIT) == REPLY_BASE_29BIT;
}

void Obd2Poller::discover()
{
    ecuList.clear();
    bitmapsAsked.clear();
    //drop discovery requests from an earlier discovery, keep one-off requests
    for (int i = queue.size() - 1; i >= 0; i--)
    {
        if (queue[i].kind == Kind::Discovery || queue[i].kind == Kind::Bitmap) queue.removeAt(i);
    }
    queue.prepend({0, OBD2::mode01Request(0x00), Kind::Discovery});
    discovering = true;
    refreshFrameFilter();
    service();
    publish();
}

void Obd2Poller::start()
{
    running = true;
    nextDtcDue = clock(); //DTCs read at once, then every dtcIntervalMs
    refreshFrameFilter();
    service();
    publish();
}

void Obd2Poller::stop()
{
    running = false;
    publish();
}

bool Obd2Poller::readVin(quint32 ecuReplyId)
{
    if (ecuReplyId == 0) return false; //flow control can only go to one ECU
    return request(ecuReplyId, OBD2::mode09Request(OBD2::VIN_PID));
}

bool Obd2Poller::request(quint32 ecuReplyId, const QByteArray &payload)
{
    if (payload.isEmpty() || !isServiceAllowed(static_cast<quint8>(payload[0])))
    {
        qWarning() << "OBD-II poller: refusing to send service" << (payload.isEmpty() ? -1 : static_cast<quint8>(payload[0]));
        return false;
    }
    if (ecuReplyId != 0 && !isReplyId(ecuReplyId)) return false;
    queue.append({ecuReplyId, payload, Kind::OneOff});
    refreshFrameFilter();
    service();
    return true;
}

void Obd2Poller::service()
{
    qint64 now = clock();

    if (outstanding.active && now >= outstanding.deadline)
    {
        //a request to all ECUs always waits the whole time; it only timed out if nobody answered
        if (outstanding.request.ecuReplyId != 0 || !outstanding.gotReply)
        {
            statistics.timeouts++;
            emit requestTimedOut(outstanding.request.ecuReplyId, outstanding.request.payload);
            emit statsChanged();
            publish();
        }
        finishOutstanding();
    }

    if (running && dtcIntervalMs > 0 && now >= nextDtcDue)
    {
        queueDtcRequests(); //ahead of the PIDs, like discovery and one-off requests
        nextDtcDue = now + dtcIntervalMs;
    }

    if (!outstanding.active && rateAllows(now))
    {
        if (!queue.isEmpty())
        {
            sendRequest(queue.takeFirst(), now);
        }
        else if (running)
        {
            int idx = nextDuePollItem(now);
            if (idx >= 0)
            {
                const PollItem &item = pollList[idx];
                nextDue[idx] = now + item.intervalMs;
                lastSent[idx] = ++sendCounter;
                sendRequest({item.ecuReplyId, OBD2::mode01Request(item.pid), Kind::Poll}, now);
            }
        }
    }

    if (outstanding.active || !queue.isEmpty() || running) startTimer();
    else timer.stop();
}

void Obd2Poller::startTimer()
{
    if (!timer.isActive()) timer.start();
}

bool Obd2Poller::rateAllows(qint64 now) const
{
    if (!hasSent) return true;
    return (now - lastSendTime) * maxRequestRate >= 1000;
}

int Obd2Poller::nextDuePollItem(qint64 now) const
{
    int best = -1;
    for (int i = 0; i < pollList.size(); i++)
    {
        const PollItem &item = pollList[i];
        if (nextDue[i] > now) continue;
        if (item.ecuReplyId != 0)
        {
            bool refused = false;
            for (const Ecu &ecu : ecuList)
            {
                if (ecu.replyId == item.ecuReplyId && ecu.unsupportedPids.contains(item.pid)) refused = true;
            }
            if (refused) continue;
        }
        if (best < 0 || nextDue[i] < nextDue[best] || (nextDue[i] == nextDue[best] && lastSent[i] < lastSent[best]))
            best = i;
    }
    return best;
}

bool Obd2Poller::sendRequest(const Request &req, qint64 now)
{
    //checked again here so nothing that bypasses request() can send a writing service: an OBD-II read, or 19 02 to a
    //UDS ECU the user listed, at its own request ID. The clear requests only as clearDtcs() and clearUdsDtcs() make
    //them.
    if (req.payload.isEmpty()) return false;
    const bool uds = req.kind == Kind::UdsDtc || req.kind == Kind::UdsClear;
    if (req.kind == Kind::UdsDtc && !isUdsDtcRequest(req.payload)) return false;
    if (req.kind == Kind::UdsClear && !isUdsClearRequest(req.payload)) return false;
    if (uds && !(isUdsReplyId(req.ecuReplyId) && req.requestId != 0)) return false;
    if (req.kind == Kind::Clear)
    {
        if (req.payload != QByteArray(1, char(OBD2::CLEAR_DTCS))) return false;
    }
    else if (!uds && !isServiceAllowed(static_cast<quint8>(req.payload[0]))) return false;

    outstanding.active = true;
    outstanding.request = req;
    outstanding.deadline = now + replyTimeoutMs;
    outstanding.gotReply = false;
    hasSent = true;
    lastSendTime = now;
    statistics.requests++;

    const quint32 to = uds ? req.requestId : requestIdFor(req.ecuReplyId);
    isotp->sendISOTPFrame(busNum, static_cast<int>(to), req.payload);
    emit statsChanged();
    publish();
    return true;
}

void Obd2Poller::finishOutstanding()
{
    outstanding = Outstanding();
    checkDiscoveryDone();
}

void Obd2Poller::checkDiscoveryDone()
{
    if (!discovering) return;
    if (outstanding.active && (outstanding.request.kind == Kind::Discovery || outstanding.request.kind == Kind::Bitmap))
        return;
    for (const Request &req : queue)
    {
        if (req.kind == Kind::Discovery || req.kind == Kind::Bitmap) return;
    }
    discovering = false;
    publish(); //before discoveryFinished, so a window in another thread has the ECUs when it hears of it
    emit discoveryFinished();
}

Obd2Poller::Ecu &Obd2Poller::ecuFor(quint32 replyId)
{
    for (Ecu &ecu : ecuList)
    {
        if (ecu.replyId == replyId) return ecu;
    }
    ecuList.append(Ecu{replyId, {}, {}});
    emit ecuFound(replyId);
    return ecuList.last();
}

void Obd2Poller::countReply(qint64 now)
{
    statistics.replies++;
    replyTimes.append(now);
    while (!replyTimes.isEmpty() && now - replyTimes.first() >= 1000) replyTimes.removeFirst();
    statistics.repliesLastSecond = replyTimes.size();
    emit statsChanged();
    publish();
}

bool Obd2Poller::replyMatchesOutstanding(quint32 ecuReplyId, const QByteArray &payload) const
{
    if (!outstanding.active) return false;
    const QByteArray &req = outstanding.request.payload;
    if (outstanding.request.ecuReplyId != 0 && outstanding.request.ecuReplyId != ecuReplyId) return false;
    if (static_cast<quint8>(payload[0]) != static_cast<quint8>(req[0]) + OBD2::POSITIVE_REPLY_OFFSET) return false;
    if (outstanding.request.kind == Kind::Clear || outstanding.request.kind == Kind::UdsClear) return true; //44, 54
    //the first PID of the reply is the first one asked for
    if (req.size() >= 2 && (payload.size() < 2 || payload[1] != req[1])) return false;
    return true;
}

void Obd2Poller::gotISOTPMessage(const ISOTP_MESSAGE &msg)
{
    if (!msg.isReceived()) return; //our own requests coming back
    if (msg.getBus() != busNum) return;
    quint32 id = msg.frameId();
    const bool obd = isReplyId(id);
    if (!obd && !isUdsReplyId(id)) return;
    QByteArray payload = msg.payload();
    if (payload.isEmpty()) return;

    qint64 now = clock();
    if (obd) ecuFor(id); //a UDS ECU isn't an OBD-II ECU to poll PIDs from
    emit replyReceived(id, payload);

    quint8 replyService = static_cast<quint8>(payload[0]);
    if (replyService == NEGATIVE_REPLY)
    {
        handleNegative(id, payload, now);
    }
    else
    {
        bool matches = replyMatchesOutstanding(id, payload);
        if (matches) outstanding.gotReply = true;

        if (replyService == OBD2::SHOW_CURRENT_DATA + OBD2::POSITIVE_REPLY_OFFSET)
        {
            handleMode01(id, payload);
        }
        else if (replyService == OBD2::SHOW_STORED_DTCS + OBD2::POSITIVE_REPLY_OFFSET
                 || replyService == OBD2::SHOW_PENDING_DTCS + OBD2::POSITIVE_REPLY_OFFSET
                 || replyService == OBD2::PERMANENT_DTCS + OBD2::POSITIVE_REPLY_OFFSET
                 || (replyService == 0x59 && payload.size() >= 2 && quint8(payload[1]) == 0x02)) //UDS 19 02
        {
            emit dtcsRead(id, payload);
        }
        else if (matches && (outstanding.request.kind == Kind::Clear || outstanding.request.kind == Kind::UdsClear))
        {
            emit dtcsCleared(id, true, 0); //only for our own request: another tester's clear isn't ours to report
        }
        else if (replyService == OBD2::VEHICLE_INFO + OBD2::POSITIVE_REPLY_OFFSET && payload.size() >= 2)
        {
            quint8 pid = static_cast<quint8>(payload[1]);
            QString text;
            if ((pid == OBD2::VIN_PID || pid == OBD2::ECU_NAME_PID) && OBD2::decodeMode09Text(payload, pid, text))
                emit vehicleInfoRead(id, pid, text);
        }
        countReply(now);

        //a request to one ECU is done when it answers; a request to all ECUs waits for the others too
        if (matches && outstanding.request.ecuReplyId != 0) finishOutstanding();
    }

    service();
}

void Obd2Poller::handleMode01(quint32 ecuReplyId, const QByteArray &payload)
{
    QList<OBD2::Reply> replies;
    if (!OBD2::parseMode01Reply(payload, replies)) return;

    for (const OBD2::Reply &reply : replies)
    {
        if (OBD2::isSupportBitmapPid(reply.pid))
        {
            QList<quint8> supported = OBD2::supportedPids(reply.pid, reply.data);
            Ecu &ecu = ecuFor(ecuReplyId);
            for (quint8 pid : supported)
            {
                if (!OBD2::isSupportBitmapPid(pid) && !ecu.supportedPids.contains(pid)) ecu.supportedPids.append(pid);
            }
            std::sort(ecu.supportedPids.begin(), ecu.supportedPids.end());

            //Follow the bitmaps of an ECU that took part in discovery, also when its answer comes after the wait for
            //it ran out and discovery had finished (a car test lost the 0x40 bitmap that way): discovery goes on.
            if (discovering) bitmapsAsked[ecuReplyId];
            int next = reply.pid + 0x20;
            if (bitmapsAsked.contains(ecuReplyId) && next <= 0xE0 && supported.contains(static_cast<quint8>(next))
                && !bitmapsAsked[ecuReplyId].contains(static_cast<quint8>(next)))
            {
                bitmapsAsked[ecuReplyId].insert(static_cast<quint8>(next));
                queue.append({ecuReplyId, OBD2::mode01Request(static_cast<quint8>(next)), Kind::Bitmap});
                discovering = true;
            }
        }

        QList<OBD2::Value> values;
        const OBD2::PidInfo *info = OBD2::findMode01Pid(reply.pid);
        if (info) OBD2::decode(*info, reply.data, values);
        emit pidUpdated(ecuReplyId, reply.pid, reply.data, values);
    }
}

void Obd2Poller::handleNegative(quint32 ecuReplyId, const QByteArray &payload, qint64 now)
{
    if (payload.size() < 3) return;
    quint8 service = static_cast<quint8>(payload[1]);
    quint8 code = static_cast<quint8>(payload[2]);

    bool forOutstanding = outstanding.active && !outstanding.request.payload.isEmpty()
                          && static_cast<quint8>(outstanding.request.payload[0]) == service
                          && (outstanding.request.ecuReplyId == 0 || outstanding.request.ecuReplyId == ecuReplyId);

    if (code == NRC_RESPONSE_PENDING)
    {
        if (forOutstanding) outstanding.deadline = now + pendingTimeoutMs;
        return;
    }

    statistics.negativeReplies++;
    emit negativeReply(ecuReplyId, service, code);
    emit statsChanged();
    publish();
    if (!forOutstanding) return;

    const QByteArray &req = outstanding.request.payload;
    if (service == OBD2::SHOW_CURRENT_DATA && req.size() >= 2
        && (code == NRC_SERVICE_NOT_SUPPORTED || code == NRC_SUB_FUNCTION_NOT_SUPPORTED || code == NRC_REQUEST_OUT_OF_RANGE))
    {
        quint8 pid = static_cast<quint8>(req[1]);
        Ecu &ecu = ecuFor(ecuReplyId);
        if (!ecu.unsupportedPids.contains(pid))
        {
            ecu.unsupportedPids.insert(pid);
            emit pidUnsupported(ecuReplyId, pid);
        }
    }
    else if ((service == OBD2::SHOW_STORED_DTCS || service == OBD2::SHOW_PENDING_DTCS || service == OBD2::PERMANENT_DTCS)
             && (code == NRC_SERVICE_NOT_SUPPORTED || code == NRC_SUB_FUNCTION_NOT_SUPPORTED
                 || code == NRC_REQUEST_OUT_OF_RANGE))
    {
        ecuFor(ecuReplyId).unsupportedServices.insert(service);
        publish();
    }
    else if (service == 0x19 && outstanding.request.kind == Kind::UdsDtc
             && (code == NRC_SERVICE_NOT_SUPPORTED || code == NRC_SUB_FUNCTION_NOT_SUPPORTED
                 || code == NRC_REQUEST_OUT_OF_RANGE || code == 0x7E || code == 0x7F)) //or not in this session
    {
        udsRefused.insert(ecuReplyId);
        publish();
    }
    else if (outstanding.request.kind == Kind::Clear || outstanding.request.kind == Kind::UdsClear)
    {
        emit dtcsCleared(ecuReplyId, false, code);
    }

    outstanding.gotReply = true;
    if (outstanding.request.ecuReplyId != 0) finishOutstanding();
}
