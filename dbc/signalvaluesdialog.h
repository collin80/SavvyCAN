#ifndef SIGNALVALUESDIALOG_H
#define SIGNALVALUESDIALOG_H

#include <QByteArray>
#include <QDialog>
#include <QList>

class DBC_MESSAGE;
class DBC_SIGNAL;
class QDialogButtonBox;
class QLabel;
class QTableWidget;

//Sets a frame's data by signal value instead of by byte: a row for each of the message's signals with its value
//in the frame, which can be changed to a number (in the signal's unit) or a name from its value table. The values
//changed are written into the frame with the DBC encoder, in the order of the rows (multiplexors first, so a
//multiplexed signal's own multiplexor value wins); the rest of the frame stays as it was. Used by the Send Frames
//window.
class SignalValuesDialog : public QDialog
{
    Q_OBJECT
public:
    SignalValuesDialog(DBC_MESSAGE *message, const QByteArray &payload, QWidget *parent = nullptr);

    QByteArray payload() const { return result; } //the frame's data with the values changed
    int rowCount() const;
    int rowOf(const QString &signal) const; //-1 if the message has no such signal
    QString signalName(int row) const;
    QString valueText(int row) const;
    void setValueText(int row, const QString &text); //as typing it does
    bool isChanged(int row) const;
    QString errorText() const { return errors; }   //values that can't be written; OK is off while there are any
    QString warningText() const { return warnings; } //values outside the DBC's min/max (written anyway)
    static QString decodedText(DBC_SIGNAL *sig, const QByteArray &payload); //a value name, else the number

private:
    void fillRows();
    void rebuild(); //the payload from the original and the values changed; refreshes the rest and the preview
    void showDecoded(int row);

    DBC_MESSAGE *msg;
    QByteArray original;
    QByteArray result;
    QList<DBC_SIGNAL *> sigs; //row order
    QList<bool> changed;
    QString errors, warnings;
    bool filling = false;

    QTableWidget *table;
    QLabel *dataLabel;
    QLabel *problemLabel;
    QDialogButtonBox *buttons;
};

#endif // SIGNALVALUESDIALOG_H
