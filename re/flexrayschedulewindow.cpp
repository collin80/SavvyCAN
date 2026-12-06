#include "flexrayschedulewindow.h"
#include "ui_flexrayschedulewindow.h"

#include <QCheckBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QHeaderView>
#include <QLabel>
#include <QLayoutItem>
#include <QMenu>
#include <QMessageBox>
#include <QSaveFile>
#include <QSettings>
#include <QTimer>
#include "mainwindow.h"
#include "utility.h"

//How often the live view coalesces incoming frames into a repaint (ms). FlexRay is a firehose, so the
//grid is updated a few times a second, not per frame - the per-frame cost is just an O(1) map update.
static constexpr int FR_LIVE_REFRESH_MS = 250;

FlexRayScheduleWindow::FlexRayScheduleWindow(const QVector<CommFrame> *frames, QWidget *parent) :
    QDialog(parent),
    ui(new Ui::FlexRayScheduleWindow)
{
    ui->setupUi(this);
    setWindowFlags(Qt::Window);

    modelFrames = frames;

    gridModel = new FlexRaySlotCycleModel(this);
    ui->tableView->setModel(gridModel);

    //64 cycle columns: keep them narrow and uniform; the slot-ID column is the (frozen) vertical header
    ui->tableView->horizontalHeader()->setDefaultSectionSize(26);
    ui->tableView->horizontalHeader()->setSectionResizeMode(QHeaderView::Fixed);
    ui->tableView->horizontalHeader()->setHighlightSections(false);
    //the summary columns (Count / Repeat / Mux) carry text, so size them to their contents
    for (int c = FR_COL_COUNT; c < FR_TOTAL_COLS; ++c)
        ui->tableView->horizontalHeader()->setSectionResizeMode(c, QHeaderView::ResizeToContents);
    ui->tableView->verticalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    ui->tableView->setSelectionMode(QAbstractItemView::SingleSelection);
    ui->tableView->setEditTriggers(QAbstractItemView::NoEditTriggers);
    ui->tableView->setContextMenuPolicy(Qt::CustomContextMenu);

    connect(ui->btnRefresh, &QAbstractButton::clicked, this, &FlexRayScheduleWindow::rebuild);
    connect(ui->cbChannel, SIGNAL(currentIndexChanged(int)), this, SLOT(channelChanged()));
    connect(ui->chkHideStatic, &QCheckBox::toggled, this, &FlexRayScheduleWindow::filtersChanged);
    connect(ui->chkOnlyMux,    &QCheckBox::toggled, this, &FlexRayScheduleWindow::filtersChanged);
    connect(ui->chkHideNull,   &QCheckBox::toggled, this, &FlexRayScheduleWindow::filtersChanged);
    connect(ui->spinMinCount, SIGNAL(valueChanged(int)), this, SLOT(filtersChanged()));

    //P3 interaction: click -> filter the main list, double-click -> graph, right-click -> menu
    connect(ui->tableView, &QAbstractItemView::clicked,       this, &FlexRayScheduleWindow::onCellClicked);
    connect(ui->tableView, &QAbstractItemView::doubleClicked, this, &FlexRayScheduleWindow::onCellDoubleClicked);
    connect(ui->tableView, &QWidget::customContextMenuRequested, this, &FlexRayScheduleWindow::onContextMenu);

    //P3 live update: coalesce incoming frames into a few-Hz repaint
    connect(MainWindow::getReference(), SIGNAL(framesUpdated(int)), this, SLOT(onFramesUpdated(int)));
    liveTimer = new QTimer(this);
    liveTimer->setInterval(FR_LIVE_REFRESH_MS);
    connect(liveTimer, &QTimer::timeout, this, &FlexRayScheduleWindow::onLiveTick);
    liveTimer->start();

    buildLegend();
    installEventFilter(this);

    rebuild();
}

FlexRayScheduleWindow::~FlexRayScheduleWindow()
{
    removeEventFilter(this);
    delete ui;
}

