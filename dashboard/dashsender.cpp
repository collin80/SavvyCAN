#include "dashsender.h"

#include <QAbstractButton>
#include <QApplication>
#include <QElapsedTimer>
#include <QLocale>
#include <QMessageBox>
#include "dbc/dbc_classes.h"
#include "dbc/dbc_encode.h"
#include "dbc/dbchandler.h"
#include "signalhub.h"

namespace
{
    //the lengths a CAN FD frame can have
    int fdLength(int bytes)
    {
        if (bytes <= 8) return bytes;
        for (int len : {12, 16, 20, 24, 32, 48, 64})
            if (bytes <= len) return len;
        return bytes;
    }

    QVariant fileStartDefault(DBCFile *file)
    {
        if (!file) return QVariant();
        DBC_ATTRIBUTE *attr = file->findAttributeByName("GenSigStartValue");
        return attr ? attr->defaultValue : QVariant();
    }

    QString valueNames(const DBC_SIGNAL &sig)
    {
        QStringList names;
        for (const DBC_VAL_ENUM_ENTRY &entry : sig.valList) names << entry.descript;
        return names.join(", ");
    }
}

DashSender::DashSender(SignalHub *hub, DBCHandler *handler, QObject *parent)
    : QObject(parent), hub(hub), dbcHandler(handler)
{
}

qint64 DashSender::now() const
{
    if (msClock) return msClock();
    static QElapsedTimer timer;
    if (!timer.isValid()) timer.start();
    return timer.elapsed();
}

void DashSender::setArmed(bool on, const QString &reason)
{
    if (on == armed) return;
    armed = on;
    confirmed.clear();
    if (hub)
    {
        if (on) hub->addControlEvent(tr("Controls armed"), "info");
        else hub->addControlEvent(reason.isEmpty() ? tr("Controls disarmed")
                                                   : tr("Controls disarmed: %1").arg(reason), "info");
    }
    emit armedChanged(armed);
}

QString DashSender::problem(const SignalRef &ref) const
{
    if (ref.derived) return tr("A derived signal can't be sent: choose a DBC signal.");
    if (!ref.isValid()) return tr("Choose the signal it sends.");
    if (ref.bus < 0) return tr("Choose the bus it sends on.");
    const ResolvedSignal resolved = resolveSignal(ref, dbcHandler);
    if (!resolved.ok()) return tr("%1 isn't in the loaded DBC files.").arg(ref.signal);
    if (resolved.signal->valType == STRING) return tr("%1 is a text signal, which can't be sent.").arg(ref.signal);
    if (!sendFunction) return tr("Sending isn't available here.");
    if (busCheck)
    {
        const QString busProblem = busCheck(ref.bus);
        if (!busProblem.isEmpty()) return busProblem;
    }
    return QString();
}

MessageRef DashSender::messageFor(const SignalRef &ref) const
{
    const ResolvedSignal resolved = resolveSignal(ref, dbcHandler);
    if (!resolved.ok() || ref.bus < 0) return MessageRef();
    return MessageRef::of(resolved.message->ID, ref.bus);
}

QString DashSender::baseText(const SignalRef &ref) const
{
    const ResolvedSignal resolved = resolveSignal(ref, dbcHandler);
    if (!resolved.ok()) return QString();
    const MessageRef msgRef = messageFor(ref);
    if (hub && msgRef.isValid() && hub->message(msgRef).hasValue) return tr("the last frame seen");
    int startValues = 0;
    DbcEncode::startPayload(*resolved.message, fileStartDefault(resolved.file), &startValues);
    return startValues > 0 ? tr("the DBC's start values") : tr("zeros");
}

ControlFrame DashSender::build(const ControlSend &request) const
{
    ControlFrame out;
    const SignalRef &ref = request.ref;
    if (ref.derived || !ref.isValid())
    {
        out.error = tr("Choose the signal it sends.");
        return out;
    }
    if (ref.bus < 0)
    {
        out.error = tr("Choose the bus it sends on.");
        return out;
    }
    const ResolvedSignal resolved = resolveSignal(ref, dbcHandler);
    if (!resolved.ok())
    {
        out.error = tr("%1 isn't in the loaded DBC files.").arg(ref.signal);
        return out;
    }
    const DBC_SIGNAL &sig = *resolved.signal;
    const DBC_MESSAGE &msg = *resolved.message;

    //the message's other signals: the last frame seen, else the start values
    QByteArray payload;
    const MessageRef msgRef = MessageRef::of(msg.ID, ref.bus);
    const MessageState state = hub ? hub->message(msgRef) : MessageState();
    if (state.hasValue && !state.payload.isEmpty())
    {
        payload = state.payload;
        out.base = tr("the last frame seen");
    }
    else
    {
        int startValues = 0;
        payload = DbcEncode::startPayload(msg, fileStartDefault(resolved.file), &startValues);
        out.base = startValues > 0 ? tr("the DBC's start values") : tr("zeros");
    }

    //the request's own signal, then the others it sets (a keep-alive's)
    QStringList assigned;
    const QString text = request.valueText.trimmed();
    if (!(text.isEmpty() && request.blankKeepsBase))
    {
        if (!encodeValue(sig, text, payload, &out.valueShown, &out.warning, &out.error)) return out;
        assigned << sig.name + " = " + out.valueShown;
    }
    for (const ControlValue &other : request.more)
    {
        const QString otherText = other.valueText.trimmed();
        if (otherText.isEmpty() && request.blankKeepsBase) continue;
        DBC_SIGNAL *otherSig = msg.sigHandler ? msg.sigHandler->findSignalByName(other.signal) : nullptr;
        if (!otherSig)
        {
            out.error = tr("%1 isn't in %2.").arg(other.signal, msg.name);
            return out;
        }
        if (otherSig->valType == STRING)
        {
            out.error = tr("%1 is a text signal, which can't be sent.").arg(other.signal);
            return out;
        }
        QString shown, warning;
        if (!encodeValue(*otherSig, otherText, payload, &shown, &warning, &out.error)) return out;
        if (out.warning.isEmpty()) out.warning = warning;
        assigned << otherSig->name + " = " + shown;
    }
    out.assignments = assigned.join(", ");

    const bool fd = msg.canFD || payload.size() > 8;
    if (!msg.canFD && payload.size() > 8)
    {
        out.error = tr("%1 is %2 bytes long, but the DBC doesn't mark it as CAN FD.").arg(msg.name).arg(payload.size());
        return out;
    }
    if (fd && payload.size() > 64)
    {
        out.error = tr("%1 is %2 bytes long: CAN FD frames hold at most 64.").arg(msg.name).arg(payload.size());
        return out;
    }
    if (fd) payload.append(QByteArray(fdLength(int(payload.size())) - int(payload.size()), '\0'));

    CommFrame frame;
    frame.setFrameId(msg.ID);
    frame.setExtendedFrameFormat(msg.extendedID);
    frame.setBus(quint8(ref.bus));
    frame.setPayload(payload);
    frame.setFlexibleDataRateFormat(fd);
    frame.setBitrateSwitch(fd && msg.bitRateSwitch);
    out.frame = frame;
    out.ok = true;
    return out;
}

