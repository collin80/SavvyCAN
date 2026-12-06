#ifndef DASHBOARDWINDOW_H
#define DASHBOARDWINDOW_H

#include <QDialog>
#include <QElapsedTimer>
#include <QHash>
#include <QTimer>
#include <QVector>
#include <functional>
#include "can_structs.h"
#include "dashlayout.h"
#include "signalhub.h" //TriggerHit
#include "dtctracker.h"
#include "dashsender.h"

class QAction;
class QLabel;
class QSplitter;
class QTabWidget;
class DashboardCanvas;
class DashWidget;
class SignalHub;
class SignalTree;
class ControlWidget;

//The Dashboard menu's window: DBC signals as values, gauges, bars, lamps, graphs, statistics and tables laid out on
//pages, saved to and opened from .sdash files. Knows nothing about MainWindow: frames come in through
//updatedFrames() (and receivedFrames() for fast updates), the time cursor through gotCenterTimeID(), and help
//through a callback.
class DashboardWindow : public QDialog
{
    Q_OBJECT
public:
    DashboardWindow(const QVector<CommFrame> *frames, DBCHandler *handler, int numBuses, QWidget *parent = nullptr);
    ~DashboardWindow() override;

    void setHelpCallback(std::function<void()> callback) { helpCallback = std::move(callback); }

    bool openFile(const QString &path, QString *error);
    bool saveFile(const QString &path, QString *error);
    DashLayout currentLayout() const; //what saving would write
    void setDashLayout(const DashLayout &layout);

    //widgets on the current page
    DashWidget *addWidget(DashWidgetConfig config); //placed in the first free space when it overlaps
    DashWidget *addValueForSignal(const SignalRef &ref);
    DashWidget *addWidgetForSignal(const QString &type, const SignalRef &ref); //default size, first free space
    DashWidget *addWidgetForMessage(const QString &type, const MessageRef &ref); //raw message, message rate
    DashWidget *addCellGrid(const QString &pattern); //every signal matching; null when none do
    DashWidget *addXYPlot(const SignalRef &x, const SignalRef &y);
    QList<MessageRef> seenMessages() const; //each ID and bus in the frame list, for the message picker
    //widgets on any page
    DashWidget *duplicateWidget(DashWidget *widget);
    //what OK in Properties does; a new type replaces the widget, and the one now in its place is returned
    DashWidget *applyConfig(DashWidget *widget, const DashWidgetConfig &config);
    void removeWidget(DashWidget *widget);
    void stepAnimations(qint64 ms); //what the animation timer does, about 30 times a second

    //pages
    int pageCount() const;
    int currentPage() const;
    void setCurrentPage(int index);
    DashboardCanvas *canvas() const; //the current page
    DashboardCanvas *canvasAt(int index) const;
    DashboardCanvas *addPage(const QString &name = QString()); //at the end, made current
    bool removePage(int index); //not the last one
    void renamePage(int index, const QString &name);
    void movePage(int from, int to);

    //what dropping signals from the Signals panel does: onto a graph or table, add them to it; elsewhere, a value each
    void dropSignals(DashboardCanvas *page, const QList<SignalRef> &refs, const QPoint &cell);
    void dropSignalsOn(DashWidget *widget, const QList<SignalRef> &refs);

    //derived signals: what OK in the Derived Signals dialog does. Widgets showing a renamed one follow it.
    void setDerivedSignals(const QList<DerivedSignal> &list, const QHash<QString, QString> &renames = {});
    QList<DerivedSignal> derivedSignals() const { return layout.derived; }

    //DTC lists: which reply IDs they read and the descriptions file (Options > DTC Settings)
    void setDtcSettings(const DtcSettings &settings);
    DtcSettings dtcSettings() const;
    DashWidget *addDtcList(); //what Add > DTC List does: no signal to pick
    DashWidget *addEventLog();
    DashWidget *addWidgetOfType(const QString &type); //default size, first free space, no signal

