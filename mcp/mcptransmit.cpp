#include "mcptransmit.h"

#include <QRegularExpression>
#include <QStringList>
#include <QTimer>
#include <algorithm>

McpTransmitter::McpTransmitter(QObject *parent)
    : QObject(parent)
{
    mClock.start();
    mNow = [this]() { return mClock.elapsed(); };
}

McpTransmitter::~McpTransmitter()
{
    for (Job &j : mJobs) delete j.timer;
}

void McpTransmitter::setAllowed(bool allowed)
{
    mAllowed = allowed;
    if (!allowed) stopAll();
}

void McpTransmitter::setBuses(bool allBuses, const QSet<int> &buses)
{
    mAllBuses = allBuses;
    mBuses = buses;
}

bool McpTransmitter::parseBuses(const QString &text, bool *allBuses, QSet<int> *buses)
{
    *allBuses = false;
    buses->clear();
    const QString t = text.trimmed();
    if (t.compare("all", Qt::CaseInsensitive) == 0)
    {
        *allBuses = true;
        return true;
    }
    if (t.compare("none", Qt::CaseInsensitive) == 0) return true;
    const QStringList parts = t.split(QRegularExpression("[,;\\s]+"), Qt::SkipEmptyParts);
    for (const QString &p : parts)
    {
        bool ok = false;
        const int b = p.toInt(&ok);
        if (!ok || b < 0) return false;
        buses->insert(b);
    }
    return true;
}

QString McpTransmitter::busesText(bool allBuses, const QSet<int> &buses)
{
    if (allBuses) return "all";
    if (buses.isEmpty()) return "none";
    QList<int> list(buses.begin(), buses.end());
    std::sort(list.begin(), list.end());
    QStringList out;
    for (int b : list) out << QString::number(b);
    return out.join(", ");
}

void McpTransmitter::setMaxPerSecond(int perSecond)
{
    mMaxPerSecond = std::max(1, perSecond);
    mTokens = std::min(mTokens, double(mMaxPerSecond));
}

QString McpTransmitter::checkFrame(const CommFrame &frame) const
{
    const QString problem = checkPermission(frame);
    if (!problem.isEmpty()) return problem;
    return mBusCheck ? mBusCheck(frame.getBus()) : QString();
}

//What the user's settings and the frame itself allow, leaving out the state of the connection.
QString McpTransmitter::checkPermission(const CommFrame &frame) const
{
    if (!mAllowed)
        return "The user has not allowed agents to send frames. They can allow it in Preferences > AI Agent Access "
               "(\"Also let agents send frames\").";
    const int bus = frame.getBus();
    if (bus < 0) return "Give a bus number (0 or more).";
    if (frame.payload().size() > 64) return "data is longer than 64 bytes";
    const int len = frame.payload().size();
    if (len > 8 && !frame.hasFlexibleDataRateFormat())
        return "Classic CAN frames carry at most 8 bytes; set fd=true for a CAN FD frame.";
    if (len > 8 && len != 12 && len != 16 && len != 20 && len != 24 && len != 32 && len != 48 && len != 64)
        return QString("A CAN FD frame has 0 to 8, 12, 16, 20, 24, 32, 48 or 64 bytes, not %1.").arg(len);
    if (frame.frameId() > (frame.hasExtendedFrameFormat() ? 0x1FFFFFFFu : 0x7FFu))
        return frame.hasExtendedFrameFormat() ? "The ID is larger than 29 bits."
                                              : "The ID is larger than 11 bits; set extended=true for a 29-bit ID.";
    if (!mAllBuses && !mBuses.contains(bus))
        return QString("Agents may not send on bus %1. The buses they may send on are set in Preferences > AI Agent "
                       "Access; now: %2.").arg(bus).arg(busesText(false, mBuses));
    return QString();
}

bool McpTransmitter::takeToken()
{
    const qint64 now = mNow();
    if (mLastRefill < 0) mLastRefill = now;
    mTokens = std::min(double(mMaxPerSecond), mTokens + (now - mLastRefill) * mMaxPerSecond / 1000.0);
    mLastRefill = now;
    if (mTokens < 1.0) return false;
    mTokens -= 1.0;
    return true;
}

