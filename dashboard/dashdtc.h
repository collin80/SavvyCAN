#ifndef DASHDTC_H
#define DASHDTC_H

#include <QDialog>
#include "dashwidget.h"
#include "dtctracker.h"

class QCheckBox;
class QLabel;
class QLineEdit;

//The DTCs seen in diagnostic replies: code, description, ECU, kind and status, times seen, first and last seen.
//Codes still present come first, newest first; a code seen in the last few seconds is marked. A click on a row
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

signals:
    void clearRequested(int bus, quint32 ecu, bool uds);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    QString tooltipText() const override;
    void aboutToDetach() override;
    void addMenuActions(QMenu *menu, const QPoint &pos) override;

private:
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
    void setDescriptionsFile(const QString &path);
    QString descriptionsStatus() const; //"312 descriptions", or why the file can't be read

public slots:
    void accept() override;

private:
    void updateDescriptionsStatus();

    QCheckBox *obd11;
    QCheckBox *obd29;
    QLineEdit *extraEdit;
    QCheckBox *extendedCheck;
    QCheckBox *j1939Check;
    QLineEdit *fileEdit;
    QLabel *fileStatus;
    QLabel *errorLabel;
};

#endif // DASHDTC_H
