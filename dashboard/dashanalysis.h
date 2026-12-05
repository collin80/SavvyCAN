#ifndef DASHANALYSIS_H
#define DASHANALYSIS_H

#include "dashwidget.h"

//Analysis widgets: they show many signals at once, or a signal's history in another shape than a line.

//Many alike signals (a battery's 96 cell voltages, 24 temperatures) as a grid of small bars. A header gives the
//lowest, highest, average and spread; the lowest and highest cells are outlined, and zones colour the bars.
class CellGridWidget : public DashWidget
{
    Q_OBJECT
public:
    using DashWidget::DashWidget;
    struct Stats
    {
        int count = 0;     //cells with a value
        double min = 0.0;
        double max = 0.0;
        double mean = 0.0;
        int minIndex = -1; //in the widget's signal list
        int maxIndex = -1;
        double spread() const { return max - min; }
    };
    Stats stats() const;
    //the bars' range: the widget's own, or else the values' lowest to highest with a margin
    void barRange(double *lo, double *hi) const;
    int columnsFor(int count, const QSize &area) const; //cells per row
    QString cellLabel(int index) const;                 //the number in its signal's name, or its place
    QString figureText(double value) const;             //formatted like the cells: decimals, no unit

protected:
    void paintEvent(QPaintEvent *event) override;
    QString tooltipText() const override;
};

//One signal against another (torque against RPM), each new value paired with the other's latest, as a trail over
//the last N seconds that fades with age. The newest point is marked.
class XYPlotWidget : public DashWidget
{
    Q_OBJECT
public:
    XYPlotWidget(const DashWidgetConfig &config, SignalHub *hub, QWidget *parent = nullptr);
    struct Point
    {
        double x = 0.0;
        double y = 0.0;
        double t = 0.0; //frame time, seconds
    };
    //pairs two histories (time, value): every time either changes, a point of both latest values
    static QVector<Point> pair(const QVector<QPointF> &xs, const QVector<QPointF> &ys);
    QVector<Point> points() const; //the trail, oldest first (up to the moment reviewed)
    void ranges(const QVector<Point> &pts, double *x0, double *x1, double *y0, double *y1) const;

protected:
    void paintEvent(QPaintEvent *event) override;
    void configChanged() override;
};

//Signals with states (gear, contactor, BMS state) as coloured bands over the last N seconds, a row each, labelled
//with the value table's names. A click on a band reviews that moment.
class TimelineWidget : public DashWidget
{
    Q_OBJECT
public:
    TimelineWidget(const DashWidgetConfig &config, SignalHub *hub, QWidget *parent = nullptr);
    struct Band
    {
        double from = 0.0; //frame time, seconds
        double to = 0.0;
        double value = 0.0;
        QString label;
        QColor colour;
    };
    QList<Band> bands(int row) const;
    void timeSpan(double *from, double *to) const; //what's shown, in frame time seconds
    bool timeAt(const QPoint &pos, double *seconds) const; //as last painted
    static QColor stateColour(double value);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void configChanged() override;

private:
    QRect bandArea; //as last painted
};

//How often a signal had each value over the last N seconds, as bars, with the current value marked
class HistogramWidget : public DashWidget
{
    Q_OBJECT
public:
    HistogramWidget(const DashWidgetConfig &config, SignalHub *hub, QWidget *parent = nullptr);
    struct Bin
    {
        double from = 0.0;
        double to = 0.0;
        int count = 0;
    };
    QList<Bin> bins() const;
    int sampleCount() const;
    //a round bin width for n values from min to max, no finer than the signal's resolution (0: any)
    static double autoBinWidth(double min, double max, int n, double resolution);
    static constexpr int MaxBins = 200;

protected:
    void paintEvent(QPaintEvent *event) override;
    void configChanged() override;

private:
    QVector<double> samples() const;
};

#endif // DASHANALYSIS_H
