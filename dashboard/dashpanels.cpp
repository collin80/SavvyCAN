#include "dashpanels.h"
#include <QPainter>
#include <cmath>

// ---------- statistic ----------

StatsWidget::StatsWidget(const DashWidgetConfig &config, SignalHub *hub, QWidget *parent)
    : DashWidget(config, hub, parent)
{
    holdHistory();
}

void StatsWidget::configChanged()
{
    holdHistory();
}

StatsWidget::Stats StatsWidget::stats() const
{
    Stats s;
    if (!hub || cfg.signalRefs.isEmpty()) return s;
    const QVector<QPointF> points = hub->history(primarySignal());
    double sum = 0.0;
    for (const QPointF &pt : points)
    {
        const double v = pt.y();
        if (s.count == 0) s.min = s.max = v;
        s.min = std::min(s.min, v);
        s.max = std::max(s.max, v);
        sum += v;
        s.count++;
    }
    if (s.count > 0) s.mean = sum / s.count;
    return s;
}

QString StatsWidget::statText(double value) const
{
    SignalValue v = primaryValue();
    v.value = value;
    v.text.clear(); //a number, even for a signal with a value table
    return DashFormat::numberText(v, cfg.decimals());
}

void StatsWidget::paintEvent(QPaintEvent *event)
{
    QFrame::paintEvent(event);
    QPainter p(this);
    p.setRenderHint(QPainter::TextAntialiasing);
    const QRect area = contentsRect().adjusted(8, 4, -8, -6);
    if (area.width() < 8 || area.height() < 8) return;

    SignalValue v = primaryValue();
    const QRect rest = paintTitle(p, area);
    const bool dim = !v.found || !v.hasValue || isStale();

    //the current value on top, the three figures in a row under it
    QFont labelFont = font();
    labelFont.setPixelSize(std::clamp(rest.height() / 9, 8, 14));
    QFontMetrics lfm(labelFont);
    const int rowHeight = std::clamp(rest.height() * 2 / 5, lfm.height() * 2, 120);
    QRect valueRect(rest.left(), rest.top(), rest.width(), rest.height() - rowHeight);
    paintValueText(p, valueRect.adjusted(2, 0, -2, 0), v, valueColour(v));

    const Stats s = stats();
    const QString labels[3] = {tr("min"), tr("avg"), tr("max")};
    const double figures[3] = {s.min, s.mean, s.max};
    const int colWidth = rest.width() / 3;
    const int top = rest.bottom() - rowHeight + 1;
    QColor labelColour = textColour();
    labelColour.setAlphaF(0.55);
    for (int c = 0; c < 3; c++)
    {
        QRect col(rest.left() + c * colWidth, top, colWidth, rowHeight);
        p.setFont(labelFont);
        p.setPen(labelColour);
        p.drawText(QRect(col.left(), col.top(), col.width(), lfm.height()), Qt::AlignHCenter | Qt::AlignTop, labels[c]);

        QString text = s.count > 0 ? statText(figures[c]) : QStringLiteral("—");
        QFont figFont = font();
        int size = std::clamp(int((rowHeight - lfm.height()) * 0.7), 8, 48);
        figFont.setPixelSize(size);
        while (size > 8 && QFontMetrics(figFont).horizontalAdvance(text) > col.width() * 0.82) //a gap between them
            figFont.setPixelSize(--size);
        p.setFont(figFont);
        QColor colour = dim || s.count == 0 ? dimColour() : textColour();
        QColor zone;
        if (!dim && s.count > 0 && DashFormat::zoneColour(cfg.zones(), figures[c], &zone)) colour = zone;
        p.setPen(colour);
        QRect figRect(col.left(), col.top() + lfm.height(), col.width(), rowHeight - lfm.height());
        p.drawText(figRect, Qt::AlignHCenter | Qt::AlignVCenter,
                   QFontMetrics(figFont).elidedText(text, Qt::ElideRight, col.width()));
    }
}

