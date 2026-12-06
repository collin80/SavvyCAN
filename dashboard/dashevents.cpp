#include "dashevents.h"
#include <QMouseEvent>
#include <QPainter>
#include <algorithm>

QColor dashSeverityColour(const QString &severity)
{
    if (severity == "alarm") return QColor(0xd0, 0x40, 0x40);
    if (severity == "warning") return QColor(0xe8, 0xa2, 0x20);
    if (severity == "info") return QColor(0x1f, 0x77, 0xd4);
    if (severity == "dtc") return QColor(0xc8, 0x6a, 0x1a);
    if (severity == "sent") return QColor(0x8e, 0x44, 0xad); //a frame the controls sent
    return QColor(0x80, 0x80, 0x80); //a DTC cleared
}

EventLogWidget::EventLogWidget(const DashWidgetConfig &config, SignalHub *hub, QWidget *parent)
    : DashWidget(config, hub, parent)
{
    useTracker(cfg.showDtcEvents());
}

EventLogWidget::~EventLogWidget()
{
    useTracker(false);
}

void EventLogWidget::aboutToDetach()
{
    useTracker(false);
}

void EventLogWidget::configChanged()
{
    useTracker(cfg.showDtcEvents());
    update();
}

void EventLogWidget::useTracker(bool on)
{
    //the DTC tracker only works while something uses it
    if (!hub || on == usingTracker) return;
    usingTracker = on;
    if (on) hub->dtcTracker().addUser();
    else hub->dtcTracker().removeUser();
}

QList<EventLogWidget::Item> EventLogWidget::items() const
{
    QList<Item> list;
    if (!hub) return list;
    if (cfg.showTriggerEvents())
    {
        for (const TriggerHit &hit : hub->triggerHits())
        {
            Item item;
            item.timeUs = hit.timeUs;
            item.severity = hit.severity;
            item.text = hit.text == hit.name ? hit.text : hit.name + ": " + hit.text;
            if (!hit.detail.isEmpty()) item.text += "  (" + hit.detail + ")";
            list.append(item);
        }
    }
    if (cfg.showControlEvents())
    {
        for (const ControlEvent &event : hub->controlEvents())
        {
            Item item;
            item.timeUs = event.timeUs;
            item.id = event.id;
            item.severity = event.severity;
            item.text = event.text;
            list.append(item);
        }
    }
    if (cfg.showDtcEvents())
    {
        for (const DtcEvent &event : hub->dtcTracker().events())
        {
            Item item;
            item.timeUs = event.timeUs;
            item.id = event.entry.frameId;
            item.severity = event.appeared ? "dtc" : "cleared";
            const QString ecu = event.entry.ecuText();
            item.text = event.appeared
                            ? tr("%1 from %2%3").arg(event.entry.dtc.text(), ecu,
                                                     event.firstTime ? tr(" (new)") : QString())
                            : tr("%1 from %2 cleared").arg(event.entry.dtc.text(), ecu);
            if (event.appeared && !event.entry.description.isEmpty()) item.text += ": " + event.entry.description;
            list.append(item);
        }
    }
    std::stable_sort(list.begin(), list.end(), [](const Item &a, const Item &b) { return a.timeUs > b.timeUs; });
    return list;
}

int EventLogWidget::rowAt(const QPoint &pos) const
{
    if (pos.y() < firstRowTop || rowHeight <= 0) return -1;
    int row = (pos.y() - firstRowTop) / rowHeight;
    return row < shown ? row : -1;
}

void EventLogWidget::paintEvent(QPaintEvent *event)
{
    QFrame::paintEvent(event);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRect area = paintTitle(p, contentsRect().adjusted(8, 4, -8, -6));
    shown = 0;
    if (area.width() < 20 || area.height() < 10) return;

    const QList<Item> list = items();
    QFontMetrics fm(font());
    p.setFont(font());
    rowHeight = fm.height() + 6;
    firstRowTop = area.top();
    if (list.isEmpty())
    {
        p.setPen(dimColour());
        p.drawText(area, Qt::AlignCenter | Qt::TextWordWrap,
                   tr("Nothing yet. Triggers acting, DTCs appearing and going, and frames the controls send show here."));
        return;
    }
    const int timeW = fm.horizontalAdvance("99999.999 s") + 10;
    shown = std::min(int(list.size()), std::max(0, area.height() / rowHeight));
    QColor stripe = textColour();
    stripe.setAlphaF(0.04);
    QColor timeColour = textColour();
    timeColour.setAlphaF(0.55);
    for (int i = 0; i < shown; i++)
    {
        const Item &item = list[i];
        const int top = firstRowTop + i * rowHeight;
        if (i % 2 == 1) p.fillRect(QRect(area.left(), top, area.width(), rowHeight), stripe);
        p.setPen(timeColour);
        p.drawText(QRect(area.left() + 2, top, timeW, rowHeight), Qt::AlignLeft | Qt::AlignVCenter,
                   QString::number(double(item.timeUs) / 1e6, 'f', 3) + " s");
        const int dot = std::max(6, fm.height() / 2);
        p.setPen(Qt::NoPen);
        p.setBrush(dashSeverityColour(item.severity));
        p.drawEllipse(QRectF(area.left() + timeW, top + (rowHeight - dot) / 2.0, dot, dot));
        p.setPen(item.severity == "cleared" ? dimColour() : textColour());
        const QRect textRect(area.left() + timeW + dot + 8, top, area.width() - timeW - dot - 10, rowHeight);
        p.drawText(textRect, Qt::AlignLeft | Qt::AlignVCenter, fm.elidedText(item.text, Qt::ElideRight, textRect.width()));
    }
}

void EventLogWidget::mousePressEvent(QMouseEvent *event)
{
    const int row = rowAt(event->position().toPoint());
    if (!editMode() && event->button() == Qt::LeftButton && row >= 0)
    {
        const QList<Item> list = items();
        if (row < list.size())
        {
            emit timeClicked(double(list[row].timeUs) / 1e6, list[row].id);
            event->accept();
            return;
        }
    }
    DashWidget::mousePressEvent(event);
}

QString EventLogWidget::tooltipText() const
{
    QStringList lines;
    lines << "<b>" + tr("Event log").toHtmlEscaped() + "</b>";
    if (hub) lines << tr("%n trigger hit(s)", nullptr, int(hub->triggerHits().size()));
    if (hub && cfg.showDtcEvents()) lines << tr("%n DTC event(s)", nullptr, int(hub->dtcTracker().events().size()));
    if (hub && cfg.showControlEvents())
    {
        const int n = int(hub->controlEvents().size());
        lines << (n == 1 ? tr("1 control event") : tr("%1 control events").arg(n));
    }
    lines << tr("Click an entry to see the log at that moment.");
    return lines.join("<br>");
}
