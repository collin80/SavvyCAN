#include "dashanalysis.h"
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <cmath>
#include <limits>

namespace {
const QColor LowColour(0x3b, 0x8e, 0xd0);
const QColor HighColour(0xd0, 0x40, 0x40);

//axis numbers along a range, at most about maxTicks
void tickMarks(double lo, double hi, int maxTicks, QList<double> *ticks, double *step)
{
    *ticks = DashFormat::niceTicks(lo, hi, std::max(2, maxTicks));
    *step = ticks->size() >= 2 ? (*ticks)[1] - (*ticks)[0] : std::max(1e-9, hi - lo);
}

void fitRange(double lo, double hi, double *outLo, double *outHi)
{
    if (!(lo <= hi))
    {
        *outLo = 0.0;
        *outHi = 1.0;
        return;
    }
    double pad = (hi - lo) * 0.06;
    if (pad == 0.0) pad = std::max(1.0, std::fabs(hi) * 0.05);
    *outLo = lo - pad;
    *outHi = hi + pad;
}

QColor faintColour(const QColor &text, double alpha)
{
    QColor c = text;
    c.setAlphaF(alpha);
    return c;
}
}

// ---------- cell grid ----------

CellGridWidget::Stats CellGridWidget::stats() const
{
    Stats s;
    if (!hub) return s;
    double sum = 0.0;
    for (int i = 0; i < cfg.signalRefs.size(); i++)
    {
        const SignalValue v = hub->value(cfg.signalRefs[i]);
        if (!v.found || !v.hasValue || v.info.isString) continue;
        if (s.count == 0 || v.value < s.min)
        {
            s.min = v.value;
            s.minIndex = i;
        }
        if (s.count == 0 || v.value > s.max)
        {
            s.max = v.value;
            s.maxIndex = i;
        }
        sum += v.value;
        s.count++;
    }
    if (s.count > 0) s.mean = sum / s.count;
    return s;
}

void CellGridWidget::barRange(double *lo, double *hi) const
{
    if (cfg.hasRange() && cfg.rangeMax() > cfg.rangeMin())
    {
        *lo = cfg.rangeMin();
        *hi = cfg.rangeMax();
        return;
    }
    //fitted: the differences between cells are what matter, so the bars span the values seen
    const Stats s = stats();
    if (s.count == 0)
    {
        *lo = 0.0;
        *hi = 1.0;
        return;
    }
    double spread = s.spread();
    if (spread <= 0.0) spread = std::max(std::fabs(s.max) * 0.02, 1e-6);
    *lo = s.min - spread * 0.5;
    *hi = s.max + spread * 0.25;
}

int CellGridWidget::columnsFor(int count, const QSize &area) const
{
    if (count <= 0) return 1;
    if (cfg.flagColumns() > 0) return std::min(cfg.flagColumns(), count);
    //cells a little taller than wide, as large as they can be
    int best = 1;
    double bestScore = -1.0;
    for (int c = 1; c <= count; c++)
    {
        const int rows = (count + c - 1) / c;
        const double w = double(area.width()) / c, h = double(area.height()) / rows;
        const double score = std::min(w, h / 1.3);
        if (score > bestScore + 0.01)
        {
            bestScore = score;
            best = c;
        }
    }
    return best;
}

QString CellGridWidget::cellLabel(int index) const
{
    if (index < 0 || index >= cfg.signalRefs.size()) return QString();
    const int n = nameNumber(cfg.signalRefs[index].signal);
    return QString::number(n >= 0 ? n : index + 1);
}

QString CellGridWidget::figureText(double value) const
{
    SignalValue v = hub && !cfg.signalRefs.isEmpty() ? hub->value(cfg.signalRefs.first()) : SignalValue();
    v.found = true;
    v.hasValue = true;
    v.value = value;
    v.text.clear();
    return DashFormat::numberText(v, cfg.decimals());
}

