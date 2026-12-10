#include "dashwidget.h"
#include "dashgauges.h"
#include "dashgraph.h"
#include "dashdtc.h"
#include "dashevents.h"
#include "dashpanels.h"
#include "dashre.h"
#include "dashanalysis.h"
#include "dashextras.h"
#include "dashcontrols.h"
#include <QContextMenuEvent>
#include <QHelpEvent>
#include <QMenu>
#include <QPainter>
#include <QTimer>
#include <QToolTip>
#include <algorithm>
#include <cmath>

namespace DashFormat
{
int autoDecimals(const SignalInfo &info)
{
    if (info.isFloat) return 3;
    //the fewest decimals that show both the step size and the offset exactly
    auto needed = [](double x) {
        x = std::fabs(x);
        for (int d = 0; d <= 6; d++)
        {
            double scaled = x * std::pow(10.0, d);
            if (std::fabs(scaled - std::round(scaled)) < 1e-6 * std::max(1.0, scaled)) return d;
        }
        return 6;
    };
    return std::max(needed(info.factor), needed(info.bias));
}

QString numberText(const SignalValue &v, int decimals)
{
    if (!v.found || !v.hasValue) return QStringLiteral("—");
    if (!v.text.isEmpty()) return v.text;
    if (v.info.isString) return QString();
    if (decimals < 0) decimals = autoDecimals(v.info);
    return QString::number(v.value, 'f', decimals);
}

QString unitText(const SignalValue &v, bool showUnit, const QString &unitOverride)
{
    if (!showUnit || !v.found || !v.hasValue || !v.text.isEmpty() || v.info.isString) return QString();
    return unitOverride.isEmpty() ? v.info.unit : unitOverride;
}

QString valueText(const SignalValue &v, int decimals, bool showUnit, const QString &unitOverride)
{
    QString number = numberText(v, decimals);
    QString unit = unitText(v, showUnit, unitOverride);
    return unit.isEmpty() ? number : number + " " + unit;
}

bool zoneColour(const QList<DashZone> &zones, double value, QColor *colour)
{
    bool found = false;
    for (const DashZone &zone : zones)
    {
        if (value >= zone.from && value <= zone.to)
        {
            if (colour) *colour = zone.colour;
            found = true;
        }
    }
    return found;
}

void range(const DashWidgetConfig &cfg, const SignalInfo &info, double *min, double *max)
{
    double lo = 0.0, hi = 100.0;
    if (cfg.hasRange())
    {
        lo = cfg.rangeMin();
        hi = cfg.rangeMax();
    }
    else if (info.max > info.min)
    {
        lo = info.min;
        hi = info.max;
    }
    else if (info.bitsMax > info.bitsMin)
    {
        lo = info.bitsMin;
        hi = info.bitsMax;
    }
    if (hi < lo) std::swap(lo, hi);
    if (hi == lo) hi = lo + 1.0;
    *min = lo;
    *max = hi;
}

double fraction(double value, double min, double max)
{
    if (!(max > min) || std::isnan(value)) return 0.0;
    return std::clamp((value - min) / (max - min), 0.0, 1.0);
}

double gaugeAngle(double fraction, int sweep)
{
    double start = 90.0 + sweep / 2.0;
    return start - std::clamp(fraction, 0.0, 1.0) * sweep;
}

QList<double> niceTicks(double min, double max, int maxTicks)
{
    QList<double> ticks;
    if (!(max > min) || maxTicks < 1) return ticks;
    double raw = (max - min) / maxTicks;
    double magnitude = std::pow(10.0, std::floor(std::log10(raw)));
    double norm = raw / magnitude;
    double step = (norm <= 1.0 ? 1.0 : norm <= 2.0 ? 2.0 : norm <= 2.5 ? 2.5 : norm <= 5.0 ? 5.0 : 10.0) * magnitude;
    double first = std::ceil(min / step - 1e-9) * step;
    for (double t = first; t <= max + step * 1e-6 && ticks.count() <= maxTicks * 2 + 2; t += step)
        ticks.append(std::fabs(t) < step * 1e-9 ? 0.0 : t);
    return ticks;
}

QString tickLabel(double value, double step)
{
    double a = std::fabs(value);
    if (a >= 10000.0 && std::fabs(step) >= 1000.0)
    {
        double k = value / 1000.0;
        int d = std::fmod(std::fabs(step), 1000.0) == 0.0 ? 0 : 1;
        return QString::number(k, 'f', d) + "k";
    }
    int decimals = 0;
    double s = std::fabs(step);
    while (decimals < 4 && std::fabs(s * std::pow(10.0, decimals) - std::round(s * std::pow(10.0, decimals))) > 1e-6)
        decimals++;
    return QString::number(value, 'f', decimals);
}
}

