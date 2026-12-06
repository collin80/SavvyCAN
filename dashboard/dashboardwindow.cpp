#include "dashboardwindow.h"
#include "dashboardcanvas.h"
#include "dashwidget.h"
#include "dashdtc.h"
#include "dashgauges.h"
#include "dashwidgetdialog.h"
#include "deriveddialog.h"
#include "dashevents.h"
#include "dashcontrols.h"
#include "dashtriggerdialog.h"
#include "dashimport.h"
#include "pastelayoutdialog.h"
#include "signalhub.h"
#include "messagepickerdialog.h"
#include "signalpickerdialog.h"
#include "dbc/dbchandler.h"
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHideEvent>
#include <QApplication>
#include <QClipboard>
#include <QPushButton>
#include <QTextStream>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QScrollArea>
#include <QSettings>
#include <QSplitter>
#include <QTabBar>
#include <QTabWidget>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>
#include <cmath>

namespace {
QString tabLabel(const QString &name)
{
    QString label = name;
    return label.replace("&", "&&"); //no keyboard mnemonics from page names
}
}

DashboardWindow::DashboardWindow(const QVector<CommFrame> *frames, DBCHandler *handler, int numBuses, QWidget *parent)
    : QDialog(parent), modelFrames(frames), dbcHandler(handler), numBuses(numBuses)
{
    setWindowFlags(Qt::Window);
    hub = new SignalHub(handler, this);
    sender = new DashSender(hub, handler, this);
    connect(sender, &DashSender::armedChanged, this, &DashboardWindow::controlsArmedChanged);

    auto *vbox = new QVBoxLayout(this);
    vbox->setContentsMargins(4, 4, 4, 4);

    auto *toolbar = new QToolBar(this);
    toolbar->setToolButtonStyle(Qt::ToolButtonTextOnly);
    QAction *newAction = toolbar->addAction(tr("New"), this, &DashboardWindow::newDashboard);
    newAction->setToolTip(tr("Start an empty dashboard"));
    toolbar->addAction(tr("Open..."), this, &DashboardWindow::openDashboard);
    QAction *saveAction = toolbar->addAction(tr("Save"), this, &DashboardWindow::saveDashboard);
    saveAction->setShortcut(QKeySequence::Save);
    toolbar->addAction(tr("Save As..."), this, &DashboardWindow::saveDashboardAs);
    toolbar->addSeparator();
    auto *addButton = new QToolButton(toolbar);
    addButton->setText(tr("Add"));
    addButton->setToolTip(tr("Show a signal from a loaded DBC file"));
    addButton->setPopupMode(QToolButton::InstantPopup);
    auto *addMenu = new QMenu(addButton);
    for (const QString &type : DashWidget::types())
        addMenu->addAction(tr("%1...").arg(DashWidget::typeName(type)), this, [this, type]() { addOfType(type); });
    addMenu->addSeparator();
    addMenu->addAction(tr("Page"), this, [this]() { addPage(); setDirty(true); });
    addButton->setMenu(addMenu);
    toolbar->addWidget(addButton);
    editAction = toolbar->addAction(tr("Edit Layout"));
    editAction->setCheckable(true);
    editAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_E));
    editAction->setToolTip(tr("Drag widgets to move them, and drag their corner to resize them (Ctrl+E)"));
    connect(editAction, &QAction::toggled, this, &DashboardWindow::setEditMode);
    signalsAction = toolbar->addAction(tr("Signals"));
    signalsAction->setCheckable(true);
    signalsAction->setToolTip(tr("Show the loaded DBC files' signals, to drag onto the page"));
    connect(signalsAction, &QAction::toggled, this, &DashboardWindow::setSignalsPanelVisible);
    QAction *derivedAction = toolbar->addAction(tr("Derived..."), this, &DashboardWindow::editDerivedSignals);
    derivedAction->setToolTip(tr("Signals worked out from others with a formula, such as power from voltage and current"));
    QAction *triggersAction = toolbar->addAction(tr("Triggers..."), this, &DashboardWindow::editTriggers);
    triggersAction->setToolTip(tr("Act when a condition becomes true or a DTC appears: an alert, a flash, a log "
                                     "marker, another page, a snapshot or logging"));
    armAction = toolbar->addAction(tr("Arm Controls"));
    armAction->setCheckable(true);
    armAction->setToolTip(tr("Let the controls (buttons, toggles, sliders, number boxes, keep-alives) send frames. "
                             "Off every time the window opens; edit mode, "
                             "log review, pausing and closing the window disarm them."));
    connect(armAction, &QAction::toggled, this, [this](bool on) {
        if (on != controlsArmed()) setControlsArmed(on, tr("Arm Controls turned off"));
    });
    toolbar->addSeparator();
    pauseAction = toolbar->addAction(tr("Pause"));
    pauseAction->setCheckable(true);
    pauseAction->setToolTip(tr("Freeze the values; capture carries on"));
    connect(pauseAction, &QAction::toggled, this, &DashboardWindow::setPaused);
    auto *optionsButton = new QToolButton(toolbar);
    optionsButton->setText(tr("Options"));
    optionsButton->setPopupMode(QToolButton::InstantPopup);
    auto *optionsMenu = new QMenu(optionsButton);
    followAction = optionsMenu->addAction(tr("Follow the Time Cursor"));
    followAction->setCheckable(true);
    followAction->setToolTip(tr("Show the values at the frame picked in the frame list (double-click) or a graph "
                                "window"));
    connect(followAction, &QAction::toggled, this, &DashboardWindow::setFollowCursor);
    fastAction = optionsMenu->addAction(tr("Fast Updates"));
    fastAction->setCheckable(true);
    fastAction->setToolTip(tr("Update as frames arrive (about 50 times a second) instead of 4 times a second"));
    connect(fastAction, &QAction::toggled, this, &DashboardWindow::setFastUpdates);
    optionsMenu->addSeparator();
    QAction *dtcAction = optionsMenu->addAction(tr("DTC Settings..."), this, &DashboardWindow::editDtcSettings);
    dtcAction->setToolTip(tr("Which reply IDs DTC lists read, and a file of code descriptions"));
    optionsMenu->addSeparator();
    QAction *copyListAction = optionsMenu->addAction(tr("Copy Signal List for AI"), this, &DashboardWindow::copySignalList);
    copyListAction->setToolTip(tr("Copy the loaded DBC files' signals, with a pointer to the layout format, for an AI "
                                  "chat to write a dashboard from"));
    QAction *pasteAction = optionsMenu->addAction(tr("Paste Layout..."), this, &DashboardWindow::pasteLayout);
    pasteAction->setToolTip(tr("Add pages, or a whole dashboard, from layout JSON: checked and repaired first"));
    optionsMenu->setToolTipsVisible(true);
    optionsButton->setMenu(optionsMenu);
    toolbar->addWidget(optionsButton);
    auto *spacer = new QWidget(toolbar);
    spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    toolbar->addWidget(spacer);
    fullScreenAction = toolbar->addAction(tr("Full Screen"), this, &DashboardWindow::toggleFullScreen);
    fullScreenAction->setCheckable(true);
    fullScreenAction->setShortcut(QKeySequence(Qt::Key_F11));
    fullScreenAction->setToolTip(tr("Fill the screen (F11; Esc to leave)"));
    toolbar->addAction(tr("Help"), this, [this]() { if (helpCallback) helpCallback(); });
    vbox->addWidget(toolbar);

    reviewBanner = new QFrame(this);
    reviewBanner->setAutoFillBackground(true);
    QPalette bannerPalette = reviewBanner->palette();
    QColor bannerColour = bannerPalette.color(QPalette::Highlight);
    bannerColour.setAlphaF(0.18);
    bannerPalette.setColor(QPalette::Window, bannerColour);
    reviewBanner->setPalette(bannerPalette);
    auto *bannerLayout = new QHBoxLayout(reviewBanner);
    bannerLayout->setContentsMargins(8, 3, 4, 3);
    reviewLabel = new QLabel(reviewBanner);
    auto *liveButton = new QPushButton(tr("Live"), reviewBanner);
    liveButton->setToolTip(tr("Back to the newest values"));
    bannerLayout->addWidget(reviewLabel, 1);
    bannerLayout->addWidget(liveButton);
    connect(liveButton, &QPushButton::clicked, this, &DashboardWindow::endReview);
    reviewBanner->hide();
    vbox->addWidget(reviewBanner);

    alertBanner = new QFrame(this);
    alertBanner->setAutoFillBackground(true);
    auto *alertLayout = new QHBoxLayout(alertBanner);
    alertLayout->setContentsMargins(8, 3, 4, 3);
    alertLabel = new QLabel(alertBanner);
    alertLabel->setWordWrap(true);
    auto *acknowledge = new QPushButton(tr("Acknowledge"), alertBanner);
    acknowledge->setToolTip(tr("Clear the alerts shown; the event log keeps them"));
    alertLayout->addWidget(alertLabel, 1);
    alertLayout->addWidget(acknowledge);
    connect(acknowledge, &QPushButton::clicked, this, &DashboardWindow::acknowledgeAlerts);
    alertBanner->hide();
    vbox->addWidget(alertBanner);

    //while the controls are armed: a bar nobody can miss, with the buses frames go out on
    armedBanner = new QFrame(this);
    armedBanner->setAutoFillBackground(true);
    QPalette armedPalette = armedBanner->palette();
    armedPalette.setColor(QPalette::Window, QColor(0xc0, 0x39, 0x2b));
    armedPalette.setColor(QPalette::WindowText, Qt::white);
    armedBanner->setPalette(armedPalette);
    auto *armedLayout = new QHBoxLayout(armedBanner);
    armedLayout->setContentsMargins(8, 3, 4, 3);
    armedLabel = new QLabel(armedBanner);
    armedLabel->setWordWrap(true);
    QFont armedFont = armedLabel->font();
    armedFont.setBold(true);
    armedLabel->setFont(armedFont);
    auto *disarmButton = new QPushButton(tr("Disarm"), armedBanner);
    disarmButton->setToolTip(tr("Stop the controls sending frames"));
    armedLayout->addWidget(armedLabel, 1);
    armedLayout->addWidget(disarmButton);
    connect(disarmButton, &QPushButton::clicked, this, [this]() { setControlsArmed(false, tr("Disarm clicked")); });
    armedBanner->hide();
    vbox->addWidget(armedBanner);

    splitter = new QSplitter(Qt::Horizontal, this);
    signalPanel = new QWidget(splitter);
    auto *panelLayout = new QVBoxLayout(signalPanel);
    panelLayout->setContentsMargins(0, 0, 0, 0);
    auto *panelHint = new QLabel(tr("Drag signals onto the page for a value each, or onto a graph to add them to it."),
                                 signalPanel);
    panelHint->setWordWrap(true);
    panelLayout->addWidget(panelHint);
    signalTree = new SignalTree(handler, signalPanel);
    signalTree->setDragEnabled(true);
    signalTree->setMultiSelect(true);
    panelLayout->addWidget(signalTree, 1);
    connect(signalTree, &SignalTree::activated, this, [this](const SignalRef &ref) { addValueForSignal(ref); });

    tabs = new QTabWidget(splitter);
    tabs->setMovable(true);
    tabs->setDocumentMode(true);
    auto *plus = new QToolButton(tabs);
    plus->setText("+");
    plus->setToolTip(tr("Add a page"));
    plus->setAutoRaise(true);
    connect(plus, &QToolButton::clicked, this, [this]() { addPage(); setDirty(true); });
    tabs->setCornerWidget(plus, Qt::TopRightCorner);
    tabs->tabBar()->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(tabs->tabBar(), &QWidget::customContextMenuRequested, this, &DashboardWindow::pageMenu);
    connect(tabs, &QTabWidget::tabBarDoubleClicked, this, &DashboardWindow::askRenamePage);
    connect(tabs->tabBar(), &QTabBar::tabMoved, this, [this]() { setDirty(true); });
    connect(tabs, &QTabWidget::currentChanged, this, [this]() { repaintWidgets(); });

    splitter->addWidget(signalPanel);
    splitter->addWidget(tabs);
    splitter->setStretchFactor(0, 0);
    splitter->setStretchFactor(1, 1);
    splitter->setSizes({260, 700});
    vbox->addWidget(splitter, 1);

    statusLabel = new QLabel(this);
    statusLabel->setWordWrap(true);
    statusLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    vbox->addWidget(statusLabel);

    connect(hub, &SignalHub::valuesChanged, this, &DashboardWindow::valuesChanged);
    connect(hub, &SignalHub::signalsResolved, this, [this]() { repaintWidgets(); updateStatus(); });
    connect(hub, &SignalHub::triggerFired, this, &DashboardWindow::triggerFired);
    connect(&refreshTimer, &QTimer::timeout, this, &DashboardWindow::refresh);
    refreshTimer.setInterval(RefreshMs);
    connect(&animationTimer, &QTimer::timeout, this, [this]() { stepAnimations(animationClock.restart()); });
    animationTimer.setInterval(AnimationMs);

    QSettings settings;
    QByteArray geometry = settings.value("Dashboard/Geometry").toByteArray();
    if (geometry.isEmpty() || !restoreGeometry(geometry)) resize(1000, 660);
    QByteArray split = settings.value("Dashboard/Splitter").toByteArray();
    if (!split.isEmpty()) splitter->restoreState(split);
    setSignalsPanelVisible(settings.value("Dashboard/SignalsPanel", false).toBool());
    setFollowCursor(settings.value("Dashboard/FollowCursor", true).toBool());
    setFastUpdates(settings.value("Dashboard/FastUpdates", false).toBool());

    setDashLayout(DashLayout::blank());
    QString last = settings.value("Dashboard/LastFile").toString();
    if (!last.isEmpty() && QFileInfo::exists(last))
    {
        QString error;
        if (!openFile(last, &error)) openError = tr("Couldn't reopen %1: %2").arg(QFileInfo(last).fileName(), error);
    }
    setDirty(false);
    updateStatus();
}

