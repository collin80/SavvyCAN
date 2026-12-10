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
#include "pollsetdialog.h"
#include "dashpollset.h"
#include <QCheckBox>
#include <QCryptographicHash>
#include <QFileDialog>
#include <QJsonDocument>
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
    QAction *openAction = toolbar->addAction(tr("Open..."), this, &DashboardWindow::openDashboard);
    QAction *saveAction = toolbar->addAction(tr("Save"), this, &DashboardWindow::saveDashboard);
    saveAction->setShortcut(QKeySequence::Save);
    QAction *saveAsAction = toolbar->addAction(tr("Save As..."), this, &DashboardWindow::saveDashboardAs);
    layoutActions << newAction << openAction << saveAction << saveAsAction << toolbar->addSeparator();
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
    layoutActions << toolbar->addWidget(addButton);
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
    layoutActions << editAction << signalsAction << derivedAction << triggersAction;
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
    logAction = toolbar->addAction(tr("Start Logging"));
    logAction->setToolTip(tr("Write every frame to a log file as it arrives. Asks for the file, and for the notes "
                             "when it stops"));
    logAction->setVisible(false); //until the main window says how (setCaptureLog)
    connect(logAction, &QAction::triggered, this, [this]() {
        if (captureLogToggle) captureLogToggle();
        updateCaptureLog();
    });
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
    keepUpAction = optionsMenu->addAction(tr("Keep Up While Hidden"));
    keepUpAction->setCheckable(true);
    keepUpAction->setToolTip(tr("Keep reading frames while this window is closed or minimised, so it shows at once "
                                "when it comes back. Off: it reads the whole capture again then, which can take a "
                                "while"));
    connect(keepUpAction, &QAction::toggled, this, &DashboardWindow::setKeepUpWhileHidden);
    optionsMenu->addSeparator();
    QAction *dtcAction = optionsMenu->addAction(tr("DTC Settings..."), this, &DashboardWindow::editDtcSettings);
    dtcAction->setToolTip(tr("Which reply IDs DTC lists read, and a file of code descriptions"));
    QAction *pollAction = optionsMenu->addAction(tr("OBD-II Polling..."), this, &DashboardWindow::editPollSet);
    pollAction->setToolTip(tr("What the OBD-II Poller should poll for this dashboard, offered when the file opens"));
    optionsMenu->addSeparator();
    QAction *copyListAction = optionsMenu->addAction(tr("Copy Signal List for AI"), this, &DashboardWindow::copySignalList);
    copyListAction->setToolTip(tr("Copy the loaded DBC files' signals, with a pointer to the layout format, for an AI "
                                  "chat to write a dashboard from"));
    QAction *pasteAction = optionsMenu->addAction(tr("Paste Layout..."), this, &DashboardWindow::pasteLayout);
    pasteAction->setToolTip(tr("Add pages, or a whole dashboard, from layout JSON: checked and repaired first"));
    layoutActions << pasteAction;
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

    //the connection bar: hidden until the main window gives the link
    connectionBar = new QWidget(this);
    auto *connectionRow = new QHBoxLayout(connectionBar);
    connectionRow->setContentsMargins(4, 0, 4, 0);
    connectionDot = new QLabel(QString(QChar(0x25CF)), connectionBar);
    connectionLabel = new QLabel(connectionBar);
    connectionLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    captureLogLabel = new QLabel(connectionBar);
    connectButton = new QPushButton(tr("Connect"), connectionBar);
    connectButton->setToolTip(tr("Connect the adapters saved in the Connection window, or disconnect them all"));
    connectionSetUpButton = new QPushButton(tr("Connections..."), connectionBar);
    connectionSetUpButton->setToolTip(tr("Open the Connection window, where the adapter, its buses and their bit "
                                         "rates are set up. They're saved and used from then on"));
    connectionRow->addWidget(connectionDot);
    connectionRow->addWidget(connectionLabel, 1);
    connectionRow->addWidget(captureLogLabel);
    connectionRow->addWidget(connectButton);
    connectionRow->addWidget(connectionSetUpButton);
    connectionBar->setVisible(false);
    vbox->addWidget(connectionBar);
    connect(connectButton, &QPushButton::clicked, this, [this]() {
        if (!connectionLink.state) return;
        if (connectionLink.state().open > 0)
        {
            if (connectionLink.disconnectAll) connectionLink.disconnectAll();
        }
        else if (connectionLink.connectSaved) connectionLink.connectSaved();
        updateConnectionBar();
    });
    connect(connectionSetUpButton, &QPushButton::clicked, this, [this]() {
        if (connectionLink.setUp) connectionLink.setUp();
    });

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

    //the dashboard's own poll set: offered on open, then the polling line with Stop
    pollBanner = new QFrame(this);
    pollBanner->setObjectName("pollBanner");
    pollBanner->setAutoFillBackground(true);
    pollBanner->setPalette(bannerPalette);
    auto *pollLayout = new QHBoxLayout(pollBanner);
    pollLayout->setContentsMargins(8, 3, 4, 3);
    pollLabel = new QLabel(pollBanner);
    pollLabel->setWordWrap(true);
    pollLayout->addWidget(pollLabel, 1);
    auto pollButton = [this, pollLayout](const QString &name, const QString &text, const QString &tip) {
        auto *button = new QPushButton(text, pollBanner);
        button->setObjectName(name);
        button->setToolTip(tip);
        button->setAutoDefault(false);
        pollLayout->addWidget(button);
        return button;
    };
    pollStartButton = pollButton("pollStart", tr("Start Polling"), tr("Load this dashboard's poll set into the OBD-II "
                                                                        "Poller and start it"));
    pollAddButton = pollButton("pollAdd", tr("Add to Current Poll"), tr("Add what this dashboard needs to what the "
                                                                          "OBD-II Poller asks now"));
    pollReplaceButton = pollButton("pollReplace", tr("Replace"), tr("Stop the OBD-II Poller, load this dashboard's "
                                                                     "poll set and start it"));
    pollLoadButton = pollButton("pollLoad", tr("Load Only"), tr("Load this dashboard's poll set into the OBD-II "
                                                                 "Poller without starting it, to check it there"));
    pollNotNowButton = pollButton("pollNotNow", tr("Not Now"), tr("Leave the OBD-II Poller as it is (Options > "
                                                                   "OBD-II Polling... offers it again)"));
    pollAlwaysCheck = new QCheckBox(tr("Always start this file's polling on this computer"), pollBanner);
    pollAlwaysCheck->setObjectName("pollAlways");
    pollAlwaysCheck->setToolTip(tr("Remembered on this computer for this file and this poll set; a changed poll set "
                                   "or a moved file asks again"));
    pollLayout->addWidget(pollAlwaysCheck);
    pollStopButton = pollButton("pollStop", tr("Stop"), tr("Stop the OBD-II Poller"));
    pollForgetButton = pollButton("pollForget", tr("Don't Start It Again"), tr("Ask again next time this file opens"));
    pollShowButton = pollButton("pollShow", tr("Show Poller"), tr("Show the OBD-II Poller window"));
    pollThemButton = pollButton("pollThem", tr("Poll Them"), tr("Offer the PIDs this dashboard shows to the OBD-II "
                                                                "Poller"));
    connect(pollThemButton, &QPushButton::clicked, this, [this]() {
        hintDismissed = false;
        offerPollSet();
    });
    pollMakeDbcButton = pollButton("pollMakeDbc", tr("Make DBC..."), tr("Write the OBD-II DBC file this dashboard's "
                                                                        "signals name, for the ECUs they name, and "
                                                                        "load it (sends nothing)"));
    connect(pollMakeDbcButton, &QPushButton::clicked, this, &DashboardWindow::makeObdDbc);
    connect(pollStartButton, &QPushButton::clicked, this, [this]() { answerPollOffer(PollAnswer::Start); });
    connect(pollAddButton, &QPushButton::clicked, this, [this]() { answerPollOffer(PollAnswer::Add); });
    connect(pollReplaceButton, &QPushButton::clicked, this, [this]() { answerPollOffer(PollAnswer::Replace); });
    connect(pollLoadButton, &QPushButton::clicked, this, [this]() { answerPollOffer(PollAnswer::LoadOnly); });
    connect(pollNotNowButton, &QPushButton::clicked, this, [this]() { answerPollOffer(PollAnswer::NotNow); });
    connect(pollStopButton, &QPushButton::clicked, this, &DashboardWindow::stopPolling);
    connect(pollForgetButton, &QPushButton::clicked, this, [this]() { setAlwaysStartPolling(false); });
    connect(pollShowButton, &QPushButton::clicked, this, [this]() { if (pollerLink.showPoller) pollerLink.showPoller(); });
    pollBanner->hide();
    vbox->addWidget(pollBanner);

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
    pollerNoteTimer.setSingleShot(true);
    pollerNoteTimer.setInterval(PollerNoteMs);
    connect(&pollerNoteTimer, &QTimer::timeout, this, [this]() {
        pollerNoteText.clear();
        updateStatus();
    });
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
    setKeepUpWhileHidden(settings.value("Dashboard/KeepUpWhileHidden", true).toBool());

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
    {
        connect(list, &DtcListWidget::clearRequested, this, [this](int bus, quint32 ecu, bool uds) {
            if (clearCodesCallback) clearCodesCallback(bus, ecu, uds);
        });
        connect(list, &DtcListWidget::readDtcsRequested, this, &DashboardWindow::readDtcsNow);
        connect(list, &DtcListWidget::dtcPollingRequested, this, &DashboardWindow::setDtcPolling);
        list->setPollerActions(pollerLink.isSet());
    }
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
    offerPending = false; //openFile() offers the new file's poll set
    autoStartedPoll = false;
    offeredSet = QJsonObject();
    updatePollHints();
    updatePollBar();
    reloadValues();
    updateStatus();
}

