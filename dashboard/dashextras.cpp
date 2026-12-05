#include "dashextras.h"
#include <QPainter>
#include <QPainterPath>
#include <QtMath>
#include <cmath>

namespace {
QPointF polar(const QPointF &centre, double radius, double degrees)
{
    const double rad = qDegreesToRadians(degrees);
    return QPointF(centre.x() + radius * std::cos(rad), centre.y() - radius * std::sin(rad));
}

//compass degrees (0 up, clockwise) to the painter's (0 right, counter-clockwise)
double screenAngle(double heading)
{
    return 90.0 - heading;
}
}

// ---------- label ----------

LabelWidget::LabelWidget(const DashWidgetConfig &config, SignalHub *hub, QWidget *parent)
    : DashWidget(config, hub, parent)
{
    setFrameShape(QFrame::NoFrame);
    setAutoFillBackground(false);
}

QString LabelWidget::shownText() const
{
    const QString text = cfg.labelText();
    return text.trimmed().isEmpty() ? tr("Double-click to write a label") : text;
}

Qt::Alignment LabelWidget::alignment() const
{
    const QString align = cfg.textAlign();
    return (align == "left" ? Qt::AlignLeft : align == "right" ? Qt::AlignRight : Qt::AlignHCenter) | Qt::AlignVCenter;
}

int LabelWidget::pixelSizeFor(const QRect &rect) const
{
    if (cfg.textSize() > 0) return cfg.textSize();
    const QString text = shownText();
    QFont f = font();
    int size = std::clamp(rect.height(), 6, 200);
    for (; size > 6; size = std::max(6, size * 9 / 10))
    {
        f.setPixelSize(size);
        const QRect needed = QFontMetrics(f).boundingRect(rect, int(alignment()) | Qt::TextWordWrap, text);
        if (needed.width() <= rect.width() && needed.height() <= rect.height()) break;
    }
    return size;
}

QString LabelWidget::tooltipText() const
{
    return QString(); //the text is what it shows
}

void LabelWidget::paintEvent(QPaintEvent *event)
{
    QFrame::paintEvent(event);
    QPainter p(this);
    p.setRenderHint(QPainter::TextAntialiasing);
    const QRect area = contentsRect().adjusted(6, 2, -6, -2);
    if (area.width() < 8 || area.height() < 6) return;
    const bool empty = cfg.labelText().trimmed().isEmpty();
    QFont f = font();
    f.setPixelSize(pixelSizeFor(area));
    p.setFont(f);
    const QColor colour = cfg.labelColour();
    p.setPen(empty ? dimColour() : colour.isValid() ? colour : textColour());
    p.drawText(area, int(alignment()) | Qt::TextWordWrap, shownText());
}

// ---------- compass ----------

double CompassWidget::wrap360(double degrees)
{
    if (!std::isfinite(degrees)) return 0.0;
    double d = std::fmod(degrees, 360.0);
    if (d < 0.0) d += 360.0;
    return d >= 360.0 ? 0.0 : d;
}