DashboardWindow::~DashboardWindow()
{
    //the widgets take their signals out of the hub before the hub goes
    for (int i = 0; i < pageCount(); i++) canvasAt(i)->clear();
}

// ---------- pages ----------

int DashboardWindow::pageCount() const
{
    return tabs->count();
}

int DashboardWindow::currentPage() const
{
    return tabs->currentIndex();
}

void DashboardWindow::setCurrentPage(int index)
{
    tabs->setCurrentIndex(index);
}

DashboardCanvas *DashboardWindow::canvasAt(int index) const
{
    auto *scroll = qobject_cast<QScrollArea *>(tabs->widget(index));
    return scroll ? qobject_cast<DashboardCanvas *>(scroll->widget()) : nullptr;
}

DashboardCanvas *DashboardWindow::canvas() const
{
    return canvasAt(std::max(0, tabs->currentIndex()));
}

DashboardCanvas *DashboardWindow::canvasOf(DashWidget *widget) const
{
    for (int i = 0; i < pageCount(); i++)
        if (canvasAt(i)->dashWidgets().contains(widget)) return canvasAt(i);
    return nullptr;
}

QList<DashWidget *> DashboardWindow::allWidgets() const
{
    QList<DashWidget *> list;
    for (int i = 0; i < pageCount(); i++) list += canvasAt(i)->dashWidgets();
    return list;
}

