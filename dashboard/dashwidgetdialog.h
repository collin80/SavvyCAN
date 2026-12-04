#ifndef DASHWIDGETDIALOG_H
#define DASHWIDGETDIALOG_H

#include <QDialog>
#include "dashlayout.h"

class QCheckBox;
class QComboBox;
class QDialogButtonBox;
class QLabel;
class QLineEdit;
class QSpinBox;
class SignalHub;

//Properties of one dashboard widget: its signal, bus, title, number format, stale timeout and place on the grid
class DashWidgetDialog : public QDialog
{
    Q_OBJECT
public:
    DashWidgetDialog(const DashWidgetConfig &config, DBCHandler *handler, SignalHub *hub, int numBuses, int columns,
                     QWidget *parent = nullptr);

    DashWidgetConfig config() const;
    void setSignal(const SignalRef &ref);
    void setOccupied(const QList<QRect> &cells) { occupied = cells; } //other widgets on the page
    QString errorText() const;

public slots:
    void accept() override;

private:
    void chooseSignal();
    void updateSignal();

    DashWidgetConfig original;
    SignalRef signal;
    DBCHandler *dbcHandler;
    SignalHub *hub;
    QList<QRect> occupied;
    int pageColumns;

    QLabel *signalLabel;
    QLabel *errorLabel;
    QComboBox *busBox;
    QLineEdit *titleEdit;
    QSpinBox *decimalsSpin;
    QCheckBox *unitCheck;
    QLineEdit *unitEdit;
    QSpinBox *staleSpin;
    QSpinBox *xSpin, *ySpin, *wSpin, *hSpin;
    QDialogButtonBox *buttons;
};

#endif // DASHWIDGETDIALOG_H
