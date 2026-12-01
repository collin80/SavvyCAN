#include "plottheme.h"
#include "qcustomplot.h"
#include "themewatcher.h"
#include "utility.h"

#include <QRandomGenerator>

namespace
{
const char *kAttachedProperty = "plotThemeAttached";
//per pen/color slot: the color the application set, and the color we displayed instead
const char *kBasePrefix = "plotThemeBase_";
const char *kShownPrefix = "plotThemeShown_";

QColor plotBackground(const QCustomPlot *plot)
{
    return plot->palette().color(QPalette::Base);
}


/*
 * Returns the color to display for one color slot of an object. Remembers the application's color so
 * an adjustment can be undone later: if the current color is the one we last displayed, the base is
 * still the remembered one; anything else means the application set a new color.
 */
QColor themedColor(QObject *owner, const char *slot, const QColor &current, const QColor &bg)
{
    if (!current.isValid() || current.alpha() == 0) return current;

    const QByteArray baseKey = QByteArray(kBasePrefix) + slot;
    const QByteArray shownKey = QByteArray(kShownPrefix) + slot;

    QColor base = current;
    const QVariant shown = owner->property(shownKey.constData());
    if (shown.isValid() && shown.value<QColor>() == current)
    {
        base = owner->property(baseKey.constData()).value<QColor>();
    }

    const QColor display = PlotTheme::displayColor(base, bg);
    owner->setProperty(baseKey.constData(), base);
    owner->setProperty(shownKey.constData(), display);
    return display;
}

QPen themedPen(QObject *owner, const char *slot, QPen pen, const QColor &bg)
{
    if (pen.style() == Qt::NoPen) return pen;
    pen.setColor(themedColor(owner, slot, pen.color(), bg));
    return pen;
}

//graphs, selections and items: everything whose color the application chooses
void adjustContent(QCustomPlot *plot)
{
    const QColor bg = plotBackground(plot);

    for (int i = 0; i < plot->plottableCount(); i++)
    {
        QCPAbstractPlottable *p = plot->plottable(i);
        const QPen pen = themedPen(p, "pen", p->pen(), bg);
        if (pen != p->pen()) p->setPen(pen);

        if (QCPSelectionDecorator *dec = p->selectionDecorator())
        {
            const QPen selPen = themedPen(p, "selPen", dec->pen(), bg);
            if (selPen != dec->pen()) dec->setPen(selPen);
        }
    }

    for (int i = 0; i < plot->itemCount(); i++)
    {
        QCPAbstractItem *item = plot->item(i);
        if (QCPItemText *text = qobject_cast<QCPItemText *>(item))
        {
            //text with its own background box is drawn against that box, not the plot
            const QColor textBg = (text->brush().style() != Qt::NoBrush && text->brush().color().alpha() == 255)
                                  ? text->brush().color() : bg;
            const QColor c = themedColor(text, "color", text->color(), textBg);
            if (c != text->color()) text->setColor(c);
            const QPen border = themedPen(text, "pen", text->pen(), bg);
            if (border != text->pen()) text->setPen(border);
        }
        else if (QCPItemStraightLine *line = qobject_cast<QCPItemStraightLine *>(item))
        {
            const QPen pen = themedPen(line, "pen", line->pen(), bg);
            if (pen != line->pen()) line->setPen(pen);
        }
        else if (QCPItemLine *line = qobject_cast<QCPItemLine *>(item))
        {
            const QPen pen = themedPen(line, "pen", line->pen(), bg);
            if (pen != line->pen()) line->setPen(pen);
        }
        else if (QCPItemTracer *tracer = qobject_cast<QCPItemTracer *>(item))
        {
            const QPen pen = themedPen(tracer, "pen", tracer->pen(), bg);
            if (pen != tracer->pen()) tracer->setPen(pen);
        }
    }
}

//Legend items copy the legend's colors only when they are created, so existing ones need updating on a
//theme change and new ones may have been created from an older legend color.
void applyLegendItems(QCustomPlot *plot)
{
    QCPLegend *legend = plot->legend;
    if (!legend) return;
    for (int i = 0; i < legend->itemCount(); i++)
    {
        QCPAbstractLegendItem *item = legend->item(i);
        if (!item) continue;
        if (item->textColor() != legend->textColor()) item->setTextColor(legend->textColor());
        if (item->selectedTextColor() != legend->selectedTextColor()) item->setSelectedTextColor(legend->selectedTextColor());
    }
}

void applyAxis(QCPAxis *axis, const QColor &fg, const QColor &selected, const QColor &grid, const QColor &subGrid)
{
    axis->setBasePen(QPen(fg, 0));
    axis->setTickPen(QPen(fg, 0));
    axis->setSubTickPen(QPen(fg, 0));
    axis->setTickLabelColor(fg);
    axis->setLabelColor(fg);
    axis->setSelectedBasePen(QPen(selected, 2));
    axis->setSelectedTickPen(QPen(selected, 2));
    axis->setSelectedSubTickPen(QPen(selected, 2));
    axis->setSelectedTickLabelColor(selected);
    axis->setSelectedLabelColor(selected);

    if (QCPGrid *g = axis->grid())
    {
        g->setPen(QPen(grid, 0, Qt::DotLine));
        g->setSubGridPen(QPen(subGrid, 0, Qt::DotLine));
        g->setZeroLinePen(QPen(grid, 0, Qt::SolidLine));
    }
}

//background, axes, grid, legend and titles
void applyChrome(QCustomPlot *plot)
{
    const QPalette pal = plot->palette();
    const QColor bg = pal.color(QPalette::Base);
    const QColor fg = pal.color(QPalette::Text);
    const QColor selected = Utility::ensureContrast(pal.color(QPalette::Highlight), bg, PlotTheme::kMinContrast);
    //QCustomPlot's light defaults are (200,200,200) on white, about a 22% mix toward the text
    const QColor grid = Utility::blendColors(bg, fg, 0.22);
    const QColor subGrid = Utility::blendColors(bg, fg, 0.12);

    plot->setBackground(QBrush(bg));

    const QList<QCPAxisRect *> rects = plot->axisRects();
    for (QCPAxisRect *rect : rects)
    {
        rect->setBackground(QBrush(Qt::NoBrush)); //let the plot background show through
        const QList<QCPAxis *> axes = rect->axes();
        for (QCPAxis *axis : axes) applyAxis(axis, fg, selected, grid, subGrid);
    }

    if (QCPLegend *legend = plot->legend)
    {
        legend->setBrush(QBrush(bg));
        legend->setBorderPen(QPen(fg, 0));
        legend->setTextColor(fg);
        legend->setSelectedTextColor(selected);
        legend->setSelectedBorderPen(QPen(selected, 2));
        legend->setSelectedIconBorderPen(QPen(selected, 1));
        legend->setSelectedBrush(QBrush(bg));
    }
    applyLegendItems(plot);

    //titles and other text elements placed in the layout
    const QList<QCPLayoutElement *> elements = plot->plotLayout()->elements(true);
    for (QCPLayoutElement *el : elements)
    {
        if (QCPTextElement *text = qobject_cast<QCPTextElement *>(el))
        {
            text->setTextColor(fg);
            text->setSelectedTextColor(selected);
        }
    }
}
} // namespace