bool FlexRayScheduleWindow::eventFilter(QObject *obj, QEvent *event)
{
    //standard event processing (no modal help doc for P1)
    return QObject::eventFilter(obj, event);
}

void FlexRayScheduleWindow::showEvent(QShowEvent *event)
{
    QDialog::showEvent(event);
    readSettings();
    //P1 is a snapshot: refresh the grid each time the window is (re)opened
    rebuild();
}

void FlexRayScheduleWindow::closeEvent(QCloseEvent *event)
{
    Q_UNUSED(event);
    writeSettings();
}

void FlexRayScheduleWindow::rebuild()
{
    if (!modelFrames) return;

    //full snapshot: re-aggregate the whole list and reset the live cursor to "caught up"
    schedules = FrScheduleAnalysis::aggregate(*modelFrames);
    processedCount = modelFrames->count();
    liveDirty = false;

    syncChannelCombo();

    if (ui->cbChannel->count() > 0)
        showChannel(static_cast<quint8>(ui->cbChannel->currentData().toUInt()));
    else
        showChannel(0);
}

//Rebuild the channel selector from the observed channels, keeping the user's current selection.
//Signals are blocked so this never triggers channelChanged(); callers refresh the grid themselves.
void FlexRayScheduleWindow::syncChannelCombo()
{
    quint8 prevBus = 0;
    bool hadSelection = (ui->cbChannel->count() > 0);
    if (hadSelection) prevBus = static_cast<quint8>(ui->cbChannel->currentData().toUInt());

    ui->cbChannel->blockSignals(true);
    ui->cbChannel->clear();
    int restoreIdx = 0, fr = 1;
    for (auto it = schedules.constBegin(); it != schedules.constEnd(); ++it, ++fr)
    {
        const quint8 bus = it.key();
        ui->cbChannel->addItem(QStringLiteral("FR%1 (bus %2)").arg(fr).arg(bus), bus);
        if (hadSelection && bus == prevBus) restoreIdx = ui->cbChannel->count() - 1;
    }
    ui->cbChannel->setCurrentIndex(restoreIdx);
    ui->cbChannel->blockSignals(false);
}

quint8 FlexRayScheduleWindow::currentBus(bool *ok) const
{
    if (ui->cbChannel->count() == 0)
    {
        if (ok) *ok = false;
        return 0;
    }
    if (ok) *ok = true;
    return static_cast<quint8>(ui->cbChannel->currentData().toUInt());
}

void FlexRayScheduleWindow::onFramesUpdated(int numFrames)
{
    //convention (MainWindow::framesUpdated): -1 = all frames cleared, -2 = a whole new set, else the
    //count of frames just appended. In every case we only flag "dirty"; the coalescing timer does the
    //actual folding/repaint so a busy bus can't thrash the UI.
    if (numFrames == -1 || numFrames == -2)
    {
        schedules.clear();
        processedCount = 0; //re-fold from the start of the (new/empty) list on the next tick
    }
    liveDirty = true;
}

void FlexRayScheduleWindow::onLiveTick()
{
    if (!liveDirty) return;
    if (!ui->chkLive->isChecked()) return; //paused: leave the view frozen (Refresh still snapshots)
    applyLiveUpdate();
    liveDirty = false;
}

void FlexRayScheduleWindow::applyLiveUpdate()
{
    if (!modelFrames) return;

    const int count = modelFrames->count();
    //the list shrank without a clear signal (shouldn't normally happen) -> rebuild from scratch
    if (count < processedCount)
    {
        schedules.clear();
        processedCount = 0;
    }

    const int channelsBefore = schedules.size();
    for (int i = processedCount; i < count; ++i)
        FrScheduleAnalysis::mergeFrame(schedules, modelFrames->at(i));
    processedCount = count;

    //a new channel may have appeared in this batch; refresh the selector if so (keeps the selection)
    if (schedules.size() != channelsBefore)
        syncChannelCombo();

    bool haveBus = false;
    const quint8 bus = currentBus(&haveBus);
    if (haveBus && schedules.contains(bus))
    {
        gridModel->updateSchedule(schedules[bus]); //in-place repaint; preserves selection when rows are stable
        updateStatusLabel(bus);
    }
    else
    {
        gridModel->clear();
        ui->lblStatus->setText(tr("No FlexRay frames in the current capture."));
    }
}

