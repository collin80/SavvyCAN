#ifndef OBD2_POLLER_H
#define OBD2_POLLER_H

#include <QByteArray>
#include <QElapsedTimer>
#include <QHash>
#include <QList>
#include <QObject>
#include <QSet>
#include <QTimer>
#include <QVector>
#include <functional>

#include "isotp_handler.h"
#include "obd2_pids.h"

/*
 * Polls OBD-II PIDs from the ECUs on one bus, through an ISO-TP handler.
 *
 * - Discovery asks every ECU for PID 0x00 (a functional request), keeps every ECU that answers, then follows each
 *   ECU's supported-PID bitmaps (0x20, 0x40 ...) with requests to that ECU alone.
 * - Polling takes the poll list in turn, weighted by each item's interval, with one request outstanding at a time:
 *   the next goes out when the reply arrives or the wait for it times out, and never faster than the request rate
 *   limit allows.
 * - DTC reading (optional) asks every ECU found for its stored (Mode 03), pending (07) and permanent (0A) codes
 *   every so often while polling, or once on request. Modes an ECU refuses aren't asked of it again. UDS ECUs the
 *   user lists (request and reply IDs, normal addressing) are asked with ReadDTCInformation by status mask (19 02)
 *   at the same times.
 * - Polling, discovery, DTC reading and request() only send read-only requests: OBD-II Mode 01, 03, 07, 09 and 0A,
 *   and UDS 19 02 to a listed UDS ECU; anything else is refused.
 * - Clearing DTCs (OBD-II Mode 04, UDS ClearDiagnosticInformation 14) goes only through clearDtcs() and
 *   clearUdsDtcs(), one request per call, which the window makes after the user confirms. Nothing in the poller
 *   calls them, and request() still refuses Mode 04.
 *
 * The poller sets the ISO-TP handler's filters, flow control and reception, so give it a handler of its own. It
 * doesn't take ownership of the handler. Timing comes from the clock passed in (milliseconds, only differences
 * matter); an internal timer calls service() while there's work, and tests can call it themselves instead.
 *
 * Running it in a thread of its own: in SavvyCAN, received frames reach the GUI thread in 20 ms batches and wait
 * there whenever the GUI is busy, which held requests back by 100 ms to 1 s in a car test. So the poller (with its
 * handler, made without a connection to the frame batches) can be moved to a worker thread. Its answers then come
 * straight from the connection's thread through gotTargettedFrame(), for the filter the frame filter hook registers.
 * State for a window in another thread goes out with stateChanged().
 */
class Obd2Poller : public QObject
{
    Q_OBJECT

public:
    using Clock = std::function<qint64()>;

    enum class Addressing
    {
        Standard11Bit,  //requests to 0x7DF or 0x7E0-0x7E7, replies from 0x7E8-0x7EF
        Extended29Bit   //requests to 0x18DB33F1 or 0x18DAxxF1, replies from 0x18DAF1xx
    };

    struct PollItem
    {
        quint32 ecuReplyId;     //0 asks all ECUs (a functional request)
        quint8 pid;
        int intervalMs;         //0 polls as often as the others and the rate limit allow
    };

    struct Ecu
    {
        quint32 replyId;
        QList<quint8> supportedPids;    //from the bitmaps, without the bitmap PIDs themselves
        QSet<quint8> unsupportedPids;   //PIDs the ECU refused with a negative reply
        QSet<quint8> unsupportedServices; //DTC modes (03, 07, 0A) the ECU refused
    };

    //A UDS ECU to read DTCs from: its own request and reply IDs (normal addressing, 11 or 29-bit)
    struct UdsEcu
    {
        quint32 requestId = 0;
        quint32 replyId = 0;
        QString name;
        bool operator==(const UdsEcu &o) const { return requestId == o.requestId && replyId == o.replyId && name == o.name; }
    };

    struct Stats
    {
        int requests = 0;
        int replies = 0;            //positive replies
        int timeouts = 0;
        int negativeReplies = 0;    //not counting "response pending"
        int repliesLastSecond = 0;
    };

