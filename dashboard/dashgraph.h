#ifndef DASHGRAPH_H
#define DASHGRAPH_H

#include "dashwidget.h"
#include <QElapsedTimer>
#include <QTimer>

class QCustomPlot;
class QCPItemStraightLine;

//A live strip chart of one or more signals over the last N seconds, ending at the newest frame. The legend shows
//each signal's current value. When the dashboard reviews a moment in a log, the graph shows the N seconds around
//that moment with a line at it; a click on the plot picks a moment. The plot itself takes no mouse input, so the
//widget's menu, double-click and edit mode work on it like on any other widget.
class GraphWidget : public DashWidget
{
    Q_OBJECT
public:
    GraphWidget(const DashWidgetConfig &config, SignalHub *hub, QWidget *parent = nullptr);

    void refreshValues() override;
    QCustomPlot *plot() const { return plotView; }
    int lineCount() const;
    //a line's points as plotted: x in seconds from the newest frame (or the moment reviewed), y the value
    QVector<QPointF> lineData(int line) const;
    QString legendText(int line) const;
    void yRange(double *min, double *max) const;
    void xRange(double *min, double *max) const;
    bool cursorShown() const; //the line at the moment reviewed
    //the moment a click here (widget coordinates) picks, in frame time seconds; false when not on the plot
    bool timeAt(const QPoint &pos, double *seconds) const;
    static QColor lineColour(int line);

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void configChanged() override;

private:
    void rebuildLines();
    void placePlot();
    void applyTheme();
    void replot();

    QCustomPlot *plotView;
    QCPItemStraightLine *cursorLine;
    QElapsedTimer replotClock;
    QTimer replotTimer; //at most 10 replots a second, however often values come
    static constexpr int ReplotMs = 100;
};

#endif // DASHGRAPH_H
