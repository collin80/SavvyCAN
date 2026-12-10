#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include "config.h"
#include <QMainWindow>
#include <QSerialPort>
#include <QSerialPortInfo>
#include "canframemodel.h"
#include "can_structs.h"
#include "framefileio.h"
#include "dbc/dbchandler.h"
#include "github/githubcache.h"
#include "bus_protocols/isotp_handler.h"
#include "framesenderobject.h"
#include "highlightitemdelegate.h"
#include "highlightoverviewbar.h"
#include "candataitemdelegate.h"
#include "re/graphingwindow.h"
#include "re/frameinfowindow.h"
#include "frameplaybackwindow.h"
#include "bisectwindow.h"
#include "re/flowviewwindow.h"
#include "framesenderwindow.h"
#include "re/filecomparatorwindow.h"
#include "dbc/dbcmaineditor.h"
#include "mainsettingsdialog.h"
#include "re/discretestatewindow.h"
#include "scriptingwindow.h"
#include "re/rangestatewindow.h"
#include "dbc/dbcloadsavewindow.h"
#include "re/fuzzingwindow.h"
#include "re/udsscanwindow.h"
#include "re/obd2window.h"
#include "dashboard/dashboardwindow.h"
#include "re/sniffer/snifferwindow.h"
#include "re/isotp_interpreterwindow.h"
#include "motorcontrollerconfigwindow.h"
#include "signalviewerwindow.h"
#include "re/temporalgraphwindow.h"
#include "re/dbccomparatorwindow.h"
#include "re/udsfirmwareuploaderwindow.h"
#include "canbridgewindow.h"
#include "re/searchwindow.h"
#include "re/flexrayschedulewindow.h"
#include "croplogdialog.h"

class McpServer;
class McpFrameTap;
class McpFileSandbox;
class McpActivityWindow;
class McpTransmitter;
#include "mcp/mcphost.h"
#include "lognotes.h"
#include "markerpresets.h"
#include <QShortcut>

class CANConnection;
class LogNotesPanel;
class ConnectionWindow;
class ISOTP_InterpreterWindow;
class ScriptingWindow;

enum SIMP_COL
{
    SC_COL_EN = 0,
    SC_COL_BUS = 1,
    SC_COL_ID = 2,
    SC_COL_EXT = 3,
    SC_COL_REM = 4,
    SC_COL_DATA = 5,
    SC_COL_INTERVAL = 6,
    SC_COL_COUNT = 7,
};

namespace Ui {
class MainWindow;
}

class MainWindow : public QMainWindow, public McpHost
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = 0);
    static QString loadedFileName;
    static MainWindow *getReference();
    CommFrameModel * getCommFrameModel();
    ~MainWindow();

    void handleDroppedFile(const QString &filename);

    //Used by the FlexRay schedule view (P3 interaction) to drive the existing main-window plumbing.
    void filterMainListToID(int ID);         //show only this frame/slot ID in the main frame list
    void graphFlexRaySlot(int ID, int bus);  //open a graph of this slot's payload (raw byte 0)

private slots:
    void handleLoadFile();
    void handleLoadFromGitHub();
    void handleSaveToGitHub();
    void showGitHubAccount();
    void handleSaveFile();
    void handleSaveFilteredFile();
    void editLogNotes();
    void addLogMarker();
    void addPresetMarker(int index);
    void addNextPresetMarker();
    void undoLastMarker();
    void showMarkerPresets();
    void goToLogTime(qint64 timeUs);
    void askCaptureNotes();
    void handleSaveFilters();
    void handleLoadFilters();
    void handleContinousLogging();
    void handleContinousLoggingFiltered();
    void showGraphingWindow();
    void showFrameDataAnalysis();
    void clearFrames();
    void expandAllRows();
    void collapseAllRows();
    void showPlaybackWindow();
    void showFlowViewWindow();
    void showFrameSenderWindow();
    void showSingleMultiWindow();
    void showRangeWindow();
    void showFuzzyScopeWindow();
    void showComparisonWindow();
    void showSettingsDialog();
    void showUDSFirmwareUploaderWindow();
    void showConnectionSettingsWindow();
    void showScriptingWindow();
    void showDBCFileWindow();
    void showFuzzingWindow();
    void showMCConfigWindow();
    void showUDSScanWindow();
    void showObd2Window();
    void showISOInterpreterWindow();
    void showSnifferWindow();
    void showBisectWindow();
    void showSignalViewer();
    void showDashboard();
    void showTemporalGraphWindow();
    void showDBCComparisonWindow();
    void showCANBridgeWindow();
    void showSearchWindow();
    void showFlexRayScheduleWindow();
    void jumpToSearchFrame(int frameIndex);
    void exitApp();
    void handleSaveDecoded();
    void handleSaveDecodedCsv();
    void connectionStatusUpdated(int conns);
    void gridClicked(QModelIndex);
    void gridDoubleClicked(QModelIndex);
    void gridContextMenuRequest(QPoint pos);
    void copyFromTable();
    void setupAddToNewGraph();
    void setupSendToLatestGraphWindow();
    void interpretAutoScroll(bool);
    void interpretToggled(bool);
    void overwriteToggled(bool);
    void changingOnlyToggled(bool);
    void presistentFiltersToggled(bool state);
    void logReceivedFrame(CANConnection*, QVector<CommFrame>);
    void tickGUIUpdate();
    void toggleCapture();
    void normalizeTiming();
    void handleCropLog();
    void updateFilterList();
    void filterListItemChanged(QListWidgetItem *item);
    void busFilterListItemChanged(QListWidgetItem *item);
    void dirFilterListItemChanged(QListWidgetItem *item);
    void lengthFilterListItemChanged(QListWidgetItem *item);
    void filterSetAll();
    void filterClearAll();
    void headerClicked (int logicalIndex);
    void DBCSettingsUpdated();
    void onSenderCellChanged(int, int);
    void onSearchFilterChanged(const QString &text);
    void clearAllHighlights();