void FlexRayScheduleWindow::channelChanged()
{
    if (ui->cbChannel->count() == 0) return;
    showChannel(static_cast<quint8>(ui->cbChannel->currentData().toUInt()));
}

void FlexRayScheduleWindow::showChannel(quint8 bus)
{
    if (!schedules.contains(bus))
    {
        gridModel->clear();
        ui->lblStatus->setText(tr("No FlexRay frames in the current capture."));
        return;
    }

    const FrChannelSchedule &sched = schedules[bus];
    gridModel->setSchedule(sched);
    updateStatusLabel(bus);
}

void FlexRayScheduleWindow::filtersChanged()
{
    FrFilterSettings f;
    f.hideStatic      = ui->chkHideStatic->isChecked();
    f.onlyMultiplexed = ui->chkOnlyMux->isChecked();
    f.hideNull        = ui->chkHideNull->isChecked();
    f.minCount        = static_cast<quint32>(ui->spinMinCount->value());
    gridModel->setFilters(f);
    if (ui->cbChannel->count() > 0)
        updateStatusLabel(static_cast<quint8>(ui->cbChannel->currentData().toUInt()));
}

void FlexRayScheduleWindow::updateStatusLabel(quint8 bus)
{
    if (!schedules.contains(bus))
    {
        ui->lblStatus->setText(tr("No FlexRay frames in the current capture."));
        return;
    }
    const int total = schedules[bus].slotRows.size();
    const int shown = gridModel->rowCount();
    if (shown == total)
        ui->lblStatus->setText(tr("%1 slot(s) on bus %2").arg(total).arg(bus));
    else
        ui->lblStatus->setText(tr("%1 of %2 slot(s) on bus %3 (filtered)").arg(shown).arg(total).arg(bus));
}

bool FlexRayScheduleWindow::slotForIndex(const QModelIndex &index, quint32 &slotId) const
{
    if (!index.isValid()) return false;
    return gridModel->slotForRow(index.row(), slotId); //any column maps to the row's slot
}

void FlexRayScheduleWindow::onCellClicked(const QModelIndex &index)
{
    quint32 slotId = 0;
    if (!slotForIndex(index, slotId)) return;
    //filter SavvyCAN's main frame list to this slot ID, reusing the main window's own filter plumbing
    MainWindow::getReference()->filterMainListToID(static_cast<int>(slotId));
}

void FlexRayScheduleWindow::onCellDoubleClicked(const QModelIndex &index)
{
    quint32 slotId = 0;
    if (!slotForIndex(index, slotId)) return;
    bool haveBus = false;
    const quint8 bus = currentBus(&haveBus);
    //hand the slot's payload to the graphing window (a raw byte-0 graph to start from)
    MainWindow::getReference()->graphFlexRaySlot(static_cast<int>(slotId), haveBus ? bus : -1);
}

void FlexRayScheduleWindow::onContextMenu(const QPoint &pos)
{
    const QModelIndex index = ui->tableView->indexAt(pos);

    QMenu menu(this);
    quint32 slotId = 0;
    const bool haveSlot = slotForIndex(index, slotId);

    if (haveSlot)
    {
        bool haveBus = false;
        const quint8 bus = currentBus(&haveBus);
        const int busArg = haveBus ? static_cast<int>(bus) : -1;
        //capture the slot/bus by value (not the QModelIndex): the live timer may reset the model while
        //this menu's nested event loop is running, which would invalidate the index.
        const QString slotStr = QStringLiteral("0x") +
                                QStringLiteral("%1").arg(slotId, 3, 16, QChar('0')).toUpper();
        QAction *actFilter = menu.addAction(tr("Filter main list to slot %1").arg(slotStr));
        QAction *actGraph  = menu.addAction(tr("Graph slot %1").arg(slotStr));
        connect(actFilter, &QAction::triggered, this, [slotId]() {
            MainWindow::getReference()->filterMainListToID(static_cast<int>(slotId));
        });
        connect(actGraph, &QAction::triggered, this, [slotId, busArg]() {
            MainWindow::getReference()->graphFlexRaySlot(static_cast<int>(slotId), busArg);
        });
        // TODO (future / deferred): "Create PiFlex injection rule for this slot" - ties into the PiFlex
        // inject workflow. Intentionally NOT implemented in this analysis-only phase; no injection here.
        menu.addSeparator();
    }

    QAction *actExport = menu.addAction(tr("Export matrix to CSV..."));
    connect(actExport, &QAction::triggered, this, &FlexRayScheduleWindow::exportCsv);

    menu.exec(ui->tableView->viewport()->mapToGlobal(pos));
}