    //layouts written outside SavvyCAN (an AI chat): the signal list to give it, and adding what comes back, already
    //checked by DashLayoutImport, as new pages or in place of the dashboard. Controls in it arrive disarmed.
    QString signalListText() const;
    void addImportedLayout(const DashLayout &imported, bool replace);

    //triggers (Triggers... in the toolbar): what the dashboard does when a condition becomes true or a DTC appears
    void setTriggers(const QList<DashTrigger> &list);
    QList<DashTrigger> triggers() const { return layout.triggers; }
    //every time a trigger would have acted in the frames loaded now (frame times, µs), for Find in Log
    QList<qint64> findInLog(const DashTrigger &trigger) const;
    //what a trigger's log marker and continuous log actions call (MainWindow sets them)
    void setMarkerCallback(std::function<void(qint64 timeUs, const QString &text)> callback) { markerCallback = std::move(callback); }
    void setLoggingCallback(std::function<bool(bool start, const QString &path)> callback) { loggingCallback = std::move(callback); }
    //a DTC list's "Clear Codes in ECU...": opens the OBD-II Poller's clear dialog (the dashboard never sends)
    void setClearCodesCallback(std::function<void(int bus, quint32 ecu, bool uds)> callback) { clearCodesCallback = std::move(callback); }
    //controls that send frames (button, toggle): MainWindow gives the function that sends and the check of whether a
    //bus can send (connected, not listen-only). Nothing is sent while the controls are disarmed.
    void setSendCallback(DashSender::SendFunction callback) { sender->setSendFunction(std::move(callback)); }
    void setBusCheck(DashSender::BusCheck check) { sender->setBusCheck(std::move(check)); }
    void setConfirmCallback(DashSender::ConfirmFunction callback) { sender->setConfirmFunction(std::move(callback)); }
    DashSender *controlSender() const { return sender; }
    QList<ControlWidget *> controls() const; //on every page
    //Arm Controls: refused (false, armProblem() says why) in edit mode, log review, paused, with no controls, or
    //with nothing to send through. Disarming lets go of held buttons first.
    bool setControlsArmed(bool on, const QString &reason = QString());
    bool controlsArmed() const { return sender->isArmed(); }
    QString armProblem() const { return armError; }
    QString armedText() const; //the bar shown while armed: the buses frames go out on
    int alertCount() const { return openAlerts.size(); } //alerts shown and not acknowledged
    QString alertText() const; //the banner's text

    //log review: the values at a moment in the frame list, until new frames come in or Live is clicked
    void reviewAt(double seconds);
    void endReview();
    bool isReviewing() const { return reviewing; }
    double reviewTime() const { return reviewSeconds; }
    //follow the time cursor of the frame list and graph windows (gotCenterTimeID); on by default
    void setFollowCursor(bool on);
    bool isFollowingCursor() const { return followCursor; }

    //fast updates: decode frames as the connections hand them over (receivedFrames), about 50 times a second,
    //instead of with the frame list's 4 updates a second. Off by default.
    void setFastUpdates(bool on);
    bool isFastUpdates() const { return fastUpdates; }

    void setEditMode(bool on);
    bool isEditMode() const { return editing; }
    void setSignalsPanelVisible(bool on);
    bool isSignalsPanelVisible() const;
    SignalTree *signalsPanel() const { return signalTree; }
    void toggleFullScreen();

    bool isDirty() const { return dirty; }
    bool isPaused() const { return paused; }
    void setPaused(bool pause);
    QString fileName() const { return filePath; }
    QString statusText() const;
    QString reviewText() const; //the banner shown while reviewing

    SignalHub *signalHub() const { return hub; }

