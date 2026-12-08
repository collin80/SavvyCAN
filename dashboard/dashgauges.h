#ifndef DASHGAUGES_H
#define DASHGAUGES_H

#include "dashwidget.h"

//A round dial with ticks, colour zones on the track, a needle and the value underneath. Up to two more signals
//get needles of their own colours on the same dial (actual and target, say), named in a legend.
class GaugeWidget : public DashWidget
{
    Q_OBJECT
public:
    using DashWidget::DashWidget;
    static constexpr int MaxNeedles = 3;
    bool advanceAnimation(qint64 ms) override;
    int needleCount() const; //one per signal, up to MaxNeedles
    double needleValue(int needle = 0) const; //where a needle points now (it eases towards the value)
    bool hasNeedle(int needle = 0) const;
    QColor needleColour(int needle) const; //the first: its zone colour; the others: their own
    static QColor extraNeedleColour(int needle);

protected:
    void paintEvent(QPaintEvent *event) override;
    void configChanged() override { anims.clear(); }

private:
    void syncTarget() const;
    mutable QVector<AnimatedValue> anims;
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
