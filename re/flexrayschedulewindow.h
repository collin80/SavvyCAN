#ifndef FLEXRAYSCHEDULEWINDOW_H
#define FLEXRAYSCHEDULEWINDOW_H

#include <QDialog>
#include <QMap>
#include "can_structs.h"
#include "re/flexrayslotcyclemodel.h"

class QTimer;
class QModelIndex;
class QPoint;

namespace Ui {
class FlexRayScheduleWindow;
}

/*
 * FlexRay slot x cycle matrix view.
 *
 * Lays the loaded FlexRay traffic out as a grid of slot ID (rows) x cycle 0..63 (columns) so the
 * cycle-multiplexed FlexRay schedule is visible at a glance. The slot-ID column is the table's frozen
 * vertical header, so it stays put while the 64 cycle columns scroll.
 *
 * P1 built the snapshot grid; P2 added colouring, multiplex detection, the per-slot summary columns
 * and the filters. P3 adds:
 *   - live incremental update as frames arrive (a few-Hz coalescing timer folding only the NEW frames
 *     into the running aggregate, never re-scanning the whole list), with a Live toggle + manual Refresh;
 *   - click a cell/slot -> filter SavvyCAN's main frame list to that slot ID;
 *   - double-click -> graph that slot's payload;
 *   - a right-click context menu (filter / graph / export) with CSV export of the current grid.
 */
class FlexRayScheduleWindow : public QDialog
{
    Q_OBJECT

public:
    explicit FlexRayScheduleWindow(const QVector<CommFrame> *frames, QWidget *parent = nullptr);
    ~FlexRayScheduleWindow();

    void showEvent(QShowEvent *) override;

private slots:
    void rebuild();          //full re-aggregate from the current frame list (open / Refresh)
    void channelChanged();   //show the selected channel's grid
    void filtersChanged();   //apply the toolbar filter controls to the grid

    void onFramesUpdated(int numFrames); //MainWindow::framesUpdated -> mark dirty (P3 live)
    void onLiveTick();       //coalescing timer: fold new frames + repaint (P3 live)

    void onCellClicked(const QModelIndex &index);       //filter the main frame list to the slot
    void onCellDoubleClicked(const QModelIndex &index); //graph the slot's payload
    void onContextMenu(const QPoint &pos);              //right-click menu on the grid
    void exportCsv();        //write the current (filtered) grid to a CSV file

private:
    Ui::FlexRayScheduleWindow *ui;
    const QVector<CommFrame> *modelFrames;
    FlexRaySlotCycleModel *gridModel;
    QMap<quint8, FrChannelSchedule> schedules; //all observed channels, accumulated incrementally

    QTimer *liveTimer = nullptr; //coalesces live repaints to a few Hz
    int  processedCount = 0;     //frames from modelFrames already folded into `schedules`
    bool liveDirty = false;      //new frames (or a reset) are waiting to be applied

    void showChannel(quint8 bus);        //switch the grid to a channel (full reset)
    void syncChannelCombo();             //rebuild the channel selector from `schedules`, keep selection
    void applyLiveUpdate();              //fold new frames into `schedules` and repaint the current grid
    quint8 currentBus(bool *ok = nullptr) const; //the bus of the selected channel
    bool slotForIndex(const QModelIndex &index, quint32 &slotId) const;
    void buildLegend();      //populate the colour-key legend (theme-aware)
    void updateStatusLabel(quint8 bus);
    void closeEvent(QCloseEvent *event) override;
    bool eventFilter(QObject *obj, QEvent *event) override;
    void readSettings();
    void writeSettings();
};

#endif // FLEXRAYSCHEDULEWINDOW_H