QString CellGridWidget::tooltipText() const
{
    QStringList lines;
    lines << "<b>" + titleText().toHtmlEscaped() + "</b>";
    if (!cfg.signalPattern().isEmpty()) lines << tr("Signals matching %1").arg(cfg.signalPattern().toHtmlEscaped());
    lines << (cfg.signalRefs.size() == 1 ? tr("1 cell") : tr("%1 cells").arg(cfg.signalRefs.size()));
    const Stats s = stats();
    if (s.count > 0)
    {
        lines << tr("Lowest: %1 (%2)").arg(figureText(s.min), cfg.signalRefs[s.minIndex].signal.toHtmlEscaped());
        lines << tr("Highest: %1 (%2)").arg(figureText(s.max), cfg.signalRefs[s.maxIndex].signal.toHtmlEscaped());
        lines << tr("Average: %1, spread %2").arg(figureText(s.mean), figureText(s.spread()));
    }
    int missing = 0;
    for (const SignalRef &ref : cfg.signalRefs) missing += hub && !hub->value(ref).found ? 1 : 0;
    if (missing > 0) lines << tr("%1 not in the loaded DBC files").arg(missing);
    return lines.join("<br>");
}

void CellGridWidget::paintEvent(QPaintEvent *event)
{
    QFrame::paintEvent(event);
    QPainter p(this);
    p.setRenderHint(QPainter::TextAntialiasing);
    const QRect area = contentsRect().adjusted(8, 4, -8, -6);
    if (area.width() < 16 || area.height() < 16) return;
    QRect rest = paintTitle(p, area);
    const int n = int(cfg.signalRefs.size());
    if (n == 0)
    {
        p.setPen(dimColour());
        p.drawText(rest, Qt::AlignCenter, tr("No signals chosen"));
        return;
    }
    const bool dim = isStale();
    const Stats s = stats();

    //header: lowest, highest, average, spread
    QFont small = font();
    small.setPixelSize(std::clamp(rest.height() / 10, 8, 13));
    QFontMetrics sfm(small);
    if (rest.height() > sfm.height() * 3)
    {
        p.setFont(small);
        const QRect header(rest.left(), rest.top(), rest.width(), sfm.height());
        const QString unit = DashFormat::unitText(hub ? hub->value(cfg.signalRefs.first()) : SignalValue(),
                                                  cfg.showUnit(), cfg.unitOverride());
        QList<QPair<QString, QColor>> parts;
        if (s.count > 0)
        {
            parts << qMakePair(tr("Min %1 (#%2)").arg(figureText(s.min), cellLabel(s.minIndex)), LowColour)
                  << qMakePair(tr("Max %1 (#%2)").arg(figureText(s.max), cellLabel(s.maxIndex)), HighColour)
                  << qMakePair(tr("Avg %1").arg(figureText(s.mean)), textColour())
                  << qMakePair(tr("Δ %1 %2").arg(figureText(s.spread()), unit).trimmed(), textColour());
        }
        else parts << qMakePair(tr("No values yet"), dimColour());
        int x = header.left();
        for (const auto &part : parts)
        {
            const int w = sfm.horizontalAdvance(part.first);
            if (x + w > header.right() + 1) break;
            p.setPen(dim ? dimColour() : part.second);
            p.drawText(QRect(x, header.top(), w, header.height()), Qt::AlignLeft | Qt::AlignVCenter, part.first);
            x += w + sfm.horizontalAdvance("    ");
        }
        rest.setTop(header.bottom() + 4);
    }

    const int cols = columnsFor(n, rest.size());
    const int rows = (n + cols - 1) / cols;
    const double cw = double(rest.width()) / cols, ch = double(rest.height()) / rows;
    double lo, hi;
    barRange(&lo, &hi);
    QFont cellFont = font();
    cellFont.setPixelSize(std::clamp(int(std::min(ch * 0.22, cw * 0.28)), 6, 12));
    QFontMetrics cfm(cellFont);
    const bool labels = ch >= cfm.height() * 1.6 && cw >= cfm.horizontalAdvance("000");
    const bool values = labels && ch >= cfm.height() * 2.6 && cw >= cfm.horizontalAdvance(figureText(hi)) + 4;
    QColor barColour = palette().color(QPalette::Active, QPalette::Highlight);
    p.setFont(cellFont);
    p.setRenderHint(QPainter::Antialiasing);
    for (int i = 0; i < n; i++)
    {
        const QRectF cell(rest.left() + (i % cols) * cw + 1, rest.top() + (i / cols) * ch + 1, cw - 2, ch - 2);
        const SignalValue v = hub ? hub->value(cfg.signalRefs[i]) : SignalValue();
        p.setPen(QPen(faintColour(textColour(), 0.18), 1));
        p.setBrush(Qt::NoBrush);
        p.drawRect(cell);
        if (v.found && v.hasValue && !v.info.isString)
        {
            const double f = DashFormat::fraction(v.value, lo, hi);
            QColor fill = barColour;
            QColor zone;
            if (DashFormat::zoneColour(cfg.zones(), v.value, &zone)) fill = zone;
            if (dim) fill = dimColour();
            fill.setAlphaF(0.75);
            const QRectF bar(cell.left() + 1, cell.bottom() - (cell.height() - 1) * f, cell.width() - 2, (cell.height() - 1) * f);
            p.fillRect(bar, fill);
        }
        if (!dim && (i == s.minIndex || i == s.maxIndex) && s.count > 1)
        {
            p.setPen(QPen(i == s.minIndex ? LowColour : HighColour, 2));
            p.drawRect(cell.adjusted(1, 1, -1, -1));
        }
        if (labels)
        {
            p.setPen(v.found ? (dim ? dimColour() : textColour()) : QColor(200, 60, 60));
            p.drawText(cell.adjusted(3, 1, -2, 0), Qt::AlignLeft | Qt::AlignTop, cellLabel(i));
        }
        if (values && v.hasValue)
        {
            p.setPen(dim ? dimColour() : textColour());
            p.drawText(cell.adjusted(2, 0, -2, -2), Qt::AlignHCenter | Qt::AlignBottom, figureText(v.value));
        }
    }
}