DashboardCanvas *DashboardWindow::createPage(const DashPage &page, int index)
{
    auto *pageCanvas = new DashboardCanvas();
    pageCanvas->pageName = page.name.isEmpty() ? tr("Page %1").arg(pageCount() + 1) : page.name;
    pageCanvas->pageExtra = page.extra;
    pageCanvas->setColumns(page.columns);
    auto *scroll = new QScrollArea();
    scroll->setWidget(pageCanvas);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    tabs->insertTab(index < 0 ? pageCount() : index, scroll, tabLabel(pageCanvas->pageName));

    connect(pageCanvas, &DashboardCanvas::layoutEdited, this, [this]() { setDirty(true); updateStatus(); });
    connect(pageCanvas, &DashboardCanvas::signalsDropped, this,
            [this, pageCanvas](const QList<SignalRef> &refs, const QPoint &cell) { dropSignals(pageCanvas, refs, cell); });
    connect(pageCanvas, &DashboardCanvas::signalsDroppedOn, this, &DashboardWindow::dropSignalsOn);

    for (const DashWidgetConfig &cfg : page.widgets) pageCanvas->addDashWidget(createWidget(cfg, pageCanvas));
    pageCanvas->setEditMode(editing);
    return pageCanvas;
}

DashboardCanvas *DashboardWindow::addPage(const QString &name)
{
    DashPage page;
    page.name = name;
    DashboardCanvas *added = createPage(page);
    tabs->setCurrentIndex(pageCount() - 1);
    return added;
}

bool DashboardWindow::removePage(int index)
{
    if (pageCount() <= 1 || index < 0 || index >= pageCount()) return false;
    canvasAt(index)->clear();
    QWidget *page = tabs->widget(index);
    tabs->removeTab(index);
    page->deleteLater();
    setDirty(true);
    updateStatus();
    return true;
}

void DashboardWindow::renamePage(int index, const QString &name)
{
    DashboardCanvas *page = canvasAt(index);
    if (!page || name.trimmed().isEmpty() || page->pageName == name.trimmed()) return;
    page->pageName = name.trimmed();
    tabs->setTabText(index, tabLabel(page->pageName));
    setDirty(true);
}

void DashboardWindow::movePage(int from, int to)
{
    if (from < 0 || from >= pageCount() || to < 0 || to >= pageCount() || from == to) return;
    tabs->tabBar()->moveTab(from, to);
}

void DashboardWindow::pageMenu(const QPoint &pos)
{
    int index = tabs->tabBar()->tabAt(pos);
    QMenu menu(this);
    if (index >= 0)
    {
        menu.addAction(tr("Rename..."), this, [this, index]() { askRenamePage(index); });
        QAction *del = menu.addAction(tr("Delete Page"), this, [this, index]() { askRemovePage(index); });
        del->setEnabled(pageCount() > 1);
        menu.addSeparator();
    }
    menu.addAction(tr("New Page"), this, [this]() { addPage(); setDirty(true); });
    menu.exec(tabs->tabBar()->mapToGlobal(pos));
}

void DashboardWindow::askRenamePage(int index)
{
    DashboardCanvas *page = canvasAt(index);
    if (!page) return;
    bool ok = false;
    QString name = QInputDialog::getText(this, tr("Rename Page"), tr("Page name:"), QLineEdit::Normal, page->pageName, &ok);
    if (ok) renamePage(index, name);
}

void DashboardWindow::askRemovePage(int index)
{
    DashboardCanvas *page = canvasAt(index);
    if (!page || pageCount() <= 1) return;
    if (!page->dashWidgets().isEmpty())
    {
        auto answer = QMessageBox::question(this, tr("Delete Page"),
                                            tr("Delete the page \"%1\" and the %n widget(s) on it?", nullptr,
                                               int(page->dashWidgets().count())).arg(page->pageName),
                                            QMessageBox::Yes | QMessageBox::No);
        if (answer != QMessageBox::Yes) return;
    }
    removePage(index);
}

// ---------- widgets ----------

DashWidget *DashboardWindow::createWidget(const DashWidgetConfig &config, DashboardCanvas *page)
{
    DashWidget *widget = DashWidget::create(config, hub, page);
    connect(widget, &DashWidget::propertiesRequested, this, &DashboardWindow::editWidget);
    connect(widget, &DashWidget::duplicateRequested, this, &DashboardWindow::duplicateWidget);
    connect(widget, &DashWidget::deleteRequested, this, &DashboardWindow::removeWidget);
    connect(widget, &DashWidget::timeClicked, this, [this](double hubSeconds, quint32 id) {
        //widgets show hub time; the frame list and the log are in frame time
        const double seconds = double(hub->realTimeUs(qint64(std::llround(hubSeconds * 1e6)))) / 1e6;
        reviewAt(seconds);
        emit sendCenterTimeID(id, seconds); //the frame list picks the frame there
    });
    if (auto *control = qobject_cast<ControlWidget *>(widget)) control->setSender(sender);
    if (auto *list = qobject_cast<DtcListWidget *>(widget))
        connect(list, &DtcListWidget::clearRequested, this, [this](int bus, quint32 ecu, bool uds) {
            if (clearCodesCallback) clearCodesCallback(bus, ecu, uds);
        });
    return widget;
}

void DashboardWindow::stepAnimations(qint64 ms)
{
    if (repaintPending) repaintWidgets(); //fast updates: new values since the last step
    DashboardCanvas *shown = canvas();
    for (int i = 0; i < pageCount(); i++)
    {
        DashboardCanvas *page = canvasAt(i);
        for (DashWidget *w : page->dashWidgets())
            if (w->advanceAnimation(ms) && page == shown) w->update();
    }
}

DashLayout DashboardWindow::currentLayout() const
{
    DashLayout out = layout;
    out.pages.clear();
    for (int i = 0; i < pageCount(); i++) out.pages.append(canvasAt(i)->page());
    if (out.pages.isEmpty()) out.pages = DashLayout::blank().pages;
    out.dbcFiles = out.usedDbcFiles();
    return out;
}

void DashboardWindow::setDashLayout(const DashLayout &newLayout)
{
    disarm(tr("another dashboard was opened"));
    layout = newLayout;
    if (layout.pages.isEmpty()) layout.pages = DashLayout::blank().pages;
    while (tabs->count() > 0)
    {
        canvasAt(0)->clear();
        QWidget *page = tabs->widget(0);
        tabs->removeTab(0);
        delete page;
    }
    //the formulas first, so widgets showing derived signals find them
    hub->setDerivedSignals(layout.derived);
    applyDtcSettings(DtcSettings::fromJson(layout.dtc));
    hub->setTriggers(layout.triggers);
    openAlerts.clear();
    updateAlertBanner();
    signalTree->setDerivedSignals(layout.derived);
    reviewing = false;
    updateReviewBanner();
    for (const DashPage &page : layout.pages) createPage(page);
    tabs->setCurrentIndex(0);
    reloadValues();
    updateStatus();
}

bool DashboardWindow::openFile(const QString &path, QString *error)
{
    DashLayout loaded;
    if (!loaded.load(path, error)) return false;
    setDashLayout(loaded);
    filePath = path;
    openError.clear();
    setDirty(false);
    QSettings().setValue("Dashboard/LastFile", path);
    return true;
}

