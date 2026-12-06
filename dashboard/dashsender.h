#ifndef DASHSENDER_H
#define DASHSENDER_H

#include <QHash>
#include <QList>
#include <QObject>
#include <QSet>
#include <functional>
#include "can_structs.h"
#include "signalref.h"

class DBCHandler;
class SignalHub;
class DBC_SIGNAL;

//Another signal of the same message, set in the same frame (a keep-alive sets several)
struct ControlValue
{
    QString signal;       //its name in the message
    QString valueText;    //as ControlSend::valueText; blank keeps the base's value
};

//What a control asks to send: one signal's value, in the signal's message, on a bus
struct ControlSend
{
    QString control;      //which control asks (a key of its own): rate limits and confirmations are per control
    QString name;         //the control's title, for the event log
    SignalRef ref;        //the signal; ref.bus is the bus to send on and has to be 0 or more
    QString valueText;    //a number ("12.5", in the signal's unit) or a name from its value table ("On")
    bool release = false; //a held control let go: never held back by the rate limits
    QList<ControlValue> more;     //other signals of the message to set in the same frame
    bool blankKeepsBase = false;  //a blank valueText leaves the signal as the base has it (else it's an error)
    bool logEach = true;          //write the frame to the event log (a keep-alive logs starting and stopping)
};

//A frame built for a control, and what went into it
struct ControlFrame
{
    bool ok = false;
    bool heldBack = false; //refused by a rate limit (the error says which)
    QString error;        //why it wasn't built or sent
    QString warning;      //the value is outside the DBC's min/max (sent anyway)
    CommFrame frame;
    QString valueShown;   //"On", "12.5 km/h": the request's own signal; empty when blank kept the base
    QString assignments;  //every value set: "Gear = Drive", "Wake = 1, Node = 5"; empty when none were
    QString base;         //where the message's other signals came from (see baseText)
};

//The one place the dashboard sends frames from. Controls (buttons, toggles) ask it to send a signal's value; it
//builds the frame from the DBC, holds the armed state, applies the rate limits, sends through the function
//MainWindow gives it and writes each frame sent to the event log.
//
//- Nothing is sent while disarmed. Arming is the window's call (DashboardWindow::setControlsArmed); the window
//  disarms on everything that should stop sending (closing, edit mode, another file, review, a lost connection).
//- The message's other signals keep the bytes of the last frame of that message seen on that bus, which the control
//  watches through the hub (messageFor). Before one has been seen they take the DBC's start values, or 0.
//- ID, ID type, length and CAN FD (with bit rate switching) come from the DBC. A CAN FD payload is padded with
//  zeros to the next length CAN FD has (12, 16, 20, 24, 32, 48 or 64 bytes).
//- Rate limits: ControlRate frames a second for each control, TotalRate for the whole dashboard, over the last
//  second. A held button's release is never held back by its own limit, so a held value can always be undone.
class DashSender : public QObject
{
    Q_OBJECT
public:
    using SendFunction = std::function<bool(const CommFrame &frame, QString *error)>;
    using BusCheck = std::function<QString(int bus)>;               //why the bus can't send; empty if it can
    using ConfirmFunction = std::function<bool(const QString &question)>;

    static constexpr int ControlRate = 10; //frames a second, each control
    static constexpr int TotalRate = 50;   //frames a second, the whole dashboard

    DashSender(SignalHub *hub, DBCHandler *handler, QObject *parent = nullptr);

    void setSendFunction(SendFunction function) { sendFunction = std::move(function); }
    bool hasSendFunction() const { return bool(sendFunction); }
    void setBusCheck(BusCheck check) { busCheck = std::move(check); }
    void setConfirmFunction(ConfirmFunction function) { confirmFunction = std::move(function); }
    void setClock(std::function<qint64()> clock) { msClock = std::move(clock); } //for tests

    bool isArmed() const { return armed; }
    //reason: why it was disarmed, for the event log ("the window closed"); emits armedChanged when it changes
    void setArmed(bool on, const QString &reason = QString());

    //why a control on this signal can't send, armed or not: no bus, not in the DBC, a text signal, the bus can't
    //send (not connected, listen-only), nothing to send through. Empty if it can.
    QString problem(const SignalRef &ref) const;
    //why the bus can't send (the bus check's answer); empty if it can or there's no check
    QString busProblem(int bus) const { return busCheck ? busCheck(bus) : QString(); }
    //the message whose last frame the control's other signals come from (its ID on ref.bus); invalid if not found
    MessageRef messageFor(const SignalRef &ref) const;
    //"the last frame seen", "the DBC's start values" or "zeros", for the properties and the control
    QString baseText(const SignalRef &ref) const;

    //the frame a request would send, without sending it or checking the armed state and rate limits
    ControlFrame build(const ControlSend &request) const;
    //build and send: refused while disarmed, with a problem, or over a rate limit
    ControlFrame send(const ControlSend &request);

    //asks the user (or the test's function); held buttons ask once each time the controls are armed
    bool confirm(const QString &question);
    bool confirmedSinceArmed(const QString &control) const { return confirmed.contains(control); }
    void markConfirmed(const QString &control) { confirmed.insert(control); }

signals:
    void armedChanged(bool armed);

private:
    bool rateAllows(const ControlSend &request, qint64 now, QString *error, bool *heldBack);
    //writes one value into the payload; what it shows ("Drive", "12.5 km/h") or an error
    bool encodeValue(const DBC_SIGNAL &sig, const QString &text, QByteArray &payload, QString *shown,
                     QString *warning, QString *error) const;
    qint64 now() const;

    SignalHub *hub;
    DBCHandler *dbcHandler;
    SendFunction sendFunction;
    BusCheck busCheck;
    ConfirmFunction confirmFunction;
    std::function<qint64()> msClock;
    bool armed = false;
    QHash<QString, QList<qint64>> controlTimes; //sends in the last second, per control
    QList<qint64> allTimes;
    QSet<QString> confirmed;
};

#endif // DASHSENDER_H
