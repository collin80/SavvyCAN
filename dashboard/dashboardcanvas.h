#ifndef DASHBOARDCANVAS_H
#define DASHBOARDCANVAS_H

#include <QJsonObject>
#include <QList>
#include <QWidget>
#include "dashlayout.h"

class DashWidget;
class QMimeData;

//One dashboard page: widgets laid out on a grid of square cells that scales with the window.
//In edit mode, widgets are dragged to move and dragged by their corner grip to resize, snapping to cells and
//never overlapping. Signals dragged from the Signals panel can be dropped on it at any time.
class DashboardCanvas : public QWidget
{
    Q_OBJECT
public:
    explicit DashboardCanvas(QWidget *parent = nullptr);

    static constexpr int Gap = 6;          //pixels between widgets
    static constexpr int MinCellSize = 40; //below this the page scrolls sideways instead
    static constexpr const char *SignalMimeType = "application/x-savvycan-signals";

    void setColumns(int columns);
    int columns() const { return cols; }
    int cellSize() const;
    QRect cellRect(const QRect &cells) const; //grid cells -> pixels
    QPoint cellAt(const QPoint &pos) const;   //pixels -> the cell under them

    QString pageName;     //the tab's name
    QJsonObject pageExtra; //page fields this version doesn't know, written back as they were
    DashPage page() const;

    void addDashWidget(DashWidget *widget);
    void removeDashWidget(DashWidget *widget); //deletes it once control is back in the event loop
    void replaceDashWidget(DashWidget *old, DashWidget *replacement); //same place in the list; deletes the old later
    void clear();
    const QList<DashWidget *> &dashWidgets() const { return widgets; }
    DashWidget *widgetAt(const QPoint &pos) const;
    QList<DashWidgetConfig> configs() const;

    void setEditMode(bool on);
    bool editMode() const { return editing; }
    //where a drag that started on start (cells) and has moved by delta (pixels) puts the widget: moved, or resized
    //from its bottom right corner. Clamped to the page; empty if it would overlap another widget.
    QRect dragTarget(DashWidget *widget, const QRect &start, const QPoint &delta, bool resize) const;
    bool placeWidget(DashWidget *widget, const QRect &cells); //false (and unchanged) if off the page or overlapping

    static QMimeData *signalMime(const QList<SignalRef> &refs);
    static QList<SignalRef> signalsFromMime(const QMimeData *mime);
    bool handleDrop(const QPoint &pos, const QMimeData *mime); //what dropping signals at pos does

    void relayout();
    QSize sizeHint() const override;

signals:
    void layoutEdited();                                          //a widget was moved or resized
    void signalsDropped(const QList<SignalRef> &refs, const QPoint &cell);
    void signalsDroppedOn(DashWidget *widget, const QList<SignalRef> &refs);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragMoveEvent(QDragMoveEvent *event) override;
    void dragLeaveEvent(QDragLeaveEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private:
    bool onGrip(DashWidget *widget, const QPoint &widgetPos) const;

    int cols = 12;
    QList<DashWidget *> widgets;
    bool editing = false;

    //a drag in progress
    DashWidget *dragged = nullptr;
    bool resizing = false;
    QPoint dragStartPos;   //canvas pixels
    QRect dragStartCells;
    QRect dropHint;        //cells highlighted while signals are dragged over the page
};

#endif // DASHBOARDCANVAS_H
