#ifndef PLOTTHEME_H
#define PLOTTHEME_H

#include <QColor>

class QCustomPlot;

/*
 * Makes QCustomPlot widgets follow the application's light/dark theme. QCustomPlot otherwise draws a
 * hardcoded white background with black axes, text and legend.
 *
 * attach() does two things:
 *  - "Chrome" (background, axes, ticks, grid, legend, title text) is set from the palette now and again
 *    whenever ThemeWatcher reports a theme change.
 *  - Before every replot, the pens of graphs, selection decorators, text and line items are checked
 *    against the plot background and, if they would be hard to see, have their lightness mirrored with
 *    the hue kept (black -> white, navy -> light blue), so series that were distinct stay distinct. The color the code originally chose is
 *    remembered, so switching back to a light theme restores it exactly, and colors set later by the
 *    application (new graphs, edited colors) are picked up automatically.
 *
 * Only what is displayed changes; colors stored in graph definitions etc. are untouched.
 */
namespace PlotTheme
{
    // Theme the plot now and keep it themed for its lifetime. Safe to call more than once.
    void attach(QCustomPlot *plot);

    // The color content chosen as `base` is actually drawn with on background `bg`. Use it for anything
    // outside the plot that has to match a series (legend swatches in tables, etc).
    QColor displayColor(const QColor &base, const QColor &bg);

    // A random but always visible series color for the current theme (random hue, lightness suited
    // to the background).
    QColor randomSeriesColor();

    // Minimum contrast enforced between plotted content and the plot background (WCAG non-text: 3:1)
    constexpr double kMinContrast = 3.0;
}

#endif // PLOTTHEME_H