void AnimatedValue::setTarget(double value, bool smooth)
{
    target = value;
    if (!valid || !smooth)
    {
        shown = value;
        valid = true;
    }
}

bool AnimatedValue::step(qint64 ms, double span)
{
    if (!valid || shown == target) return false;
    double diff = target - shown;
    if (std::fabs(diff) <= std::fabs(span) * 0.0005 || ms >= 2000)
    {
        shown = target;
        return true;
    }
    shown += diff * (1.0 - std::exp(-double(std::max<qint64>(ms, 0)) / TimeConstantMs));
    return true;
}

DashWidget::DashWidget(const DashWidgetConfig &config, SignalHub *hub, QWidget *parent)
    : QFrame(parent), hub(hub), cfg(config)
{
    setFrameShape(QFrame::StyledPanel);
    setBackgroundRole(QPalette::Base);
    setAutoFillBackground(true);
    setMinimumSize(24, 24);
    subscribe();
}

DashWidget::~DashWidget()
{
    releaseHistory();
    unsubscribe();
}

void DashWidget::subscribe()
{
    if (!hub) return;
    for (const SignalRef &ref : cfg.signalRefs) hub->addSignal(ref);
    subscribeMessage();
}

void DashWidget::unsubscribe()
{
    if (!hub) return;
    for (const SignalRef &ref : cfg.signalRefs) hub->removeSignal(ref);
    unsubscribeMessage(subscribedMessage, subscribedWindowMs);
    subscribedMessage = MessageRef();
}

void DashWidget::subscribeMessage()
{
    if (!hub) return;
    const MessageRef old = subscribedMessage;
    const int oldWindow = subscribedWindowMs;
    subscribedMessage = usesMessage() ? cfg.messageRef() : MessageRef();
    subscribedWindowMs = cfg.type == "msgrate" ? cfg.windowSeconds() * 1000 : SignalHub::DefaultMessageWindowMs;
    //the new one before the old, so a message kept by both keeps what it has seen
    if (subscribedMessage.isValid()) hub->addMessage(subscribedMessage, subscribedWindowMs);
    unsubscribeMessage(old, oldWindow);
}

void DashWidget::unsubscribeMessage(const MessageRef &ref, int windowMs)
{
    if (hub && ref.isValid()) hub->removeMessage(ref, windowMs);
}

void DashWidget::holdHistory()
{
    releaseHistory();
    if (!hub) return;
    historyRefs = cfg.signalRefs;
    historyMs = cfg.windowSeconds() * 1000;
    for (const SignalRef &ref : historyRefs) hub->requestHistory(ref, historyMs);
}

void DashWidget::releaseHistory()
{
    if (hub)
        for (const SignalRef &ref : historyRefs) hub->releaseHistory(ref, historyMs);
    historyRefs.clear();
    historyMs = 0;
}

void DashWidget::detachFromHub()
{
    aboutToDetach();
    releaseHistory();
    unsubscribe();
    hub = nullptr;
}

namespace {
//drawn over the widget (and any child, such as a graph's plot) in edit mode; lets every mouse event through
class EditOverlay : public QWidget
{
public:
    explicit EditOverlay(QWidget *parent) : QWidget(parent)
    {
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setAttribute(Qt::WA_NoSystemBackground);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        QColor accent = palette().color(QPalette::Active, QPalette::Highlight);
        p.setPen(QPen(accent, 1.5, Qt::DashLine));
        p.setBrush(Qt::NoBrush);
        p.drawRect(QRectF(rect()).adjusted(1, 1, -1, -1));
        //resize grip: a triangle in the bottom right corner
        const int g = DashWidget::GripSize;
        QPolygonF grip;
        grip << QPointF(width() - 2, height() - g) << QPointF(width() - 2, height() - 2) << QPointF(width() - g, height() - 2);
        p.setPen(Qt::NoPen);
        p.setBrush(accent);
        p.drawPolygon(grip);
    }
};
}

