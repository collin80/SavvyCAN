#ifndef DASHWIDGETDIALOG_H
#define DASHWIDGETDIALOG_H

#include <QDialog>
#include <QHash>
#include "dashlayout.h"

class QCheckBox;
class QComboBox;
class QDialogButtonBox;
class QDoubleSpinBox;
class QFormLayout;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QTableWidget;
class SignalHub;

//Table of colour zones: from, to, colour. Rows are added with sensible defaults for the range.
class DashZoneEditor : public QWidget
{
    Q_OBJECT
public:
    explicit DashZoneEditor(QWidget *parent = nullptr);
    void setZones(const QList<DashZone> &zones);
    QList<DashZone> zones() const;
    void setRangeHint(double min, double max) { hintMin = min; hintMax = max; }
    void addZone(); //the next default zone: red at the top of the range, then amber below it, then others
    void removeSelected();
    int count() const;

private:
    void addRow(const DashZone &zone);
    void setColour(int row, const QColor &colour);

    QTableWidget *table;
    double hintMin = 0.0, hintMax = 100.0;
};

//Properties of one dashboard widget: its type, signal, bus, title, number format, range, zones, stale timeout
//and place on the grid. Only the settings that apply to the chosen type are shown.
class DashWidgetDialog : public QDialog
{
    Q_OBJECT
public:
    DashWidgetDialog(const DashWidgetConfig &config, DBCHandler *handler, SignalHub *hub, int numBuses, int columns,
                     QWidget *parent = nullptr);

    DashWidgetConfig config() const;
    void setSignal(const SignalRef &ref);
    void setType(const QString &type);
    void setOccupied(const QList<QRect> &cells) { occupied = cells; } //other widgets on the page
    QString errorText() const;
    QString otherSignalsText() const; //controls: where the message's other signals come from
    //keep-alive: the value for each signal in the list, in its order (blank: as the base has it)
    QStringList sendValueList() const;
    void setSendValue(int row, const QString &value);
    bool isRowShown(const QString &setting) const; //for tests: "range", "sweep", "orientation", "lit", ...
    DashZoneEditor *zoneEditor() const { return zoneEdit; }
    QList<SignalRef> graphSignalList() const;
    void setDerivedSignals(const QList<DerivedSignal> &list) { derivedList = list; } //offered by Change... and Add...
    //raw message and message rate: the message (its bus is the bus box's) and the ones the picker lists as seen
    void setMessage(const MessageRef &ref);
    MessageRef currentMessage() const;
    void setSeenMessages(const QList<MessageRef> &list) { seenMessages = list; }
    //cell grid: fill the signal list with every signal matching a pattern; how many matched
    int applyPattern(const QString &pattern);
    //gauge: the signals of the second and third needles (an invalid ref: none)
    void setExtraNeedle(int index, const SignalRef &ref);
    QList<SignalRef> extraNeedles() const; //the ones chosen, in order
    void setLabelText(const QString &text); //label

public slots:
    void accept() override;

private:
    void chooseSignal();
    void updateSignal();
    void updateRows();
    void chooseLitColour();
    void chooseMessage();
    bool usesMessage() const;
    void updateSignalList();
    void updateValuesTable();
    QString currentType() const;

    DashWidgetConfig original;
    SignalRef signal;
    QList<SignalRef> graphSignals; //bus -1; the bus box sets it
    QList<DerivedSignal> derivedList;
    MessageRef message;
    QList<MessageRef> seenMessages;
    int numBuses;
    DBCHandler *dbcHandler;
    SignalHub *hub;
    QList<QRect> occupied;
    int pageColumns;
    QColor lit;
    QColor labelCol; //invalid: the theme's
    SignalRef needleRefs[2];

    QFormLayout *form;
    QHash<QString, QWidget *> rows; //setting -> the field whose row is shown or hidden
    QComboBox *typeBox;
    QLabel *signalLabel;
    QLabel *messageLabel;
    QComboBox *viewBox;
    QSpinBox *fadeSpin;
    QComboBox *bitOrderBox;
    QSpinBox *periodsSpin;
    QSpinBox *expectedSpin;
    QPlainTextEdit *labelsEdit;
    QCheckBox *activeLowCheck;
    QSpinBox *columnsSpin;
    QLineEdit *patternEdit;
    QLabel *patternLabel;
    QCheckBox *xRangeAuto;
    QDoubleSpinBox *xMinSpin, *xMaxSpin;
    QDoubleSpinBox *binSpin;
    QPlainTextEdit *labelTextEdit;
    QSpinBox *textSizeSpin;
    QComboBox *alignBox;
    QPushButton *labelColourButton;
    QCheckBox *sparklineCheck;
    QCheckBox *compassPointsCheck;
    QLabel *needleLabels[2];
    QListWidget *signalList;
    QSpinBox *secondsSpin;
    QComboBox *busBox;
    QLineEdit *titleEdit;
    QSpinBox *decimalsSpin;
    QCheckBox *unitCheck;
    QLineEdit *unitEdit;
    QCheckBox *rangeAuto;
    QDoubleSpinBox *minSpin, *maxSpin;
    QSpinBox *sweepSpin;
    QComboBox *orientationBox;
    QCheckBox *smoothCheck;
    QPushButton *litButton;
    QCheckBox *showValueCheck;
    QCheckBox *presentOnlyCheck;
    QComboBox *dtcSourceBox;
    QCheckBox *triggerEventsCheck;
    QCheckBox *dtcEventsCheck;
    QCheckBox *controlEventsCheck;
    QLineEdit *pressEdit, *releaseEdit, *onEdit, *offEdit; //button and toggle values
    QDoubleSpinBox *stepSpin;        //slider and number box
    QComboBox *sendModeBox;
    QSpinBox *holdRateSpin;
    QSpinBox *intervalSpin;          //keep-alive
    QTableWidget *valuesTable = nullptr;
    QHash<QString, QString> keptValues; //keep-alive values by signal, kept while the list changes
    QCheckBox *confirmCheck;
    QLabel *otherSignalsLabel;
    DashZoneEditor *zoneEdit;
    QLabel *zoneHint;
    QSpinBox *staleSpin;
    QSpinBox *xSpin, *ySpin, *wSpin, *hSpin;
    QLabel *errorLabel;
    QDialogButtonBox *buttons;
};

#endif // DASHWIDGETDIALOG_H
