#ifndef TIMESCRUBBER_H
#define TIMESCRUBBER_H

#include <QWidget>
#include <algorithm>
#include <climits>

class QLabel;
class QSlider;
class QToolButton;

//The strip along the bottom of the dashboard for moving through the frame list by time: a slider over the
//FrameTimeline, buttons a second back and forward, the moment shown, and a Live button. Positions are microseconds
//from the oldest frame in the list. It only reports what the user does; DashboardWindow decides what to show.
class TimeScrubber : public QWidget
{
    Q_OBJECT
public:
    static constexpr qint64 StepUs = 1000000; //the back and forward buttons

    explicit TimeScrubber(QWidget *parent = nullptr);

    //the timeline's length; while live, the handle stays at its end
    void setLength(qint64 lengthUs);
    qint64 length() const { return lengthUs; }
    //live: the newest values (handle at the end, Live pressed); otherwise the handle is at positionUs
    void setLive(bool live);
    bool isLive() const { return live; }
    void setPosition(qint64 positionUs);
    qint64 position() const;
    void setTimeText(const QString &text);
    QString timeText() const;
    bool isDragging() const;

    QSlider *slider() const { return bar; } //for tests
    QToolButton *backButton() const { return back; }
    QToolButton *forwardButton() const { return forward; }
    QToolButton *liveButton() const { return liveToggle; }

signals:
    //the user moved the handle (dragging, clicking the bar, the keys or the buttons); done is false while dragging
    void scrubbed(qint64 positionUs, bool done);
    void liveRequested(); //Live pressed

private:
    void step(qint64 byUs);
    static int toSlider(qint64 us) { return int(std::min<qint64>(us / 1000, INT_MAX)); } //milliseconds
    qint64 lengthUs = 0;
    bool live = true;
    QSlider *bar;
    QToolButton *back;
    QToolButton *forward;
    QToolButton *liveToggle;
    QLabel *timeLabel;
};

#endif // TIMESCRUBBER_H