// ---------- XY plot ----------

XYPlotWidget::XYPlotWidget(const DashWidgetConfig &config, SignalHub *hub, QWidget *parent)
    : DashWidget(config, hub, parent)
{
    holdHistory();
}

void XYPlotWidget::configChanged()
{
    holdHistory();
}

QVector<XYPlotWidget::Point> XYPlotWidget::pair(const QVector<QPointF> &xs, const QVector<QPointF> &ys)
{
    QVector<Point> out;
    int i = 0, j = 0;
    bool haveX = false, haveY = false;
    double lastX = 0.0, lastY = 0.0;
    while (i < xs.size() || j < ys.size())
    {
        //the next moment either changes; both, when they come in the same frame, give one point
        double t = std::numeric_limits<double>::max();
        if (i < xs.size()) t = std::min(t, xs[i].x());
        if (j < ys.size()) t = std::min(t, ys[j].x());
        while (i < xs.size() && xs[i].x() == t)
        {
            lastX = xs[i].y();
            haveX = true;
            i++;
        }
        while (j < ys.size() && ys[j].x() == t)
        {
            lastY = ys[j].y();
            haveY = true;
            j++;
        }
        if (haveX && haveY) out.append({lastX, lastY, t});
    }
    return out;
}

QVector<XYPlotWidget::Point> XYPlotWidget::points() const
{
    if (!hub || cfg.signalRefs.size() < 2) return {};
    QVector<Point> all = pair(hub->history(cfg.signalRefs[0]), hub->history(cfg.signalRefs[1]));
    //a trail up to now, or up to the moment reviewed
    const double now = double(hub->newestFrameTimeUs()) / 1e6;
    const double from = now - cfg.windowSeconds();
    QVector<Point> trail;
    for (const Point &pt : all)
        if (pt.t >= from && pt.t <= now) trail.append(pt);
    return trail;
}

void XYPlotWidget::ranges(const QVector<Point> &pts, double *x0, double *x1, double *y0, double *y1) const
{
    double xl = std::numeric_limits<double>::max(), xh = std::numeric_limits<double>::lowest();
    double yl = xl, yh = xh;
    for (const Point &pt : pts)
    {
        xl = std::min(xl, pt.x);
        xh = std::max(xh, pt.x);
        yl = std::min(yl, pt.y);
        yh = std::max(yh, pt.y);
    }
    if (cfg.hasXRange() && cfg.xRangeMax() > cfg.xRangeMin())
    {
        *x0 = cfg.xRangeMin();
        *x1 = cfg.xRangeMax();
    }
    else fitRange(xl, xh, x0, x1);
    if (cfg.hasRange() && cfg.rangeMax() > cfg.rangeMin())
    {
        *y0 = cfg.rangeMin();
        *y1 = cfg.rangeMax();
    }
    else fitRange(yl, yh, y0, y1);
}

