#ifndef DASHTRIGGERDIALOG_H
#define DASHTRIGGERDIALOG_H

#include <QDialog>
#include <functional>
#include "dashlayout.h"

class DBCHandler;
class QCheckBox;
class QComboBox;
class QDialogButtonBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QRadioButton;
class QSpinBox;
class QWidget;

//The dashboard's triggers: each a condition (a formula, a DTC appearing, or a message missing), when it acts, and what it does
//(alert, flash, log marker, show a page, snapshot, start or stop logging). Find in Log runs a trigger over the
//loaded log and lists every time it would have acted.
class DashTriggerDialog : public QDialog
{
    Q_OBJECT
public:
    using FindFunction = std::function<QList<qint64>(const DashTrigger &)>; //frame times, in µs
    using ReviewFunction = std::function<void(double seconds)>;

    DashTriggerDialog(const QList<DashTrigger> &triggers, DBCHandler *handler, const QStringList &pageNames,
                  QWidget *parent = nullptr);
    void setFindFunction(FindFunction f) { findFunction = std::move(f); }
    void setReviewFunction(ReviewFunction f) { reviewFunction = std::move(f); }
    //"message missing": the messages Choose... lists as seen in the frames, and how many buses there are
    void setMessageSources(const QList<MessageRef> &seen, int numBuses);
    //a DTC trigger while nothing asks for codes: what to say under it (empty: codes are being asked for)
    void setDtcNote(const QString &note) { dtcNote = note; updateStatus(); }

    QList<DashTrigger> triggers() const;
    QString errorText() const; //what stops OK, or empty
    QString statusText() const; //under the formula: what it uses, or what's wrong

    //what the buttons and boxes do, for tests
    void addTrigger();
    void removeCurrent();
    int count() const;
    void selectRow(int row);
    DashTrigger current() const;
    void setCurrent(const DashTrigger &trigger); //into the editor and the list
    void setFormula(const QString &formula);    //as typed: names are tied to signals
    void setMissingMessage(const MessageRef &ref, int periods = 3, int expectedMs = 0); //a "message missing" condition
    int findInLog();                             //returns how many times; the list shows them
    QStringList findResults() const;
    void reviewResult(int row);                  //what double-clicking a result does

public slots:
    void accept() override;

private:
    void load(int row);
    void store();
    void edited();
    void updateRows();
    void updateStatus();
    void pickSignal();
    void pickMessage();
    void fillBusBox(int buses);
    MessageRef missingMessageFromEditor() const;
    QString uniqueName(const QString &base) const;

    QList<DashTrigger> rows;
    QList<qint64> found;
    int currentRow = -1;
    bool loading = false;
    DBCHandler *dbcHandler;
    FindFunction findFunction;
    QString dtcNote;
    ReviewFunction reviewFunction;
    QList<MessageRef> seenMessages;
    int busCount = 1;

    QListWidget *list;
    QWidget *editor;
    QLineEdit *nameEdit;
    QCheckBox *enabledCheck;
    QRadioButton *formulaRadio;
    QRadioButton *dtcRadio;
    QRadioButton *missingRadio;
    QWidget *missingRow;
    QLineEdit *missingIdEdit;
    QComboBox *missingBusBox;
    QWidget *missingTimeRow;
    QSpinBox *missingPeriodsSpin;
    QSpinBox *missingExpectedSpin;
    QWidget *formulaRow;
    QLineEdit *formulaEdit;
    QLabel *statusLabel;
    QWidget *dtcRow;
    QLineEdit *patternEdit;
    QCheckBox *newOnlyCheck;
    QComboBox *whenBox;
    QSpinBox *holdSpin;
    QSpinBox *cooldownSpin;
    QCheckBox *alertCheck;
    QComboBox *severityBox;
    QLineEdit *messageEdit;
    QSpinBox *alertSecondsSpin;
    QCheckBox *soundCheck;
    QCheckBox *flashCheck;
    QCheckBox *markerCheck;
    QComboBox *pageBox;
    QLineEdit *snapshotEdit;
    QComboBox *loggingBox;
    QLineEdit *logFileEdit;
    QListWidget *resultsList;
    QLabel *resultsLabel;
    QLabel *errorLabel;
    QDialogButtonBox *buttons;
};

#endif // DASHTRIGGERDIALOG_H
