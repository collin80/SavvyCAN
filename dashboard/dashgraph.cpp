#include "dashgraph.h"
#include "qcustomplot.h"
#include <QPainter>
#include <cmath>

GraphWidget::GraphWidget(const DashWidgetConfig &config, SignalHub *hub, QWidget *parent)
    : DashWidget(config, hub, parent)
{
    plotView = new QCustomPlot(this);
    plotView->setAttribute(Qt::WA_TransparentForMouseEvents); //menu, double-click and edit mode go to the widget
    plotView->setNoAntialiasingOnDrag(true);
    plotView->legend->setVisible(true);
    plotView->axisRect()->insetLayout()->setInsetAlignment(0, Qt::AlignTop | Qt::AlignLeft);
    QFont legendFont = font();
    if (legendFont.pointSizeF() > 0) legendFont.setPointSizeF(legendFont.pointSizeF() * 0.9);
    plotView->legend->setFont(legendFont);
    plotView->legend->setRowSpacing(0);
    plotView->xAxis->setLabel(tr("seconds"));
    applyTheme();
    rebuildLines();
    requestHistories();
    placePlot();
    refreshValues();
}

GraphWidget::~GraphWidget()
{
    releaseHistories();
}

void GraphWidget::aboutToDetach()
{
    releaseHistories();
}

void GraphWidget::requestHistories()
{
    if (!hub) return;
    requested = cfg.signalRefs;
    requestedMs = cfg.windowSeconds() * 1000;
    for (const SignalRef &ref : requested) hub->requestHistory(ref, requestedMs);
}

void GraphWidget::releaseHistories()
{
    if (hub)
        for (const SignalRef &ref : requested) hub->releaseHistory(ref, requestedMs);
    requested.clear();
    requestedMs = 0;
}

void GraphWidget::configChanged()
{
    releaseHistories();
    requestHistories();
    rebuildLines();
    refreshValues();
}

QColor GraphWidget::lineColour(int line)
{
    static const QColor colours[] = {QColor(0x1f, 0x77, 0xd4), QColor(0xe0, 0x6c, 0x1a), QColor(0x2e, 0xa0, 0x43),
                                     QColor(0xc8, 0x32, 0x3c), QColor(0x8a, 0x4f, 0xc9), QColor(0x0f, 0x9b, 0xa6),
                                     QColor(0xb8, 0x8a, 0x00), QColor(0xd0, 0x4f, 0x9a)};
    return colours[std::abs(line) % 8];
}

void GraphWidget::applyTheme()
{
    const QColor text = palette().color(QPalette::Active, QPalette::Text);
    QColor faint = text;
    faint.setAlphaF(0.15);
    plotView->setBackground(palette().brush(QPalette::Base));
    plotView->axisRect()->setBackground(palette().brush(QPalette::Base));
    for (QCPAxis *axis : {plotView->xAxis, plotView->yAxis})
    {
        axis->setBasePen(QPen(faint));
        axis->setTickPen(QPen(faint));
        axis->setSubTickPen(QPen(faint));
        axis->setTickLabelColor(text);
        axis->setLabelColor(text);
        axis->grid()->setPen(QPen(faint, 1, Qt::DotLine));
    }
    QColor legendBack = palette().color(QPalette::Base);
    legendBack.setAlphaF(0.8);
    plotView->legend->setBrush(legendBack);
    plotView->legend->setBorderPen(QPen(faint));
    plotView->legend->setTextColor(text);
}

void GraphWidget::rebuildLines()
{
    plotView->clearGraphs();
    for (int i = 0; i < cfg.signalRefs.count(); i++)
    {
        QCPGraph *graph = plotView->addGraph();
        graph->setPen(QPen(lineColour(i), 1.6));
        graph->setName(cfg.signalRefs[i].displayName());
    }
}

int GraphWidget::lineCount() const
{
    return plotView->graphCount();
}

QVector<QPointF> GraphWidget::lineData(int line) const
{
    QVector<QPointF> points;
    if (line < 0 || line >= plotView->graphCount()) return points;
    QSharedPointer<QCPGraphDataContainer> data = plotView->graph(line)->data();
    for (auto it = data->constBegin(); it != data->constEnd(); ++it) points.append(QPointF(it->key, it->value));
    return points;
}

QString GraphWidget::legendText(int line) const
{
    if (line < 0 || line >= plotView->graphCount()) return QString();
    return plotView->graph(line)->name();
}

void GraphWidget::yRange(double *min, double *max) const
{
    *min = plotView->yAxis->range().lower;
    *max = plotView->yAxis->range().upper;
}

void GraphWidget::refreshValues()
{
    if (plotView->graphCount() != cfg.signalRefs.count()) rebuildLines();
    const double seconds = cfg.windowSeconds();
    const double newest = hub ? double(hub->newestFrameTimeUs()) / 1e6 : 0.0;
    double lo = std::numeric_limits<double>::max(), hi = std::numeric_limits<double>::lowest();

    for (int i = 0; i < cfg.signalRefs.count(); i++)
    {
        const SignalRef &ref = cfg.signalRefs[i];
        SignalValue v = hub ? hub->value(ref) : SignalValue();
        QCPGraph *graph = plotView->graph(i);

        QVector<double> keys, values;
        if (hub)
        {
            const QVector<QPointF> points = hub->history(ref);
            keys.reserve(points.size());
            values.reserve(points.size());
            for (const QPointF &pt : points)
            {
                double x = pt.x() - newest;
                if (x < -seconds) continue;
                keys.append(x);
                values.append(pt.y());
                lo = std::min(lo, pt.y());
                hi = std::max(hi, pt.y());
            }
        }
        graph->setData(keys, values, false); //frames from different buses can arrive slightly out of order

        QColor colour = lineColour(i);
        if (!v.found || (hub && hub->isStale(ref, cfg.staleMs))) colour.setAlphaF(0.35);
        graph->setPen(QPen(colour, 1.6));

        QString name = ref.displayName();
        if (!v.found) name += " " + tr("(not found)");
        else if (v.hasValue) name += ": " + DashFormat::valueText(v, cfg.decimals(), cfg.showUnit(), QString());
        graph->setName(name);
    }

    plotView->xAxis->setRange(-seconds, 0.0);
    if (cfg.hasRange())
    {
        plotView->yAxis->setRange(std::min(cfg.rangeMin(), cfg.rangeMax()), std::max(cfg.rangeMin(), cfg.rangeMax()));
    }
    else if (lo <= hi)
    {
        double pad = (hi - lo) * 0.08;
        if (pad == 0.0) pad = std::max(1.0, std::fabs(hi) * 0.1);
        plotView->yAxis->setRange(lo - pad, hi + pad);
    }
    else plotView->yAxis->setRange(0.0, 1.0);

    plotView->replot(QCustomPlot::rpQueuedReplot);
    update(); //title and its stale tag
}

void GraphWidget::placePlot()
{
    const QRect area = contentsRect().adjusted(4, 4, -4, -4);
    const int titleHeight = QFontMetrics(font()).height() + 2;
    plotView->setGeometry(area.left(), area.top() + titleHeight, area.width(), std::max(0, area.height() - titleHeight));
}

void GraphWidget::resizeEvent(QResizeEvent *event)
{
    placePlot();
    DashWidget::resizeEvent(event);
}

void GraphWidget::paintEvent(QPaintEvent *event)
{
    QFrame::paintEvent(event);
    QPainter p(this);
    p.setRenderHint(QPainter::TextAntialiasing);
    const QRect area = contentsRect().adjusted(8, 4, -8, -6);
    if (area.width() < 8 || area.height() < 8) return;
    paintTitle(p, area);
}