    //Everything a window shows, copied so it can go to another thread
    struct State
    {
        bool running = false;
        bool discovering = false;
        QList<Ecu> ecus;
        QSet<quint32> udsRefused; //reply IDs of the UDS ECUs that refused 19 02
        Stats stats;
    };

    //Adds (add true) or removes the filter that sends the replies on this bus to gotTargettedFrame()
    using FrameFilterHook = std::function<void(int bus, quint32 id, quint32 mask, bool add)>;

    static const int DEFAULT_REPLY_TIMEOUT_MS = 50;     //P2 of ISO 15765-4
    static const int DEFAULT_PENDING_TIMEOUT_MS = 5000; //P2* after a "response pending" reply
    static const int DEFAULT_MAX_REQUEST_RATE = 20;     //requests a second

    explicit Obd2Poller(ISOTP_HANDLER *isotp, Clock clock = Clock(), QObject *parent = nullptr);
    ~Obd2Poller();

    //Changing the bus or addressing forgets the ECUs found and anything outstanding
    void setBus(int bus);
    int bus() const { return busNum; }
    void setAddressing(Addressing mode);
    Addressing addressing() const { return addressMode; }
    void setReplyTimeout(int ms);
    void setPendingTimeout(int ms);
    void setMaxRequestRate(int perSecond);
    void setPollList(const QList<PollItem> &items);
    void setFrameFilterHook(FrameFilterHook hook);
    //While polling, ask every ECU found for its DTCs this often (ms); 0 doesn't
    void setDtcInterval(int ms);
    int dtcInterval() const { return dtcIntervalMs; }
    //UDS ECUs whose DTCs are read with 19 02 along with the OBD-II ECUs' (an ECU listed twice by reply ID: the first)
    void setUdsEcus(const QList<UdsEcu> &list);
    const QList<UdsEcu> &udsEcus() const { return udsList; }
    void setUdsStatusMask(quint8 mask) { udsMask = mask; } //the 19 02 status mask: FF reports every code stored
    quint8 udsStatusMask() const { return udsMask; }

    const QList<Ecu> &ecus() const { return ecuList; }
    const Stats &stats() const { return statistics; }
    bool isRunning() const { return running; }
    bool isDiscovering() const { return discovering; }
    State state() const;

    static bool isServiceAllowed(quint8 service);
    //the one UDS request the poller sends: ReadDTCInformation, report DTCs by status mask (19 02 <mask>)
    static bool isUdsDtcRequest(const QByteArray &payload);
    quint32 functionalRequestId() const;
    quint32 requestIdFor(quint32 ecuReplyId) const;
    bool isReplyId(quint32 id) const;    //an OBD-II reply ID
    bool isUdsReplyId(quint32 id) const; //a listed UDS ECU's reply ID

    void discover();
    void start();
    void stop();
    //Mode 09 VIN from one ECU (its reply spans several frames, so it can't go to all ECUs at once)
    bool readVin(quint32 ecuReplyId);
    //Mode 03, 07 and 0A from every ECU found, and 19 02 from every UDS ECU listed, once; false when there are none
    bool readDtcs();
    //One request outside the poll list, sent before the next poll; false for a service that isn't read-only
    bool request(quint32 ecuReplyId, const QByteArray &payload);
    //Clears DTCs: OBD-II Mode 04 to one ECU (its reply ID) or to all (0, a functional request). Changes what the ECU
    //holds, so only after the user confirms. False for a reply ID that isn't an OBD-II one.
    bool clearDtcs(quint32 ecuReplyId);
    //Clears DTCs in a listed UDS ECU: ClearDiagnosticInformation (14) for a group (FFFFFF: every code). False for
    //an ECU that isn't listed or a group over 24 bits.
    bool clearUdsDtcs(quint32 udsReplyId, quint32 group = 0xFFFFFF);
    static bool isUdsClearRequest(const QByteArray &payload); //14 and a 3-byte group

public slots:
    void service();
    //A reply from the connection's thread (CANConnection's targetted frames: the bus is the connection's own)
    void gotTargettedFrame(const CommFrame &frame);

signals:
    void ecuFound(quint32 ecuReplyId);
    void discoveryFinished();
    void pidUpdated(quint32 ecuReplyId, quint8 pid, const QByteArray &data, const QList<OBD2::Value> &values);
    void pidUnsupported(quint32 ecuReplyId, quint8 pid);
    void vehicleInfoRead(quint32 ecuReplyId, quint8 pid, const QString &text);
    void dtcsRead(quint32 ecuReplyId, const QByteArray &payload); //a positive Mode 03, 07, 0A or UDS 19 02 reply, whole
    //the answer to clearDtcs() or clearUdsDtcs(): cleared (44 or 54), or refused with this negative response code
    void dtcsCleared(quint32 ecuReplyId, bool cleared, quint8 code);
    void requestTimedOut(quint32 ecuReplyId, const QByteArray &request);
    void negativeReply(quint32 ecuReplyId, quint8 service, quint8 code);
    void replyReceived(quint32 ecuReplyId, const QByteArray &payload); //every reply, positive or negative
    void statsChanged();
    void stateChanged(const Obd2Poller::State &state);

private:
    enum class Kind { Discovery, Bitmap, Poll, OneOff, Dtc, UdsDtc, Clear, UdsClear };