// ---------- table ----------

QString TableWidget::rowValueText(int row) const
{
    if (!hub || row < 0 || row >= cfg.signalRefs.count()) return QString();
    const SignalRef &ref = cfg.signalRefs[row];
    SignalValue v = hub->value(ref);
    if (!v.found) return ref.derived ? tr("error") : tr("not found");
    return DashFormat::valueText(v, cfg.decimals(), cfg.showUnit(), cfg.unitOverride());
}

void TableWidget::paintEvent(QPaintEvent *event)
{
    QFrame::paintEvent(event);
    QPainter p(this);
    p.setRenderHint(QPainter::TextAntialiasing);
    QRect area = contentsRect().adjusted(8, 4, -8, -6);
    if (area.width() < 8 || area.height() < 8) return;

    QFontMetrics fm(font());
    p.setFont(font());
    if (!cfg.title.isEmpty())
    {
        QColor titleColour = textColour();
        titleColour.setAlphaF(0.65);
        p.setPen(titleColour);
        QRect titleRect(area.left(), area.top(), area.width(), fm.height());
        p.drawText(titleRect, Qt::AlignLeft | Qt::AlignVCenter, fm.elidedText(cfg.title, Qt::ElideRight, area.width()));
        area.setTop(titleRect.bottom() + 3);
    }

    const int rowHeight = fm.height() + 6;
    const int total = cfg.signalRefs.count();
    int fit = std::max(0, area.height() / rowHeight);
    shownRows = std::min(total, fit);
    const bool more = shownRows < total && shownRows > 0;
    if (more) shownRows--; //the last row says how many more there are

    QColor stripe = textColour();
    stripe.setAlphaF(0.04);
    for (int row = 0; row < shownRows; row++)
    {
        QRect r(area.left(), area.top() + row * rowHeight, area.width(), rowHeight);
        if (row % 2 == 1) p.fillRect(r, stripe);
        const SignalRef &ref = cfg.signalRefs[row];
        SignalValue v = hub ? hub->value(ref) : SignalValue();
        const bool stale = hub && hub->isStale(ref, cfg.staleMs);

        QString valueText = rowValueText(row);
        QColor valueColour = textColour();
        if (!v.found) valueColour = QColor(200, 60, 60);
        else if (!v.hasValue || stale) valueColour = dimColour();
        else
        {
            QColor zone;
            if (DashFormat::zoneColour(cfg.zones(), v.value, &zone)) valueColour = zone;
        }
        const int valueWidth = std::min(fm.horizontalAdvance(valueText) + 4, r.width() * 3 / 5);
        QRect valueRect(r.right() - valueWidth - 4, r.top(), valueWidth, r.height());
        QRect nameRect(r.left() + 4, r.top(), r.width() - valueWidth - 12, r.height());

        QColor nameColour = textColour();
        nameColour.setAlphaF(stale || !v.found ? 0.45 : 0.75);
        p.setPen(nameColour);
        p.drawText(nameRect, Qt::AlignLeft | Qt::AlignVCenter, fm.elidedText(ref.displayName(), Qt::ElideRight, nameRect.width()));
        p.setPen(valueColour);
        p.drawText(valueRect, Qt::AlignRight | Qt::AlignVCenter, fm.elidedText(valueText, Qt::ElideLeft, valueRect.width()));
    }
    if (more)
    {
        QRect r(area.left(), area.top() + shownRows * rowHeight, area.width(), rowHeight);
        p.setPen(dimColour());
        p.drawText(r.adjusted(4, 0, -4, 0), Qt::AlignLeft | Qt::AlignVCenter,
                   tr("+%n more (make the table taller)", nullptr, int(total - shownRows)));
    }
    if (total == 0)
    {
        p.setPen(dimColour());
        p.drawText(area, Qt::AlignCenter | Qt::TextWordWrap, tr("Drop signals here"));
    }
}