void XYPlotWidget::paintEvent(QPaintEvent *event)
{
    QFrame::paintEvent(event);
    QPainter p(this);
    p.setRenderHint(QPainter::TextAntialiasing);
    const QRect area = contentsRect().adjusted(8, 4, -8, -6);
    if (area.width() < 24 || area.height() < 24) return;
    const QRect rest = paintTitle(p, area);
    if (cfg.signalRefs.size() < 2)
    {
        p.setPen(dimColour());
        p.drawText(rest, Qt::AlignCenter, tr("Needs two signals: X, then Y"));
        return;
    }
    const QVector<Point> pts = points();
    double x0, x1, y0, y1;
    ranges(pts, &x0, &x1, &y0, &y1);

    QFont small = font();
    small.setPixelSize(std::clamp(rest.height() / 14, 7, 11));
    QFontMetrics sfm(small);
    p.setFont(small);
    QList<double> xt, yt;
    double xs, ys;
    tickMarks(x0, x1, std::max(2, rest.width() / 70), &xt, &xs);
    tickMarks(y0, y1, std::max(2, rest.height() / 35), &yt, &ys);
    int yLabelW = 0;
    for (double t : yt) yLabelW = std::max(yLabelW, sfm.horizontalAdvance(DashFormat::tickLabel(t, ys)));
    const QRect plot(rest.left() + yLabelW + 6, rest.top() + 2, rest.width() - yLabelW - 8,
                     rest.height() - sfm.height() * 2 - 6);
    if (plot.width() < 10 || plot.height() < 10) return;
    auto toPx = [&](double x, double y) {
        return QPointF(plot.left() + (x - x0) / (x1 - x0) * plot.width(), plot.bottom() - (y - y0) / (y1 - y0) * plot.height());
    };

    //grid and axis numbers
    const QColor faint = faintColour(textColour(), 0.15);
    p.setPen(QPen(faint, 1, Qt::DotLine));
    for (double t : xt)
    {
        const double px = toPx(t, y0).x();
        if (px < plot.left() - 0.5 || px > plot.right() + 0.5) continue;
        p.drawLine(QPointF(px, plot.top()), QPointF(px, plot.bottom()));
    }
    for (double t : yt)
    {
        const double py = toPx(x0, t).y();
        if (py < plot.top() - 0.5 || py > plot.bottom() + 0.5) continue;
        p.drawLine(QPointF(plot.left(), py), QPointF(plot.right(), py));
    }
    p.setPen(QPen(faintColour(textColour(), 0.35), 1));
    p.drawRect(plot);
    p.setPen(dimColour());
    for (double t : xt)
    {
        const double px = toPx(t, y0).x();
        if (px < plot.left() - 0.5 || px > plot.right() + 0.5) continue;
        const QString label = DashFormat::tickLabel(t, xs);
        p.drawText(QRectF(px - 40, plot.bottom() + 2, 80, sfm.height()), Qt::AlignHCenter | Qt::AlignTop, label);
    }
    for (double t : yt)
    {
        const double py = toPx(x0, t).y();
        if (py < plot.top() - 0.5 || py > plot.bottom() + 0.5) continue;
        p.drawText(QRectF(rest.left(), py - sfm.height() / 2.0, yLabelW + 2, sfm.height()), Qt::AlignRight | Qt::AlignVCenter,
                   DashFormat::tickLabel(t, ys));
    }
    //axis names: X under the numbers, Y in the top left corner of the plot
    const SignalValue vx = hub ? hub->value(cfg.signalRefs[0]) : SignalValue();
    const SignalValue vy = hub ? hub->value(cfg.signalRefs[1]) : SignalValue();
    auto axisName = [](const SignalRef &ref, const SignalValue &v) {
        return v.info.unit.isEmpty() ? ref.displayName() : QString("%1 (%2)").arg(ref.displayName(), v.info.unit);
    };
    p.drawText(QRect(plot.left(), plot.bottom() + 2 + sfm.height(), plot.width(), sfm.height()), Qt::AlignRight | Qt::AlignVCenter,
               sfm.elidedText(tr("X: %1").arg(axisName(cfg.signalRefs[0], vx)), Qt::ElideRight, plot.width()));

    //the trail: older segments fainter
    const bool dim = isStale();
    QColor line = palette().color(QPalette::Active, QPalette::Highlight);
    if (dim) line = dimColour();
    p.setRenderHint(QPainter::Antialiasing);
    p.save();
    p.setClipRect(plot.adjusted(-1, -1, 1, 1));
    const double newest = pts.isEmpty() ? 0.0 : pts.last().t;
    const double span = std::max(1e-6, double(cfg.windowSeconds()));
    for (int k = 1; k < pts.size(); k++)
    {
        const double age = std::clamp((newest - pts[k].t) / span, 0.0, 1.0);
        QColor c = line;
        c.setAlphaF(0.12 + 0.88 * (1.0 - age));
        p.setPen(QPen(c, 1.6));
        p.drawLine(toPx(pts[k - 1].x, pts[k - 1].y), toPx(pts[k].x, pts[k].y));
    }
    if (pts.size() == 1)
    {
        p.setPen(Qt::NoPen);
        p.setBrush(line);
        p.drawEllipse(toPx(pts[0].x, pts[0].y), 2.0, 2.0);
    }
    if (!pts.isEmpty())
    {
        const QPointF at = toPx(pts.last().x, pts.last().y);
        p.setPen(QPen(palette().color(QPalette::Base), 2));
        p.setBrush(dim ? dimColour() : HighColour);
        p.drawEllipse(at, 5.0, 5.0);
    }
    p.restore();
    //the newest pair in words, and Y's name
    p.setPen(dim ? dimColour() : textColour());
    QString now = axisName(cfg.signalRefs[1], vy);
    if (!pts.isEmpty())
    {
        SignalValue a = vx, b = vy;
        a.value = pts.last().x;
        b.value = pts.last().y;
        a.text.clear();
        b.text.clear();
        now = tr("Y: %1   now %2, %3").arg(axisName(cfg.signalRefs[1], vy), DashFormat::numberText(a, cfg.decimals()),
                                           DashFormat::numberText(b, cfg.decimals()));
    }
    else now = tr("Y: %1").arg(now);
    p.drawText(plot.adjusted(4, 2, -4, 0), Qt::AlignLeft | Qt::AlignTop, sfm.elidedText(now, Qt::ElideRight, plot.width() - 8));
}

