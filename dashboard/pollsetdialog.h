#ifndef POLLSETDIALOG_H
#define POLLSETDIALOG_H

#include <QDialog>
#include <QJsonObject>
#include <functional>
#include "bus_protocols/obd2_pollset.h"

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QTableWidget;

//Options > OBD-II Polling...: the dashboard's own poll set (its "obd2" object), seen and edited without touching the
//OBD-II Poller. From Poller copies what the poller has now; Import .obd... reads a saved poll set; Clear removes it.
//Start Polling and Load into Poller close the dialog with OK and then do what the offer bar's buttons do.
class PollSetDialog : public QDialog
{
    Q_OBJECT
public:
    explicit PollSetDialog(const QJsonObject &obd2, QWidget *parent = nullptr);

    void setFromPoller(std::function<QJsonObject()> current); //enables From Poller
    //enables From Layout: the PIDs the dashboard's signals show (DashPollSet::fromLayout), and what it leaves out
    void setFromLayout(std::function<OBD2PollSet::PollSet(QStringList *leftOut)> derive);
    void useLayout(); //what From Layout does: its PIDs, keeping the UDS ECUs and mask in the form
    void setAlwaysStart(bool remembered, bool hasFile);       //shows the "always start" choice, with Forget

    //what OK gives: the "obd2" object, empty when nothing is polled (the key goes); keys this version doesn't know are
    //kept. False, with a message, when a cell can't be read.
    bool readForm(QJsonObject *out, QString *error = nullptr) const;
    QJsonObject pollSet() const { return result; }
    bool forgetAlwaysStart() const { return forget; }
    enum class Action { None, Start, Load };
    Action action() const { return chosen; }

    void showPollSet(const OBD2PollSet::PollSet &set); //fills the form
    void accept() override;

private:
    void addItemRow(quint32 ecu, quint8 pid, int intervalMs);
    void addUdsRow(const QString &name, quint32 request, quint32 reply);
    void updateName(int row);
    void importFile();

    QJsonObject original;
    QJsonObject result;
    bool forget = false;
    Action chosen = Action::None;
    std::function<QJsonObject()> fromPoller;
    std::function<OBD2PollSet::PollSet(QStringList *)> fromLayout;
    QLabel *layoutNote;

    QSpinBox *busSpin;
    QComboBox *addressingCombo;
    QSpinBox *rateSpin;
    QTableWidget *itemTable;
    QCheckBox *dtcCheck;
    QSpinBox *dtcSpin;
    QTableWidget *udsTable;
    QLineEdit *maskEdit;
    QComboBox *onOpenCombo;
    QLabel *alwaysLabel;
    QPushButton *forgetButton;
    QPushButton *fromPollerButton;
    QPushButton *fromLayoutButton;
};

#endif // POLLSETDIALOG_H