namespace {
//the border a trigger's flash blinks; lets every mouse event through
class FlashOverlay : public QWidget
{
public:
    explicit FlashOverlay(QWidget *parent) : QWidget(parent)
    {
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setAttribute(Qt::WA_NoSystemBackground);
    }
    QColor colour;

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(colour, 4));
        p.setBrush(Qt::NoBrush);
        p.drawRect(QRectF(rect()).adjusted(2, 2, -2, -2));
    }
};
}

void DashWidget::flash(const QColor &colour)
{
    auto *overlay = static_cast<FlashOverlay *>(flashOverlay);
    if (!overlay)
    {
        overlay = new FlashOverlay(this);
        flashOverlay = overlay;
        auto *timer = new QTimer(this);
        timer->setInterval(FlashMs / 12);
        connect(timer, &QTimer::timeout, this, [this, timer]() {
            if (--flashTicks <= 0)
            {
                flashTicks = 0;
                timer->stop();
                flashOverlay->hide();
                return;
            }
            flashOverlay->setVisible(flashTicks % 2 == 0);
        });
        overlay->setProperty("timer", QVariant::fromValue<QObject *>(timer));
    }
    overlay->colour = colour;
    overlay->setGeometry(rect());
    overlay->raise();
    overlay->show();
    flashTicks = 12;
    if (auto *timer = qobject_cast<QTimer *>(overlay->property("timer").value<QObject *>())) timer->start();
}

void DashWidget::setEditMode(bool on)
{
    editing = on;
    if (on && !editOverlay) editOverlay = new EditOverlay(this);
    if (editOverlay)
    {
        editOverlay->setGeometry(rect());
        editOverlay->setVisible(on);
        if (on) editOverlay->raise();
    }
    setMouseTracking(on); //for the move and resize cursors
}

void DashWidget::resizeEvent(QResizeEvent *event)
{
    QFrame::resizeEvent(event);
    if (editOverlay) editOverlay->setGeometry(rect());
    if (flashOverlay) flashOverlay->setGeometry(rect());
}

void DashWidget::setConfig(const DashWidgetConfig &config)
{
    //add the new signals before dropping the old so a signal kept by both stays in the hub with its value
    DashWidgetConfig old = cfg;
    cfg = config;
    if (hub)
    {
        for (const SignalRef &ref : cfg.signalRefs) hub->addSignal(ref);
        subscribeMessage(); //drops the old message itself
        for (const SignalRef &ref : old.signalRefs) hub->removeSignal(ref);
    }
    configChanged();
    update();
}

SignalValue DashWidget::primaryValue() const
{
    if (!hub || cfg.signalRefs.isEmpty()) return SignalValue();
    return hub->value(primarySignal());
}

QString DashWidget::titleText() const
{
    if (!cfg.title.isEmpty()) return cfg.title;
    QStringList names;
    for (const SignalRef &ref : cfg.signalRefs) names << ref.displayName();
    if (names.isEmpty() && cfg.type == "dtclist") return tr("Trouble codes (DTCs)");
    if (names.isEmpty() && cfg.type == "eventlog") return tr("Events");
    if (cfg.type == "cells" && names.size() > 1) //a pattern says it shorter than 96 names
    {
        const QString count = tr("%1 cells").arg(names.size());
        return cfg.signalPattern().isEmpty() ? count : QString("%1 (%2)").arg(cfg.signalPattern(), count);
    }
    if (names.isEmpty() && usesMessage())
    {
        const MessageRef msg = cfg.messageRef();
        if (!msg.isValid()) return tr("No message chosen");
        return hub ? hub->messageTitle(msg) : msg.fullName();
    }
    return names.join(", ");
}

bool DashWidget::isStale() const
{
    if (hub && usesMessage()) return hub->isMessageStale(cfg.messageRef(), cfg.staleMs);
    return hub && !cfg.signalRefs.isEmpty() && hub->isStale(primarySignal(), cfg.staleMs);
}

bool DashWidget::isMissing() const
{
    return hub && !cfg.signalRefs.isEmpty() && !hub->value(primarySignal()).found;
}

QStringList DashWidget::types()
{
    return {"value", "gauge", "bar", "indicator", "graph", "stats", "table", "dtclist", "eventlog",
            "rawmessage", "msgrate", "flags", "cells", "xy", "timeline", "histogram", "label", "compass", "button", "toggle",
            "slider", "numberbox", "periodic"};
}