// ---------- state timeline ----------

TimelineWidget::TimelineWidget(const DashWidgetConfig &config, SignalHub *hub, QWidget *parent)
    : DashWidget(config, hub, parent)
{
    holdHistory();
}

void TimelineWidget::configChanged()
{
    holdHistory();
}

QColor TimelineWidget::stateColour(double value)
{
    static const QColor colours[] = {QColor(0x4e, 0x79, 0xa7), QColor(0xf2, 0x8e, 0x2b), QColor(0x59, 0xa1, 0x4f),
                                     QColor(0xe1, 0x57, 0x59), QColor(0x76, 0xb7, 0xb2), QColor(0xed, 0xc9, 0x48),
                                     QColor(0xb0, 0x7a, 0xa1), QColor(0xff, 0x9d, 0xa7), QColor(0x9c, 0x75, 0x5f),
                                     QColor(0xba, 0xb0, 0xac)};
    const qint64 k = std::llround(value);
    const int n = int(sizeof(colours) / sizeof(colours[0]));
    return colours[int(((k % n) + n) % n)];
}

void TimelineWidget::timeSpan(double *from, double *to) const
{
    const double now = hub ? double(hub->newestFrameTimeUs()) / 1e6 : 0.0;
    const double w = cfg.windowSeconds();
    if (hub && hub->isReviewing())
    {
        *from = now - w / 2.0;
        *to = now + w / 2.0;
    }
    else
    {
        *from = now - w;
        *to = now;
    }
}

QList<TimelineWidget::Band> TimelineWidget::bands(int row) const
{
    QList<Band> list;
    if (!hub || row < 0 || row >= cfg.signalRefs.size()) return list;
    const SignalRef &ref = cfg.signalRefs[row];
    const SignalValue v = hub->value(ref);
    const QVector<QPointF> points = hub->history(ref);
    double from, to;
    timeSpan(&from, &to);
    for (int i = 0; i < points.size(); i++)
    {
        const double value = points[i].y();
        if (!list.isEmpty() && list.last().value == value) continue; //the same state goes on
        if (!list.isEmpty()) list.last().to = points[i].x();
        Band b;
        b.from = points[i].x();
        b.to = to;
        b.value = value;
        list.append(b);
    }
    //clipped to what's shown, then named and coloured
    QList<Band> shown;
    for (Band b : list)
    {
        b.from = std::max(b.from, from);
        b.to = std::min(b.to, to);
        if (b.to <= b.from) continue;
        SignalValue named = v;
        named.value = b.value;
        named.text.clear();
        if (v.info.hasValueTable && v.info.factor != 0.0)
            named.text = hub->valueName(ref, std::llround((b.value - v.info.bias) / v.info.factor));
        b.label = named.text.isEmpty() ? DashFormat::numberText(named, cfg.decimals()) : named.text;
        if (!DashFormat::zoneColour(cfg.zones(), b.value, &b.colour)) b.colour = stateColour(b.value);
        shown.append(b);
    }
    return shown;
}

