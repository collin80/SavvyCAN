#include "dashgauges.h"
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>
#include <QtMath>
#include <cmath>

namespace {
QColor trackColour(const QPalette &pal)
{
    QColor c = pal.color(QPalette::Active, QPalette::Text);
    c.setAlphaF(0.12);
    return c;
}

QPointF polar(const QPointF &centre, double radius, double degrees)
{
    double rad = qDegreesToRadians(degrees);
    return QPointF(centre.x() + radius * std::cos(rad), centre.y() - radius * std::sin(rad));
}

QFont smallFont(const QFont &base, double pixels)
{
    QFont f = base;
    f.setPixelSize(std::max(7, int(pixels)));
    return f;
}
}

// ---------- gauge ----------

void GaugeWidget::syncTarget() const
{
    SignalValue v = primaryValue();
    if (!v.found || !v.hasValue) anim.reset();
    else anim.setTarget(v.value, cfg.smooth());
}

bool GaugeWidget::advanceAnimation(qint64 ms)
{
    syncTarget();
    double lo, hi;
    DashFormat::range(cfg, primaryValue().info, &lo, &hi);
    return anim.step(ms, hi - lo);
}

double GaugeWidget::needleValue() const
{
    syncTarget();
    return anim.value();
}

bool GaugeWidget::hasNeedle() const
{
    syncTarget();
    return anim.isValid();
}

void GaugeWidget::paintEvent(QPaintEvent *event)
{
    QFrame::paintEvent(event);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRect area = contentsRect().adjusted(8, 4, -8, -6);
    if (area.width() < 16 || area.height() < 16) return;
    const QRect rest = paintTitle(p, area);
    if (rest.height() < 16) return;

    syncTarget();
    const SignalValue v = primaryValue();
    const bool dim = !v.found || !v.hasValue || isStale();
    const int sweep = cfg.sweep();
    double lo, hi;
    DashFormat::range(cfg, v.info, &lo, &hi);

    //the dial reaches down to the lower ends of its arc, plus room for the value under the centre
    const double belowCentre = std::max(0.62, -std::sin(qDegreesToRadians(90.0 + sweep / 2.0)) + 0.12);
    const double radius = std::min(rest.width() / 2.0, rest.height() / (1.0 + belowCentre)) - 2.0;
    if (radius < 12) return;
    const QPointF centre(rest.center().x() + 0.5, rest.top() + 2.0 + radius);
    const double trackWidth = std::max(3.0, radius * 0.11);
    const double trackRadius = radius - trackWidth / 2.0;
    const QRectF trackRect(centre.x() - trackRadius, centre.y() - trackRadius, trackRadius * 2, trackRadius * 2);
    const double start = 90.0 + sweep / 2.0;

    //track, then the zones over it
    QPen pen(trackColour(palette()), trackWidth, Qt::SolidLine, Qt::FlatCap);
    p.setPen(pen);
    p.drawArc(trackRect, int(start * 16), int(-sweep * 16));
    for (const DashZone &zone : cfg.zones())
    {
        double f0 = DashFormat::fraction(zone.from, lo, hi);
        double f1 = DashFormat::fraction(zone.to, lo, hi);
        if (f1 <= f0) continue;
        QColor c = zone.colour;
        c.setAlphaF(dim ? 0.3 : 0.85);
        pen.setColor(c);
        p.setPen(pen);
        double a0 = DashFormat::gaugeAngle(f0, sweep);
        double a1 = DashFormat::gaugeAngle(f1, sweep);
        p.drawArc(trackRect, int(a0 * 16), int((a1 - a0) * 16));
    }

    //ticks and their labels
    const QColor tickColour = dim ? dimColour() : textColour();
    const int maxTicks = std::clamp(int(radius / 22), 2, 10);
    const QList<double> ticks = DashFormat::niceTicks(lo, hi, maxTicks);
    const double step = ticks.count() > 1 ? ticks[1] - ticks[0] : hi - lo;
    QFont labelFont = smallFont(font(), radius * 0.115);
    p.setFont(labelFont);
    QFontMetricsF lfm(labelFont);
    for (double t : ticks)
    {
        double a = DashFormat::gaugeAngle(DashFormat::fraction(t, lo, hi), sweep);
        QColor c = tickColour;
        c.setAlphaF(0.7);
        p.setPen(QPen(c, std::max(1.0, radius * 0.015)));
        p.drawLine(polar(centre, radius - trackWidth * 1.15, a), polar(centre, radius - trackWidth * 1.15 - radius * 0.08, a));
        if (radius >= 40)
        {
            QString label = DashFormat::tickLabel(t, step);
            QPointF at = polar(centre, radius - trackWidth * 1.15 - radius * 0.2, a);
            QRectF box(at.x() - lfm.horizontalAdvance(label) / 2.0, at.y() - lfm.height() / 2.0,
                       lfm.horizontalAdvance(label), lfm.height());
            p.drawText(box, Qt::AlignCenter, label);
        }
    }

    //the value under the centre
    //between the tick labels at the lower ends of the dial
    QRectF textRect(centre.x() - radius * 0.4, centre.y() + radius * 0.18, radius * 0.8, radius * (belowCentre - 0.16));
    paintValueText(p, textRect.toRect(), v, valueColour(v), radius * 0.28);

    //needle
    QColor needle = dim ? dimColour() : valueColour(v);
    if (anim.isValid())
    {
        double a = DashFormat::gaugeAngle(DashFormat::fraction(anim.value(), lo, hi), sweep);
        QPointF tip = polar(centre, radius - trackWidth * 0.6, a);
        QPointF left = polar(centre, radius * 0.045, a + 90.0);
        QPointF right = polar(centre, radius * 0.045, a - 90.0);
        QPointF tail = polar(centre, radius * 0.12, a + 180.0);
        QPainterPath path;
        path.moveTo(tip);
        path.lineTo(left);
        path.lineTo(tail);
        path.lineTo(right);
        path.closeSubpath();
        p.setPen(Qt::NoPen);
        p.setBrush(needle);
        p.drawPath(path);
    }
    p.setPen(Qt::NoPen);
    p.setBrush(dim ? dimColour() : textColour());
    p.drawEllipse(centre, radius * 0.07, radius * 0.07);
}