public slots:
    void gotFrames(int);
    void updateSettings();
    void readUpdateableSettings();
    void gotCenterTimeID(uint32_t ID, double timestamp);
    void updateConnectionSettings(QString connectionType, QString port, int speed0, int speed1);

signals:
    void sendCommFrame(const CommFrame *, int);
    void suspendCapturing(bool);

    //-1 = frames cleared, -2 = a new file has been loaded (so all frames are different), otherwise # of new frames
    void framesUpdated(int numFrames); //something has updated the frame list (send at gui update frequency)
    void frameUpdateRapid(int numFrames);
    void settingsUpdated();
    void sendCenterTimeID(uint32_t ID, double timestamp);

private:
    Ui::MainWindow *ui;
    QAction *copyAct;
    static MainWindow *selfRef;

    //canbus related data
    CommFrameModel *model;
    DBCHandler *dbcHandler;
    QByteArray inputBuffer;
    QTimer updateTimer;
    QElapsedTimer *elapsedTime;
    FrameSenderObject *frameSender;
    int framesPerSec;
    int rxFrames;
    bool inhibitFilterUpdate;
    bool useHex;
    bool useColorsByCanId;
    bool useHexAndDec;
    bool allowCapture;
    bool ignoreDBCColors;
    bool CSVAbsTime;
    bool bDirty; //have frames been added or subtracted since the last save/load?
    int savedFrameCount; //frames the main window held at the last save/load; -1 if cleared or edited since
    bool useFiltered; //should sub-windows use the unfiltered or filtered frames list?
    bool inhibitSenderChanged;

    bool continuousLogging;
    bool continuousLoggingUseFilter;
    int continuousLogFlushCounter;
    qint64 continuousFrameCount; //what the continuous log has, for its notes
    qint64 continuousFirstUs;
    qint64 continuousLastUs;
    int connectedBusCount; //to notice the first bus connecting

    //Log notes (see lognotes.h): those of the loaded or last saved log, or typed for a capture not saved yet
    LogNotes logNotes;
    QString logNotesFile;   //the log file they're saved back to by File > Log Notes...; empty if none (or GitHub's)
    QString logNotesSource; //the log they're from, as shown; empty if they aren't from a log file
    LogNotesPanel *logNotesPanel;
    //marker presets (markerpresets.h): their keys, and the markers added since the log was loaded, for Undo
    MarkerPresets markerPresets;
    QList<QShortcut *> presetShortcuts;
    QAction *actNextPreset;
    QAction *actUndoMarker;
    struct AddedMarker
    {
        LogMarker marker;
        bool byNextKey;
    };
    QVector<AddedMarker> addedMarkers;

    //References to other windows we can display

    //Graph window is allowed to instantiate more than once. All the rest are not (yet).
    GraphingWindow *lastGraphingWindow;
    QList<GraphingWindow *> graphWindows;

    FrameInfoWindow *frameInfoWindow;
    FramePlaybackWindow *playbackWindow;
    FlowViewWindow *flowViewWindow;
    FrameSenderWindow *frameSenderWindow;
    DBCMainEditor *dbcMainEditor;
    FileComparatorWindow *comparatorWindow;
    MainSettingsDialog *settingsDialog;
    DiscreteStateWindow *discreteStateWindow;
    UDSFirmwareUploaderWindow *udsFirmwareUploaderWindow;
    ConnectionWindow *connectionWindow;
    ScriptingWindow *scriptingWindow;
    RangeStateWindow *rangeWindow;
    DBCLoadSaveWindow *dbcFileWindow;
    FuzzingWindow *fuzzingWindow;
    UDSScanWindow *udsScanWindow;
    Obd2Window *obd2Window;
    ISOTP_InterpreterWindow *isoWindow;
    SnifferWindow* snifferWindow;
    MotorControllerConfigWindow *motorctrlConfigWindow;
    BisectWindow* bisectWindow;
    SignalViewerWindow *signalViewerWindow;
    DashboardWindow *dashboardWindow;
    TemporalGraphWindow *temporalGraphWindow;
    DBCComparatorWindow *dbcComparatorWindow;
    CANBridgeWindow *canBridgeWindow;
    SearchWindow *searchWindow;
    FlexRayScheduleWindow *flexRayScheduleWindow;

    //various private storage
    QLabel lbStatusConnected;
    QLabel lbStatusFilename;
    QLabel lbStatusDatabase;
    QLabel lbHelp;
    QLabel lbMcpStatus;
    McpServer *mcpServer = nullptr;  //AI agent access (Model Context Protocol)
    McpFrameTap *mcpTap = nullptr;
    McpFileSandbox *mcpFiles = nullptr;
    McpActivityWindow *mcpActivity = nullptr;
    McpTransmitter *mcpTransmit = nullptr;
    bool mcpTransmitNoAsk = false;  //the user chose "Send, and Stop Asking"
    bool mcpStartFailed = false;
    void updateMcpStatus();
    QString mcpRunningToken;
    void applyMcpSettings();
    void showMcpActivity();
    void turnOffMcp();

    //McpHost: what AI agents' control tools may do here
    bool mcpCaptureRunning() const override;
    void mcpSetCapture(bool running) override;
    void mcpClearFrames() override;
    void mcpSetInterpret(bool on) override;
    void mcpFiltersChanged() override;
    bool mcpAddMarker(qint64 timeUs, const QString &text, QString *error) override;
    bool mcpNewestFrameTime(qint64 *timeUs) const override;
    const LogNotes &mcpLogNotes() const override;
    QString mcpLoadedFileName() const override;
    bool mcpUnsavedFrames() const override;
    int mcpSavedFrameCount() const override;
    bool mcpLoadLog(const QString &path, int formatIndex, QString *error) override;
    bool mcpSaveLog(const QString &path, int formatIndex, bool filtered, QString *savedPath,
                    int *frameCount, QString *error) override;
    DBCFile *mcpLoadDbc(const QString &path, int formatIndex, int bus, QString *error) override;
    std::function<void()> mcpConfirmTransmit(const QString &what, std::function<void(bool)> answer) override;
    int normalRowHeight;
    bool isConnected;
    QPoint contextMenuPosition;
    bool rowExpansionActive = false;
    HighlightItemDelegate *m_highlightDelegate = nullptr;
    HighlightOverviewBar *m_overviewBar = nullptr;

    //private methods
    QString getSignalNameFromPosition(QPoint pos);
    uint32_t getMessageIDFromPosition(QPoint pos);
    void copySelection();
    void handleSaveDecodedMethod(bool csv);
    void addFrameToDisplay(CommFrame &, bool);
    void updateFileStatus();
    void markFramesSaved();
    bool loadLogFile(const QString &filename, int fileType, const QString &displayName, bool reportFailure,
                     bool notesWritable = true);
    GitHubOrigin gitHubLogOrigin; //where the log shown came from or went to on GitHub, if it did
    void saveLog(const QVector<CommFrame> *frames, bool filtered);
    LogNotes notesForSaving(const QVector<CommFrame> *frames, bool filtered) const;
    void loadNotesOfLog(const QString &filename, const QString &displayName, bool writable);
    void updateLogNotesPanel();
    bool anyBusConnected() const;
    void finishContinuousLogNotes(bool ask = true);
    bool markerTime(qint64 &timeUs) const;
    void addMarkerAt(qint64 timeUs, const QString &text, bool byNextKey);
    //dashboard triggers: start continuous logging to a file named in advance (a number added if it exists),
    //or stop it without asking for notes. Neither does anything when logging is already so.
    bool startContinuousLogging(const QString &path);
