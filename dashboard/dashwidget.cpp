#include "dashwidget.h"
#include <QContextMenuEvent>
#include <QHelpEvent>
#include <QMenu>
#include <QPainter>
#include <QToolTip>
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
    unsubscribe();
}

void DashWidget::subscribe()
{
    if (!hub) return;
    for (const SignalRef &ref : cfg.signalRefs) hub->addSignal(ref);
}

void DashWidget::unsubscribe()
{
    if (!hub) return;
    for (const SignalRef &ref : cfg.signalRefs) hub->removeSignal(ref);
}

void DashWidget::detachFromHub()
{
    unsubscribe();
    hub = nullptr;
}

void DashWidget::setConfig(const DashWidgetConfig &config)
{
    //add the new signals before dropping the old so a signal kept by both stays in the hub with its value
    DashWidgetConfig old = cfg;
    cfg = config;
    subscribe();
    if (hub)
        for (const SignalRef &ref : old.signalRefs) hub->removeSignal(ref);
    update();
}

QString DashWidget::titleText() const
{
    if (!cfg.title.isEmpty()) return cfg.title;
    return primarySignal().displayName();
}

bool DashWidget::isStale() const
{
    return hub && !cfg.signalRefs.isEmpty() && hub->isStale(primarySignal(), cfg.staleMs);
}

bool DashWidget::isMissing() const
{
    return hub && !cfg.signalRefs.isEmpty() && !hub->value(primarySignal()).found;
}

QStringList DashWidget::types()
{
    return {"value"};
}

QString DashWidget::typeName(const QString &type)
{
    if (type == "value") return tr("Value");
    return type;
}

DashWidget *DashWidget::create(const DashWidgetConfig &config, SignalHub *hub, QWidget *parent)
{
    //unknown types (from a newer version) still show as a value so the file keeps them on save
    return new ValueWidget(config, hub, parent);
}

void DashWidget::contextMenuEvent(QContextMenuEvent *event)
{
    QMenu menu(this);
    QAction *props = menu.addAction(tr("Properties..."));
    QAction *del = menu.addAction(tr("Delete"));
    QAction *chosen = menu.exec(event->globalPos());
    if (chosen == props) emit propertiesRequested(this);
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
        if (!v.found)
        {
            lines << tr("Not in any loaded DBC file");
            continue;
        }
        lines << tr("Message ID 0x%1").arg(QString::number(v.info.messageId, 16).toUpper());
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

    SignalValue v = (hub && !cfg.signalRefs.isEmpty()) ? hub->value(primarySignal()) : SignalValue();
    const bool stale = isStale();
    const bool missing = !cfg.signalRefs.isEmpty() && !v.found;

    QColor textColour = palette().color(QPalette::Active, QPalette::Text);
    QColor dimColour = palette().color(QPalette::Disabled, QPalette::Text);
    QColor titleColour = textColour;
    titleColour.setAlphaF(0.65);

    //title along the top
    QFont titleFont = font();
    p.setFont(titleFont);
    QFontMetrics tfm(titleFont);
    QRect titleRect(area.left(), area.top(), area.width(), tfm.height());
    QString tag = missing ? tr("not found") : (stale ? tr("stale") : QString());
    int tagWidth = 0;
    if (!tag.isEmpty())
    {
        tagWidth = tfm.horizontalAdvance(tag) + 6;
        p.setPen(missing ? QColor(200, 60, 60) : dimColour);
        p.drawText(titleRect, Qt::AlignRight | Qt::AlignVCenter, tag);
    }
    p.setPen(titleColour);
    p.drawText(titleRect.adjusted(0, 0, -tagWidth, 0), Qt::AlignLeft | Qt::AlignVCenter,
               tfm.elidedText(titleText(), Qt::ElideRight, titleRect.width() - tagWidth));

    //the value, as large as fits below it
    QRect valueRect(area.left() + 2, titleRect.bottom() + 2, area.width() - 4, area.bottom() - titleRect.bottom() - 2);
    if (valueRect.height() < 6) return;
    QString number = DashFormat::numberText(v, cfg.decimals());
    if (cfg.signalRefs.isEmpty()) number = QStringLiteral("—");
    QString unit = DashFormat::unitText(v, cfg.showUnit(), cfg.unitOverride());

    int size = std::clamp(int(valueRect.height() * 0.7), 8, 400);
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
        if (numWidth + gap + unitWidth <= valueRect.width() || size <= 8) break;
        size = std::max(8, size * 9 / 10);
    }

    QFontMetrics nfm(numFont);
    int total = numWidth + gap + unitWidth;
    int x = valueRect.left() + std::max(0, (valueRect.width() - total) / 2);
    int baseline = valueRect.top() + (valueRect.height() + nfm.ascent() - nfm.descent()) / 2;

    p.setPen((stale || missing || !v.hasValue) ? dimColour : textColour);
    p.setFont(numFont);
    p.drawText(QPoint(x, baseline), nfm.elidedText(number, Qt::ElideRight, valueRect.width()));
    if (!unit.isEmpty() && numWidth + gap + unitWidth <= valueRect.width())
    {
        p.setFont(unitFont);
        QColor unitColour = p.pen().color();
        unitColour.setAlphaF(unitColour.alphaF() * 0.75);
        p.setPen(unitColour);
        p.drawText(QPoint(x + numWidth + gap, baseline), unit);
    }
}
