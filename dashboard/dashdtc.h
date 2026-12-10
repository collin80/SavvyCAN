#ifndef DASHDTC_H
#define DASHDTC_H

#include <QDialog>
#include "dashwidget.h"
#include "dtctracker.h"

class QCheckBox;
class QLabel;
class QLineEdit;

//The DTCs seen in diagnostic replies: code, description, ECU, kind and status, times seen, first and last seen.
//Codes still present come first, newest first (broadcast codes in the order of their numbers, so that they stay
//put); a code seen in the last few seconds is marked. A click on a row
//shows the log at the moment the code was first seen. It needs no signal.
class DtcListWidget : public DashWidget
{
    Q_OBJECT
public:
    DtcListWidget(const DashWidgetConfig &config, SignalHub *hub, QWidget *parent = nullptr);
    ~DtcListWidget() override;

    QList<DtcEntry> rows() const; //as shown: filtered and in order
    int rowAt(const QPoint &pos) const; //-1 when not on a row (as last painted)
    static constexpr qint64 NewUs = 5000000; //"new" for this long after it was first seen
    //an OBD-II or UDS code, whose ECU the OBD-II Poller can clear
    bool canClear(int row) const;
    //asks for the OBD-II Poller's clear dialog for that row's ECU; nothing is sent from the dashboard
    void requestClear(int row);
    //lines shown under the list when it can't show what the OBD-II Poller reads: its source filter leaves those
    //codes out, or DTC Settings doesn't read the poller's OBD-II replies
    QStringList pollerHints() const;
    static QStringList pollerHints(const QString &dtcSource, const PollerStatus &poller, const DtcSettings &settings);

    //Reading DTCs through the OBD-II Poller (it sends; the dashboard doesn't), from the right-click menu and the
    //empty list's links: offered when the window has a poller to ask, and not while reviewing a log
    void setPollerActions(bool available);
    bool canAskPoller() const;
    QString emptyText() const; //shown while the list is empty
    void requestReadDtcs();
    void requestDtcPolling(bool on);
    static constexpr int DtcPollSeconds = 5; //"Read DTCs Every 5 s" when the poller has no interval of its own
    void populateMenu(QMenu *menu, const QPoint &pos) { addMenuActions(menu, pos); } //what right-click adds
    QRect readNowLink() const { return readNowRect; } //the empty list's links, as last painted (empty when not shown)
    QRect everyLink() const { return everyRect; }

signals:
    void clearRequested(int bus, quint32 ecu, bool uds);
    void readDtcsRequested();
    void dtcPollingRequested(bool on);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    QString tooltipText() const override;
    void aboutToDetach() override;
    void addMenuActions(QMenu *menu, const QPoint &pos) override;

private:
    bool pollerActions = false;
    QRect readNowRect, everyRect;
    int firstRowTop = 0; //as last painted
    int rowHeight = 1;
    int shown = 0;
};

//Options > DTC Settings: where the dashboard looks for diagnostic replies, and the descriptions file
class DtcSettingsDialog : public QDialog
{
    Q_OBJECT
public:
    DtcSettingsDialog(const DtcSettings &settings, QWidget *parent = nullptr);
    DtcSettings settings() const;
    QString errorText() const;
    void setExtraIdsText(const QString &text); //for tests
    void setBroadcastsText(const QString &text); //for tests
    void setDescriptionsFile(const QString &path);
    //the dashboard's own file: a descriptions file written without a folder is looked for beside it
    void setDashboardFile(const QString &path);
    QString descriptionsStatus() const; //"312 descriptions", or why the file can't be read
    //the reply IDs read from the OBD-II Poller's UDS ECUs (not saved); hidden before the poller window exists
    void setPollerStatus(const PollerStatus &poller);
    QString pollerText() const;
    //"From the OBD-II Poller (bus 1, not saved): BCM 0x7EA, 0x18DAF158"; empty before the poller window exists
    static QString pollerIdsText(const PollerStatus &poller);

public slots:
    void accept() override;

private:
    void updateDescriptionsStatus();

    QCheckBox *obd11;
    QCheckBox *obd29;
    QLineEdit *extraEdit;
    QCheckBox *extendedCheck;
    QCheckBox *j1939Check;
    QLineEdit *broadcastEdit;
    QLabel *pollerLabel;
    QLineEdit *fileEdit;
    QLabel *fileStatus;
    QLabel *errorLabel;
    QString dashboardFile;
};

#endif // DASHDTC_H