QString DashWidget::typeName(const QString &type)
{
    if (type == "value") return tr("Value");
    if (type == "gauge") return tr("Gauge");
    if (type == "bar") return tr("Bar");
    if (type == "indicator") return tr("Indicator");
    if (type == "graph") return tr("Graph");
    if (type == "stats") return tr("Statistic");
    if (type == "table") return tr("Table");
    if (type == "dtclist") return tr("DTC List");
    if (type == "eventlog") return tr("Event Log");
    if (type == "rawmessage") return tr("Raw Message");
    if (type == "msgrate") return tr("Message Rate");
    if (type == "flags") return tr("Bit Flags");
    if (type == "cells") return tr("Cell Grid");
    if (type == "xy") return tr("XY Plot");
    if (type == "timeline") return tr("State Timeline");
    if (type == "histogram") return tr("Histogram");
    if (type == "label") return tr("Label");
    if (type == "compass") return tr("Compass");
    if (type == "button") return tr("Button");
    if (type == "toggle") return tr("Toggle");
    if (type == "slider") return tr("Slider");
    if (type == "numberbox") return tr("Number Box");
    if (type == "periodic") return tr("Keep-Alive");
    return type;
}

QSize DashWidget::defaultSize(const QString &type)
{
    if (type == "graph") return QSize(6, 3);
    if (type == "gauge") return QSize(3, 3);
    if (type == "bar") return QSize(4, 2);
    if (type == "indicator") return QSize(2, 2);
    if (type == "stats") return QSize(3, 3);
    if (type == "table") return QSize(4, 4);
    if (type == "dtclist") return QSize(8, 4);
    if (type == "eventlog") return QSize(6, 4);
    if (type == "rawmessage") return QSize(6, 4);
    if (type == "msgrate") return QSize(3, 3);
    if (type == "flags") return QSize(4, 2);
    if (type == "cells") return QSize(8, 4);
    if (type == "xy") return QSize(5, 4);
    if (type == "timeline") return QSize(8, 3);
    if (type == "histogram") return QSize(4, 3);
    if (type == "label") return QSize(4, 1);
    if (type == "compass") return QSize(3, 3);
    if (type == "button") return QSize(3, 2);
    if (type == "toggle") return QSize(3, 2);
    if (type == "slider") return QSize(4, 2);
    if (type == "numberbox") return QSize(3, 2);
    if (type == "periodic") return QSize(3, 2);
    return QSize(3, 2);
}

bool DashWidget::keepsHistory(const QString &type)
{
    return type == "graph" || type == "stats" || type == "xy" || type == "timeline" || type == "histogram";
}

bool DashWidget::keepsHistory(const DashWidgetConfig &config)
{
    return keepsHistory(config.type) || (config.type == "value" && config.sparkline());
}

bool DashWidget::takesSignalList(const QString &type)
{
    return type == "graph" || type == "table" || type == "flags" || type == "cells" || type == "xy" || type == "timeline"
        || type == "periodic";
}

DashWidget *DashWidget::create(const DashWidgetConfig &config, SignalHub *hub, QWidget *parent)
{
    if (config.type == "gauge") return new GaugeWidget(config, hub, parent);
    if (config.type == "bar") return new BarWidget(config, hub, parent);
    if (config.type == "indicator") return new IndicatorWidget(config, hub, parent);
    if (config.type == "graph") return new GraphWidget(config, hub, parent);
    if (config.type == "stats") return new StatsWidget(config, hub, parent);
    if (config.type == "table") return new TableWidget(config, hub, parent);
    if (config.type == "dtclist") return new DtcListWidget(config, hub, parent);
    if (config.type == "eventlog") return new EventLogWidget(config, hub, parent);
    if (config.type == "rawmessage") return new RawMessageWidget(config, hub, parent);
    if (config.type == "msgrate") return new MessageRateWidget(config, hub, parent);
    if (config.type == "flags") return new BitFlagsWidget(config, hub, parent);
    if (config.type == "cells") return new CellGridWidget(config, hub, parent);
    if (config.type == "xy") return new XYPlotWidget(config, hub, parent);
    if (config.type == "timeline") return new TimelineWidget(config, hub, parent);
    if (config.type == "histogram") return new HistogramWidget(config, hub, parent);
    if (config.type == "label") return new LabelWidget(config, hub, parent);
    if (config.type == "compass") return new CompassWidget(config, hub, parent);
    if (config.type == "button") return new ButtonWidget(config, hub, parent);
    if (config.type == "toggle") return new ToggleWidget(config, hub, parent);
    if (config.type == "slider") return new SliderWidget(config, hub, parent);
    if (config.type == "numberbox") return new NumberBoxWidget(config, hub, parent);
    if (config.type == "periodic") return new KeepAliveWidget(config, hub, parent);
    //value, and unknown types (from a newer version) so the file keeps them on save
    return new ValueWidget(config, hub, parent);
}

