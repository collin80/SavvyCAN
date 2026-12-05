#ifndef DASHEXTRAS_H
#define DASHEXTRAS_H

#include "dashwidget.h"

//Text with no signal: headings and notes on a page. No frame, so it sits on the page like a caption.
class LabelWidget : public DashWidget
{
    Q_OBJECT
public:
    LabelWidget(const DashWidgetConfig &config, SignalHub *hub, QWidget *parent = nullptr);
    QString shownText() const; //the text, or a hint to double-click when there's none
    Qt::Alignment alignment() const;
    //the largest pixel size (up to 200) at which the text, wrapped, fits the rect; the set size when there is one
    int pixelSizeFor(const QRect &rect) const;

protected:
    void paintEvent(QPaintEvent *event) override;
    QString tooltipText() const override;
};

//A dial that goes all the way round and wraps at 360°, for a heading or a steering angle: 0 at the top, clockwise.
//The needle takes the short way round when the value crosses 0/360.
class CompassWidget : public DashWidget
{
    Q_OBJECT
public:
    using DashWidget::DashWidget;
    bool advanceAnimation(qint64 ms) override;
    bool hasNeedle() const;
    double heading() const;              //where the needle points now, 0 to 360
    static double wrap360(double degrees); //into [0, 360)
    static QString pointName(double degrees); //N, NE, E ... the nearest of eight

protected:
    void paintEvent(QPaintEvent *event) override;
    void configChanged() override { anim.reset(); }

private:
    void syncTarget() const;
    mutable AnimatedValue anim;
};

#endif // DASHEXTRAS_H