bool DashSender::encodeValue(const DBC_SIGNAL &sig, const QString &valueText, QByteArray &payload, QString *shown,
                             QString *warning, QString *error) const
{
    //a value-table name, else a number
    const QString text = valueText.trimmed();
    quint64 raw = 0;
    if (!sig.valList.isEmpty() && DbcEncode::rawForName(sig, text, raw, nullptr))
    {
        if (!DbcEncode::encodeRaw(sig, raw, payload, error)) return false;
        *shown = text;
        for (const DBC_VAL_ENUM_ENTRY &entry : sig.valList)
            if (entry.descript.trimmed().compare(text, Qt::CaseInsensitive) == 0) *shown = entry.descript;
        return true;
    }
    bool ok = false;
    double value = QLocale::c().toDouble(text, &ok);
    if (!ok) value = QLocale().toDouble(text, &ok);
    if (!ok)
    {
        *error = text.isEmpty() ? tr("No value to send for %1.").arg(sig.name)
                 : sig.valList.isEmpty()
                     ? tr("\"%1\" isn't a number.").arg(text)
                     : tr("\"%1\" isn't a number or one of %2's value names (%3).").arg(text, sig.name, valueNames(sig));
        return false;
    }
    if (!DbcEncode::encode(sig, value, payload, error, warning)) return false;
    *shown = QString::number(value, 'g', 12);
    if (!sig.unitName.trimmed().isEmpty()) *shown += " " + sig.unitName.trimmed();
    return true;
}

bool DashSender::rateAllows(const ControlSend &request, qint64 nowMs, QString *error, bool *heldBack)
{
    auto prune = [nowMs](QList<qint64> &times) {
        while (!times.isEmpty() && times.first() <= nowMs - 1000) times.removeFirst();
    };
    prune(allTimes);
    QList<qint64> &mine = controlTimes[request.control];
    prune(mine);
    if (request.release) return true; //letting go of a held button always gets through
    if (allTimes.size() >= TotalRate || mine.size() >= ControlRate) *heldBack = true;
    if (allTimes.size() >= TotalRate)
    {
        *error = tr("Held back: the dashboard sends at most %1 frames a second.").arg(TotalRate);
        return false;
    }
    if (mine.size() >= ControlRate)
    {
        *error = tr("Held back: one control sends at most %1 frames a second.").arg(ControlRate);
        return false;
    }
    return true;
}

ControlFrame DashSender::send(const ControlSend &request)
{
    ControlFrame out;
    if (!armed)
    {
        out.error = tr("The controls aren't armed.");
        return out;
    }
    const QString why = problem(request.ref);
    if (!why.isEmpty())
    {
        out.error = why;
        return out;
    }
    const qint64 nowMs = now();
    if (!rateAllows(request, nowMs, &out.error, &out.heldBack)) return out;

    out = build(request);
    if (!out.ok) return out;

    QString error;
    if (!sendFunction(out.frame, &error))
    {
        out.ok = false;
        out.error = error.isEmpty() ? tr("The connection didn't take the frame.") : error;
        return out;
    }
    allTimes.append(nowMs);
    controlTimes[request.control].append(nowMs);
    if (hub && request.logEach)
    {
        const QString who = request.name.isEmpty() ? QString() : request.name + ": ";
        const QString id = MessageRef::of(out.frame.frameId()).idText();
        hub->addControlEvent(out.assignments.isEmpty()
                                 ? tr("%1sent %2 (%3) on bus %4").arg(who, id, out.base).arg(request.ref.bus)
                                 : tr("%1sent %2 in %3 on bus %4").arg(who, out.assignments, id).arg(request.ref.bus),
                             "sent", out.frame.frameId());
    }
    return out;
}

bool DashSender::confirm(const QString &question)
{
    if (confirmFunction) return confirmFunction(question);
    QMessageBox box(QMessageBox::Question, tr("Send a Frame"), question, QMessageBox::Yes | QMessageBox::Cancel,
                    QApplication::activeWindow());
    box.button(QMessageBox::Yes)->setText(tr("Send"));
    box.setDefaultButton(QMessageBox::Cancel);
    return box.exec() == QMessageBox::Yes;
}