bool DashboardWindow::saveFile(const QString &path, QString *error)
{
    DashLayout out = currentLayout();
    if (!out.save(path, error)) return false;
    layout = out;
    filePath = path;
    setDirty(false);
    QSettings().setValue("Dashboard/LastFile", path);
    return true;
}

static DashWidget *addToPage(DashboardCanvas *page, DashWidgetConfig config,
                             const std::function<DashWidget *(const DashWidgetConfig &)> &create)
{
    QList<DashWidgetConfig> existing = page->configs();
    QRect r = DashGrid::clampToColumns(config.rect(), page->columns());
    if (DashGrid::overlapsAny(existing, r))
        r.moveTopLeft(DashGrid::findFreeSpot(existing, r.width(), r.height(), page->columns()));
    config.setRect(r);
    DashWidget *widget = create(config);
    page->addDashWidget(widget);
    return widget;
}

DashWidget *DashboardWindow::addWidget(DashWidgetConfig config)
{
    DashboardCanvas *page = canvas();
    DashWidget *widget = addToPage(page, config, [&](const DashWidgetConfig &c) { return createWidget(c, page); });
    setDirty(true);
    reloadValues(); //a new signal gets its value (and a graph its history) from the frames already there
    updateStatus();
    return widget;
}

DashWidget *DashboardWindow::addValueForSignal(const SignalRef &ref)
{
    return addWidgetForSignal("value", ref);
}

DashWidget *DashboardWindow::addWidgetForSignal(const QString &type, const SignalRef &ref)
{
    DashWidgetConfig cfg;
    cfg.type = type;
    QSize size = DashWidget::defaultSize(type);
    cfg.w = size.width();
    cfg.h = size.height();
    SignalRef sent = ref;
    if (cfg.isControl())
    {
        //a control sends on the bus its DBC file is attached to unless Properties says otherwise; it needs one
        if (sent.bus < 0 && dbcHandler && !sent.derived)
            if (DBCFile *file = dbcHandler->getFileByName(sent.file)) sent.bus = file->getAssocBus();
        cfg.staleMs = 0;
        //a toggle between the first two names of the signal's value table (0 and 1), when it has them
        const ResolvedSignal resolved = resolveSignal(sent, dbcHandler);
        if (type == "toggle" && resolved.ok())
        {
            for (const DBC_VAL_ENUM_ENTRY &entry : resolved.signal->valList)
            {
                if (entry.value == 0) cfg.setOffValue(entry.descript);
                if (entry.value == 1) cfg.setOnValue(entry.descript);
            }
        }
    }
    cfg.signalRefs.append(sent);
    QPoint spot = DashGrid::findFreeSpot(canvas()->configs(), cfg.w, cfg.h, canvas()->columns());
    cfg.x = spot.x();
    cfg.y = spot.y();
    return addWidget(cfg);
}

DashWidget *DashboardWindow::addWidgetForMessage(const QString &type, const MessageRef &ref)
{
    DashWidgetConfig cfg;
    cfg.type = type;
    cfg.setMessageRef(ref);
    QSize size = DashWidget::defaultSize(type);
    QPoint spot = DashGrid::findFreeSpot(canvas()->configs(), size.width(), size.height(), canvas()->columns());
    cfg.setRect(QRect(spot, size));
    return addWidget(cfg);
}

DashWidget *DashboardWindow::addCellGrid(const QString &pattern)
{
    DashWidgetConfig cfg;
    cfg.type = "cells";
    cfg.setSignalPattern(pattern);
    cfg.signalRefs = matchSignals(pattern, dbcHandler);
    if (cfg.signalRefs.isEmpty()) return nullptr;
    QSize size = DashWidget::defaultSize(cfg.type);
    QPoint spot = DashGrid::findFreeSpot(canvas()->configs(), size.width(), size.height(), canvas()->columns());
    cfg.setRect(QRect(spot, size));
    return addWidget(cfg);
}

DashWidget *DashboardWindow::addXYPlot(const SignalRef &x, const SignalRef &y)
{
    DashWidgetConfig cfg;
    cfg.type = "xy";
    cfg.signalRefs = {x, y};
    QSize size = DashWidget::defaultSize(cfg.type);
    QPoint spot = DashGrid::findFreeSpot(canvas()->configs(), size.width(), size.height(), canvas()->columns());
    cfg.setRect(QRect(spot, size));
    return addWidget(cfg);
}

QList<MessageRef> DashboardWindow::seenMessages() const
{
    QSet<MessageRef> seen;
    if (modelFrames)
        for (const CommFrame &frame : *modelFrames)
            if (frame.isDataFrame()) seen.insert(MessageRef::of(frame.frameId(), frame.getBus()));
    return seen.values();
}

void DashboardWindow::dropSignals(DashboardCanvas *page, const QList<SignalRef> &refs, const QPoint &cell)
{
    if (!page || refs.isEmpty()) return;
    QPoint at = cell;
    for (const SignalRef &ref : refs)
    {
        DashWidgetConfig cfg;
        cfg.signalRefs.append(ref);
        QSize size = DashWidget::defaultSize(cfg.type);
        cfg.setRect(QRect(at, size));
        DashWidget *added = addToPage(page, cfg, [&](const DashWidgetConfig &c) { return createWidget(c, page); });
        at = added->config().rect().topRight() + QPoint(1, 0); //the next one beside it
    }
    setDirty(true);
    reloadValues();
    updateStatus();
}

void DashboardWindow::dropSignalsOn(DashWidget *widget, const QList<SignalRef> &refs)
{
    DashboardCanvas *page = canvasOf(widget);
    if (!page) return;
    const QString type = widget->config().type;
    if (type == "graph" || type == "table" || type == "cells" || type == "timeline" || type == "flags")
    {
        DashWidgetConfig cfg = widget->config();
        for (const SignalRef &ref : refs)
            if (!cfg.signalRefs.contains(ref)) cfg.signalRefs.append(ref);
        if (cfg.signalRefs != widget->config().signalRefs) applyConfig(widget, cfg);
        return;
    }
    if (type == "gauge") //more needles, up to the most a gauge has; the rest go into free space
    {
        DashWidgetConfig cfg = widget->config();
        QList<SignalRef> rest;
        for (const SignalRef &ref : refs)
        {
            if (cfg.signalRefs.contains(ref)) continue;
            if (cfg.signalRefs.size() < GaugeWidget::MaxNeedles) cfg.signalRefs.append(ref);
            else rest.append(ref);
        }
        if (cfg.signalRefs != widget->config().signalRefs) applyConfig(widget, cfg);
        if (!rest.isEmpty()) dropSignals(page, rest, widget->config().rect().topLeft());
        return;
    }
    dropSignals(page, refs, widget->config().rect().topLeft()); //taken: they go into free space
}

void DashboardWindow::removeWidget(DashWidget *widget)
{
    DashboardCanvas *page = canvasOf(widget);
    if (!page) return;
    page->removeDashWidget(widget);
    if (controls().isEmpty()) disarm(tr("no controls are left"));
    setDirty(true);
    updateStatus();
}

void DashboardWindow::applyDtcSettings(const DtcSettings &s)
{
    hub->dtcTracker().setSettings(s);
    DtcDescriptions descriptions;
    dtcError.clear();
    QString error;
    if (!s.descriptionsFile.isEmpty() && !descriptions.load(s.descriptionsFile, &error))
        dtcError = tr("Couldn't read the DTC descriptions %1: %2").arg(QFileInfo(s.descriptionsFile).fileName(), error);
    hub->dtcTracker().setDescriptions(descriptions);
}