bool TimelineWidget::timeAt(const QPoint &pos, double *seconds) const
{
    if (!bandArea.contains(pos) || bandArea.width() <= 0) return false;
    double from, to;
    timeSpan(&from, &to);
    *seconds = from + (to - from) * double(pos.x() - bandArea.left()) / bandArea.width();
    return true;
}

void TimelineWidget::mousePressEvent(QMouseEvent *event)
{
    double seconds = 0.0;
    if (!editMode() && event->button() == Qt::LeftButton && !cfg.signalRefs.isEmpty()
        && timeAt(event->position().toPoint(), &seconds))
    {
        const int rows = int(cfg.signalRefs.size());
        const int row = std::clamp(int((event->position().y() - bandArea.top()) * rows / std::max(1, bandArea.height())), 0, rows - 1);
        emit timeClicked(seconds, hub ? hub->value(cfg.signalRefs[row]).info.messageId : 0);
        event->accept();
        return;
    }
    DashWidget::mousePressEvent(event);
}

void TimelineWidget::paintEvent(QPaintEvent *event)
{
    QFrame::paintEvent(event);
    QPainter p(this);
    p.setRenderHint(QPainter::TextAntialiasing);
    const QRect area = contentsRect().adjusted(8, 4, -8, -6);
    bandArea = QRect();
    if (area.width() < 24 || area.height() < 16) return;
    const QRect rest = paintTitle(p, area);
    const int rows = int(cfg.signalRefs.size());
    if (rows == 0)
    {
        p.setPen(dimColour());
        p.drawText(rest, Qt::AlignCenter, tr("No signals chosen"));
        return;
    }
    QFont small = font();
    small.setPixelSize(std::clamp(rest.height() / (rows * 3 + 2), 7, 12));
    QFontMetrics sfm(small);
    p.setFont(small);
    int nameW = 0;
    for (const SignalRef &ref : cfg.signalRefs) nameW = std::max(nameW, sfm.horizontalAdvance(ref.displayName()));
    nameW = std::min(nameW + 8, rest.width() / 3);
    const QRect bandsRect(rest.left() + nameW, rest.top(), rest.width() - nameW, rest.height() - sfm.height() - 4);
    if (bandsRect.width() < 10 || bandsRect.height() < rows) return;
    bandArea = bandsRect;
    double from, to;
    timeSpan(&from, &to);
    const double rowH = double(bandsRect.height()) / rows;
    const bool dim = isStale();
    auto xOf = [&](double t) { return bandsRect.left() + (t - from) / (to - from) * bandsRect.width(); };

    for (int r = 0; r < rows; r++)
    {
        const QRectF rowRect(bandsRect.left(), bandsRect.top() + r * rowH, bandsRect.width(), rowH);
        const SignalValue v = hub ? hub->value(cfg.signalRefs[r]) : SignalValue();
        p.setPen(v.found ? textColour() : QColor(200, 60, 60));
        p.drawText(QRectF(rest.left(), rowRect.top(), nameW - 6, rowH), Qt::AlignRight | Qt::AlignVCenter,
                   sfm.elidedText(cfg.signalRefs[r].displayName(), Qt::ElideRight, nameW - 6));
        p.fillRect(rowRect.adjusted(0, 1, 0, -1), faintColour(textColour(), 0.05));
        for (const Band &b : bands(r))
        {
            const QRectF br(xOf(b.from), rowRect.top() + 1.5, std::max(1.0, xOf(b.to) - xOf(b.from)), rowH - 3);
            QColor c = dim ? dimColour() : b.colour;
            c.setAlphaF(0.85);
            p.fillRect(br, c);
            if (br.width() >= sfm.horizontalAdvance(b.label) + 6 && br.height() >= sfm.height())
            {
                p.setPen(c.lightness() > 150 ? QColor(20, 20, 20) : QColor(250, 250, 250));
                p.drawText(br.adjusted(3, 0, -3, 0), Qt::AlignLeft | Qt::AlignVCenter, b.label);
            }
        }
    }
    //time axis, in seconds from now (or from the moment reviewed)
    const double anchor = hub ? double(hub->newestFrameTimeUs()) / 1e6 : 0.0;
    QList<double> ticks;
    double step;
    tickMarks(from - anchor, to - anchor, std::max(2, bandsRect.width() / 60), &ticks, &step);
    p.setPen(dimColour());
    for (double t : ticks)
    {
        const double px = xOf(t + anchor);
        if (px < bandsRect.left() - 0.5 || px > bandsRect.right() + 1.5) continue; //now sits on the right edge
        p.drawLine(QPointF(px, bandsRect.bottom() + 1), QPointF(px, bandsRect.bottom() + 4));
        p.drawText(QRectF(px - 30, bandsRect.bottom() + 3, 60, sfm.height()), Qt::AlignHCenter | Qt::AlignTop,
                   DashFormat::tickLabel(t, step));
    }
    if (hub && hub->isReviewing())
    {
        p.setPen(QPen(palette().color(QPalette::Active, QPalette::Highlight), 1.4, Qt::DashLine));
        const double px = xOf(anchor);
        p.drawLine(QPointF(px, bandsRect.top()), QPointF(px, bandsRect.bottom()));
    }
}

