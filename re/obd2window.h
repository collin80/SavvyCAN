#ifndef OBD2WINDOW_H
#define OBD2WINDOW_H

#include <QDialog>
#include <QHash>
#include <QJsonObject>
#include <QPointer>
#include <functional>

#include "bus_protocols/obd2_poller.h"
#include "bus_protocols/dtc_decode.h"
#include "dashboard/pollerlink.h"
#include <QDateTime>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QTableWidget;
class QTabWidget;
class Obd2ClearDialog;

/*
 * Send Frames > OBD-II Poller: discovers the ECUs on a bus, polls the PIDs ticked in the table and shows their
 * values. Its DTCs tab reads the ECUs' stored, pending and permanent trouble codes (Mode 03, 07, 0A), once or
 * every few seconds while polling. Clear Codes... erases them in one ECU (Mode 04, or UDS 14), only after the user
 * picks the ECU and confirms in Obd2ClearDialog. The requests and replies go into the capture like any other
 * traffic, so the log holds them next to the other buses.
 *
 * The window drives an Obd2Poller it's given (and takes ownership of). What it needs from the rest of SavvyCAN
 * comes in through setters, so the unit tests can build it without a MainWindow.
 *
 * The window only talks to the poller through call() and the poller's signals, keeping a copy of its state, so
 * runPollerInThread() can move the poller to a thread of its own (SavvyCAN does; the tests mostly don't, and then
 * every call is direct).
 *
 * A dashboard follows what the window does through linkState() and linkStateChanged() (MainWindow passes it on), so
 * its DTC list reads the UDS ECUs listed here without them being typed twice. The dashboard never sends: anything it
 * asks for goes through this window and the poller's allowlist.
 */
class Obd2Window : public QDialog
{
    Q_OBJECT

public:
    enum Column
    {
        COL_POLL,
        COL_ECU,
        COL_PID,
        COL_NAME,
        COL_VALUE,
        COL_INTERVAL,
        COL_UPDATES,
        COL_TIMEOUTS,
        COL_COUNT
    };

    Obd2Window(Obd2Poller *poller, int numBuses, QWidget *parent = nullptr);
    ~Obd2Window();

    //Moves the poller (and the objects it owns, such as its ISO-TP handler) to a worker thread
    void runPollerInThread();
    bool pollerInThread() const { return workerThread != nullptr; }
    const Obd2Poller::State &pollerState() const { return state; }

    //(ECU reply ID, DBC signal name) of one value to graph
    using GraphSignal = QPair<quint32, QString>;
    //Loads the DBC file just written and attaches it to the bus; false (with a reason) if it can't
    using DbcLoader = std::function<bool(const QString &path, int bus, const QList<quint32> &ecus, QString *error)>;
    //Opens a graph window with these signals of the OBD DBC on that bus; false (with a reason) if it can't
    using GraphOpener = std::function<bool(int bus, const QList<GraphSignal> &sigs, QString *error)>;

    void setListenOnlyCheck(std::function<bool(int bus)> check);
    void setHelpCallback(std::function<void()> callback);
    void setDbcLoader(DbcLoader loader);
    void setGraphOpener(GraphOpener opener);
    //True when the buses come from adapters with clocks of their own (more than one, and not the system clock)
    void setClockCheck(std::function<bool()> check);

    //The ECUs the OBD DBC gets a message for: those discovered, or the usual reply IDs before discovery
    QList<quint32> dbcEcus() const;
    //Writes the OBD DBC to path and hands it to the DBC loader
    bool makeDbc(const QString &path, QString *error = nullptr);
    //the same for the ECUs and bus given (a dashboard's missing OBD DBC, phase 9f)
    bool makeDbc(const QString &path, int bus, const QList<quint32> &ecus, QString *error = nullptr);
    //The signals for the ticked PIDs (a PID for all ECUs gives one per ECU in dbcEcus())
    QList<GraphSignal> polledSignals() const;