void DashboardWindow::setDtcSettings(const DtcSettings &s)
{
    DtcSettings defaults;
    layout.dtc = s == defaults ? QJsonObject() : s.toJson();
    applyDtcSettings(s);
    setDirty(true);
    reloadValues(); //the list again, read with the new settings
    updateStatus();
}

DtcSettings DashboardWindow::dtcSettings() const
{
    return hub->dtcTracker().settings();
}

void DashboardWindow::editDtcSettings()
{
    DtcSettingsDialog dialog(dtcSettings(), this);
    if (dialog.exec() != QDialog::Accepted) return;
    if (dialog.settings() == dtcSettings() && dtcError.isEmpty()) return;
    setDtcSettings(dialog.settings());
}

DashWidget *DashboardWindow::addDtcList()
{
    return addWidgetOfType("dtclist");
}

DashWidget *DashboardWindow::addEventLog()
{
    return addWidgetOfType("eventlog");
}

DashWidget *DashboardWindow::addWidgetOfType(const QString &type)
{
    DashWidgetConfig cfg;
    cfg.type = type;
    QSize size = DashWidget::defaultSize(cfg.type);
    QPoint spot = DashGrid::findFreeSpot(canvas()->configs(), size.width(), size.height(), canvas()->columns());
    cfg.setRect(QRect(spot, size));
    return addWidget(cfg);
}

void DashboardWindow::addOfType(const QString &type)
{
    if (type == "dtclist" || type == "eventlog")
    {
        addWidgetOfType(type); //no signal to pick
        return;
    }
    if (type == "label")
    {
        if (DashWidget *label = addWidgetOfType(type)) editWidget(label); //straight to writing its text
        return;
    }
    if (type == "rawmessage" || type == "msgrate")
    {
        MessagePickerDialog picker(dbcHandler, seenMessages(), numBuses, this);
        picker.setWindowTitle(tr("Choose a Message for the %1").arg(DashWidget::typeName(type)));
        if (picker.exec() == QDialog::Accepted && picker.selected().isValid()) addWidgetForMessage(type, picker.selected());
        return;
    }
    SignalPickerDialog picker(dbcHandler, this);
    picker.setDerivedSignals(layout.derived);
    picker.setWindowTitle(type == "cells" ? tr("Choose One of the Cells")
                          : type == "xy"  ? tr("Choose the Signal for the X Axis")
                                          : tr("Choose a Signal for the %1").arg(DashWidget::typeName(type)));
    if (picker.exec() != QDialog::Accepted) return;
    SignalRef ref = picker.selected();
    if (!ref.isValid()) return;
    if (type == "cells")
    {
        addCellGrid(patternFor(ref));
        return;
    }
    if (type == "xy")
    {
        SignalPickerDialog second(dbcHandler, this);
        second.setDerivedSignals(layout.derived);
        second.setWindowTitle(tr("Choose the Signal for the Y Axis"));
        if (second.exec() != QDialog::Accepted || !second.selected().isValid()) return;
        addXYPlot(ref, second.selected());
        return;
    }
    DashWidget *added = addWidgetForSignal(type, ref);
    if (added && added->config().isControl()) editWidget(added); //the bus and the values it sends
}

DashWidget *DashboardWindow::duplicateWidget(DashWidget *widget)
{
    DashboardCanvas *page = canvasOf(widget);
    if (!page) return nullptr;
    //it overlaps the original, so it goes into the first free space
    DashWidget *copy = addToPage(page, widget->config(), [&](const DashWidgetConfig &c) { return createWidget(c, page); });
    setDirty(true);
    reloadValues();
    updateStatus();
    return copy;
}

void DashboardWindow::editWidget(DashWidget *widget)
{
    DashboardCanvas *page = canvasOf(widget);
    if (!page) return;
    DashWidgetDialog dialog(widget->config(), dbcHandler, hub, numBuses, page->columns(), this);
    dialog.setDerivedSignals(layout.derived);
    if (widget->usesMessage() || dialog.config().type == "rawmessage" || dialog.config().type == "msgrate")
        dialog.setSeenMessages(seenMessages());
    QList<QRect> others;
    for (DashWidget *w : page->dashWidgets())
        if (w != widget) others.append(w->config().rect());
    dialog.setOccupied(others);
    if (dialog.exec() != QDialog::Accepted) return;
    applyConfig(widget, dialog.config());
}

DashWidget *DashboardWindow::applyConfig(DashWidget *widget, const DashWidgetConfig &changed)
{
    DashboardCanvas *page = canvasOf(widget);
    if (!page) return nullptr;
    if (changed.isControl() || widget->config().isControl()) disarm(tr("a control was changed"));
    bool signalsChanged = changed.signalRefs != widget->config().signalRefs;
    if (changed.type != widget->config().type)
    {
        //another kind of widget: a new one in its place
        DashWidget *replacement = createWidget(changed, page);
        page->replaceDashWidget(widget, replacement);
        widget = replacement;
        signalsChanged = true; //a graph needs its history filled
    }
    else widget->setConfig(changed);
    page->relayout();
    setDirty(true);
    if (signalsChanged || DashWidget::keepsHistory(changed)) reloadValues(); //history to fill
    updateStatus();
    return widget;
}

// ---------- modes ----------

void DashboardWindow::setEditMode(bool on)
{
    if (on) disarm(tr("edit mode"));
    editing = on;
    if (editAction->isChecked() != on) editAction->setChecked(on);
    for (int i = 0; i < pageCount(); i++) canvasAt(i)->setEditMode(on);
    updateStatus();
}

void DashboardWindow::setSignalsPanelVisible(bool on)
{
    signalPanel->setVisible(on);
    if (signalsAction->isChecked() != on) signalsAction->setChecked(on);
    if (on) signalTree->populateIfChanged();
}

bool DashboardWindow::isSignalsPanelVisible() const
{
    return !signalPanel->isHidden();
}

void DashboardWindow::toggleFullScreen()
{
    if (isFullScreen()) showNormal();
    else showFullScreen();
    fullScreenAction->setChecked(isFullScreen());
}

// ---------- files ----------

void DashboardWindow::newDashboard()
{
    if (!maybeSave()) return;
    setDashLayout(DashLayout::blank());
    filePath.clear();
    openError.clear();
    setDirty(false);
}

void DashboardWindow::openDashboard()
{
    if (!maybeSave()) return;
    QSettings settings;
    QString dir = settings.value("Dashboard/Directory").toString();
    QString path = QFileDialog::getOpenFileName(this, tr("Open Dashboard"), dir,
                                                tr("SavvyCAN dashboards (*.sdash);;All files (*)"));
    if (path.isEmpty()) return;
    settings.setValue("Dashboard/Directory", QFileInfo(path).absolutePath());
    QString error;
    if (!openFile(path, &error))
        QMessageBox::warning(this, tr("Open Dashboard"), tr("Couldn't open %1:\n%2").arg(QFileInfo(path).fileName(), error));
}

bool DashboardWindow::saveDashboard()
{
    if (filePath.isEmpty()) return saveDashboardAs();
    QString error;
    if (saveFile(filePath, &error)) return true;
    QMessageBox::warning(this, tr("Save Dashboard"), tr("Couldn't save %1:\n%2").arg(QFileInfo(filePath).fileName(), error));
    return false;
}

