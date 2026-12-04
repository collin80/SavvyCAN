#ifndef DASHGAUGES_H
#define DASHGAUGES_H

#include "dashwidget.h"

//A round dial with ticks, colour zones on the track, a needle and the value underneath
class GaugeWidget : public DashWidget
{
    Q_OBJECT
public:
    using DashWidget::DashWidget;
    bool advanceAnimation(qint64 ms) override;
    double needleValue() const; //where the needle points now (it eases towards the value)
    bool hasNeedle() const;

protected:
    void paintEvent(QPaintEvent *event) override;
    void configChanged() override { anim.reset(); }

private:
    void syncTarget() const;
    mutable AnimatedValue anim;
};

//A horizontal or vertical bar filled to the value, with the range ends and the value written beside it
class BarWidget : public DashWidget
{
    Q_OBJECT
public:
    using DashWidget::DashWidget;
    bool advanceAnimation(qint64 ms) override;
    double fillValue() const;
    //fill as fractions of the bar: from (0 = min end) to (1 = max end); bars over a range that spans zero fill from zero
    void fillSpan(double *from, double *to) const;

protected:
    void paintEvent(QPaintEvent *event) override;
    void configChanged() override { anim.reset(); }

private:
    void syncTarget() const;
    mutable AnimatedValue anim;
};

//A lamp: lit in the colour of the zone the value is in, or (without zones) in its lit colour whenever the value
//isn't 0. The value or its value-table name can be written underneath.
class IndicatorWidget : public DashWidget
{
    Q_OBJECT
public:
    using DashWidget::DashWidget;
    bool isLit() const;
    QColor lampColour() const; //the lit colour; invalid when off

protected:
    void paintEvent(QPaintEvent *event) override;
};

#endif // DASHGAUGES_H
