#include "dashboardwindow.h"
#include "dashboardcanvas.h"
#include "dashwidget.h"
#include "dashwidgetdialog.h"
#include "signalhub.h"
#include "signalpickerdialog.h"
#include "dbc/dbchandler.h"
#include <QHideEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QKeyEvent>
#include <QLabel>
#include <QMessageBox>
#include <QScrollArea>
#include <QSettings>
#include <QMenu>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>

DashboardWindow::DashboardWindow(const QVector<CommFrame> *frames, DBCHandler *handler, int numBuses, QWidget *parent)
    : QDialog(parent), modelFrames(frames), dbcHandler(handler), numBuses(numBuses)
{
    setWindowFlags(Qt::Window);
    hub = new SignalHub(handler, this);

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
    addButton->setMenu(addMenu);
    toolbar->addWidget(addButton);
    toolbar->addSeparator();
    pauseAction = toolbar->addAction(tr("Pause"));
    pauseAction->setCheckable(true);
    pauseAction->setToolTip(tr("Freeze the values; capture carries on"));
    connect(pauseAction, &QAction::toggled, this, &DashboardWindow::setPaused);
    auto *spacer = new QWidget(toolbar);
    spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    toolbar->addWidget(spacer);
    toolbar->addAction(tr("Help"), this, [this]() { if (helpCallback) helpCallback(); });
    vbox->addWidget(toolbar);

    pageCanvas = new DashboardCanvas();
    scroll = new QScrollArea(this);
    scroll->setWidget(pageCanvas);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    vbox->addWidget(scroll, 1);

    statusLabel = new QLabel(this);
    statusLabel->setWordWrap(true);
    statusLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    vbox->addWidget(statusLabel);

    connect(hub, &SignalHub::valuesChanged, this, &DashboardWindow::repaintWidgets);
    connect(hub, &SignalHub::signalsResolved, this, [this]() { repaintWidgets(); updateStatus(); });
    connect(&refreshTimer, &QTimer::timeout, this, &DashboardWindow::refresh);
    refreshTimer.setInterval(RefreshMs);
    connect(&animationTimer, &QTimer::timeout, this, [this]() { stepAnimations(animationClock.restart()); });
    animationTimer.setInterval(AnimationMs);

    QSettings settings;
    QByteArray geometry = settings.value("Dashboard/Geometry").toByteArray();
    if (geometry.isEmpty() || !restoreGeometry(geometry)) resize(960, 640);

    layout = DashLayout::blank();
    QString last = settings.value("Dashboard/LastFile").toString();
    if (!last.isEmpty() && QFileInfo::exists(last))
    {
        QString error;
        if (!openFile(last, &error)) openError = tr("Couldn't reopen %1: %2").arg(QFileInfo(last).fileName(), error);
    }
    updateTitle();
    updateStatus();
}

DashboardWindow::~DashboardWindow()
{
    pageCanvas->clear(); //the widgets take their signals out of the hub before the hub goes
}

DashWidget *DashboardWindow::createWidget(const DashWidgetConfig &config)
{
    DashWidget *widget = DashWidget::create(config, hub, pageCanvas);
    connect(widget, &DashWidget::propertiesRequested, this, &DashboardWindow::editWidget);
    connect(widget, &DashWidget::duplicateRequested, this, &DashboardWindow::duplicateWidget);
    connect(widget, &DashWidget::deleteRequested, this, &DashboardWindow::removeWidget);
    return widget;
}

void DashboardWindow::stepAnimations(qint64 ms)
{
    for (DashWidget *w : pageCanvas->dashWidgets())
        if (w->advanceAnimation(ms)) w->update();
}

DashLayout DashboardWindow::currentLayout() const
{
    DashLayout out = layout;
    if (out.pages.isEmpty()) out.pages = DashLayout::blank().pages;
    out.pages[0].columns = pageCanvas->columns();
    out.pages[0].widgets = pageCanvas->configs();
    out.dbcFiles = out.usedDbcFiles();
    return out;
}