// ---------- histogram ----------

HistogramWidget::HistogramWidget(const DashWidgetConfig &config, SignalHub *hub, QWidget *parent)
    : DashWidget(config, hub, parent)
{
    holdHistory();
}

void HistogramWidget::configChanged()
{
    holdHistory();
}

QVector<double> HistogramWidget::samples() const
{
    QVector<double> list;
    if (!hub || cfg.signalRefs.isEmpty()) return list;
    double from, to;
    const double now = double(hub->newestFrameTimeUs()) / 1e6;
    from = now - cfg.windowSeconds();
    to = now;
    if (hub->isReviewing())
    {
        from = now - cfg.windowSeconds() / 2.0;
        to = now + cfg.windowSeconds() / 2.0;
    }
    for (const QPointF &pt : hub->history(primarySignal()))
        if (pt.x() >= from && pt.x() <= to && std::isfinite(pt.y())) list.append(pt.y());
    return list;
}

int HistogramWidget::sampleCount() const
{
    return int(samples().size());
}

double HistogramWidget::autoBinWidth(double min, double max, int n, double resolution)
{
    resolution = std::fabs(resolution);
    if (!(max > min)) return resolution > 0.0 ? resolution : 1.0;
    const int target = std::clamp(int(std::ceil(std::sqrt(double(std::max(n, 1))))), 5, 40);
    const double raw = (max - min) / target;
    const double mag = std::pow(10.0, std::floor(std::log10(raw)));
    double width = mag * 10.0;
    for (double m : {1.0, 2.0, 5.0, 10.0})
    {
        if (mag * m >= raw)
        {
            width = mag * m;
            break;
        }
    }
    //no finer than one step of the signal, and a whole number of steps
    if (resolution > 0.0) width = std::max(resolution, std::round(width / resolution) * resolution);
    return width;
}

QList<HistogramWidget::Bin> HistogramWidget::bins() const
{
    QList<Bin> list;
    const QVector<double> values = samples();
    if (values.isEmpty()) return list;
    const auto [minIt, maxIt] = std::minmax_element(values.cbegin(), values.cend());
    const double lo = *minIt, hi = *maxIt;
    const SignalValue v = primaryValue();
    const double resolution = v.info.isFloat ? 0.0 : v.info.factor;
    double width = cfg.binWidth() > 0.0 ? cfg.binWidth() : autoBinWidth(lo, hi, int(values.size()), resolution);
    if ((hi - lo) / width >= MaxBins) width = (hi - lo) / (MaxBins - 1); //too fine to draw
    //bins centred on whole steps when each holds one value of the signal, else starting at a multiple of the width
    const bool perValue = resolution > 0.0 && std::fabs(width - resolution) < resolution * 1e-6;
    const double start = perValue ? std::floor(lo / width + 0.5) * width - width / 2.0 : std::floor(lo / width) * width;
    const int count = std::max(1, int(std::floor((hi - start) / width + 1e-9)) + 1);
    for (int i = 0; i < count; i++) list.append({start + i * width, start + (i + 1) * width, 0});
    for (double x : values)
    {
        const int k = std::clamp(int(std::floor((x - start) / width + 1e-9)), 0, count - 1);
        list[k].count++;
    }
    return list;
}

