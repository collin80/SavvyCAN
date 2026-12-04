#include "dashwidgetdialog.h"
#include "dashwidget.h"
#include "signalhub.h"
#include "signalpickerdialog.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

DashWidgetDialog::DashWidgetDialog(const DashWidgetConfig &config, DBCHandler *handler, SignalHub *hub, int numBuses,
                                   int columns, QWidget *parent)
    : QDialog(parent), original(config), dbcHandler(handler), hub(hub), pageColumns(std::max(1, columns))
{
    setWindowTitle(tr("%1 Properties").arg(DashWidget::typeName(config.type)));
    auto *layout = new QVBoxLayout(this);
    auto *form = new QFormLayout();
    layout->addLayout(form);

    auto *signalRow = new QHBoxLayout();
    signalLabel = new QLabel(this);
    signalLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    signalLabel->setWordWrap(true);
    auto *change = new QPushButton(tr("Change..."), this);
    signalRow->addWidget(signalLabel, 1);
    signalRow->addWidget(change);
    form->addRow(tr("Signal:"), signalRow);

    busBox = new QComboBox(this);
    busBox->addItem(tr("Same as its DBC file"), -1);
    int buses = std::max(numBuses, 1);
    if (!config.signalRefs.isEmpty()) buses = std::max(buses, config.signalRefs.first().bus + 1);
    for (int b = 0; b < buses; b++) busBox->addItem(tr("Bus %1 only").arg(b), b);
    form->addRow(tr("Bus:"), busBox);

    titleEdit = new QLineEdit(config.title, this);
    form->addRow(tr("Title:"), titleEdit);

    decimalsSpin = new QSpinBox(this);
    decimalsSpin->setRange(-1, 6);
    decimalsSpin->setSpecialValueText(tr("Auto (from the DBC scale)"));
    decimalsSpin->setValue(config.decimals());
    form->addRow(tr("Decimal places:"), decimalsSpin);

    auto *unitRow = new QHBoxLayout();
    unitCheck = new QCheckBox(tr("Show"), this);
    unitCheck->setChecked(config.showUnit());
    unitEdit = new QLineEdit(config.unitOverride(), this);
    unitRow->addWidget(unitCheck);
    unitRow->addWidget(unitEdit, 1);
    form->addRow(tr("Unit:"), unitRow);
    connect(unitCheck, &QCheckBox::toggled, unitEdit, &QWidget::setEnabled);
    unitEdit->setEnabled(unitCheck->isChecked());

    staleSpin = new QSpinBox(this);
    staleSpin->setRange(0, 600000);
    staleSpin->setSingleStep(500);
    staleSpin->setSuffix(tr(" ms"));
    staleSpin->setSpecialValueText(tr("Never"));
    staleSpin->setValue(config.staleMs);
    staleSpin->setToolTip(tr("Grey the value out when no new one has come for this long"));
    form->addRow(tr("Stale after:"), staleSpin);

    auto makeSpin = [this](int min, int max, int value) {
        auto *spin = new QSpinBox(this);
        spin->setRange(min, max);
        spin->setValue(value);
        return spin;
    };
    auto *placeRow = new QHBoxLayout();
    xSpin = makeSpin(0, columns - 1, config.x);
    ySpin = makeSpin(0, 999, config.y);
    wSpin = makeSpin(1, columns, config.w);
    hSpin = makeSpin(1, 99, config.h);
    placeRow->addWidget(new QLabel(tr("Column"), this));
    placeRow->addWidget(xSpin);
    placeRow->addWidget(new QLabel(tr("Row"), this));
    placeRow->addWidget(ySpin);
    placeRow->addWidget(new QLabel(tr("Width"), this));
    placeRow->addWidget(wSpin);
    placeRow->addWidget(new QLabel(tr("Height"), this));
    placeRow->addWidget(hSpin);
    form->addRow(tr("Place (cells):"), placeRow);

    errorLabel = new QLabel(this);
    errorLabel->setStyleSheet("color: #c03c3c;");
    errorLabel->setWordWrap(true);
    errorLabel->hide();
    layout->addWidget(errorLabel);

    buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, this, &DashWidgetDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(change, &QPushButton::clicked, this, &DashWidgetDialog::chooseSignal);

    signal = config.signalRefs.isEmpty() ? SignalRef() : config.signalRefs.first();
    busBox->setCurrentIndex(std::max(0, busBox->findData(signal.bus)));
    updateSignal();
}

void DashWidgetDialog::setSignal(const SignalRef &ref)
{
    signal = ref;
    updateSignal();
}

void DashWidgetDialog::chooseSignal()
{
    SignalPickerDialog picker(dbcHandler, this);
    picker.setCurrent(signal);
    if (picker.exec() != QDialog::Accepted) return;
    SignalRef chosen = picker.selected();
    if (!chosen.isValid()) return;
    setSignal(chosen);
}

void DashWidgetDialog::updateSignal()
{
    if (!signal.isValid())
    {
        signalLabel->setText(tr("<i>none</i>"));
    }
    else
    {
        SignalRef plain = signal;
        plain.bus = -1;
        signalLabel->setText(plain.fullName().toHtmlEscaped());
    }
    titleEdit->setPlaceholderText(signal.displayName());
    //the DBC's unit, when the hub knows the signal (it does for the widget's own signal)
    QString unit;
    if (hub && signal.isValid())
    {
        SignalRef current = signal;
        current.bus = busBox->currentData().toInt();
        SignalValue v = hub->value(current);
        if (!v.found) v = hub->value(signal);
        unit = v.info.unit;
    }
    unitEdit->setPlaceholderText(unit.isEmpty() ? tr("from the DBC") : unit);
    buttons->button(QDialogButtonBox::Ok)->setEnabled(signal.isValid());
}

DashWidgetConfig DashWidgetDialog::config() const
{
    DashWidgetConfig cfg = original;
    SignalRef ref = signal;
    ref.bus = busBox->currentData().toInt();
    cfg.signalRefs.clear();
    if (ref.isValid()) cfg.signalRefs.append(ref);
    cfg.title = titleEdit->text().trimmed();
    cfg.setDecimals(decimalsSpin->value());
    cfg.setShowUnit(unitCheck->isChecked());
    cfg.setUnitOverride(unitEdit->text().trimmed());
    cfg.staleMs = staleSpin->value();
    cfg.setRect(QRect(xSpin->value(), ySpin->value(), wSpin->value(), hSpin->value()));
    return cfg;
}

QString DashWidgetDialog::errorText() const
{
    QRect r = config().rect();
    if (r.x() + r.width() > pageColumns)
        return tr("The widget goes past the right edge of the page (%1 columns).").arg(pageColumns);
    for (const QRect &other : occupied)
    {
        if (other.intersects(r)) return tr("That place overlaps another widget.");
    }
    return QString();
}

void DashWidgetDialog::accept()
{
    QString error = errorText();
    if (!error.isEmpty())
    {
        errorLabel->setText(error);
        errorLabel->show();
        return;
    }
    QDialog::accept();
}