void FlexRayScheduleWindow::exportCsv()
{
    bool haveBus = false;
    const quint8 bus = currentBus(&haveBus);
    if (!haveBus || !schedules.contains(bus))
    {
        QMessageBox::information(this, tr("Export matrix to CSV"),
                                 tr("There is no FlexRay schedule to export yet."));
        return;
    }

    const QString suggested = QStringLiteral("flexray_schedule_bus%1.csv").arg(bus);
    const QString filename = QFileDialog::getSaveFileName(
        this, tr("Export FlexRay matrix to CSV"), suggested, tr("CSV files (*.csv);;All files (*)"));
    if (filename.isEmpty()) return;

    //export exactly what the grid shows: the current channel, through the current row filters
    const QByteArray csv = FrScheduleAnalysis::matrixToCsv(schedules[bus], bus, gridModel->filters()).toUtf8();

    QSaveFile file(filename);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text) ||
        file.write(csv) != csv.size() ||
        !file.commit())
    {
        QMessageBox::warning(this, tr("Export matrix to CSV"),
                             tr("Could not write the file:\n%1").arg(file.errorString()));
        return;
    }

    ui->lblStatus->setText(tr("Exported %1 slot(s) to %2")
                               .arg(gridModel->rowCount()).arg(QFileInfo(filename).fileName()));
}

void FlexRayScheduleWindow::buildLegend()
{
    QLayout *lay = ui->legendBar->layout();
    if (!lay) return;

    //clear any previous swatches (e.g. if rebuilt on a theme change)
    QLayoutItem *item;
    while ((item = lay->takeAt(0)) != nullptr)
    {
        if (item->widget()) delete item->widget();
        delete item;
    }

    const bool dark = FlexRaySlotCycleModel::isDarkTheme();
    struct LegEntry { FrCellState state; const char *label; };
    const LegEntry entries[] = {
        { FrCellState::Static,   "static" },
        { FrCellState::Changing, "changing" },
        { FrCellState::Null,     "null" },
        { FrCellState::Error,    "CRC error" },
    };

    for (const LegEntry &e : entries)
    {
        QLabel *swatch = new QLabel(ui->legendBar);
        swatch->setFixedSize(14, 14);
        const QColor c = FlexRaySlotCycleModel::colorForState(e.state, dark);
        swatch->setStyleSheet(QStringLiteral("background:%1; border:1px solid palette(mid);").arg(c.name()));
        lay->addWidget(swatch);
        lay->addWidget(new QLabel(QString::fromLatin1(e.label), ui->legendBar));
    }
}

void FlexRayScheduleWindow::readSettings()
{
    QSettings settings;
    if (settings.value("Main/SaveRestorePositions", false).toBool())
    {
        resize(settings.value("FlexRaySchedule/WindowSize", QSize(900, 500)).toSize());
        move(Utility::constrainedWindowPos(settings.value("FlexRaySchedule/WindowPos", QPoint(50, 50)).toPoint()));
    }
}

void FlexRayScheduleWindow::writeSettings()
{
    QSettings settings;
    if (settings.value("Main/SaveRestorePositions", false).toBool())
    {
        settings.setValue("FlexRaySchedule/WindowSize", size());
        settings.setValue("FlexRaySchedule/WindowPos", pos());
    }
}
