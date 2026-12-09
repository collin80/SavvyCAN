#include "dashgraph.h"
#include "qcustomplot.h"
#include <QMouseEvent>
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
    //lines wider than a pixel drawn piece by piece: as one polyline they took most of the GUI thread's time with a few
    //graphs of fast signals on a page (the joins between pieces are a little less neat, which doesn't show at 1.6 px)
    plotView->setPlottingHints(plotView->plottingHints() | QCP::phFastPolylines);
    plotView->xAxis->setLabel(tr("seconds"));
    cursorLine = new QCPItemStraightLine(plotView);
    cursorLine->point1->setCoords(0.0, 0.0);
    cursorLine->point2->setCoords(0.0, 1.0);
    cursorLine->setVisible(false);
    replotTimer.setSingleShot(true);
    connect(&replotTimer, &QTimer::timeout, this, [this]() {
        replotClock.restart();
        plotView->replot(QCustomPlot::rpQueuedReplot);
    });
    applyTheme();
    rebuildLines();
    holdHistory();
    placePlot();
    refreshValues();
}

void GraphWidget::configChanged()
{
    holdHistory();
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
    QColor cursor = palette().color(QPalette::Active, QPalette::Highlight);
    cursorLine->setPen(QPen(cursor, 1.4, Qt::DashLine));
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

void GraphWidget::xRange(double *min, double *max) const
{
    *min = plotView->xAxis->range().lower;
    *max = plotView->xAxis->range().upper;
}

bool GraphWidget::cursorShown() const
{
    return cursorLine->visible();
}

void GraphWidget::refreshValues()
{
    if (plotView->graphCount() != cfg.signalRefs.count()) rebuildLines();
    const double seconds = cfg.windowSeconds();
    const bool review = hub && hub->isReviewing();
    //live: the last N seconds up to the newest frame; reviewing: N seconds centred on the moment
    const double from = review ? -seconds / 2.0 : -seconds;
    const double to = review ? seconds / 2.0 : 0.0;
    const double anchor = hub ? double(hub->newestFrameTimeUs()) / 1e6 : 0.0;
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
                double x = pt.x() - anchor;
                if (x < from || x > to) continue;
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
        if (!v.found) name += " " + (ref.derived ? tr("(error)") : tr("(not found)"));
        else if (v.hasValue) name += ": " + DashFormat::valueText(v, cfg.decimals(), cfg.showUnit(), QString());
        graph->setName(name);
    }

    plotView->xAxis->setRange(from, to);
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
    cursorLine->setVisible(review);

    replot();
    update(); //title and its stale tag
}

void GraphWidget::replot()
{
    if (replotTimer.isActive()) return; //one is coming
    if (!replotClock.isValid() || replotClock.elapsed() >= ReplotMs)
    {
        replotClock.restart();
        plotView->replot(QCustomPlot::rpQueuedReplot);
        return;
    }
    replotTimer.start(int(ReplotMs - replotClock.elapsed()));
}

bool GraphWidget::timeAt(const QPoint &pos, double *seconds) const
{
    if (!hub) return false;
    const QPoint inPlot = plotView->mapFrom(this, pos);
    if (!plotView->axisRect()->rect().contains(inPlot)) return false;
    const double x = plotView->xAxis->pixelToCoord(inPlot.x());
    *seconds = double(hub->newestFrameTimeUs()) / 1e6 + x;
    return true;
}

void GraphWidget::mousePressEvent(QMouseEvent *event)
{
    double seconds = 0.0;
    if (!editMode() && event->button() == Qt::LeftButton && !cfg.signalRefs.isEmpty()
        && timeAt(event->position().toPoint(), &seconds))
    {
        emit timeClicked(seconds, primaryValue().info.messageId);
        event->accept();
        return;
    }
    DashWidget::mousePressEvent(event);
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