bool DashboardWindow::saveDashboardAs()
{
    QSettings settings;
    QString dir = filePath.isEmpty() ? settings.value("Dashboard/Directory").toString() : filePath;
    QString path = QFileDialog::getSaveFileName(this, tr("Save Dashboard"), dir, tr("SavvyCAN dashboards (*.sdash)"));
    if (path.isEmpty()) return false;
    if (QFileInfo(path).suffix().isEmpty()) path += ".sdash";
    settings.setValue("Dashboard/Directory", QFileInfo(path).absolutePath());
    QString error;
    if (saveFile(path, &error)) return true;
    QMessageBox::warning(this, tr("Save Dashboard"), tr("Couldn't save %1:\n%2").arg(QFileInfo(path).fileName(), error));
    return false;
}

bool DashboardWindow::maybeSave()
{
    if (!dirty) return true;
    auto answer = QMessageBox::question(this, tr("Dashboard"), tr("Save the changes to this dashboard?"),
                                        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
    if (answer == QMessageBox::Save) return saveDashboard();
    return answer == QMessageBox::Discard;
}

void DashboardWindow::setDirty(bool isDirty)
{
    dirty = isDirty;
    updateTitle();
}

void DashboardWindow::updateTitle()
{
    QString name = filePath.isEmpty() ? tr("untitled") : QFileInfo(filePath).fileName();
    setWindowTitle(tr("Dashboard - %1%2").arg(name, dirty ? "*" : ""));
}

// ---------- values ----------

void DashboardWindow::setPaused(bool pause)
{
    if (paused == pause) return;
    if (pause) disarm(tr("paused")); //the last frames seen stop moving on
    paused = pause;
    if (pauseAction->isChecked() != pause) pauseAction->setChecked(pause);
    if (!paused)
    {
        //catch up with what came in meanwhile; a review ends, since values move on again
        reviewing = false;
        updateReviewBanner();
        reloadValues();
    }
    updateStatus();
}

void DashboardWindow::reloadValues()
{
    reloadPending = false;
    if (!modelFrames) hub->clearValues();
    else if (reviewing) hub->reviewFrames(*modelFrames, qint64(std::llround(reviewSeconds * 1e6)));
    else hub->reloadFromFrames(*modelFrames);
    repaintWidgets();
}

void DashboardWindow::updatedFrames(int numFrames)
{
    if (!modelFrames) return;
    //hidden or paused: nothing to show, so catch up from the frame list later instead of decoding every batch
    if (paused || !isVisible())
    {
        reloadPending = true;
        return;
    }
    if (reviewing && numFrames != 0)
    {
        //new frames, or the list cleared or replaced: back to live values
        reviewing = false;
        updateReviewBanner();
        reloadValues();
        return;
    }
    if (reloadPending) reloadValues();
    else if (fastUpdates && numFrames > 0) return; //receivedFrames() decoded them as they came
    else hub->framesUpdated(*modelFrames, numFrames);
}

void DashboardWindow::receivedFrames(const QVector<CommFrame> &frames, qint64 offsetUs)
{
    if (!fastUpdates || !modelFrames || frames.isEmpty()) return;
    if (paused || !isVisible() || reviewing || reloadPending) return; //updatedFrames() catches up from the list
    hub->processFrames(frames, 0, int(frames.count()), offsetUs);
}

void DashboardWindow::setFastUpdates(bool on)
{
    if (fastAction->isChecked() != on) fastAction->setChecked(on);
    if (fastUpdates == on) return;
    fastUpdates = on;
    QSettings().setValue("Dashboard/FastUpdates", on);
    //anything between the last list update and now would be missed or decoded twice: start from the list
    if (isVisible()) reloadValues();
}

void DashboardWindow::gotCenterTimeID(uint32_t id, double seconds)
{
    Q_UNUSED(id); //the dashboard shows every signal at that moment, not just that frame's
    if (followCursor) reviewAt(seconds);
}

void DashboardWindow::setFollowCursor(bool on)
{
    if (followAction->isChecked() != on) followAction->setChecked(on);
    followCursor = on;
    QSettings().setValue("Dashboard/FollowCursor", on);
}

void DashboardWindow::reviewAt(double seconds)
{
    if (!modelFrames || !std::isfinite(seconds)) return;
    disarm(tr("log review"));
    reviewing = true;
    reviewSeconds = seconds;
    reloadPending = false;
    updateReviewBanner();
    reloadValues();
}

void DashboardWindow::endReview()
{
    if (!reviewing) return;
    reviewing = false;
    updateReviewBanner();
    reloadValues();
}

QString DashboardWindow::reviewText() const
{
    if (!reviewing) return QString();
    return tr("Showing the log at %1 s. Click a graph for another moment; new frames or Live go back to the "
              "newest values.").arg(reviewSeconds, 0, 'f', 3);
}

void DashboardWindow::updateReviewBanner()
{
    reviewLabel->setText(reviewText());
    reviewBanner->setVisible(reviewing);
}

void DashboardWindow::valuesChanged()
{
    //fast updates bring values up to 50 times a second: repaint with the next animation step instead
    if (fastUpdates && animationTimer.isActive()) repaintPending = true;
    else repaintWidgets();
}

void DashboardWindow::repaintWidgets()
{
    repaintPending = false;
    //only the page on show; another page's widgets catch up when it's picked
    if (DashboardCanvas *page = canvas())
        for (DashWidget *w : page->dashWidgets()) w->refreshValues();
}

void DashboardWindow::setDerivedSignals(const QList<DerivedSignal> &list, const QHash<QString, QString> &renames)
{
    layout.derived = list;
    hub->setDerivedSignals(list);
    signalTree->setDerivedSignals(list);
    //widgets showing a renamed derived signal show it under its new name
    if (!renames.isEmpty())
    {
        for (DashWidget *widget : allWidgets())
        {
            DashWidgetConfig cfg = widget->config();
            bool changed = false;
            for (SignalRef &ref : cfg.signalRefs)
            {
                if (!ref.derived || !renames.contains(ref.signal)) continue;
                ref = SignalRef::derivedSignal(renames.value(ref.signal));
                changed = true;
            }
            if (changed) widget->setConfig(cfg);
        }
    }
    setDirty(true);
    reloadValues();
    updateStatus();
}

// ---------- layouts written outside SavvyCAN ----------

QString DashboardWindow::signalListText() const
{
    return DashAi::signalListText(dbcHandler, layout.derived);
}

void DashboardWindow::copySignalList()
{
    QApplication::clipboard()->setText(signalListText());
    const int files = dbcHandler ? dbcHandler->getFileCount() : 0;
    if (files == 0)
    {
        QMessageBox::information(this, tr("Copy Signal List for AI"),
                                 tr("No DBC files are loaded, so the list has no signals. Load them in the DBC File "
                                    "Manager first."));
        return;
    }
    QMessageBox::information(this, tr("Copy Signal List for AI"),
                             tr("The signals of %n DBC file(s) are on the clipboard. Paste them into an AI chat with "
                                "what you'd like the dashboard to show, then copy its answer and use Paste Layout... "
                                "to check it and add it.", nullptr, files));
}

void DashboardWindow::pasteLayout()
{
    PasteLayoutDialog dialog(dbcHandler, layout.derived, this);
    if (dialog.exec() != QDialog::Accepted || !dialog.canApply()) return;
    if (dialog.replaceChosen() && !maybeSave()) return;
    addImportedLayout(dialog.result(), dialog.replaceChosen());
}

void DashboardWindow::addImportedLayout(const DashLayout &imported, bool replace)
{
    disarm(tr("a layout was pasted"));
    if (replace)
    {
        setDashLayout(imported);
        filePath.clear();
        openError.clear();
        setDirty(true);
        return;
    }
    //derived signals and triggers join the dashboard's; where a name is taken, the dashboard's stays
    QList<DerivedSignal> derived = layout.derived;
    for (const DerivedSignal &d : imported.derived)
    {
        bool taken = false;
        for (const DerivedSignal &have : derived) taken = taken || have.name == d.name;
        if (!taken) derived.append(d);
    }
    if (derived != layout.derived) setDerivedSignals(derived);
    if (!imported.triggers.isEmpty()) setTriggers(layout.triggers + imported.triggers);
    if (layout.dtc.isEmpty() && !imported.dtc.isEmpty())
    {
        layout.dtc = imported.dtc;
        applyDtcSettings(DtcSettings::fromJson(layout.dtc));
    }

    QStringList names;
    for (int i = 0; i < pageCount(); i++) names << canvasAt(i)->pageName;
    const int first = pageCount();
    for (DashPage page : imported.pages)
    {
        if (page.widgets.isEmpty()) continue; //only derived signals or triggers were pasted
        const QString base = page.name.isEmpty() ? tr("Pasted") : page.name;
        page.name = base;
        for (int n = 2; names.contains(page.name, Qt::CaseInsensitive); n++) page.name = QString("%1 (%2)").arg(base).arg(n);
        names << page.name;
        createPage(page);
    }
    if (pageCount() > first) tabs->setCurrentIndex(first);
    setDirty(true);
    reloadValues();
    updateStatus();
}

void DashboardWindow::editDerivedSignals()
{
    DerivedSignalsDialog dialog(layout.derived, dbcHandler, this);
    if (dialog.exec() != QDialog::Accepted) return;
    if (dialog.derivedSignals() == layout.derived) return;
    setDerivedSignals(dialog.derivedSignals(), dialog.renames());
}

void DashboardWindow::refresh()
{
    hub->resolve(); //a DBC loaded, removed or edited since the last batch
    repaintWidgets(); //stale state changes with time alone
    updateStatus();
    if (isSignalsPanelVisible()) signalTree->populateIfChanged();
}

QString DashboardWindow::statusText() const
{
    QStringList parts;
    if (editing) parts << tr("Editing the layout: drag a widget to move it, drag its corner to resize it.");
    if (paused) parts << tr("Paused: values are frozen while capture carries on.");
    if (!armError.isEmpty()) parts << tr("Controls not armed: %1").arg(armError);
    if (!openError.isEmpty()) parts << openError;
    if (!dtcError.isEmpty()) parts << dtcError;
    for (int t = 0; t < layout.triggers.size(); t++)
    {
        const QString problem = hub->triggerProblem(t);
        if (!problem.isEmpty()) parts << tr("Trigger %1: %2.").arg(layout.triggers[t].name, problem);
    }

    QStringList notLoaded;
    for (const QString &file : currentLayout().usedDbcFiles())
    {
        if (!dbcHandler || !dbcHandler->getFileByName(file)) notLoaded << file;
    }
    if (!notLoaded.isEmpty())
        parts << tr("Not loaded: %1. Load it in File > DBC File Manager.").arg(notLoaded.join(", "));

    QStringList missing;
    QStringList badFormulas;
    for (const SignalRef &ref : hub->missingSignals())
    {
        if (ref.derived)
        {
            badFormulas << tr("%1: %2.").arg(ref.signal, hub->problem(ref));
            continue;
        }
        bool fileLoaded = dbcHandler && dbcHandler->getFileByName(ref.file);
        if (fileLoaded && !missing.contains(ref.signal)) missing << ref.signal;
    }
    if (!missing.isEmpty())
    {
        missing.sort();
        parts << tr("Not in the loaded DBC files: %1.").arg(missing.join(", "));
    }
    badFormulas.sort();
    parts << badFormulas;
    return parts.join("  ");
}

void DashboardWindow::updateStatus()
{
    armAction->setEnabled(controlsArmed() || !controls().isEmpty());
    QString text = statusText();
    statusLabel->setText(text);
    statusLabel->setVisible(!text.isEmpty());
}

// ---------- controls ----------

QList<ControlWidget *> DashboardWindow::controls() const
{
    QList<ControlWidget *> list;
    for (DashWidget *w : allWidgets())
        if (auto *control = qobject_cast<ControlWidget *>(w)) list.append(control);
    return list;
}

bool DashboardWindow::setControlsArmed(bool on, const QString &reason)
{
    if (!on)
    {
        disarm(reason);
        armError.clear();
        updateStatus();
        return true;
    }
    if (controlsArmed()) return true;
    if (editing) armError = tr("leave Edit Layout first.");
    else if (reviewing) armError = tr("go back to the newest values first (Live).");
    else if (paused) armError = tr("unpause first.");
    else if (controls().isEmpty()) armError = tr("there are no controls on this dashboard.");
    else if (!sender->hasSendFunction()) armError = tr("sending isn't available here.");
    else armError.clear();
    if (armError.isEmpty()) sender->setArmed(true);
    else controlsArmedChanged(false); //the toolbar button goes back off
    updateStatus();
    return armError.isEmpty();
}

void DashboardWindow::disarm(const QString &reason)
{
    if (!controlsArmed()) return;
    //a held value is undone while it still can be
    for (ControlWidget *control : controls())
        if (auto *button = qobject_cast<ButtonWidget *>(control)) button->release();
    sender->setArmed(false, reason);
}

QString DashboardWindow::armedText() const
{
    if (!controlsArmed()) return QString();
    QList<int> buses;
    for (ControlWidget *control : controls())
    {
        const int bus = control->primarySignal().bus;
        if (bus >= 0 && !buses.contains(bus)) buses.append(bus);
    }
    std::sort(buses.begin(), buses.end());
    QStringList names;
    for (int bus : buses) names << QString::number(bus);
    if (names.isEmpty()) return tr("Controls armed: using a control sends frames.");
    return names.size() == 1 ? tr("Controls armed: using a control sends frames on bus %1.").arg(names.first())
                             : tr("Controls armed: using a control sends frames on buses %1.").arg(names.join(", "));
}

void DashboardWindow::controlsArmedChanged(bool armed)
{
    if (armAction->isChecked() != armed)
    {
        const bool blocked = armAction->blockSignals(true);
        armAction->setChecked(armed);
        armAction->blockSignals(blocked);
    }
    armedLabel->setText(armedText());
    armedBanner->setVisible(armed);
    if (armed) armError.clear();
    for (ControlWidget *control : controls()) control->update();
    updateStatus();
}

void DashboardWindow::connectionsChanged()
{
    if (!controlsArmed()) return;
    for (ControlWidget *control : controls())
    {
        const int bus = control->primarySignal().bus;
        const QString problem = bus >= 0 ? sender->busProblem(bus) : QString();
        if (!problem.isEmpty())
        {
            disarm(problem);
            return;
        }
    }
}

// ---------- events ----------

void DashboardWindow::hideEvent(QHideEvent *event)
{
    //closing (or Esc) only hides the window, so nothing is lost; MainWindow asks about unsaved changes on exit
    QSettings settings;
    if (!isFullScreen()) settings.setValue("Dashboard/Geometry", saveGeometry());
    settings.setValue("Dashboard/Splitter", splitter->saveState());
    settings.setValue("Dashboard/SignalsPanel", isSignalsPanelVisible());
    refreshTimer.stop();
    animationTimer.stop();
    disarm(tr("the window closed"));
    QDialog::hideEvent(event);
}

void DashboardWindow::showEvent(QShowEvent *event)
{
    QDialog::showEvent(event);
    refreshTimer.start();
    animationClock.start();
    animationTimer.start();
    reloadValues();
    updateStatus();
}

void DashboardWindow::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_F1)
    {
        if (helpCallback) helpCallback();
        return;
    }
    if (event->key() == Qt::Key_Escape && isFullScreen())
    {
        toggleFullScreen(); //Esc leaves full screen instead of closing the window
        return;
    }
    QDialog::keyPressEvent(event);
}

