#ifndef DASHCONTROLS_H
#define DASHCONTROLS_H

#include <QPointer>
#include <QTime>
#include "dashsender.h"
#include "dashwidget.h"

//Base for the widgets that send frames (phase 7): a signal, the bus it's sent on (the signal's bus) and the values
//to send. Everything goes through the window's DashSender, which builds the frame, checks the armed state and the
//rate limits, and logs what was sent. While the controls are disarmed, or the control has a problem (no bus, not in
//the DBC, the bus can't send), it shows why and sends nothing.
class ControlWidget : public DashWidget
{
    Q_OBJECT
public:
    ControlWidget(const DashWidgetConfig &config, SignalHub *hub, QWidget *parent = nullptr);
    ~ControlWidget() override;

    void setSender(DashSender *sender);
    DashSender *sender() const { return snd; }
    QString controlKey() const; //its own key for the sender's rate limits and confirmations

    //why it can't send now (a problem, or not armed); empty when it can
    QString blockedText() const;
    bool canSendNow() const { return blockedText().isEmpty(); }
    //what it last sent ("On"), when (local time), and the last error (a refusal, a rate limit); empty if none
    QString lastSent() const { return lastShown; }
    QTime lastSentTime() const { return lastTime; }
    QString lastError() const { return lastErr; }
    //the line under the control: why it can't send, the last error, or what it last sent
    QString statusText() const;

    //sends one value (a number or a value name). askFirst: ask the user first (refused: nothing sent). True when
    //the frame went out.
    bool sendValue(const QString &valueText, bool release, bool askFirst);
    //what the confirmation asks before sending a value
    QString confirmQuestion(const QString &valueText, const QString &releaseText = QString()) const;

protected:
    void refreshValues() override;
    void configChanged() override;
    void aboutToDetach() override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    QString tooltipText() const override;
    void paintStatus(QPainter &p, const QRect &rect) const;
    QColor accentColour() const; //the face of a control that can send
    virtual void armedChanged(bool armed) { Q_UNUSED(armed); update(); }

private:
    void watchMessage(); //the message's last frame, for the other signals
    void unwatchMessage();

    QPointer<DashSender> snd;
    MessageRef watched;
    QString lastShown;
    QTime lastTime;
    QString lastErr;
};

//Sends a value when clicked. With a release value it's held: the press value goes out when pressed and the release
//value when let go (and when the controls are disarmed while it's held).
class ButtonWidget : public ControlWidget
{
    Q_OBJECT
public:
    ButtonWidget(const DashWidgetConfig &config, SignalHub *hub, QWidget *parent = nullptr);
    bool isMomentary() const { return !cfg.releaseValue().isEmpty(); }
    bool isHeld() const { return held; }
    //what the mouse does: press() and release() for a held button, click() for one that sends once
    void press();
    void release();
    void click();
    QString faceText() const;

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void armedChanged(bool armed) override;

private:
    QRect faceRect() const;
    bool held = false;
    bool pressedInside = false; //a click in progress (one that sends once)
};

//Switches a signal between two values: each click sends the other one. Shows what it last sent and the value on the
//bus.
class ToggleWidget : public ControlWidget
{
    Q_OBJECT
public:
    ToggleWidget(const DashWidgetConfig &config, SignalHub *hub, QWidget *parent = nullptr);
    bool hasState() const { return known; } //it has sent at least once
    bool isOn() const { return on; }
    void toggle();
    QString stateText() const; //"On", "Off" (the values), or "—" before the first send

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;

private:
    QRect switchRect() const;
    bool on = false;
    bool known = false;
};

#endif // DASHCONTROLS_H