bool DashboardWindow::openFile(const QString &path, QString *error)
{
    DashLayout loaded;
    if (!loaded.load(path, error)) return false;
    const QString previousOwner = pollOwnerPath();
    openingPath = path;
    setDashLayout(loaded);
    openingPath.clear();
    filePath = path;
    openError.clear();
    setDirty(false);
    QSettings().setValue("Dashboard/LastFile", path);
    offerPollSetOnOpen(previousOwner);
    return true;
}

bool DashboardWindow::saveFile(const QString &path, QString *error)
{
    DashLayout out = currentLayout();
    if (!out.save(path, error)) return false;
    const QString previousOwner = pollOwnerPath();
    layout = out;
    filePath = path;
    //a poll this dashboard started stays its own under the new name
    if (pollerLink.renameOwner && previousOwner != pollOwnerPath()) pollerLink.renameOwner(previousOwner, pollOwnerPath());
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
    const QString file = DtcSettings::descriptionsPath(s.descriptionsFile, openingPath.isEmpty() ? filePath : openingPath);
    if (!file.isEmpty() && !descriptions.load(file, &error))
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

PollerStatus DashboardWindow::pollerStatus() const
{
    return hub->dtcTracker().poller();
}

void DashboardWindow::pollerChanged(const PollerStatus &status)
{
    if (status == hub->dtcTracker().poller()) return;
    //nothing is read again: what's listed stays, and replies from now on use the new IDs
    hub->dtcTracker().setPoller(status);
    for (DashWidget *w : allWidgets())
        if (qobject_cast<DtcListWidget *>(w)) w->update();
    updatePollHints();
    updatePollBar();
    //a request from here: how it went
    if (pollerNoteTimer.isActive() && !status.dtcStatus.isEmpty() && status.dtcStatus != pollerNoteText)
    {
        pollerNoteText = status.dtcStatus;
        updateStatus();
    }
}

void DashboardWindow::setPollerLink(PollerLink link)
{
    pollerLink = std::move(link);
    for (DashWidget *w : allWidgets())
        if (auto *list = qobject_cast<DtcListWidget *>(w)) list->setPollerActions(pollerLink.isSet());
    updatePollHints();
    updatePollBar(); //a file opened before the link was there
}

QString DashboardWindow::showPollerNote(const QString &text)
{
    pollerNoteText = text;
    pollerNoteTimer.start();
    updateStatus();
    return text;
}

QString DashboardWindow::readDtcsNow()
{
    if (reviewing) return showPollerNote(tr("Read DTCs isn't available in log review: click Live first."));
    if (!pollerLink.isSet()) return showPollerNote(tr("There's no OBD-II Poller to ask."));
    //the poller stopped: the dashboard's poll set says which bus, addressing and UDS ECUs to read
    const QJsonObject own = pollThemSet();
    if (!pollerStatus().running && !own.isEmpty() && pollerLink.usePollSet)
        pollerLink.usePollSet(own, PollerLink::Use::Load, pollOwnerPath());
    return showPollerNote(pollerLink.readDtcsNow());
}

QString DashboardWindow::setDtcPolling(bool on)
{
    if (reviewing) return showPollerNote(tr("Reading DTCs isn't available in log review: click Live first."));
    if (!pollerLink.isSet()) return showPollerNote(tr("There's no OBD-II Poller to ask."));
    const PollerStatus &poller = hub->dtcTracker().poller();
    const int seconds = poller.dtcIntervalMs > 0 ? poller.dtcIntervalMs / 1000 : DtcListWidget::DtcPollSeconds;
    //the poll is this dashboard's until the user changes it in the poller window
    return showPollerNote(pollerLink.setDtcPolling(on, seconds, pollOwnerPath()));
}

// ---------- the dashboard's own poll set ----------

QString DashboardWindow::dtcTriggerNote() const
{
    const PollerStatus poller = pollerStatus();
    if (!pollerLink.isSet() || (poller.running && poller.dtcIntervalMs > 0)) return QString();
    return tr("Nothing is asking for trouble codes: the OBD-II Poller isn't reading DTCs. A DTC list's right-click "
              "menu can have it read them every %1 s.").arg(DtcListWidget::DtcPollSeconds);
}

QString DashboardWindow::pollOwnerPath() const
{
    return filePath.isEmpty() ? tr("(unsaved dashboard)") : QFileInfo(filePath).absoluteFilePath();
}

QString DashboardWindow::pollSetHash(const QJsonObject &obd2)
{
    QJsonObject set = obd2;
    set.remove("onOpen");
    return QString::fromLatin1(
        QCryptographicHash::hash(QJsonDocument(set).toJson(QJsonDocument::Compact), QCryptographicHash::Sha1).toHex());
}

static QString alwaysKey(const QString &path)
{
    //QSettings keys can't hold every character a path can: the path's hash names it
    return "Dashboard/AutoPoll/" + QString::fromLatin1(
        QCryptographicHash::hash(QFileInfo(path).absoluteFilePath().toUtf8(), QCryptographicHash::Sha1).toHex());
}

bool DashboardWindow::alwaysStartsPolling() const
{
    if (filePath.isEmpty() || layout.obd2.isEmpty()) return false;
    return QSettings().value(alwaysKey(filePath)).toString() == pollSetHash(layout.obd2);
}

void DashboardWindow::setAlwaysStartPolling(bool on)
{
    if (filePath.isEmpty()) return;
    QSettings settings;
    if (on && !layout.obd2.isEmpty()) settings.setValue(alwaysKey(filePath), pollSetHash(layout.obd2));
    else settings.remove(alwaysKey(filePath));
    if (!on) autoStartedPoll = false;
    updatePollBar();
}

void DashboardWindow::setPollSet(const QJsonObject &obd2)
{
    if (obd2 == layout.obd2) return;
    layout.obd2 = obd2;
    setDirty(true);
    updatePollBar();
    updateStatus();
}

DashboardWindow::PollOffer DashboardWindow::pollOffer(OBD2PollSet::PollSet *set) const
{
    if (offeredSet.isEmpty() || !OBD2PollSet::PollSet::fromJson(offeredSet, set) || set->isEmpty())
        return PollOffer::None;
    const PollerStatus &poller = pollerStatus();
    if (!poller.exists || !poller.running) return PollOffer::Start;
    const OBD2PollSet::PollSet running = poller.pollSet();
    if (OBD2PollSet::covers(running, *set)) return PollOffer::Covered;
    return OBD2PollSet::sameBus(running, *set) ? PollOffer::AddOrReplace : PollOffer::Replace;
}

void DashboardWindow::offerPollSetOnOpen(const QString &previousOwner)
{
    //a poll the previous file started runs on until this file's offer is answered: no gap when it's taken over
    const PollerStatus &poller = pollerStatus();
    orphanOwner = poller.running && !previousOwner.isEmpty() && poller.startedBy == previousOwner ? previousOwner
                                                                                                    : QString();
    hintDismissed = false;
    autoStartedPoll = false;
    //the file's own poll set; without one, the PIDs its widgets show (question 8: offered, never written)
    if (!layout.obd2.isEmpty()) setOffer(layout.obd2.value("onOpen").toString() != "off" ? layout.obd2 : QJsonObject());
    else setOffer(pollThemSet());
    if (!offerPending) releaseOrphan();
    updatePollHints();
    updatePollBar();
}

void DashboardWindow::setOffer(const QJsonObject &set)
{
    offeredSet = set;
    offerNotes.clear();
    if (!offerFromFile() && !set.isEmpty()) offerNotes = DashPollSet::fromLayout(currentLayout(), dbcHandler).leftOut;
    OBD2PollSet::PollSet parsed;
    offerPending = pollOffer(&parsed) != PollOffer::None;
}

void DashboardWindow::offerPollSet()
{
    setOffer(pollThemSet());
    updatePollBar();
}

QJsonObject DashboardWindow::pollThemSet() const
{
    const DashPollSet::Result fromWidgets = DashPollSet::fromLayout(currentLayout(), dbcHandler);
    if (layout.obd2.isEmpty()) return fromWidgets.hasPids() ? fromWidgets.set.toJson() : QJsonObject();
    OBD2PollSet::PollSet own;
    if (!OBD2PollSet::PollSet::fromJson(layout.obd2, &own)) return QJsonObject();
    if (!fromWidgets.hasPids() || !OBD2PollSet::sameBus(own, fromWidgets.set)) return layout.obd2;
    OBD2PollSet::PollSet pids = fromWidgets.set;
    pids.dtcIntervalMs = 0; //the file says how often codes are read
    if (OBD2PollSet::covers(own, pids)) return layout.obd2;
    return DashPollSet::mergedInto(layout.obd2, own, pids); //keys this version doesn't know, and onOpen, stay
}

QString DashboardWindow::missingDbcText() const
{
    if (missingDbcs.isEmpty()) return QString();
    if (missingDbcs.size() == 1)
        return tr("This dashboard's OBD-II signals are in %1, which isn't loaded, so they can't show. Make DBC... "
                  "writes it and loads it.").arg(missingDbcs.first().file);
    QStringList files;
    for (const DashPollSet::MissingDbc &m : missingDbcs) files << m.file;
    return tr("%1 OBD-II DBC files this dashboard's signals use aren't loaded: %2. Make DBC... writes the first.")
        .arg(missingDbcs.size()).arg(files.join(", "));
}

void DashboardWindow::makeObdDbc()
{
    if (missingDbcs.isEmpty() || !pollerLink.makeDbc) return;
    const DashPollSet::MissingDbc missing = missingDbcs.first();
    QSettings settings;
    QString folder = settings.value("OBD2/LastDbcFolder").toString(); //where the poller's Make DBC saves
    if (folder.isEmpty() && !filePath.isEmpty()) folder = QFileInfo(filePath).absolutePath();
    QString path = QFileDialog::getSaveFileName(this, tr("Make OBD-II DBC File"),
                                                folder.isEmpty() ? missing.file : folder + "/" + missing.file,
                                                tr("DBC files (*.dbc)"));
    if (path.isEmpty()) return;
    if (!path.endsWith(".dbc", Qt::CaseInsensitive)) path += ".dbc";
    settings.setValue("OBD2/LastDbcFolder", QFileInfo(path).absolutePath());
    const QString error = makeObdDbcAt(path);
    if (!error.isEmpty()) QMessageBox::warning(this, tr("Make DBC"), error);
}

QString DashboardWindow::makeObdDbcAt(const QString &path)
{
    if (missingDbcs.isEmpty()) return tr("Every OBD-II DBC file this dashboard names is loaded.");
    if (!pollerLink.makeDbc) return tr("The OBD-II Poller can't be reached from here.");
    const DashPollSet::MissingDbc missing = missingDbcs.first();
    //the bus a signal names, else the dashboard's poll set's, else the poller's, else 0
    int bus = missing.bus;
    OBD2PollSet::PollSet set;
    if (bus < 0 && !layout.obd2.isEmpty() && OBD2PollSet::PollSet::fromJson(layout.obd2, &set)) bus = set.bus;
    const PollerStatus poller = pollerStatus();
    if (bus < 0 && poller.exists) bus = poller.bus;
    bus = qMax(0, bus);
    const QString error = pollerLink.makeDbc(path, bus, missing.ecus);
    if (!error.isEmpty()) return error;
    refresh(); //the signals find the file now
    if (QFileInfo(path).fileName().compare(missing.file, Qt::CaseInsensitive) != 0)
        showPollerNote(tr("DBC saved as %1, but this dashboard's signals name %2, so they stay \"not found\".")
                           .arg(QFileInfo(path).fileName(), missing.file));
    else
        showPollerNote(tr("%1 written and attached to bus %2.").arg(missing.file).arg(bus));
    return QString();
}

void DashboardWindow::updatePollHints()
{
    QHash<SignalRef, QString> reasons;
    QList<DashPollSet::Pid> pids;
    const PollerStatus status = pollerStatus();
    //only live, with a poller to ask: a loaded log or a bus that can't send gets no nagging
    if (pollerLink.hasPollSetLink() && !reviewing)
    {
        for (DashWidget *widget : allWidgets())
        {
            const DashWidgetConfig &cfg = widget->config();
            for (const SignalRef &ref : cfg.signalRefs)
            {
                DashPollSet::Pid pid;
                if (!DashPollSet::pidOf(ref, dbcHandler, &pid) || DashPollSet::isPolled(pid, status)) continue;
                if (!sender->busProblem(pid.bus).isEmpty()) continue;
                const SignalValue v = hub->value(ref);
                if (v.hasValue && !hub->isStale(ref, cfg.staleMs > 0 ? cfg.staleMs : 5000)) continue; //asked by something
                reasons.insert(ref, tr("%1 isn't in the OBD-II Poller's poll.").arg(DashPollSet::pidText(pid)));
                if (!pids.contains(pid)) pids.append(pid);
            }
        }
    }
    const QList<DashPollSet::MissingDbc> missing =
        pollerLink.makeDbc ? DashPollSet::missingDbcs(currentLayout(), dbcHandler) : QList<DashPollSet::MissingDbc>();
    if (int(pids.size()) == notPolledPids && reasons == hub->notPolledReasons() && missing == missingDbcs) return;
    missingDbcs = missing;
    notPolledPids = int(pids.size());
    hub->setNotPolled(reasons);
    for (DashWidget *w : allWidgets()) w->update();
    updatePollBar();
}

void DashboardWindow::releaseOrphan()
{
    if (orphanOwner.isEmpty()) return;
    const QString owner = orphanOwner;
    orphanOwner.clear();
    if (pollerLink.stopPolling) pollerLink.stopPolling(owner); //only if it's still that file's
}

void DashboardWindow::answerPollOffer(PollAnswer answer)
{
    if (!offerPending)
    {
        if (answer != PollAnswer::NotNow) return;
        hintDismissed = true; //the "not polled" line
        updatePollBar();
        return;
    }
    if (reviewing)
    {
        showPollerNote(tr("Polling isn't started in log review: click Live first."));
        return;
    }
    if (!pollerLink.hasPollSetLink())
    {
        showPollerNote(tr("There's no OBD-II Poller to ask."));
        return;
    }
    offerPending = false;
    const QString owner = pollOwnerPath();
    switch (answer)
    {
    case PollAnswer::Start:
        if (pollAlwaysCheck->isChecked() && offerFromFile()) setAlwaysStartPolling(true);
        orphanOwner.clear();
        showPollerNote(pollerLink.usePollSet(offeredSet, PollerLink::Use::Start, owner));
        break;
    case PollAnswer::Add:
        orphanOwner.clear(); //this file owns the poll now
        showPollerNote(pollerLink.usePollSet(offeredSet, PollerLink::Use::Add, owner));
        break;
    case PollAnswer::Replace:
        orphanOwner.clear();
        showPollerNote(pollerLink.usePollSet(offeredSet, PollerLink::Use::Replace, owner));
        break;
    case PollAnswer::LoadOnly:
        releaseOrphan();
        showPollerNote(pollerLink.usePollSet(offeredSet, PollerLink::Use::Load, owner));
        break;
    case PollAnswer::NotNow:
        releaseOrphan();
        break;
    }
    pollAlwaysCheck->setChecked(false);
    updatePollBar();
}

void DashboardWindow::stopPolling()
{
    if (!pollerLink.stopPolling) return;
    autoStartedPoll = false;
    const QString text = pollerLink.stopPolling(QString());
    if (!text.isEmpty()) showPollerNote(text);
    updatePollBar();
}

void DashboardWindow::updatePollBar()
{
    const QList<QWidget *> parts = {pollStartButton, pollAddButton, pollReplaceButton, pollLoadButton,
                                    pollNotNowButton, pollAlwaysCheck, pollStopButton, pollForgetButton, pollShowButton,
                                    pollThemButton, pollMakeDbcButton};
    auto show = [&](std::initializer_list<QWidget *> shown, const QString &text) {
        for (QWidget *w : parts) w->setVisible(std::find(shown.begin(), shown.end(), w) != shown.end());
        pollLabel->setText(text);
        pollBanner->show();
    };
    PollerStatus poller = pollerStatus();
    const QString owner = pollOwnerPath();

    if (offerPending && !reviewing && pollerLink.hasPollSetLink())
    {
        OBD2PollSet::PollSet set;
        const PollOffer offer = pollOffer(&set);
        const QString busProblem = sender->busProblem(set.bus);
        if (offer == PollOffer::None) offerPending = false;
        else if (offer == PollOffer::Covered)
        {
            offerPending = false;
            //a poll the previous file started does what this one needs: it's this file's now, and stops with it
            if (!orphanOwner.isEmpty())
            {
                orphanOwner.clear();
                pollerLink.usePollSet(offeredSet, PollerLink::Use::Add, owner);
            }
            showPollerNote(tr("Already polling what this dashboard needs."));
        }
        else if (offer == PollOffer::Start && offerFromFile() && alwaysStartsPolling() && busProblem.isEmpty()
                 && isVisible())
        {
            //the user's own choice for this file and this poll set, on this computer
            offerPending = false;
            autoStartedPoll = true;
            orphanOwner.clear();
            showPollerNote(pollerLink.usePollSet(offeredSet, PollerLink::Use::Start, owner));
        }
        else if (offer == PollOffer::Start)
        {
            QString text = offerFromFile()
                               ? tr("This dashboard polls %1 with the OBD-II Poller.").arg(set.describe())
                               : tr("This dashboard shows OBD-II PIDs that nothing is polling: %1.").arg(set.describe());
            if (!offerNotes.isEmpty()) text += " " + offerNotes.join(" ");
            if (!busProblem.isEmpty()) text += " " + tr("Can't start: %1").arg(busProblem);
            pollStartButton->setEnabled(busProblem.isEmpty());
            pollStartButton->setToolTip(busProblem.isEmpty() ? tr("Load this dashboard's poll set into the OBD-II "
                                                                  "Poller and start it")
                                                             : busProblem);
            if (filePath.isEmpty() || !offerFromFile()) show({pollStartButton, pollLoadButton, pollNotNowButton}, text);
            else show({pollStartButton, pollLoadButton, pollNotNowButton, pollAlwaysCheck}, text);
            return;
        }
        else if (offer == PollOffer::AddOrReplace)
        {
            show({pollAddButton, pollReplaceButton, pollNotNowButton},
                 tr("The OBD-II Poller is polling %1. This dashboard also needs %2.")
                     .arg(poller.pollSet().describe(), set.describe()));
            return;
        }
        else
        {
            show({pollReplaceButton, pollNotNowButton},
                 tr("The OBD-II Poller is polling %1. This dashboard polls %2: one poller, one bus, so it can "
                    "only replace it.").arg(poller.pollSet().describe(), set.describe()));
            return;
        }
    }

    poller = pollerStatus(); //starting it above may have changed it already
    if (poller.exists && poller.running)
    {
        const QString what = poller.pollSet().describe();
        const bool mine = !poller.startedBy.isEmpty() && poller.startedBy == owner;
        QList<QWidget *> shown = {pollStopButton};
        QString text;
        if (mine && autoStartedPoll && alwaysStartsPolling())
        {
            text = tr("Polling started (this file's choice): %1.").arg(what);
            shown << pollForgetButton;
        }
        else if (mine) text = tr("Polling for this dashboard: %1.").arg(what);
        else text = tr("The OBD-II Poller is polling %1.").arg(what);
        if (notPolledPids > 0)
        {
            text += " " + (notPolledPids == 1 ? tr("1 PID this dashboard shows isn't in it.")
                                              : tr("%1 PIDs this dashboard shows aren't in it.").arg(notPolledPids));
            shown << pollThemButton;
        }
        if (!missingDbcs.isEmpty())
        {
            text += " " + missingDbcText();
            shown << pollMakeDbcButton;
        }
        if (pollerLink.showPoller) shown << pollShowButton;
        for (QWidget *w : parts) w->setVisible(shown.contains(w));
        pollLabel->setText(text);
        pollBanner->show();
        return;
    }
    //a missing OBD DBC comes first: until it's loaded nothing decodes, polled or not. Making it sends nothing, so it's
    //offered in log review too (the log's answers decode once it's loaded).
    if (!missingDbcs.isEmpty() && !hintDismissed)
    {
        show({pollMakeDbcButton, pollNotNowButton}, missingDbcText());
        return;
    }
    if (notPolledPids > 0 && !hintDismissed && !reviewing)
    {
        show({pollThemButton, pollNotNowButton},
             notPolledPids == 1 ? tr("1 OBD-II PID on this dashboard isn't polled, so its value won't come.")
                                : tr("%1 OBD-II PIDs on this dashboard aren't polled, so their values won't come.")
                                      .arg(notPolledPids));
        return;
    }
    pollBanner->hide();
}

bool DashboardWindow::isPollBarShown() const
{
    return !pollBanner->isHidden();
}

QString DashboardWindow::pollBarText() const
{
    return isPollBarShown() ? pollLabel->text() : QString();
}

QStringList DashboardWindow::pollBarButtons() const
{
    QStringList list;
    if (!isPollBarShown()) return list;
    for (QPushButton *b : {pollStartButton, pollAddButton, pollReplaceButton, pollLoadButton, pollNotNowButton,
                           pollStopButton, pollForgetButton, pollThemButton, pollMakeDbcButton, pollShowButton})
        if (!b->isHidden()) list << b->text();
    return list;
}

void DashboardWindow::editPollSet()
{
    PollSetDialog dialog(layout.obd2, this);
    if (pollerLink.currentPollSet) dialog.setFromPoller(pollerLink.currentPollSet);
    dialog.setFromLayout([this](QStringList *leftOut) {
        const DashPollSet::Result result = DashPollSet::fromLayout(currentLayout(), dbcHandler);
        if (leftOut) *leftOut = result.leftOut;
        return result.set;
    });
    dialog.setAlwaysStart(alwaysStartsPolling(), !filePath.isEmpty());
    if (dialog.exec() != QDialog::Accepted) return;
    if (dialog.forgetAlwaysStart()) setAlwaysStartPolling(false);
    setPollSet(dialog.pollSet());
    if (dialog.action() == PollSetDialog::Action::None || layout.obd2.isEmpty()) return;
    offerPollSet();
    //while the poller runs, the bar asks (Add or Replace) instead of changing what runs
    OBD2PollSet::PollSet set;
    if (pollOffer(&set) != PollOffer::Start) return;
    answerPollOffer(dialog.action() == PollSetDialog::Action::Load ? PollAnswer::LoadOnly : PollAnswer::Start);
}

void DashboardWindow::editDtcSettings()
{
    DtcSettingsDialog dialog(dtcSettings(), this);
    dialog.setDashboardFile(filePath);
    dialog.setPollerStatus(hub->dtcTracker().poller());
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
    const QString previousOwner = pollOwnerPath();
    setDashLayout(DashLayout::blank());
    filePath.clear();
    openError.clear();
    setDirty(false);
    offerPollSetOnOpen(previousOwner); //no poll set: the previous file's poll stops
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
    //paused, or hidden and not keeping up: catch up from the frame list later instead of decoding every batch
    if (leavesFrames())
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
    if (leavesFrames() || reviewing || reloadPending) return; //updatedFrames() catches up from the list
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
    else reloadPending = true; //kept up while hidden: the same holds, when it shows
}

bool DashboardWindow::leavesFrames() const
{
    return paused || (!isVisible() && !(keepUpHidden && shownOnce));
}

void DashboardWindow::setKeepUpWhileHidden(bool on)
{
    if (keepUpAction->isChecked() != on) keepUpAction->setChecked(on);
    if (keepUpHidden == on) return;
    keepUpHidden = on;
    QSettings().setValue("Dashboard/KeepUpWhileHidden", on);
    //hidden right now: what came in while it wasn't keeping up is only in the list, so start from that when it shows
    if (!isVisible()) reloadPending = true;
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
    updatePollHints(); //none while reviewing
    updatePollBar(); //the offer waits while reviewing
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
    dialog.setCurrentPollSet(layout.obd2);
    if (dialog.exec() != QDialog::Accepted || !dialog.canApply()) return;
    if (dialog.replaceChosen() && !maybeSave()) return;
    addImportedLayout(dialog.result(), dialog.replaceChosen());
}

void DashboardWindow::addImportedLayout(const DashLayout &imported, bool replace)
{
    disarm(tr("a layout was pasted"));
    if (replace)
    {
        const QString previousOwner = pollOwnerPath();
        setDashLayout(imported);
        filePath.clear();
        openError.clear();
        setDirty(true);
        //as closing the replaced dashboard: its poll stops. Pasting never starts one (Options > OBD-II Polling...).
        if (pollerLink.stopPolling) pollerLink.stopPolling(previousOwner);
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
    //joined with the dashboard's when on its bus, else the dashboard's kept (the paste report says which); stored, not
    //started
    layout.obd2 = DashPollSet::joined(layout.obd2, imported.obd2);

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
    updatePollHints();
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
    updatePollHints(); //a value going stale, a widget added
    repaintWidgets(); //stale state changes with time alone
    updateStatus();
    if (isSignalsPanelVisible()) signalTree->populateIfChanged();
    updateCaptureLog(); //started or stopped from the main window's File menu, or by a trigger
    if (++connectionTicks >= 4) //about once a second: a connection made or removed in the Connection window
    {
        connectionTicks = 0;
        updateConnectionBar();
    }
}

// ---------- capture log, connections, locked ----------

void DashboardWindow::setCaptureLog(std::function<void()> toggle, std::function<QString()> file)
{
    captureLogToggle = std::move(toggle);
    captureLogFileNow = std::move(file);
    logAction->setVisible(bool(captureLogToggle));
    updateCaptureLog();
    updateConnectionBar(); //the bar shows the logging state too
}

void DashboardWindow::updateCaptureLog()
{
    const QString file = captureLogFileNow ? captureLogFileNow() : QString();
    if (file == captureLogFile && !captureLogLabel->text().isEmpty()) return;
    captureLogFile = file;
    logAction->setText(file.isEmpty() ? tr("Start Logging") : tr("Stop Logging"));
    //always there, so it's as plain that nothing is being logged as that something is
    captureLogLabel->setText(file.isEmpty() ? tr("Not logging")
                                            : tr("%1 Logging to %2").arg(QChar(0x25CF)).arg(QFileInfo(file).fileName()));
    captureLogLabel->setStyleSheet(file.isEmpty() ? QString() : QString("color: #c8372d; font-weight: bold;"));
    captureLogLabel->setToolTip(file.isEmpty() ? tr("Frames aren't being written to a log file. Start Logging "
                                                    "starts one") : file);
    captureLogLabel->setVisible(bool(captureLogToggle)); //no logging to show without the main window's
}

QString DashboardWindow::captureLogText() const
{
    return captureLogLabel->text();
}

void DashboardWindow::setConnectionLink(const ConnectionLink &link)
{
    connectionLink = link;
    updateConnectionBar();
}

void DashboardWindow::updateConnectionBar()
{
    if (!connectionLink.state)
    {
        //no connections to show: the bar is still there for the logging state, when there is logging
        connectionDot->setVisible(false);
        connectionLabel->clear();
        connectButton->setVisible(false);
        connectionSetUpButton->setVisible(false);
        connectionBar->setVisible(bool(captureLogToggle));
        return;
    }
    connectionDot->setVisible(true);
    connectButton->setVisible(true);
    const ConnectionState state = connectionLink.state();
    QString text;
    QString colour;
    if (state.open > 0)
    {
        text = state.text;
        colour = state.connected == state.open ? "#2e9d4e" : (state.connected > 0 ? "#d99a1c" : "#c8372d");
    }
    else
    {
        text = state.saved > 0 ? tr("Not connected. %n saved connection(s).", "", state.saved)
                               : tr("No connection is set up yet: Connections... sets one up, once.");
        colour = "#808080";
    }
    connectionLabel->setText(text);
    connectionDot->setStyleSheet(QString("color: %1;").arg(colour));
    connectButton->setText(state.open > 0 ? tr("Disconnect") : tr("Connect"));
    connectButton->setEnabled(state.open > 0 || state.saved > 0);
    //locked: setting up is for whoever prepares the computer, unless nothing is set up at all
    connectionSetUpButton->setVisible(!locked || (state.open == 0 && state.saved == 0));
    connectionBar->setVisible(true);
}

QString DashboardWindow::connectionBarText() const
{
    return connectionLabel->text();
}

void DashboardWindow::setLocked(bool on)
{
    locked = on;
    if (on) setEditMode(false);
    for (QAction *action : layoutActions) action->setVisible(!on);
    updateConnectionBar();
}

QString DashboardWindow::statusText() const
{
    QStringList parts;
    if (editing) parts << tr("Editing the layout: drag a widget to move it, drag its corner to resize it.");
    if (paused) parts << tr("Paused: values are frozen while capture carries on.");
    if (!armError.isEmpty()) parts << tr("Controls not armed: %1").arg(armError);
    if (!openError.isEmpty()) parts << openError;
    if (!dtcError.isEmpty()) parts << dtcError;
    if (!pollerNoteText.isEmpty()) parts << tr("OBD-II Poller: %1").arg(pollerNoteText);
    QString pollSetError;
    OBD2PollSet::PollSet pollSetRead;
    if (!layout.obd2.isEmpty() && !OBD2PollSet::PollSet::fromJson(layout.obd2, &pollSetRead, &pollSetError))
        parts << tr("The OBD-II poll set isn't used: %1").arg(pollSetError);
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
    updateConnectionBar();
    updatePollHints();
    updatePollBar(); //Start Polling waits for the poll set's bus to be able to send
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
    //closing (not minimising) stops a poll this dashboard started and nobody has changed in the poller since; it's
    //offered again when the window shows
    if (!event->spontaneous() && !isMinimized() && pollerLink.stopPolling)
    {
        releaseOrphan();
        if (!pollerLink.stopPolling(pollOwnerPath()).isEmpty()) setOffer(pollThemSet());
        autoStartedPoll = false;
    }
    QDialog::hideEvent(event);
}

void DashboardWindow::showEvent(QShowEvent *event)
{
    QDialog::showEvent(event);
    refreshTimer.start();
    animationClock.start();
    animationTimer.start();
    //kept up while hidden: the values are current, and reading a long capture again would freeze the window
    if (keepUpHidden && shownOnce && !reloadPending) repaintWidgets();
    else reloadValues();
    shownOnce = true;
    updatePollBar(); //an offer waiting, or this file's "always" choice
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
    if (event->key() == Qt::Key_Escape && locked) return; //locked: Esc mustn't close the technician's only window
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
    dialog.setDtcNote(dtcTriggerNote());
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