// ---------- triggers ----------

void DashboardWindow::setTriggers(const QList<DashTrigger> &list)
{
    layout.triggers = list;
    hub->setTriggers(list);
    reloadValues(); //a DTC trigger may have just started the DTC tracker: fill it from the frames (nothing acts on a reload)
    openAlerts.clear();
    updateAlertBanner();
    setDirty(true);
    updateStatus();
}

void DashboardWindow::editTriggers()
{
    QStringList pages;
    for (int i = 0; i < pageCount(); i++) pages << canvasAt(i)->pageName;
    DashTriggerDialog dialog(layout.triggers, dbcHandler, pages, this);
    dialog.setMessageSources(seenMessages(), numBuses);
    dialog.setFindFunction([this](const DashTrigger &t) { return findInLog(t); });
    dialog.setReviewFunction([this](double seconds) { reviewAt(seconds); });
    if (dialog.exec() != QDialog::Accepted) return;
    if (dialog.triggers() == layout.triggers) return;
    setTriggers(dialog.triggers());
}

QList<qint64> DashboardWindow::findInLog(const DashTrigger &trigger) const
{
    QList<qint64> times;
    if (!modelFrames) return times;
    //a hub of its own, fed the whole list as if it came in live, so the trigger works exactly as it would
    SignalHub scan(dbcHandler);
    DashTrigger t = trigger;
    t.enabled = true;
    if (t.onDtc)
    {
        scan.dtcTracker().setSettings(hub->dtcTracker().settings());
        scan.dtcTracker().addUser();
    }
    scan.setTriggers({t});
    scan.processFrames(*modelFrames, 0, int(modelFrames->count()));
    for (const TriggerHit &hit : scan.triggerHits()) times.append(scan.realTimeUs(hit.timeUs));
    return times;
}