// ---------- bar ----------

void BarWidget::syncTarget() const
{
    SignalValue v = primaryValue();
    if (!v.found || !v.hasValue) anim.reset();
    else anim.setTarget(v.value, cfg.smooth());
}

bool BarWidget::advanceAnimation(qint64 ms)
{
    syncTarget();
    double lo, hi;
    DashFormat::range(cfg, primaryValue().info, &lo, &hi);
    return anim.step(ms, hi - lo);
}

double BarWidget::fillValue() const
{
    syncTarget();
    return anim.value();
}

void BarWidget::fillSpan(double *from, double *to) const
{
    syncTarget();
    double lo, hi;
    DashFormat::range(cfg, primaryValue().info, &lo, &hi);
    double origin = (lo < 0.0 && hi > 0.0) ? DashFormat::fraction(0.0, lo, hi) : 0.0;
    double at = anim.isValid() ? DashFormat::fraction(anim.value(), lo, hi) : origin;
    *from = std::min(origin, at);
    *to = std::max(origin, at);
}

void BarWidget::paintEvent(QPaintEvent *event)
{
    QFrame::paintEvent(event);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRect area = contentsRect().adjusted(8, 4, -8, -6);
    if (area.width() < 16 || area.height() < 12) return;
    const QRect rest = paintTitle(p, area);
    if (rest.height() < 8) return;

    syncTarget();
    const SignalValue v = primaryValue();
    const bool dim = !v.found || !v.hasValue || isStale();
    const bool vertical = cfg.vertical();
    double lo, hi;
    DashFormat::range(cfg, v.info, &lo, &hi);
    double f0, f1;
    fillSpan(&f0, &f1);

    QFont labelFont = font();
    if (labelFont.pointSizeF() > 0) labelFont.setPointSizeF(labelFont.pointSizeF() * 0.85);
    QFontMetrics lfm(labelFont);
    const QString minLabel = QString::number(lo, 'g', 7);
    const QString maxLabel = QString::number(hi, 'g', 7);

    QRectF bar;
    QRect textRect;
    if (!vertical)
    {
        double h = std::clamp(rest.height() * 0.32, 6.0, 36.0);
        bar = QRectF(rest.left(), rest.top() + 2, rest.width(), h);
        QRect labels(rest.left(), int(bar.bottom()) + 2, rest.width(), lfm.height());
        p.setFont(labelFont);
        QColor lc = dimColour();
        p.setPen(lc);
        p.drawText(labels, Qt::AlignLeft | Qt::AlignTop, minLabel);
        p.drawText(labels, Qt::AlignRight | Qt::AlignTop, maxLabel);
        textRect = QRect(rest.left() + lfm.horizontalAdvance(minLabel) + 4, labels.top(),
                         rest.width() - lfm.horizontalAdvance(minLabel) - lfm.horizontalAdvance(maxLabel) - 8,
                         rest.bottom() - labels.top());
        if (textRect.height() < lfm.height() * 2) //no room under: let the value use the labels' row too
            textRect.setTop(labels.top());
    }
    else
    {
        double w = std::clamp(rest.width() * 0.22, 8.0, 40.0);
        bar = QRectF(rest.left() + 2, rest.top() + lfm.height() / 2.0, w, rest.height() - lfm.height());
        p.setFont(labelFont);
        p.setPen(dimColour());
        QRect labels(int(bar.right()) + 4, rest.top(), rest.width() - int(w) - 6, rest.height());
        p.drawText(labels, Qt::AlignLeft | Qt::AlignTop, maxLabel);
        p.drawText(labels, Qt::AlignLeft | Qt::AlignBottom, minLabel);
        textRect = QRect(labels.left(), rest.top() + lfm.height(), labels.width(), rest.height() - 2 * lfm.height());
    }

    //track, zones, fill
    const double radius = std::min(bar.width(), bar.height()) * 0.25;
    p.setPen(Qt::NoPen);
    p.setBrush(trackColour(palette()));
    p.drawRoundedRect(bar, radius, radius);

    auto segment = [&](double a, double b) {
        if (!vertical) return QRectF(bar.left() + a * bar.width(), bar.top(), (b - a) * bar.width(), bar.height());
        return QRectF(bar.left(), bar.bottom() - b * bar.height(), bar.width(), (b - a) * bar.height());
    };
    for (const DashZone &zone : cfg.zones())
    {
        double z0 = DashFormat::fraction(zone.from, lo, hi);
        double z1 = DashFormat::fraction(zone.to, lo, hi);
        if (z1 <= z0) continue;
        QColor c = zone.colour;
        c.setAlphaF(0.22);
        p.setBrush(c);
        p.drawRect(segment(z0, z1));
    }
    if (anim.isValid() && f1 > f0)
    {
        QColor fill = dim ? dimColour() : palette().color(QPalette::Active, QPalette::Highlight);
        QColor zone;
        if (!dim && DashFormat::zoneColour(cfg.zones(), anim.targetValue(), &zone)) fill = zone;
        p.setBrush(fill);
        p.drawRoundedRect(segment(f0, f1), radius, radius);
    }

    paintValueText(p, textRect, v, valueColour(v), vertical ? 400 : std::max(14.0, rest.height() * 0.5));
}