    static constexpr int RefreshMs = 500;  //stale state, graphs and DBC changes
    static constexpr int AnimationMs = 33; //gauge needles and bars easing to new values

public slots:
    //the toolbar's New, Open and Derived (also in MainWindow's Dashboard menu)
    void newDashboard();
    void openDashboard();
    void editDerivedSignals();
    void editTriggers();
    void acknowledgeAlerts();
    void editDtcSettings();
    void copySignalList(); //Options > Copy Signal List for AI (also in MainWindow's Dashboard menu)
    void pasteLayout();    //Options > Paste Layout...
    void updatedFrames(int numFrames); //MainWindow::framesUpdated
    //CANConManager::framesReceived, for fast updates. offsetUs: what the frame list takes off each timestamp.
    void receivedFrames(const QVector<CommFrame> &frames, qint64 offsetUs = 0);
    //another window's time cursor: the frame list's double-click, a graph window's click (seconds of frame time)
    void gotCenterTimeID(uint32_t id, double seconds);
    //CANConManager::connectionStatusUpdated: a control's bus that can no longer send disarms the controls
    void connectionsChanged();

signals:
    //a click on one of the dashboard's graphs, for the frame list and other windows to follow
    void sendCenterTimeID(uint32_t id, double seconds);

protected:
    void hideEvent(QHideEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void showEvent(QShowEvent *event) override;

private slots:
    bool saveDashboard();
    bool saveDashboardAs();
    void addOfType(const QString &type);
    void editWidget(DashWidget *widget);
    void refresh();
    void updateStatus();
    void pageMenu(const QPoint &pos);
    void askRenamePage(int index);
    void askRemovePage(int index);

private:
    DashWidget *createWidget(const DashWidgetConfig &config, DashboardCanvas *page);
    DashboardCanvas *createPage(const DashPage &page, int index = -1);
    DashboardCanvas *canvasOf(DashWidget *widget) const;
    QList<DashWidget *> allWidgets() const;
    bool maybeSave();
    void setDirty(bool isDirty);
    void updateTitle();
    void reloadValues();
    void repaintWidgets();
    void valuesChanged();
    void updateReviewBanner();
    void applyDtcSettings(const DtcSettings &settings); //to the tracker, loading the descriptions
    void triggerFired(const TriggerHit &hit);
    void updateAlertBanner();
    void writeSnapshot(const QString &path, const TriggerHit &hit);
    void disarm(const QString &reason);
    void controlsArmedChanged(bool armed);

    const QVector<CommFrame> *modelFrames;
    DBCHandler *dbcHandler;
    int numBuses;
    SignalHub *hub;
    DashSender *sender;
    QString armError; //why the last Arm Controls was refused
    DashLayout layout; //file-level settings this version doesn't know are kept here and written back
    QString filePath;
    bool dirty = false;
    bool paused = false;
    bool editing = false;
    bool reloadPending = false;
    bool reviewing = false;
    double reviewSeconds = 0.0;
    bool followCursor = true;
    bool fastUpdates = false;
    bool repaintPending = false; //fast updates: values changed, repainted with the next animation step
    QString openError;
    QString dtcError; //the descriptions file couldn't be read
    QList<TriggerHit> openAlerts;
    std::function<void(qint64, const QString &)> markerCallback;
    std::function<bool(bool, const QString &)> loggingCallback;
    std::function<void(int, quint32, bool)> clearCodesCallback;

    QSplitter *splitter;
    QWidget *signalPanel;
    SignalTree *signalTree;
    QTabWidget *tabs;
    QLabel *statusLabel;
    QWidget *reviewBanner;
    QLabel *reviewLabel;
    QWidget *alertBanner;
    QLabel *alertLabel;
    QAction *pauseAction;
    QAction *armAction;
    QWidget *armedBanner;
    QLabel *armedLabel;
    QAction *editAction;
    QAction *signalsAction;
    QAction *fullScreenAction;
    QAction *followAction;
    QAction *fastAction;
    QTimer refreshTimer;
    QTimer animationTimer;
    QElapsedTimer animationClock;
    std::function<void()> helpCallback;
};

#endif // DASHBOARDWINDOW_H
