#include "dashboardcanvas.h"
#include "dashwidget.h"
#include <QPainter>

DashboardCanvas::DashboardCanvas(QWidget *parent) : QWidget(parent)
{
    setMinimumWidth(cols * MinCellSize);
}

void DashboardCanvas::setColumns(int columns)
{
    cols = std::clamp(columns, int(DashLayout::MinColumns), int(DashLayout::MaxColumns));
    setMinimumWidth(cols * MinCellSize);
    relayout();
}

int DashboardCanvas::cellSize() const
{
    return std::max(int(MinCellSize), (width() - Gap) / cols);
}

QRect DashboardCanvas::cellRect(const QRect &cells) const
{
    const int cell = cellSize();
    return QRect(Gap + cells.x() * cell, Gap + cells.y() * cell, cells.width() * cell - Gap, cells.height() * cell - Gap);
}

void DashboardCanvas::addDashWidget(DashWidget *widget)
{
    widget->setParent(this);
    widgets.append(widget);
    widget->show();
    relayout();
    update(); //the empty-page hint goes
}

void DashboardCanvas::removeDashWidget(DashWidget *widget)
{
    if (!widgets.removeOne(widget)) return;
    //deleted later: this often comes from the widget's own context menu, still on the stack
    widget->detachFromHub();
    widget->hide();
    widget->deleteLater();
    relayout();
    update();
}

void DashboardCanvas::replaceDashWidget(DashWidget *old, DashWidget *replacement)
{
    int idx = widgets.indexOf(old);
    if (idx < 0)
    {
        addDashWidget(replacement);
        return;
    }
    old->detachFromHub();
    old->hide();
    old->deleteLater();
    replacement->setParent(this);
    widgets[idx] = replacement;
    replacement->show();
    relayout();
}

void DashboardCanvas::clear()
{
    qDeleteAll(widgets);
    widgets.clear();
    relayout();
    update();
}

QList<DashWidgetConfig> DashboardCanvas::configs() const
{
    QList<DashWidgetConfig> list;
    for (DashWidget *w : widgets) list.append(w->config());
    return list;
}

void DashboardCanvas::relayout()
{
    int rows = 0;
    for (DashWidget *w : widgets)
    {
        w->setGeometry(cellRect(w->config().rect()));
        rows = std::max(rows, w->config().y + w->config().h);
    }
    //tall enough for every widget, so the scroll area scrolls down to the last row
    int needed = Gap + rows * cellSize();
    if (minimumHeight() != needed) setMinimumHeight(needed);
}

QSize DashboardCanvas::sizeHint() const
{
    return QSize(cols * 80, 6 * 80);
}

void DashboardCanvas::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    relayout();
}

void DashboardCanvas::paintEvent(QPaintEvent *event)
{
    QWidget::paintEvent(event);
    if (!widgets.isEmpty()) return;
    QPainter p(this);
    QColor colour = palette().color(QPalette::Disabled, QPalette::WindowText);
    p.setPen(colour);
    p.drawText(rect(), Qt::AlignCenter | Qt::TextWordWrap,
               tr("This page is empty.\nAdd a value, gauge, bar or indicator with Add, and pick a signal from a loaded DBC file."));
}