void HistogramWidget::paintEvent(QPaintEvent *event)
{
    QFrame::paintEvent(event);
    QPainter p(this);
    p.setRenderHint(QPainter::TextAntialiasing);
    const QRect area = contentsRect().adjusted(8, 4, -8, -6);
    if (area.width() < 24 || area.height() < 24) return;
    const QRect rest = paintTitle(p, area);
    const QList<Bin> list = bins();
    if (list.isEmpty())
    {
        p.setPen(dimColour());
        p.drawText(rest, Qt::AlignCenter, cfg.signalRefs.isEmpty() ? tr("No signal chosen") : tr("No values yet"));
        return;
    }
    QFont small = font();
    small.setPixelSize(std::clamp(rest.height() / 12, 7, 11));
    QFontMetrics sfm(small);
    p.setFont(small);
    int most = 0, total = 0;
    for (const Bin &b : list)
    {
        most = std::max(most, b.count);
        total += b.count;
    }
    const QString mostText = QString::number(most);
    const int left = sfm.horizontalAdvance(mostText) + 4;
    const QRect plot(rest.left() + left, rest.top() + sfm.height() + 2, rest.width() - left, rest.height() - sfm.height() * 2 - 6);
    if (plot.width() < 10 || plot.height() < 10) return;
    const double x0 = list.first().from, x1 = list.last().to;
    auto xOf = [&](double x) { return plot.left() + (x - x0) / (x1 - x0) * plot.width(); };

    //what the current value is, top line
    const SignalValue v = primaryValue();
    const bool dim = isStale();
    p.setPen(dim ? dimColour() : textColour());
    p.drawText(QRect(rest.left(), rest.top(), rest.width(), sfm.height()), Qt::AlignLeft | Qt::AlignVCenter,
               (total == 1 ? tr("1 value") : tr("%1 values").arg(total)) + (v.hasValue ? tr(", now %1").arg(DashFormat::valueText(v, cfg.decimals(), cfg.showUnit(), cfg.unitOverride())) : QString()));

    QColor barColour = palette().color(QPalette::Active, QPalette::Highlight);
    for (const Bin &b : list)
    {
        if (b.count == 0) continue;
        const double h = double(b.count) / most * plot.height();
        const QRectF bar(xOf(b.from) + 0.5, plot.bottom() - h, std::max(1.0, xOf(b.to) - xOf(b.from) - 1.0), h);
        QColor c = barColour;
        QColor zone;
        if (DashFormat::zoneColour(cfg.zones(), (b.from + b.to) / 2.0, &zone)) c = zone;
        if (dim) c = dimColour();
        c.setAlphaF(0.8);
        p.fillRect(bar, c);
    }
    p.setPen(QPen(faintColour(textColour(), 0.35), 1));
    p.drawLine(plot.bottomLeft(), plot.bottomRight());
    p.setPen(dimColour());
    p.drawText(QRect(rest.left(), plot.top(), left - 3, sfm.height()), Qt::AlignRight | Qt::AlignTop, mostText);
    p.drawText(QRect(rest.left(), plot.bottom() - sfm.height() / 2, left - 3, sfm.height()), Qt::AlignRight | Qt::AlignVCenter, "0");
    QList<double> ticks;
    double step;
    tickMarks(x0, x1, std::max(2, plot.width() / 60), &ticks, &step);
    for (double t : ticks)
    {
        const double px = xOf(t);
        if (px < plot.left() - 0.5 || px > plot.right() + 0.5) continue;
        p.drawLine(QPointF(px, plot.bottom() + 1), QPointF(px, plot.bottom() + 4));
        p.drawText(QRectF(px - 40, plot.bottom() + 3, 80, sfm.height()), Qt::AlignHCenter | Qt::AlignTop,
                   DashFormat::tickLabel(t, step));
    }
    //the current value
    if (v.hasValue && v.value >= x0 && v.value <= x1)
    {
        const double px = xOf(v.value);
        p.setPen(QPen(dim ? dimColour() : HighColour, 2));
        p.drawLine(QPointF(px, plot.top()), QPointF(px, plot.bottom()));
    }
}
