#include "dashboardcanvas.h"
#include "dashwidget.h"
#include <QDragEnterEvent>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <cmath>

DashboardCanvas::DashboardCanvas(QWidget *parent) : QWidget(parent)
{
    setMinimumWidth(cols * MinCellSize);
    setAcceptDrops(true);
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

QPoint DashboardCanvas::cellAt(const QPoint &pos) const
{
    const int cell = cellSize();
    int x = std::clamp((pos.x() - Gap / 2) / cell, 0, cols - 1);
    int y = std::max(0, (pos.y() - Gap / 2) / cell);
    return QPoint(x, y);
}

DashPage DashboardCanvas::page() const
{
    DashPage p;
    p.name = pageName;
    p.columns = cols;
    p.widgets = configs();
    p.extra = pageExtra;
    return p;
}

void DashboardCanvas::addDashWidget(DashWidget *widget)
{
    widget->setParent(this);
    widgets.append(widget);
    widget->installEventFilter(this);
    widget->setEditMode(editing);
    widget->show();
    relayout();
    update(); //the empty-page hint goes
}

void DashboardCanvas::removeDashWidget(DashWidget *widget)
{
    if (!widgets.removeOne(widget)) return;
    if (dragged == widget) dragged = nullptr;
    //deleted later: this often comes from the widget's own context menu, still on the stack
    widget->removeEventFilter(this);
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
    if (dragged == old) dragged = nullptr;
    old->removeEventFilter(this);
    old->detachFromHub();
    old->hide();
    old->deleteLater();
    replacement->setParent(this);
    widgets[idx] = replacement;
    replacement->installEventFilter(this);
    replacement->setEditMode(editing);
    replacement->show();
    relayout();
}

void DashboardCanvas::clear()
{
    dragged = nullptr;
    qDeleteAll(widgets);
    widgets.clear();
    relayout();
    update();
}

DashWidget *DashboardCanvas::widgetAt(const QPoint &pos) const
{
    for (DashWidget *w : widgets)
        if (w->geometry().contains(pos)) return w;
    return nullptr;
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
    if (editing) rows += 2; //room to drag widgets further down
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

// ---------- edit mode ----------

void DashboardCanvas::setEditMode(bool on)
{
    editing = on;
    dragged = nullptr;
    for (DashWidget *w : widgets)
    {
        w->setEditMode(on);
        w->unsetCursor();
    }
    relayout();
    update();
}

QRect DashboardCanvas::dragTarget(DashWidget *widget, const QRect &start, const QPoint &delta, bool resize) const
{
    const int cell = cellSize();
    const int dx = int(std::lround(double(delta.x()) / cell));
    const int dy = int(std::lround(double(delta.y()) / cell));
    QRect target = start;
    if (resize)
    {
        target.setWidth(std::clamp(start.width() + dx, 1, cols - start.x()));
        target.setHeight(std::max(1, start.height() + dy));
    }
    else
    {
        target.moveTo(std::clamp(start.x() + dx, 0, cols - start.width()), std::max(0, start.y() + dy));
    }
    QList<DashWidgetConfig> others;
    for (DashWidget *w : widgets)
        if (w != widget) others.append(w->config());
    if (DashGrid::overlapsAny(others, target)) return QRect();
    return target;
}

bool DashboardCanvas::placeWidget(DashWidget *widget, const QRect &cells)
{
    if (!widgets.contains(widget) || cells.isEmpty()) return false;
    if (cells.x() < 0 || cells.y() < 0 || cells.x() + cells.width() > cols) return false;
    QList<DashWidgetConfig> others;
    for (DashWidget *w : widgets)
        if (w != widget) others.append(w->config());
    if (DashGrid::overlapsAny(others, cells)) return false;
    if (widget->config().rect() == cells) return true;
    widget->setCellRect(cells);
    relayout();
    emit layoutEdited();
    return true;
}

bool DashboardCanvas::onGrip(DashWidget *widget, const QPoint &widgetPos) const
{
    const int g = DashWidget::GripSize + 4;
    return widgetPos.x() >= widget->width() - g && widgetPos.y() >= widget->height() - g;
}

bool DashboardCanvas::eventFilter(QObject *watched, QEvent *event)
{
    auto *widget = qobject_cast<DashWidget *>(watched);
    if (!editing || !widget || !widgets.contains(widget)) return QWidget::eventFilter(watched, event);

    switch (event->type())
    {
    case QEvent::MouseButtonPress:
    {
        auto *me = static_cast<QMouseEvent *>(event);
        if (me->button() != Qt::LeftButton) return false;
        dragged = widget;
        resizing = onGrip(widget, me->position().toPoint());
        dragStartPos = widget->mapTo(this, me->position().toPoint());
        dragStartCells = widget->config().rect();
        widget->raise();
        return true;
    }
    case QEvent::MouseMove:
    {
        auto *me = static_cast<QMouseEvent *>(event);
        if (dragged != widget)
        {
            widget->setCursor(onGrip(widget, me->position().toPoint()) ? Qt::SizeFDiagCursor : Qt::SizeAllCursor);
            return false;
        }
        QPoint delta = widget->mapTo(this, me->position().toPoint()) - dragStartPos;
        QRect target = dragTarget(widget, dragStartCells, delta, resizing);
        if (!target.isEmpty() && target != widget->config().rect())
        {
            widget->setCellRect(target); //snaps as it goes; stays at the last place that was free
            relayout();
        }
        return true;
    }
    case QEvent::MouseButtonRelease:
    {
        if (dragged != widget) return false;
        dragged = nullptr;
        if (widget->config().rect() != dragStartCells) emit layoutEdited();
        relayout();
        return true;
    }
    default:
        return false;
    }
}

// ---------- signals dropped from the Signals panel ----------

QMimeData *DashboardCanvas::signalMime(const QList<SignalRef> &refs)
{
    QJsonArray list;
    for (const SignalRef &ref : refs) list.append(ref.toJson());
    auto *mime = new QMimeData;
    mime->setData(SignalMimeType, QJsonDocument(list).toJson(QJsonDocument::Compact));
    QStringList names;
    for (const SignalRef &ref : refs) names << ref.signal;
    mime->setText(names.join(", "));
    return mime;
}

QList<SignalRef> DashboardCanvas::signalsFromMime(const QMimeData *mime)
{
    QList<SignalRef> refs;
    if (!mime || !mime->hasFormat(SignalMimeType)) return refs;
    for (const QJsonValue &v : QJsonDocument::fromJson(mime->data(SignalMimeType)).array())
    {
        SignalRef ref = SignalRef::fromJson(v.toObject());
        if (ref.isValid()) refs.append(ref);
    }
    return refs;
}

bool DashboardCanvas::handleDrop(const QPoint &pos, const QMimeData *mime)
{
    QList<SignalRef> refs = signalsFromMime(mime);
    if (refs.isEmpty()) return false;
    if (DashWidget *target = widgetAt(pos))
    {
        emit signalsDroppedOn(target, refs);
        return true;
    }
    emit signalsDropped(refs, cellAt(pos));
    return true;
}

void DashboardCanvas::dragEnterEvent(QDragEnterEvent *event)
{
    if (event->mimeData()->hasFormat(SignalMimeType)) event->acceptProposedAction();
}

void DashboardCanvas::dragMoveEvent(QDragMoveEvent *event)
{
    if (!event->mimeData()->hasFormat(SignalMimeType)) return;
    event->acceptProposedAction();
    QPoint pos = event->position().toPoint();
    QRect hint;
    if (DashWidget *w = widgetAt(pos)) hint = w->config().rect();
    else hint = QRect(cellAt(pos), QSize(1, 1));
    if (hint != dropHint)
    {
        dropHint = hint;
        update();
    }
}

void DashboardCanvas::dragLeaveEvent(QDragLeaveEvent *event)
{
    Q_UNUSED(event);
    dropHint = QRect();
    update();
}

void DashboardCanvas::dropEvent(QDropEvent *event)
{
    dropHint = QRect();
    update();
    if (handleDrop(event->position().toPoint(), event->mimeData())) event->acceptProposedAction();
}

void DashboardCanvas::paintEvent(QPaintEvent *event)
{
    QWidget::paintEvent(event);
    QPainter p(this);

    if (editing)
    {
        //the grid the widgets snap to
        QColor line = palette().color(QPalette::Active, QPalette::WindowText);
        line.setAlphaF(0.045);
        p.setPen(Qt::NoPen);
        p.setBrush(line);
        const int rows = std::max(1, (height() - Gap) / cellSize());
        for (int y = 0; y < rows; y++)
            for (int x = 0; x < cols; x++)
                p.drawRect(cellRect(QRect(x, y, 1, 1)));
    }

    if (!dropHint.isEmpty())
    {
        QColor accent = palette().color(QPalette::Active, QPalette::Highlight);
        p.setPen(QPen(accent, 2, Qt::DashLine));
        accent.setAlphaF(0.15);
        p.setBrush(accent);
        p.drawRect(cellRect(dropHint));
    }

    if (widgets.isEmpty() && !editing)
    {
        p.setPen(palette().color(QPalette::Disabled, QPalette::WindowText));
        p.drawText(rect(), Qt::AlignCenter | Qt::TextWordWrap,
                   tr("This page is empty.\nAdd a value, gauge, bar, indicator or graph with Add, or drag signals here "
                      "from the Signals panel."));
    }
}