QString CompassWidget::pointName(double degrees)
{
    static const char *names[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
    return QString::fromLatin1(names[int(std::floor(wrap360(degrees) / 45.0 + 0.5)) % 8]);
}

void CompassWidget::syncTarget() const
{
    const SignalValue v = primaryValue();
    if (!v.found || !v.hasValue || !std::isfinite(v.value))
    {
        anim.reset();
        return;
    }
    double target = v.value;
    //the needle goes the short way round: the target moved by whole turns to within half a turn of the needle
    if (anim.isValid()) target += 360.0 * std::round((anim.value() - target) / 360.0);
    if (!anim.isValid() || std::fabs(target - anim.targetValue()) > 1e-9) anim.setTarget(target, cfg.smooth());
}

bool CompassWidget::advanceAnimation(qint64 ms)
{
    syncTarget();
    return anim.step(ms, 360.0);
}

bool CompassWidget::hasNeedle() const
{
    syncTarget();
    return anim.isValid();
}

double CompassWidget::heading() const
{
    syncTarget();
    return wrap360(anim.value());
}

void CompassWidget::paintEvent(QPaintEvent *event)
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
    //the dial, then the value in a strip under it
    const int textHeight = std::clamp(rest.height() / 5, 12, 60);
    const double radius = std::min(rest.width(), rest.height() - textHeight) / 2.0 - 2.0;
    if (radius < 12) return;
    const QPointF centre(rest.center().x() + 0.5, rest.top() + 2.0 + radius);
    const double ring = std::max(3.0, radius * 0.1);
    const QRectF ringRect(centre.x() - radius + ring / 2, centre.y() - radius + ring / 2, 2 * radius - ring, 2 * radius - ring);

    QColor track = textColour();
    track.setAlphaF(0.12);
    QPen pen(track, ring, Qt::SolidLine, Qt::FlatCap);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    p.drawEllipse(ringRect);
    //zones in degrees, clockwise from their From
    for (const DashZone &zone : cfg.zones())
    {
        const double span = std::min(360.0, zone.to - zone.from);
        if (span <= 0.0) continue;
        QColor c = zone.colour;
        c.setAlphaF(dim ? 0.3 : 0.85);
        pen.setColor(c);
        p.setPen(pen);
        p.drawArc(ringRect, int(screenAngle(wrap360(zone.from)) * 16), int(-span * 16));
    }

    //ticks every 10°, longer every 30°; N E S W or degrees
    const QColor tickColour = dim ? dimColour() : textColour();
    QFont labelFont = font();
    labelFont.setPixelSize(std::max(7, int(radius * 0.14)));
    labelFont.setBold(cfg.compassPoints());
    p.setFont(labelFont);
    QFontMetricsF lfm(labelFont);
    for (int d = 0; d < 360; d += 10)
    {
        const double a = screenAngle(d);
        const bool major = d % 30 == 0;
        QColor c = tickColour;
        c.setAlphaF(major ? 0.75 : 0.4);
        p.setPen(QPen(c, std::max(1.0, radius * (major ? 0.018 : 0.01))));
        const double r0 = radius - ring * 1.2;
        p.drawLine(polar(centre, r0, a), polar(centre, r0 - radius * (major ? 0.09 : 0.05), a));
        QString label;
        if (cfg.compassPoints()) label = d % 90 == 0 ? pointName(d) : QString();
        else if (major) label = QString::number(d);
        if (label.isEmpty() || radius < 30) continue;
        const QPointF at = polar(centre, r0 - radius * 0.22, a);
        p.setPen(cfg.compassPoints() && d == 0 && !dim ? QColor(0xd0, 0x40, 0x40) : tickColour);
        p.drawText(QRectF(at.x() - lfm.horizontalAdvance(label) / 2.0 - 1, at.y() - lfm.height() / 2.0,
                          lfm.horizontalAdvance(label) + 2, lfm.height()),
                   Qt::AlignCenter, label);
    }

    //the needle: a slim diamond, its point coloured, its tail dim
    if (anim.isValid())
    {
        const double a = screenAngle(wrap360(anim.value()));
        const QPointF tip = polar(centre, radius - ring * 1.4, a);
        const QPointF tail = polar(centre, radius * 0.55, a + 180.0);
        const QPointF left = polar(centre, radius * 0.07, a + 90.0);
        const QPointF right = polar(centre, radius * 0.07, a - 90.0);
        QPainterPath head, back;
        head.moveTo(tip);
        head.lineTo(left);
        head.lineTo(right);
        head.closeSubpath();
        back.moveTo(tail);
        back.lineTo(left);
        back.lineTo(right);
        back.closeSubpath();
        p.setPen(Qt::NoPen);
        p.setBrush(dim ? dimColour() : valueColour(v));
        p.drawPath(head);
        QColor tailColour = dimColour();
        tailColour.setAlphaF(0.6);
        p.setBrush(tailColour);
        p.drawPath(back);
    }
    p.setPen(Qt::NoPen);
    p.setBrush(dim ? dimColour() : textColour());
    p.drawEllipse(centre, radius * 0.05, radius * 0.05);

    const QRect textRect(rest.left(), int(centre.y() + radius + 2), rest.width(), rest.bottom() - int(centre.y() + radius + 2));
    paintValueText(p, textRect, v, valueColour(v), textHeight);
}
