#ifndef DASHCONTROLS_H
#define DASHCONTROLS_H

#include <QPointer>
#include <QTime>
#include <QTimer>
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
    virtual QString statusText() const;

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
    void setLastError(const QString &error) { lastErr = error; }
    void clearLastSent() { lastShown.clear(); }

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

//Base for the slider and the number box: a number kept in a range (the widget's, else the DBC's) and on a step from
//its bottom (the widget's, else the DBC's factor). It sends once when let go, asking first if it should; or, set to
//send while held, it sends holdRate times a second for as long as it's held (asking once each time the controls are
//armed; the press that asks doesn't send) and the last value again when let go if that one wasn't sent.
class ValueControlWidget : public ControlWidget
{
    Q_OBJECT
public:
    ValueControlWidget(const DashWidgetConfig &config, SignalHub *hub, QWidget *parent = nullptr);
    void rangeOf(double *lo, double *hi) const;
    double stepSize() const;
    double snapped(double value) const; //into the range, onto a step
    //what it sends next: the value set on it, else the value on the bus, else the nearest to 0 in the range
    double value() const;
    bool hasSetValue() const { return touched; }
    void setValue(double value); //snapped; sends nothing
    QString valueShown() const;  //value() as the widget shows it, with its decimals and unit
    static QString numberText(double value); //for the sender: "12.5"
    bool isHolding() const { return holding; }
    int holdIntervalMs() const { return 1000 / cfg.holdRate(); }

    //what the mouse does. beginHold: send while held (false when it asked first or can't send); holdTick: one send
    //while held (the timer's); endHold: let go (sends the value when not sending while held)
    bool beginHold();
    bool beginHoldAt(double value); //set to this value first, if it doesn't ask
    virtual void holdTick();
    void endHold();
    bool sendNow(bool askFirst); //sends value()
    QString holdQuestion() const;

protected:
    void armedChanged(bool armed) override;
    void configChanged() override;
    bool sendNumber(double value, bool release, bool askFirst);
    void paintBusValue(QPainter &p, const QRect &rect) const;

private:
    void stopHold();
    QTimer holdTimer;
    double setVal = 0.0;
    bool touched = false;
    bool holding = false;
    double lastSentVal = 0.0;
    bool sentAny = false;
};

//A slider across the range: drag it to a value
class SliderWidget : public ValueControlWidget
{
    Q_OBJECT
public:
    SliderWidget(const DashWidgetConfig &config, SignalHub *hub, QWidget *parent = nullptr);
    double valueAt(int x) const; //the value under a point of the track, snapped
    QRect trackRect() const;

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    bool dragging = false;
};

//A number with - and + either side: each press steps it; a click on the number types one
class NumberBoxWidget : public ValueControlWidget
{
    Q_OBJECT
public:
    NumberBoxWidget(const DashWidgetConfig &config, SignalHub *hub, QWidget *parent = nullptr);
    //a press and let go of - (direction -1) or + (1); typing a number (false: not a number, or not sent)
    void pressStep(int direction);
    void releaseStep();
    bool enterValue(const QString &text);
    void holdTick() override; //while held: a step, then a send
    QRect minusRect() const;
    QRect plusRect() const;
    QRect numberRect() const;

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    int stepDirection = 0; //the button held: -1, 1, or 0 for none
};

//Keep-alive: sends its message every intervalMs while running, with the values set for its signals (the rest from
//the base, as for any control). A click starts it (asking first if it should) and stops it; disarming stops it. It
//counts against the rate limits like any control, and writes starting and stopping to the event log rather than
//every frame.
class KeepAliveWidget : public ControlWidget
{
    Q_OBJECT
public:
    KeepAliveWidget(const DashWidgetConfig &config, SignalHub *hub, QWidget *parent = nullptr);
    ~KeepAliveWidget() override;
    bool isRunning() const { return running; }
    int sentCount() const { return count; }
    int heldBackCount() const { return heldBack; }
    int timerInterval() const { return timer.interval(); }
    //what each frame asks for: a signal whose value is "counter" takes the counter's value for this frame
    ControlSend request() const;
    static bool isCounter(const QString &valueText); //"counter", any case
    //a counter's values for one of its signals: its lowest value to its highest (the DBC's range, else what its
    //bits hold), in steps of the factor; false if the signal can't count (a float, not found)
    bool counterRange(int index, double *lo, double *hi, double *step) const;
    double counterValue(int index) const; //what the counter of signal index sends next
    QString messageText() const;   //"0x500"
    QString valuesText() const;    //"Wake = 1, Node = 5", or where the values come from when none are set
    QString startQuestion() const;
    bool start();                  //false: it can't send, or the question was refused
    void stop(const QString &reason = QString());
    void toggleRunning();
    void tick();                   //one frame (the timer's)
    QString statusText() const override;

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void armedChanged(bool armed) override;
    void configChanged() override;
    void aboutToDetach() override;

private:
    QRect faceRect() const;
    void advanceCounters();
    QTimer timer;
    QList<qint64> counterSteps; //per signal: steps from its lowest value, for the next frame
    bool running = false;
    int count = 0;
    int heldBack = 0;
};

#endif // DASHCONTROLS_H