void DashboardWindow::setDashLayout(const DashLayout &newLayout)
{
    layout = newLayout;
    if (layout.pages.isEmpty()) layout.pages = DashLayout::blank().pages;
    pageCanvas->clear();
    const DashPage &page = layout.pages.first();
    pageCanvas->setColumns(page.columns);
    for (const DashWidgetConfig &cfg : page.widgets) pageCanvas->addDashWidget(createWidget(cfg));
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

DashWidget *DashboardWindow::addWidget(DashWidgetConfig config)
{
    QList<DashWidgetConfig> existing = pageCanvas->configs();
    QRect r = DashGrid::clampToColumns(config.rect(), pageCanvas->columns());
    if (DashGrid::overlapsAny(existing, r))
    {
        QPoint spot = DashGrid::findFreeSpot(existing, r.width(), r.height(), pageCanvas->columns());
        r.moveTopLeft(spot);
    }
    config.setRect(r);
    DashWidget *widget = createWidget(config);
    pageCanvas->addDashWidget(widget);
    setDirty(true);
    reloadValues(); //a new signal gets its value from the frames already captured or loaded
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
    cfg.signalRefs.append(ref);
    QPoint spot = DashGrid::findFreeSpot(pageCanvas->configs(), cfg.w, cfg.h, pageCanvas->columns());
    cfg.x = spot.x();
    cfg.y = spot.y();
    return addWidget(cfg);
}

void DashboardWindow::removeWidget(DashWidget *widget)
{
    pageCanvas->removeDashWidget(widget);
    setDirty(true);
    updateStatus();
}

void DashboardWindow::addOfType(const QString &type)
{
    SignalPickerDialog picker(dbcHandler, this);
    picker.setWindowTitle(tr("Choose a Signal for the %1").arg(DashWidget::typeName(type)));
    if (picker.exec() != QDialog::Accepted) return;
    SignalRef ref = picker.selected();
    if (ref.isValid()) addWidgetForSignal(type, ref);
}

DashWidget *DashboardWindow::duplicateWidget(DashWidget *widget)
{
    if (!pageCanvas->dashWidgets().contains(widget)) return nullptr;
    return addWidget(widget->config()); //it overlaps the original, so it goes into the first free space
}

void DashboardWindow::editWidget(DashWidget *widget)
{
    if (!pageCanvas->dashWidgets().contains(widget)) return;
    DashWidgetDialog dialog(widget->config(), dbcHandler, hub, numBuses, pageCanvas->columns(), this);
    QList<QRect> others;
    for (DashWidget *w : pageCanvas->dashWidgets())
        if (w != widget) others.append(w->config().rect());
    dialog.setOccupied(others);
    if (dialog.exec() != QDialog::Accepted) return;
    if (!pageCanvas->dashWidgets().contains(widget)) return;

    applyConfig(widget, dialog.config());
}

DashWidget *DashboardWindow::applyConfig(DashWidget *widget, const DashWidgetConfig &changed)
{
    if (!pageCanvas->dashWidgets().contains(widget)) return nullptr;
    bool signalsChanged = changed.signalRefs != widget->config().signalRefs;
    if (changed.type != widget->config().type)
    {
        //another kind of widget: a new one in its place
        DashWidget *replacement = createWidget(changed);
        pageCanvas->replaceDashWidget(widget, replacement);
        widget = replacement;
    }
    else widget->setConfig(changed);
    pageCanvas->relayout();
    setDirty(true);
    if (signalsChanged) reloadValues();
    updateStatus();
    return widget;
}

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

void DashboardWindow::setPaused(bool pause)
{
    if (paused == pause) return;
    paused = pause;
    if (pauseAction->isChecked() != pause) pauseAction->setChecked(pause);
    if (!paused) reloadValues(); //catch up with what came in meanwhile
    updateStatus();
}

void DashboardWindow::reloadValues()
{
    reloadPending = false;
    if (modelFrames) hub->reloadFromFrames(*modelFrames);
    else hub->clearValues();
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
    if (reloadPending) reloadValues();
    else hub->framesUpdated(*modelFrames, numFrames);
}

void DashboardWindow::repaintWidgets()
{
    for (DashWidget *w : pageCanvas->dashWidgets()) w->update();
}

void DashboardWindow::refresh()
{
    hub->resolve(); //a DBC loaded, removed or edited since the last batch
    repaintWidgets(); //stale state changes with time alone
    updateStatus();
}

QString DashboardWindow::statusText() const
{
    QStringList parts;
    if (paused) parts << tr("Paused: values are frozen while capture carries on.");
    if (!openError.isEmpty()) parts << openError;

    QStringList notLoaded;
    for (const QString &file : currentLayout().usedDbcFiles())
    {
        if (!dbcHandler || !dbcHandler->getFileByName(file)) notLoaded << file;
    }
    if (!notLoaded.isEmpty())
        parts << tr("Not loaded: %1. Load it in File > DBC File Manager.").arg(notLoaded.join(", "));

    QStringList missing;
    for (const SignalRef &ref : hub->missingSignals())
    {
        bool fileLoaded = dbcHandler && dbcHandler->getFileByName(ref.file);
        if (fileLoaded) missing << ref.signal;
    }
    if (!missing.isEmpty())
    {
        missing.sort();
        parts << tr("Not in the loaded DBC files: %1.").arg(missing.join(", "));
    }
    return parts.join("  ");
}

void DashboardWindow::updateStatus()
{
    QString text = statusText();
    statusLabel->setText(text);
    statusLabel->setVisible(!text.isEmpty());
}

void DashboardWindow::hideEvent(QHideEvent *event)
{
    //closing (or Esc) only hides the window, so nothing is lost; MainWindow asks about unsaved changes on exit
    QSettings().setValue("Dashboard/Geometry", saveGeometry());
    refreshTimer.stop();
    animationTimer.stop();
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
    QDialog::keyPressEvent(event);
}