    //Poll sets (.obd files): bus, addressing, rate and the ticked PIDs with their intervals
    QJsonObject pollSetToJson() const;
    bool pollSetFromJson(const QJsonObject &json, QString *error = nullptr);
    bool savePollSet(const QString &filename, QString *error = nullptr) const;
    bool loadPollSet(const QString &filename, QString *error = nullptr);

    //One line of values for display, e.g. "1726 rpm" or "0.900 V, 0 %"
    static QString formatValues(const QList<OBD2::Value> &values);

    //For the tests
    QTableWidget *table() const { return pidTable; }
    Obd2Poller *obd2Poller() const { return poller; }
    int rowFor(quint32 ecuReplyId, quint8 pid) const;
    QString statusText() const;
    QString vinText() const;
    QString warningText() const;
    void setPolled(quint32 ecuReplyId, quint8 pid, bool polled, int intervalMs = 0);

    enum DtcColumn
    {
        DTC_COL_ECU,
        DTC_COL_CODE,
        DTC_COL_KIND,
        DTC_COL_PRESENT,
        DTC_COL_TIMES,
        DTC_COL_FIRST,
        DTC_COL_LAST,
        DTC_COL_COUNT
    };
    QTableWidget *dtcTable() const { return dtcTableWidget; }
    QTabWidget *tabWidget() const { return tabs; }
    QString dtcStatusText() const;
    //what the DTCs tab's "Read DTCs while polling" box and its seconds do
    void setDtcPolling(bool on, int seconds = 5);
    //the DTCs tab's UDS ECUs (19 02); udsEcuError() says why a row was left out
    void setUdsEcus(const QList<Obd2Poller::UdsEcu> &ecus);
    QList<Obd2Poller::UdsEcu> udsEcus() const;
    QString udsEcuError() const { return udsError; }
    QTableWidget *udsTable() const { return udsTableWidget; }
    bool isDtcPolling() const;

    //Clearing DTCs changes what the ECU holds. A target is an OBD-II ECU by its reply ID (0: all of them, with a
    //functional request) or a listed UDS ECU.
    struct ClearTarget
    {
        bool uds = false;
        quint32 replyId = 0;
        bool operator==(const ClearTarget &o) const { return uds == o.uds && replyId == o.replyId; }
    };
    //the ECUs found, all OBD-II ECUs, and the UDS ECUs listed (and one asked for from the dashboard)
    QList<ClearTarget> clearTargets() const;
    QString clearTargetName(const ClearTarget &t) const;
    QString clearWarning(const ClearTarget &t) const; //what clearing does, for the confirmation
    //sends the clear request without asking: what the dialog does once the user confirms
    bool clearCodes(const ClearTarget &t);
    Obd2ClearDialog *clearDialog() const { return openDialog; } //the one open, if any
    static QString nrcText(quint8 code); //a negative response code in words

    //For a dashboard: what the poller is set to and doing. linkStateChanged() follows any change to it (coalesced:
    //a Load Poll Set gives one).
    PollerStatus linkState() const;
    //Starts polling for a dashboard (its .sdash path), as Start Polling does; false when there's nothing to poll.
    //startedBy() names it until the user changes the poll or starts or stops it here.
    bool startPollingFor(const QString &dashboardPath);
    QString startedBy() const { return pollStartedBy; }
    //For a dashboard's DTC list: reads the codes once, as Read DTCs Now does, finding the ECUs first when none have
    //been found and no UDS ECU is listed. Returns what it's doing, in words; how it went follows in the DTC status
    //(dtcStatusText(), linkState().dtcStatus). Only read-only requests: Mode 01 PID 00, then 03, 07, 0A and 19 02.
    QString readDtcsForDashboard();
    //For a dashboard's DTC list: "Read DTCs while polling" on (every seconds) or off. Turning it on starts the poll
    //for that dashboard when it isn't running (after finding the ECUs when none have been found and no UDS ECU is
    //listed); turning it off stops a poll left with no PIDs to ask. Returns what it did, in words.
    QString setDtcPollingForDashboard(bool on, int seconds, const QString &dashboardPath);