/*
 * Color to draw content with on the given background. Colors that already stand out are untouched.
 * Others get their HSL lightness mirrored (black -> white, navy -> light blue) rather than nudged just
 * over the threshold: nudging every too-dark color to the same minimum lightness would make e.g. a
 * black and a gray series look identical on a dark background. Falls back to a minimal nudge if the
 * mirrored color still isn't enough.
 */
QColor PlotTheme::displayColor(const QColor &base, const QColor &bg)
{
    if (Utility::contrastRatio(base, bg) >= PlotTheme::kMinContrast) return base;
    float h, s, l, a;
    base.toHsl().getHslF(&h, &s, &l, &a);
    const QColor mirrored = QColor::fromHslF(h, s, 1.0f - l, a).toRgb();
    return Utility::ensureContrast(mirrored, bg, PlotTheme::kMinContrast);
}

void PlotTheme::attach(QCustomPlot *plot)
{
    if (!plot || plot->property(kAttachedProperty).toBool()) return;
    plot->setProperty(kAttachedProperty, true);

    applyChrome(plot);

    //Graphs, items and legend entries are added and recolored by the application at any time; checking
    //them right before drawing catches all of that without touching every call site. Cheap compared
    //to the drawing itself, and only objects whose colors are actually off get modified.
    QObject::connect(plot, &QCustomPlot::beforeReplot, plot, [plot]() {
        applyLegendItems(plot);
        adjustContent(plot);
    });

    QObject::connect(ThemeWatcher::instance(), &ThemeWatcher::themeChanged, plot, [plot]() {
        applyChrome(plot);
        plot->replot(); //beforeReplot re-checks the content against the new background
    });
}

QColor PlotTheme::randomSeriesColor()
{
    const bool dark = Utility::isDarkTheme();
    QRandomGenerator *rng = QRandomGenerator::global();
    const float hue = rng->bounded(360) / 360.0f;
    const float sat = 0.55f + rng->bounded(35) / 100.0f;           // 0.55 - 0.89
    const float light = (dark ? 0.60f : 0.32f) + rng->bounded(12) / 100.0f;
    //greens and yellows are much brighter than blues at the same HSL lightness, so make sure
    const QColor bg = QApplication::palette().color(QPalette::Base);
    return Utility::ensureContrast(QColor::fromHslF(hue, sat, light).toRgb(), bg, PlotTheme::kMinContrast);
}
