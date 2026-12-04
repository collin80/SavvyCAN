#ifndef DASHBOARDCANVAS_H
#define DASHBOARDCANVAS_H

#include <QList>
#include <QWidget>
#include "dashlayout.h"

class DashWidget;

//One dashboard page: widgets laid out on a grid of square cells that scales with the window
class DashboardCanvas : public QWidget
{
    Q_OBJECT
public:
    explicit DashboardCanvas(QWidget *parent = nullptr);

    static constexpr int Gap = 6;          //pixels between widgets
    static constexpr int MinCellSize = 40; //below this the page scrolls sideways instead

    void setColumns(int columns);
    int columns() const { return cols; }
    int cellSize() const;
    QRect cellRect(const QRect &cells) const; //grid cells -> pixels

    void addDashWidget(DashWidget *widget);
    void removeDashWidget(DashWidget *widget); //deletes it once control is back in the event loop
    void replaceDashWidget(DashWidget *old, DashWidget *replacement); //same place in the list; deletes the old later
    void clear();
    const QList<DashWidget *> &dashWidgets() const { return widgets; }
    QList<DashWidgetConfig> configs() const;

    void relayout();
    QSize sizeHint() const override;

protected:
    void resizeEvent(QResizeEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    int cols = 12;
    QList<DashWidget *> widgets;
};

#endif // DASHBOARDCANVAS_H