    //The poll set as plain data (bus_protocols/obd2_pollset.h): what pollSetToJson() writes, without its format and
    //version, and what a dashboard's "obd2" object holds.
    OBD2PollSet::PollSet currentPollSet() const;
    //Sets the window to a poll set: bus, addressing, rate, the PIDs ticked (only those), DTC polling, UDS ECUs and
    //mask. *note says when its bus isn't open (the current one is kept).
    void applyPollSet(const OBD2PollSet::PollSet &set, QString *note = nullptr);
    //For a dashboard's own poll set (its "obd2" object, read forgivingly): Load (not started), Start, Add (joined to
    //the running poll: OBD2PollSet::merged) or Replace (stop, load, start). Start, Add and Replace make the poll the
    //dashboard's (startedBy()). Returns what it did, in words. The poll set can only tick PIDs, set DTC polling and
    //list UDS ECUs, so nothing outside the poller's read-only requests can be asked for.
    QString usePollSetForDashboard(const QJsonObject &obd2, PollerLink::Use use, const QString &dashboardPath);
    //Stops polling for a dashboard: with a path, only a poll that dashboard started and nobody has changed here
    //since; with none (the dashboard's Stop button), any poll. Returns what it did; empty when it did nothing.
    QString stopPollingForDashboard(const QString &dashboardPath);
    void renamePollOwner(const QString &from, const QString &to); //the dashboard was saved under another name

signals:
    void linkStateChanged();

public slots:
    void discover();
    void startPolling();
    void stopPolling();
    void readVin();
    void readDtcs();
    void clearDtcList(); //the list only: nothing is sent
    void clearCodesDialog(); //asks which ECU, and to confirm
    //from the dashboard's DTC list: the clear dialog with this ECU chosen, or a line saying why it can't be
    void askToClear(int bus, quint32 replyId, bool uds);
    void graphPolledPids();

protected:
    void closeEvent(QCloseEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

private slots:
    void busChanged();
    void addressingChanged();
    void rateChanged(int perSecond);
    void ecuFound(quint32 ecuReplyId);
    void discoveryFinished();
    void pidUpdated(quint32 ecuReplyId, quint8 pid, const QByteArray &data, const QList<OBD2::Value> &values);
    void pidUnsupported(quint32 ecuReplyId, quint8 pid);
    void requestTimedOut(quint32 ecuReplyId, const QByteArray &request);
    void vehicleInfoRead(quint32 ecuReplyId, quint8 pid, const QString &text);
    void statsChanged();
    void tableChanged();
    void savePollSetDialog();
    void loadPollSetDialog();
    void makeDbcDialog();
    void stateUpdated(const Obd2Poller::State &newState);
    void dtcsRead(quint32 ecuReplyId, const QByteArray &payload);
    void dtcSettingsChanged();
    void udsEcusChanged();
    void dtcsCleared(quint32 ecuReplyId, bool cleared, quint8 code);

private:
    struct RowKey
    {
        quint32 ecu;
        quint8 pid;
        bool operator==(const RowKey &o) const { return ecu == o.ecu && pid == o.pid; }
    };
    friend size_t qHash(const RowKey &key, size_t seed) { return qHash((quint64(key.ecu) << 8) | key.pid, seed); }

    void buildLayout(int numBuses);
    void rebuildTable();
    int addRow(quint32 ecuReplyId, quint8 pid, bool polled, int intervalMs);
    void applyPollList();
    void updateControls();
    void updateWarning();
    QString ecuText(quint32 ecuReplyId) const;
    Obd2Poller::Addressing addressingMode() const;
    void rebuildDtcTable();
    void updateDtcStatus();
    int currentBus() const;
    bool isObdReplyId(quint32 id) const;
    QString functionalText() const; //the functional request ID, "0x7DF"
    void openClearDialog(const ClearTarget &chosen);
    bool askPollerToStart(); //startPolling without the bookkeeping; false when nothing is ticked
    void pollChanged();      //a change to the poll: no longer the dashboard's, and the dashboard is told
    void scheduleLinkUpdate();
    void setDtcStatus(const QString &text); //the DTCs tab's status line, which the dashboard shows too
    QString cantSendReason() const;         //no bus, or listen-only; empty when requests can go out
    bool anyPidTicked() const;
    void setClearNote(const QString &text);
    //Runs f on the poller's thread: at once when that's this thread, else queued
    template <typename F> void call(F f) { QMetaObject::invokeMethod(poller, f, Qt::AutoConnection); }

    Obd2Poller *poller;
    QThread *workerThread = nullptr;
    Obd2Poller::State state;    //the poller's, as last reported
    std::function<bool(int)> listenOnlyCheck;
    std::function<void()> helpCallback;
    DbcLoader dbcLoader;
    GraphOpener graphOpener;
    std::function<bool()> clockCheck;
    bool updatingTable = false;
    QString pollStartedBy;
    bool readAfterDiscovery = false;  //a dashboard asked for DTCs before any ECU was found
    bool startAfterDiscovery = false; //...or for DTC polling
    QString startAfterDiscoveryFor;
    bool linkUpdatePending = false;

    QComboBox *cbBus;
    QComboBox *cbAddressing;
    QSpinBox *spinRate;
    QPushButton *btnDiscover;
    QPushButton *btnVin;
    QComboBox *cbVinEcu;
    QCheckBox *ckShowAll;
    QTableWidget *pidTable;
    QPushButton *btnStart;
    QPushButton *btnStop;
    QPushButton *btnSave;
    QPushButton *btnLoad;
    QPushButton *btnHelp;
    QPushButton *btnMakeDbc;
    QPushButton *btnGraph;
    QLabel *lblWarning;
    QLabel *lblStatus;
    QLabel *lblVin;

    QHash<RowKey, int> rows;    //table row of each (ECU, PID)

    QTabWidget *tabs;
    QCheckBox *ckDtcPolling;
    QSpinBox *spinDtcSeconds;
    QPushButton *btnReadDtcs;
    QPushButton *btnClearDtcs;
    QPushButton *btnClearCodes;
    QPointer<Obd2ClearDialog> openDialog;
    bool hasAskedTarget = false;
    ClearTarget askedTarget;     //an OBD-II ECU not found by discovery, asked for from the dashboard
    QString clearNote;           //how the last clear went, after the DTC status
    QStringList clearAnswers;
    QTableWidget *dtcTableWidget;
    QLabel *lblDtcStatus;
    QTableWidget *udsTableWidget;
    QLineEdit *udsMaskEdit;
    QString udsError;
    bool updatingUds = false;
    struct DtcRow
    {
        quint32 ecu = 0;
        DtcDecode::Dtc dtc;
        QDateTime first, last;
        int count = 0;
        bool present = false;
    };
    QList<DtcRow> dtcRows;
    QDateTime lastDtcRead;
};

//Asks which ECU to clear the codes of, says what it does, and only clears when the user presses Clear Codes (the
//default button is Cancel)
class Obd2ClearDialog : public QDialog
{
    Q_OBJECT
public:
    Obd2ClearDialog(const QList<Obd2Window::ClearTarget> &targets, const QStringList &names, const QStringList &warnings,
                    int chosen, QWidget *parent = nullptr);
    Obd2Window::ClearTarget target() const;
    QString warningText() const;
    QComboBox *ecuBox() const { return box; }
    QPushButton *clearButton() const { return clearBtn; }

private:
    QList<Obd2Window::ClearTarget> targetList;
    QStringList warningList;
    QComboBox *box;
    QLabel *warning;
    QPushButton *clearBtn;
};

#endif // OBD2WINDOW_H