bool McpTransmitter::send(const CommFrame &frame, QString *error)
{
    QString problem = checkFrame(frame);
    if (problem.isEmpty() && !takeToken())
        problem = QString("Rate limit: agents may send at most %1 frames per second (set in Preferences > AI Agent "
                          "Access).").arg(mMaxPerSecond);
    if (problem.isEmpty() && (!mSend || !mSend(frame)))
        problem = QString("The connection for bus %1 did not take the frame.").arg(frame.getBus());
    if (!problem.isEmpty())
    {
        mRefused++;
        if (error) *error = problem;
        return false;
    }
    mSent++;
    return true;
}

int McpTransmitter::startPeriodic(const CommFrame &frame, int intervalMs, int count, QString *error)
{
    const QString problem = checkFrame(frame);
    if (!problem.isEmpty())
    {
        *error = problem;
        return -1;
    }
    if (intervalMs < MinIntervalMs)
    {
        *error = QString("The interval must be at least %1 ms.").arg(MinIntervalMs);
        return -1;
    }
    if (1000.0 / intervalMs > mMaxPerSecond)
    {
        *error = QString("Every %1 ms is more than the %2 frames per second agents may send (Preferences > AI Agent "
                         "Access).").arg(intervalMs).arg(mMaxPerSecond);
        return -1;
    }
    if (mJobs.size() >= MaxPeriodicJobs)
    {
        *error = QString("There are already %1 periodic sends; stop one first.").arg(MaxPeriodicJobs);
        return -1;
    }

    const int id = mNextJobId++;
    Job job;
    job.info.id = id;
    job.info.frame = frame;
    job.info.intervalMs = intervalMs;
    job.info.count = std::max(0, count);
    job.timer = new QTimer;
    job.timer->setTimerType(Qt::PreciseTimer);
    job.timer->setInterval(intervalMs);
    connect(job.timer, &QTimer::timeout, this, [this, id]() { tick(id); });
    mJobs.insert(id, job);
    job.timer->start();
    tick(id); //the first frame at once, so a problem shows up in the reply
    if (!mJobs.contains(id))
    {
        const QString reason = mEnded.value(id);
        if (!reason.startsWith("Stopped: ")) return id; //count was 1: done already, and fine
        *error = reason.mid(9);
        return -1;
    }
    emit periodicChanged(mJobs.size());
    return id;
}

void McpTransmitter::tick(int id)
{
    auto it = mJobs.find(id);
    if (it == mJobs.end()) return;
    Periodic &p = it->info;

    //the user took the permission away: stop for good
    const QString denied = checkPermission(p.frame);
    if (!denied.isEmpty())
    {
        mRefused++;
        endJob(id, "Stopped: " + denied);
        return;
    }
    //the connection cannot send just now (it may be reconnecting), or the rate limit: skip this one
    QString skip = mBusCheck ? mBusCheck(p.frame.getBus()) : QString();
    if (skip.isEmpty() && !takeToken())
        skip = QString("over the %1 frames per second limit").arg(mMaxPerSecond);
    if (skip.isEmpty() && (!mSend || !mSend(p.frame)))
        skip = QString("the connection for bus %1 did not take the frame").arg(p.frame.getBus());
    if (!skip.isEmpty())
    {
        p.skipped++;
        p.lastSkip = skip;
        mRefused++;
        return;
    }
    mSent++;
    p.sent++;
    if (p.count > 0 && p.sent >= quint64(p.count))
        endJob(id, QString("Sent all %1 frames.").arg(p.count));
}

void McpTransmitter::endJob(int id, const QString &reason)
{
    auto it = mJobs.find(id);
    if (it == mJobs.end()) return;
    it->timer->stop();
    it->timer->deleteLater();
    mJobs.erase(it);
    mEnded.insert(id, reason);
    while (mEnded.size() > 64) mEnded.erase(mEnded.begin());
    emit periodicChanged(mJobs.size());
}

bool McpTransmitter::stopPeriodic(int id)
{
    auto it = mJobs.find(id);
    if (it == mJobs.end()) return false;
    it->timer->stop();
    it->timer->deleteLater();
    mJobs.erase(it);
    emit periodicChanged(mJobs.size());
    return true;
}

int McpTransmitter::stopAll()
{
    const int n = mJobs.size();
    for (Job &j : mJobs)
    {
        j.timer->stop();
        j.timer->deleteLater();
    }
    mJobs.clear();
    if (n) emit periodicChanged(0);
    return n;
}

QList<McpTransmitter::Periodic> McpTransmitter::periodic() const
{
    QList<Periodic> out;
    for (const Job &j : mJobs) out << j.info;
    return out;
}