public:
    //started with --dashboard: opens that dashboard file. technician: the dashboard is locked and is the only
    //window, and closing it ends the program. Returns false with the reason when the file can't be opened.
    bool launchDashboard(const QString &path, bool technician, bool fullScreen, QString *error);
private:
    bool technicianMode = false;
    void stopContinuousLogging();
    void saveMarkersBack();
    void applyMarkerPresets();
    void reloadMarkerPresets();
    void closeEvent(QCloseEvent *event);
    void killEmAll();
    void killWindow(QDialog *win);
    //Show a child window and bring it to the front (raise + activate, un-minimising if needed), so re-picking
    //an already-open window from a menu actually surfaces it instead of looking like a no-op.
    void raiseChildWindow(QWidget *win);
    bool attachObd2Dbc(const QString &path, int bus, const QList<quint32> &ecus, QString *error);
    void obd2LinkChanged(); //passes the OBD-II Poller's link state to the dashboard
    void obd2WindowCreate(); //makes the OBD-II Poller window (not shown) if it isn't there yet
    bool graphObd2Signals(int bus, const QList<Obd2Window::GraphSignal> &sigs, QString *error);
    void readSettings();
    void writeSettings();
    bool eventFilter(QObject *obj, QEvent *event);
    void manageRowExpansion();
    void disableAutoRowExpansion();
    void createSenderRow();
    void processSenderCellChange(int line, int col);
};

#endif // MAINWINDOW_H
