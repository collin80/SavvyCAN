#ifndef DASHGRAPH_H
#define DASHGRAPH_H

#include "dashwidget.h"

class QCustomPlot;

//A live strip chart of one or more signals over the last N seconds, ending at the newest frame. The legend shows
//each signal's current value. The plot takes no mouse input, so the widget's menu, double-click and edit mode work
//on it like on any other widget.
class GraphWidget : public DashWidget
{
    Q_OBJECT
public:
    GraphWidget(const DashWidgetConfig &config, SignalHub *hub, QWidget *parent = nullptr);
    ~GraphWidget() override;

    void refreshValues() override;
    QCustomPlot *plot() const { return plotView; }
    int lineCount() const;
    //a line's points as plotted: x in seconds before the newest frame (0 = newest), y the value
    QVector<QPointF> lineData(int line) const;
    QString legendText(int line) const;
    void yRange(double *min, double *max) const;
    static QColor lineColour(int line);

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void configChanged() override;
    void aboutToDetach() override;

private:
    void requestHistories();
    void releaseHistories();
    void rebuildLines();
    void placePlot();
    void applyTheme();

    QCustomPlot *plotView;
    QList<SignalRef> requested;
    int requestedMs = 0;
};

#endif // DASHGRAPH_H
