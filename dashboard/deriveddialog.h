#ifndef DERIVEDDIALOG_H
#define DERIVEDDIALOG_H

#include <QDialog>
#include <QHash>
#include "dashlayout.h"

class DBCHandler;
class QCheckBox;
class QDialogButtonBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QListWidget;

//The dashboard's derived signals: each a name, a formula over DBC signals, a unit and an optional range.
//Names in a formula are tied to DBC signals as it's typed ("RPM", or "ENGINE.RPM" when two messages have one),
//or by Insert Signal, which picks one exactly.
class DerivedSignalsDialog : public QDialog
{
    Q_OBJECT
public:
    DerivedSignalsDialog(const QList<DerivedSignal> &list, DBCHandler *handler, QWidget *parent = nullptr);

    QList<DerivedSignal> derivedSignals() const;
    QHash<QString, QString> renames() const; //old name -> new, for the ones that were there when it opened

    //ties each name in d's formula to a signal: those already tied stay, the rest are looked up in the DBC files,
    //or are one of derivedNames (other derived signals it may use)
    static bool bindInputs(DerivedSignal &d, DBCHandler *handler, QString *error,
                           const QStringList &derivedNames = QStringList());
    static QList<SignalRef> findSignals(const QString &name, DBCHandler *handler); //"Signal" or "Message.Signal"

    QString errorText() const; //what stops OK, or empty
    QString statusText() const; //under the formula: what it uses, or what's wrong with it

    //what the buttons and boxes do, for tests
    void addDerived();
    void removeCurrent();
    int count() const;
    void selectRow(int row);
    void setName(const QString &name);
    void setFormula(const QString &formula);
    void setUnit(const QString &unit);
    void setRange(bool on, double min = 0.0, double max = 100.0);
    void insertSignal(const SignalRef &ref); //what Insert Signal does with the signal picked

public slots:
    void accept() override;

private:
    struct Row
    {
        DerivedSignal def;
        QString original; //its name when the dialog opened; empty for new ones
    };
    void load(int row);
    void editedName();
    void editedFormula();
    void editedOther();
    void pickSignal();
    void updateStatus();
    QString uniqueName(const QString &base) const;

    QList<Row> rows;
    int current = -1;
    QStringList otherNames(int row) const; //the other derived signals, which row's formula may use
    bool loading = false;
    DBCHandler *dbcHandler;

    QListWidget *list;
    QWidget *editor;
    QLineEdit *nameEdit;
    QLineEdit *formulaEdit;
    QLineEdit *unitEdit;
    QCheckBox *rangeCheck;
    QDoubleSpinBox *minSpin;
    QDoubleSpinBox *maxSpin;
    QLabel *statusLabel;
    QLabel *errorLabel;
    QDialogButtonBox *buttons;
};

#endif // DERIVEDDIALOG_H