    struct Request
    {
        quint32 ecuReplyId;
        QByteArray payload;
        Kind kind;
        quint32 requestId = 0; //a UDS ECU's own; 0: worked out from the reply ID (OBD-II)
    };
    struct Filter
    {
        int bus;
        quint32 id;
        quint32 mask;
    };

    struct Outstanding
    {
        bool active = false;
        Request request{0, QByteArray(), Kind::OneOff};
        qint64 deadline = 0;
        bool gotReply = false;
    };

    void configureHandler();
    void refreshFrameFilter();
    void publish();
    void reset();
    void gotISOTPMessage(const ISOTP_MESSAGE &msg);
    void handleMode01(quint32 ecuReplyId, const QByteArray &payload);
    void handleNegative(quint32 ecuReplyId, const QByteArray &payload, qint64 now);
    bool replyMatchesOutstanding(quint32 ecuReplyId, const QByteArray &payload) const;
    bool sendRequest(const Request &req, qint64 now);
    void finishOutstanding();
    void checkDiscoveryDone();
    void queueDtcRequests();
    int nextDuePollItem(qint64 now) const;
    bool rateAllows(qint64 now) const;
    void countReply(qint64 now);
    Ecu &ecuFor(quint32 replyId);
    void startTimer();

    ISOTP_HANDLER *isotp;
    Clock clock;
    QElapsedTimer elapsed;
    QTimer timer;
    QMetaObject::Connection isotpConnection;
    FrameFilterHook frameFilterHook;
    QList<Filter> registeredFilters; //through the hook: the OBD-II replies, then each UDS ECU's
    QList<Filter> replyFilters() const;

    int busNum = 0;
    Addressing addressMode = Addressing::Standard11Bit;
    int replyTimeoutMs = DEFAULT_REPLY_TIMEOUT_MS;
    int pendingTimeoutMs = DEFAULT_PENDING_TIMEOUT_MS;
    int maxRequestRate = DEFAULT_MAX_REQUEST_RATE;
    int dtcIntervalMs = 0;
    qint64 nextDtcDue = 0;
    QList<UdsEcu> udsList;
    quint8 udsMask = 0xFF;
    QSet<quint32> udsRefused; //reply IDs of UDS ECUs that refused 19 02: not asked again

    QList<PollItem> pollList;
    QVector<qint64> nextDue;    //per poll item: when it may be sent again
    QVector<quint64> lastSent;  //per poll item: send order, so items due together take turns
    quint64 sendCounter = 0;

    QList<Request> queue;       //discovery and one-off requests, sent before polling
    QList<Ecu> ecuList;
    QHash<quint32, QSet<quint8>> bitmapsAsked; //per ECU that took part in discovery: the bitmap PIDs asked for
    Outstanding outstanding;
    bool running = false;
    bool discovering = false;
    bool hasSent = false;
    qint64 lastSendTime = 0;

    Stats statistics;
    QList<qint64> replyTimes;   //positive replies in the last second
};

#endif // OBD2_POLLER_H