void DashWidget::contextMenuEvent(QContextMenuEvent *event)
{
    QMenu menu(this);
    addMenuActions(&menu, event->pos());
    if (!menu.isEmpty()) menu.addSeparator();
    QAction *props = menu.addAction(tr("Properties..."));
    QAction *dup = menu.addAction(tr("Duplicate"));
    menu.addSeparator();
    QAction *del = menu.addAction(tr("Delete"));
    QAction *chosen = menu.exec(event->globalPos());
    if (chosen == props) emit propertiesRequested(this);
    else if (chosen == dup) emit duplicateRequested(this);
    else if (chosen == del) emit deleteRequested(this);
}

void DashWidget::mouseDoubleClickEvent(QMouseEvent *event)
{
    Q_UNUSED(event);
    emit propertiesRequested(this);
}

QString DashWidget::tooltipText() const
{
    if (cfg.signalRefs.isEmpty()) return tr("No signal chosen");
    QStringList lines;
    for (const SignalRef &ref : cfg.signalRefs)
    {
        SignalValue v = hub ? hub->value(ref) : SignalValue();
        lines << "<b>" + ref.fullName().toHtmlEscaped() + "</b>";
        if (!v.info.formula.isEmpty()) lines << tr("= %1").arg(v.info.formula.toHtmlEscaped());
        if (!v.found)
        {
            lines << (hub ? hub->problem(ref) : tr("Not in any loaded DBC file")).toHtmlEscaped();
            if (ref.message.startsWith("OBD2_ECU_", Qt::CaseInsensitive))
                lines << tr("Make DBC... (in the dashboard's bar, or in the OBD-II Poller) writes it.").toHtmlEscaped();
            continue;
        }
        const QString notPolled = hub ? hub->notPolledReason(ref) : QString();
        if (!notPolled.isEmpty()) lines << notPolled.toHtmlEscaped();
        if (!ref.derived) lines << tr("Message ID 0x%1").arg(QString::number(v.info.messageId, 16).toUpper());
        if (!v.info.unit.isEmpty()) lines << tr("Unit: %1").arg(v.info.unit.toHtmlEscaped());
        if (v.hasValue)
        {
            lines << tr("Value: %1").arg(DashFormat::valueText(v).toHtmlEscaped());
            lines << tr("Last frame at %1 s").arg(double(v.frameTimeUs) / 1e6, 0, 'f', 3);
            lines << tr("Updates: %1").arg(v.updates);
            if (hub->isStale(ref, cfg.staleMs)) lines << tr("Stale: no new value for over %1 ms").arg(cfg.staleMs);
        }
        else lines << tr("No value yet");
        if (!v.info.comment.isEmpty()) lines << "<i>" + v.info.comment.toHtmlEscaped() + "</i>";
    }
    return lines.join("<br>");
}

bool DashWidget::event(QEvent *event)
{
    if (event->type() == QEvent::ToolTip)
    {
        QHelpEvent *help = static_cast<QHelpEvent *>(event);
        QToolTip::showText(help->globalPos(), tooltipText(), this);
        return true;
    }
    return QFrame::event(event);
}

QColor DashWidget::textColour() const
{
    return palette().color(QPalette::Active, QPalette::Text);
}

QColor DashWidget::dimColour() const
{
    return palette().color(QPalette::Disabled, QPalette::Text);
}

QColor DashWidget::valueColour(const SignalValue &v) const
{
    if (!v.found || !v.hasValue || isStale()) return dimColour();
    QColor zone;
    if (DashFormat::zoneColour(cfg.zones(), v.value, &zone)) return zone;
    return textColour();
}

