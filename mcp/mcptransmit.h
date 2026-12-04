#ifndef MCPTRANSMIT_H
#define MCPTRANSMIT_H

#include <QElapsedTimer>
#include <QList>
#include <QMap>
#include <QObject>
#include <QSet>
#include <QString>
#include <functional>

#include "can_structs.h"

class QTimer;

/*
 * Every frame an AI agent sends goes through here: single frames, periodic frames and the frames of
 * an ISO-TP/UDS request. It enforces what the user set in Preferences: transmit on or off, the buses
 * agents may send on, and a rate limit shared by everything agents send. It also runs the periodic
 * sends, so the kill switch can stop them all at once.
 *
 * Depends on QtCore (and CommFrame) only, so it can be unit tested; the actual sending and the check
 * that a bus exists and can send are handed in as functions.
 */
class McpTransmitter : public QObject
{
    Q_OBJECT

public:
    static constexpr int DefaultMaxPerSecond = 100;
    static constexpr int MaxPeriodicJobs = 32;
    static constexpr int MinIntervalMs = 5;

    explicit McpTransmitter(QObject *parent = nullptr);
    ~McpTransmitter() override;

    //Sends one frame (bus numbers as SavvyCAN shows them). Returns false if it could not.
    void setSendFunction(std::function<bool(const CommFrame &)> send) { mSend = std::move(send); }
    //Why a bus cannot send (does not exist, listen-only, ...), or "" if it can.
    void setBusCheck(std::function<QString(int bus)> check) { mBusCheck = std::move(check); }
    //Milliseconds from any fixed point; for tests. Default: a monotonic clock.
    void setClock(std::function<qint64()> nowMs) { mNow = std::move(nowMs); }

    //Turning transmit off stops every periodic send.
    void setAllowed(bool allowed);
    bool allowed() const { return mAllowed; }
    //Buses agents may send on. allBuses wins over the list.
    void setBuses(bool allBuses, const QSet<int> &buses);
    bool allBuses() const { return mAllBuses; }
    QSet<int> buses() const { return mBuses; }
    //Parses the Preferences text: "all", or bus numbers separated by commas or spaces. Returns false
    //if something in it is not a bus number.
    static bool parseBuses(const QString &text, bool *allBuses, QSet<int> *buses);
    static QString busesText(bool allBuses, const QSet<int> &buses);
    //Frames per second, for everything agents send together (at least 1).
    void setMaxPerSecond(int perSecond);
    int maxPerSecond() const { return mMaxPerSecond; }
    //Ask the user before each transmit (one ask per send_frame, start_periodic or uds_request).
    void setConfirm(bool confirm) { mConfirm = confirm; }
    bool confirm() const { return mConfirm; }

    //Why this frame may not be sent right now, or "" if it may. Does not use up the rate limit.
    QString checkFrame(const CommFrame &frame) const;
    //Checks and sends one frame. On failure returns false with *error set and sends nothing.
    bool send(const CommFrame &frame, QString *error = nullptr);

    quint64 framesSent() const { return mSent; }
    quint64 framesRefused() const { return mRefused; }

    struct Periodic
    {
        int id = 0;
        CommFrame frame;
        int intervalMs = 0;
        int count = 0;          //0 = until stopped
        quint64 sent = 0;
        quint64 skipped = 0;    //not sent: over the rate limit, or the connection could not send just then
        QString lastSkip;       //why the last one was skipped
    };
    //Starts sending frame every intervalMs, count times (0 = until stopped). Returns the job id, or
    //-1 with *error set. The first frame goes out at once.
    int startPeriodic(const CommFrame &frame, int intervalMs, int count, QString *error);
    //Stops one job. Returns false if there is no such job.
    bool stopPeriodic(int id);
    //Stops every job; returns how many were running.
    int stopAll();
    QList<Periodic> periodic() const;
    //Why the job with this id stopped by itself (its count ran out, its bus can no longer send), or ""
    //if it is running or never existed. Kept for the last few jobs.
    QString endReason(int id) const { return mEnded.value(id); }

signals:
    //A periodic job started or stopped.
    void periodicChanged(int running);

private:
    struct Job
    {
        Periodic info;
        QTimer *timer = nullptr;
    };
    QString checkPermission(const CommFrame &frame) const;
    bool takeToken();
    void tick(int id);
    void endJob(int id, const QString &reason);

    std::function<bool(const CommFrame &)> mSend;
    std::function<QString(int)> mBusCheck;
    std::function<qint64()> mNow;
    QElapsedTimer mClock;

    bool mAllowed = false;
    bool mAllBuses = true;
    QSet<int> mBuses;
    int mMaxPerSecond = DefaultMaxPerSecond;
    bool mConfirm = true;

    //token bucket: up to one second's worth of frames may go out at once
    double mTokens = DefaultMaxPerSecond;
    qint64 mLastRefill = -1;

    quint64 mSent = 0;
    quint64 mRefused = 0;
    int mNextJobId = 1;
    QMap<int, Job> mJobs;
    QMap<int, QString> mEnded;
};

#endif // MCPTRANSMIT_H