// ---------- indicator ----------

bool IndicatorWidget::isLit() const
{
    return lampColour().isValid();
}

QColor IndicatorWidget::lampColour() const
{
    SignalValue v = primaryValue();
    if (!v.found || !v.hasValue) return QColor();
    const QList<DashZone> zones = cfg.zones();
    if (zones.isEmpty()) return v.value != 0.0 ? cfg.litColour() : QColor();
    QColor colour;
    if (DashFormat::zoneColour(zones, v.value, &colour)) return colour;
    return QColor();
}

void IndicatorWidget::paintEvent(QPaintEvent *event)
{
    QFrame::paintEvent(event);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRect area = contentsRect().adjusted(8, 4, -8, -6);
    if (area.width() < 12 || area.height() < 12) return;
    const QRect rest = paintTitle(p, area);
    if (rest.height() < 8) return;

    const SignalValue v = primaryValue();
    const bool stale = isStale();
    int textHeight = cfg.showValue() ? std::clamp(int(rest.height() * 0.28), 0, 60) : 0;
    QRect lampArea(rest.left(), rest.top(), rest.width(), rest.height() - textHeight);
    double d = std::min(lampArea.width(), lampArea.height()) * 0.82;
    if (d < 6) return;
    QRectF lamp(lampArea.center().x() - d / 2.0 + 0.5, lampArea.center().y() - d / 2.0 + 0.5, d, d);

    QColor lit = lampColour();
    if (stale) p.setOpacity(0.35);
    if (lit.isValid())
    {
        QRadialGradient glow(lamp.center(), d * 0.5, lamp.center() - QPointF(d * 0.15, d * 0.15));
        glow.setColorAt(0.0, lit.lighter(160));
        glow.setColorAt(0.7, lit);
        glow.setColorAt(1.0, lit.darker(130));
        p.setBrush(glow);
        p.setPen(QPen(lit.darker(150), std::max(1.0, d * 0.03)));
    }
    else
    {
        QColor off = textColour();
        off.setAlphaF(0.08);
        QColor rim = textColour();
        rim.setAlphaF(0.3);
        p.setBrush(off);
        p.setPen(QPen(rim, std::max(1.0, d * 0.03)));
    }
    p.drawEllipse(lamp);
    p.setOpacity(1.0);

    if (textHeight > 0)
    {
        QRect textRect(rest.left(), rest.bottom() - textHeight, rest.width(), textHeight);
        paintValueText(p, textRect, v, (!v.found || !v.hasValue || stale) ? dimColour() : textColour());
    }
}