QRect DashWidget::paintTitle(QPainter &p, const QRect &area) const
{
    const bool missing = !cfg.signalRefs.isEmpty() && hub && !hub->value(primarySignal()).found;
    const bool stale = isStale();
    QFontMetrics tfm(font());
    p.setFont(font());
    QRect titleRect(area.left(), area.top(), area.width(), tfm.height());
    const bool notPolled = !missing && hub && !cfg.signalRefs.isEmpty() && !hub->notPolledReason(primarySignal()).isEmpty();
    QString tag = missing ? (primarySignal().derived ? tr("error") : tr("not found"))
                          : notPolled ? tr("not polled") : (stale ? tr("stale") : QString());
    int tagWidth = 0;
    if (!tag.isEmpty())
    {
        tagWidth = tfm.horizontalAdvance(tag) + 6;
        p.setPen(missing ? QColor(200, 60, 60) : dimColour());
        p.drawText(titleRect, Qt::AlignRight | Qt::AlignVCenter, tag);
    }
    QColor titleColour = textColour();
    titleColour.setAlphaF(0.65);
    p.setPen(titleColour);
    p.drawText(titleRect.adjusted(0, 0, -tagWidth, 0), Qt::AlignLeft | Qt::AlignVCenter,
               tfm.elidedText(titleText(), Qt::ElideRight, titleRect.width() - tagWidth));
    return QRect(area.left(), titleRect.bottom() + 2, area.width(), area.bottom() - titleRect.bottom() - 2);
}

void DashWidget::paintValueText(QPainter &p, const QRect &rect, const SignalValue &v, const QColor &colour,
                                double maxPixelSize) const
{
    if (rect.width() < 6 || rect.height() < 6) return;
    QString number = cfg.signalRefs.isEmpty() && !usesMessage() ? QStringLiteral("—") : DashFormat::numberText(v, cfg.decimals());
    QString unit = DashFormat::unitText(v, cfg.showUnit(), cfg.unitOverride());

    int size = std::clamp(int(std::min(rect.height() * 0.7, maxPixelSize)), 8, 400);
    QFont numFont = font();
    QFont unitFont = font();
    int numWidth = 0, unitWidth = 0, gap = 0;
    for (;;)
    {
        numFont.setPixelSize(size);
        unitFont.setPixelSize(std::max(6, size * 45 / 100));
        numWidth = QFontMetrics(numFont).horizontalAdvance(number);
        unitWidth = unit.isEmpty() ? 0 : QFontMetrics(unitFont).horizontalAdvance(unit);
        gap = unit.isEmpty() ? 0 : size / 5;
        if (numWidth + gap + unitWidth <= rect.width() || size <= 8) break;
        size = std::max(8, size * 9 / 10);
    }

    QFontMetrics nfm(numFont);
    int total = numWidth + gap + unitWidth;
    int x = rect.left() + std::max(0, (rect.width() - total) / 2);
    int baseline = rect.top() + (rect.height() + nfm.ascent() - nfm.descent()) / 2;

    p.setPen(colour);
    p.setFont(numFont);
    p.drawText(QPoint(x, baseline), nfm.elidedText(number, Qt::ElideRight, rect.width()));
    if (!unit.isEmpty() && total <= rect.width())
    {
        p.setFont(unitFont);
        QColor unitColour = colour;
        unitColour.setAlphaF(unitColour.alphaF() * 0.75);
        p.setPen(unitColour);
        p.drawText(QPoint(x + numWidth + gap, baseline), unit);
    }
}

ValueWidget::ValueWidget(const DashWidgetConfig &config, SignalHub *hub, QWidget *parent)
    : DashWidget(config, hub, parent)
{
    configChanged();
}

void ValueWidget::configChanged()
{
    if (cfg.sparkline()) holdHistory();
    else releaseHistory();
}

void ValueWidget::sparkSpan(double *from, double *to) const
{
    const double now = hub ? double(hub->newestFrameTimeUs()) / 1e6 : 0.0;
    const double w = cfg.windowSeconds();
    *from = hub && hub->isReviewing() ? now - w / 2.0 : now - w;
    *to = hub && hub->isReviewing() ? now + w / 2.0 : now;
}

QVector<QPointF> ValueWidget::sparkPoints() const
{
    QVector<QPointF> points;
    if (!hub || !cfg.sparkline() || cfg.signalRefs.isEmpty()) return points;
    double from, to;
    sparkSpan(&from, &to);
    for (const QPointF &pt : hub->history(primarySignal()))
        if (pt.x() >= from && pt.x() <= to && std::isfinite(pt.y())) points.append(pt);
    return points;
}