void DashboardWindow::triggerFired(const TriggerHit &hit)
{
    if (hit.index < 0 || hit.index >= layout.triggers.size()) return;
    const DashTrigger &t = layout.triggers[hit.index];
    if (t.alert)
    {
        openAlerts.append(hit);
        if (openAlerts.size() > 100) openAlerts.removeFirst();
        updateAlertBanner();
        if (t.sound) QApplication::beep();
        if (t.alertSeconds > 0)
        {
            QTimer::singleShot(t.alertSeconds * 1000, this, [this, hit]() {
                for (int i = 0; i < openAlerts.size(); i++)
                {
                    if (openAlerts[i].index == hit.index && openAlerts[i].timeUs == hit.timeUs)
                    {
                        openAlerts.removeAt(i);
                        break;
                    }
                }
                updateAlertBanner();
            });
        }
    }
    if (t.flash)
    {
        const QColor colour = dashSeverityColour(t.severity);
        for (DashWidget *w : allWidgets())
        {
            bool shows = false;
            if (t.onDtc) shows = w->config().type == "dtclist" || w->config().type == "eventlog";
            if (t.onMissing && w->usesMessage())
            {
                const MessageRef shown = w->messageRef();
                shows = shown.isValid() && shown.id == t.missingMessage.id
                        && (shown.bus < 0 || t.missingMessage.bus < 0 || shown.bus == t.missingMessage.bus);
            }
            for (const SignalRef &ref : w->config().signalRefs)
            {
                for (const DerivedInput &in : t.inputs)
                {
                    SignalRef plain = ref;
                    plain.bus = -1;
                    shows = shows || plain == in.ref;
                }
            }
            if (shows) w->flash(colour);
        }
    }
    if (t.marker && markerCallback) markerCallback(hub->realTimeUs(hit.timeUs), tr("Trigger: %1").arg(hit.text));
    if (!t.showPage.isEmpty())
    {
        for (int i = 0; i < pageCount(); i++)
        {
            if (canvasAt(i)->pageName != t.showPage) continue;
            setCurrentPage(i);
            break;
        }
    }
    if (!t.snapshotFile.isEmpty()) writeSnapshot(t.snapshotFile, hit);
    if (t.logging == "start" && loggingCallback) loggingCallback(true, t.logFile);
    else if (t.logging == "stop" && loggingCallback) loggingCallback(false, QString());
}

QString DashboardWindow::alertText() const
{
    if (openAlerts.isEmpty()) return QString();
    const TriggerHit &last = openAlerts.last();
    QString text = tr("%1 at %2 s").arg(last.text.toHtmlEscaped()).arg(double(last.timeUs) / 1e6, 0, 'f', 3);
    text = "<b>" + text + "</b>";
    if (!last.detail.isEmpty()) text += " &nbsp;(" + last.detail.toHtmlEscaped() + ")";
    if (openAlerts.size() > 1) text += " &nbsp;" + tr("and %n more", nullptr, int(openAlerts.size() - 1));
    return text;
}

void DashboardWindow::updateAlertBanner()
{
    if (openAlerts.isEmpty())
    {
        alertBanner->hide();
        return;
    }
    //the most serious of the open alerts sets the colour
    QString severity = "info";
    for (const TriggerHit &hit : openAlerts)
    {
        if (hit.severity == "alarm") severity = "alarm";
        else if (hit.severity == "warning" && severity == "info") severity = "warning";
    }
    QPalette banner = alertBanner->palette();
    QColor colour = dashSeverityColour(severity);
    colour.setAlphaF(0.28);
    banner.setColor(QPalette::Window, colour);
    alertBanner->setPalette(banner);
    alertLabel->setText(alertText());
    alertBanner->show();
}

void DashboardWindow::acknowledgeAlerts()
{
    openAlerts.clear();
    updateAlertBanner();
}

static QString csvField(const QString &text)
{
    if (!text.contains(',') && !text.contains('"') && !text.contains('\n')) return text;
    QString quoted = text;
    return "\"" + quoted.replace("\"", "\"\"") + "\"";
}

void DashboardWindow::writeSnapshot(const QString &path, const TriggerHit &hit)
{
    QFile file(path);
    const bool fresh = !file.exists() || file.size() == 0;
    if (!file.open(QIODevice::Append | QIODevice::Text))
    {
        openError = tr("Couldn't write the snapshot to %1: %2").arg(QFileInfo(path).fileName(), file.errorString());
        updateStatus();
        return;
    }
    QTextStream out(&file);
    if (fresh) out << "time_s,trigger,signal,value,text,unit\n";
    const QString time = QString::number(double(hub->realTimeUs(hit.timeUs)) / 1e6, 'f', 6); //frame time, as the log
    QList<SignalRef> refs = hub->signalRefs();
    std::sort(refs.begin(), refs.end(), [](const SignalRef &a, const SignalRef &b) { return a.fullName() < b.fullName(); });
    for (const SignalRef &ref : refs)
    {
        const SignalValue v = hub->value(ref);
        if (!v.found || !v.hasValue) continue;
        out << time << ',' << csvField(hit.name) << ',' << csvField(ref.fullName()) << ','
            << (v.info.isString ? QString() : QString::number(v.value, 'g', 12)) << ',' << csvField(v.text) << ','
            << csvField(v.info.unit) << '\n';
    }
}