QVector<QPointF> ValueWidget::thinned(const QVector<QPointF> &points, double from, double to, int columns)
{
    if (columns < 1 || points.size() <= qsizetype(columns) * 4 || !(to > from)) return points;
    QVector<QPointF> out;
    out.reserve(qsizetype(columns) * 4);
    qsizetype i = 0;
    while (i < points.size())
    {
        auto columnOf = [&](const QPointF &pt) {
            return std::clamp(int((pt.x() - from) / (to - from) * columns), 0, columns - 1);
        };
        const int column = columnOf(points[i]);
        qsizetype lowest = i, highest = i, last = i;
        for (qsizetype j = i + 1; j < points.size() && columnOf(points[j]) == column; j++)
        {
            if (points[j].y() < points[lowest].y()) lowest = j;
            if (points[j].y() > points[highest].y()) highest = j;
            last = j;
        }
        //in the order they came, each once
        qsizetype keep[4] = {i, std::min(lowest, highest), std::max(lowest, highest), last};
        for (int k = 0; k < 4; k++)
            if (k == 0 || keep[k] != keep[k - 1]) out.append(points[keep[k]]);
        i = last + 1;
    }
    return out;
}

void ValueWidget::paintSparkline(QPainter &p, const QRect &rect, const QColor &colour) const
{
    if (rect.width() < 8 || rect.height() < 4) return;
    double from, to;
    sparkSpan(&from, &to);
    const QVector<QPointF> points = thinned(sparkPoints(), from, to, rect.width());
    if (points.isEmpty()) return;
    double lo = points.first().y(), hi = lo;
    for (const QPointF &pt : points)
    {
        lo = std::min(lo, pt.y());
        hi = std::max(hi, pt.y());
    }
    if (hi - lo < 1e-12) //flat: a line across the middle
    {
        lo -= 1.0;
        hi += 1.0;
    }
    auto toPx = [&](double t, double y) {
        return QPointF(rect.left() + (t - from) / std::max(1e-9, to - from) * rect.width(),
                       rect.bottom() - (y - lo) / (hi - lo) * rect.height());
    };
    //each value holds until the next, and the last until now
    QPolygonF line;
    for (int i = 0; i < points.size(); i++)
    {
        if (i > 0) line << toPx(points[i].x(), points[i - 1].y());
        line << toPx(points[i].x(), points[i].y());
    }
    const double end = hub && hub->isReviewing() ? std::min(to, double(hub->newestFrameTimeUs()) / 1e6) : to;
    line << toPx(std::max(end, points.last().x()), points.last().y());
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setClipRect(rect.adjusted(-2, -2, 2, 2));
    QPolygonF fill = line;
    fill << QPointF(line.last().x(), rect.bottom()) << QPointF(line.first().x(), rect.bottom());
    QColor under = colour;
    under.setAlphaF(colour.alphaF() * 0.12);
    p.setPen(Qt::NoPen);
    p.setBrush(under);
    p.drawPolygon(fill);
    QColor stroke = colour;
    stroke.setAlphaF(colour.alphaF() * 0.8);
    p.setPen(QPen(stroke, 1.5));
    p.setBrush(Qt::NoBrush);
    p.drawPolyline(line);
    p.restore();
}

QString ValueWidget::displayText() const
{
    if (cfg.signalRefs.isEmpty() || !hub) return QStringLiteral("—");
    return DashFormat::valueText(hub->value(primarySignal()), cfg.decimals(), cfg.showUnit(), cfg.unitOverride());
}

void ValueWidget::paintEvent(QPaintEvent *event)
{
    QFrame::paintEvent(event);
    QPainter p(this);
    p.setRenderHint(QPainter::TextAntialiasing);
    const QRect area = contentsRect().adjusted(8, 4, -8, -6);
    if (area.width() < 8 || area.height() < 8) return;

    SignalValue v = primaryValue();
    QRect valueRect = paintTitle(p, area).adjusted(2, 0, -2, 0);
    if (cfg.sparkline() && valueRect.height() >= 36)
    {
        //the line takes the bottom third, the number the rest
        const int lineHeight = std::max(12, valueRect.height() / 3);
        const QRect lineRect(valueRect.left(), valueRect.bottom() - lineHeight + 1, valueRect.width(), lineHeight);
        valueRect.setBottom(lineRect.top() - 3);
        paintSparkline(p, lineRect, valueColour(v));
    }
    paintValueText(p, valueRect, v, valueColour(v));
}
