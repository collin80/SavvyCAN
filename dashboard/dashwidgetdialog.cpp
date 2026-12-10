#include "dashwidgetdialog.h"
#include "dashwidget.h"
#include "dashgauges.h"
#include "signalhub.h"
#include "dashsender.h"
#include "dashcontrols.h"
#include "dbc/dbc_classes.h"
#include "messagepickerdialog.h"
#include "signalpickerdialog.h"
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QVBoxLayout>

namespace {
QDoubleSpinBox *numberSpin(QWidget *parent, double value)
{
    auto *spin = new QDoubleSpinBox(parent);
    spin->setRange(-1e9, 1e9);
    spin->setDecimals(3);
    spin->setValue(value);
    return spin;
}

void paintSwatch(QPushButton *button, const QColor &colour)
{
    button->setText(colour.name());
    button->setStyleSheet(QString("QPushButton { background-color: %1; color: %2; }")
                              .arg(colour.name(), colour.lightness() > 140 ? "#000000" : "#ffffff"));
    button->setProperty("colour", colour);
}
}

// ---------- zone editor ----------

DashZoneEditor::DashZoneEditor(QWidget *parent) : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    table = new QTableWidget(0, 3, this);
    table->setHorizontalHeaderLabels({tr("From"), tr("To"), tr("Colour")});
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    table->verticalHeader()->hide();
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setMinimumHeight(100);
    table->setMaximumHeight(150);
    layout->addWidget(table);

    auto *buttonRow = new QHBoxLayout();
    auto *add = new QPushButton(tr("Add Zone"), this);
    auto *remove = new QPushButton(tr("Remove"), this);
    buttonRow->addWidget(add);
    buttonRow->addWidget(remove);
    buttonRow->addStretch(1);
    layout->addLayout(buttonRow);
    connect(add, &QPushButton::clicked, this, &DashZoneEditor::addZone);
    connect(remove, &QPushButton::clicked, this, &DashZoneEditor::removeSelected);
}

int DashZoneEditor::count() const
{
    return table->rowCount();
}

void DashZoneEditor::addRow(const DashZone &zone)
{
    int row = table->rowCount();
    table->insertRow(row);
    table->setCellWidget(row, 0, numberSpin(table, zone.from));
    table->setCellWidget(row, 1, numberSpin(table, zone.to));
    auto *button = new QPushButton(table);
    table->setCellWidget(row, 2, button);
    setColour(row, zone.colour);
    connect(button, &QPushButton::clicked, this, [this, button]() {
        for (int r = 0; r < table->rowCount(); r++)
        {
            if (table->cellWidget(r, 2) != button) continue;
            QColor chosen = QColorDialog::getColor(button->property("colour").value<QColor>(), this, tr("Zone Colour"));
            if (chosen.isValid()) setColour(r, chosen);
        }
    });
}

void DashZoneEditor::setColour(int row, const QColor &colour)
{
    auto *button = qobject_cast<QPushButton *>(table->cellWidget(row, 2));
    if (button) paintSwatch(button, colour);
}

void DashZoneEditor::setZones(const QList<DashZone> &zones)
{
    table->setRowCount(0);
    for (const DashZone &zone : zones) addRow(zone);
}

QList<DashZone> DashZoneEditor::zones() const
{
    QList<DashZone> list;
    for (int r = 0; r < table->rowCount(); r++)
    {
        auto *from = qobject_cast<QDoubleSpinBox *>(table->cellWidget(r, 0));
        auto *to = qobject_cast<QDoubleSpinBox *>(table->cellWidget(r, 1));
        auto *button = qobject_cast<QPushButton *>(table->cellWidget(r, 2));
        if (!from || !to || !button) continue;
        DashZone zone;
        zone.from = std::min(from->value(), to->value());
        zone.to = std::max(from->value(), to->value());
        zone.colour = button->property("colour").value<QColor>();
        list.append(zone);
    }
    return list;
}

void DashZoneEditor::addZone()
{
    //red at the top fifth of the range, then amber below it, then green below that, then grey
    static const QColor colours[] = {QColor(0xd0, 0x40, 0x40), QColor(0xe8, 0xa2, 0x20), QColor(0x2e, 0xb8, 0x4b),
                                     QColor(0x80, 0x80, 0x80)};
    int n = table->rowCount();
    double span = hintMax - hintMin;
    double top = hintMax - std::min(n, 3) * span * 0.2;
    DashZone zone;
    zone.to = top;
    zone.from = n >= 2 ? hintMin : top - span * 0.2;
    zone.colour = colours[std::min(n, 3)];
    addRow(zone);
}

void DashZoneEditor::removeSelected()
{
    QList<int> rowsToRemove;
    for (const QModelIndex &index : table->selectionModel()->selectedRows()) rowsToRemove.append(index.row());
    if (rowsToRemove.isEmpty() && table->currentRow() >= 0) rowsToRemove.append(table->currentRow());
    std::sort(rowsToRemove.begin(), rowsToRemove.end(), std::greater<int>());
    for (int r : rowsToRemove) table->removeRow(r);
}

// ---------- dialog ----------

DashWidgetDialog::DashWidgetDialog(const DashWidgetConfig &config, DBCHandler *handler, SignalHub *hub, int numBuses,
                                   int columns, QWidget *parent)
    : QDialog(parent), original(config), message(config.messageRef()), numBuses(numBuses), dbcHandler(handler), hub(hub),
      pageColumns(std::max(1, columns)), lit(config.litColour()), labelCol(config.labelColour())
{
    setWindowTitle(tr("Widget Properties"));
    auto *layout = new QVBoxLayout(this);
    form = new QFormLayout();
    layout->addLayout(form);

    typeBox = new QComboBox(this);
    for (const QString &type : DashWidget::types()) typeBox->addItem(DashWidget::typeName(type), type);
    if (typeBox->findData(config.type) < 0) typeBox->addItem(config.type, config.type); //from a newer version
    form->addRow(tr("Type:"), typeBox);
    rows["type"] = typeBox;

    auto *signalRow = new QWidget(this);
    auto *signalLayout = new QHBoxLayout(signalRow);
    signalLayout->setContentsMargins(0, 0, 0, 0);
    signalLabel = new QLabel(signalRow);
    signalLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    signalLabel->setWordWrap(true);
    auto *change = new QPushButton(tr("Change..."), signalRow);
    signalLayout->addWidget(signalLabel, 1);
    signalLayout->addWidget(change);
    form->addRow(tr("Signal:"), signalRow);
    rows["signal"] = signalRow;

    //raw message and message rate: a message by ID instead of a signal
    auto *messageRow = new QWidget(this);
    auto *messageLayout = new QHBoxLayout(messageRow);
    messageLayout->setContentsMargins(0, 0, 0, 0);
    messageLabel = new QLabel(messageRow);
    messageLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    auto *changeMessage = new QPushButton(tr("Change..."), messageRow);
    messageLayout->addWidget(messageLabel, 1);
    messageLayout->addWidget(changeMessage);
    form->addRow(tr("Message:"), messageRow);
    rows["message"] = messageRow;
    connect(changeMessage, &QPushButton::clicked, this, &DashWidgetDialog::chooseMessage);

    //a graph's signals: a list instead of the single signal
    auto *listRow = new QWidget(this);
    auto *listLayout = new QHBoxLayout(listRow);
    listLayout->setContentsMargins(0, 0, 0, 0);
    signalList = new QListWidget(listRow);
    signalList->setMaximumHeight(110);
    auto *listButtons = new QVBoxLayout();
    auto *addSignal = new QPushButton(tr("Add..."), listRow);
    auto *removeSignal = new QPushButton(tr("Remove"), listRow);
    listButtons->addWidget(addSignal);
    listButtons->addWidget(removeSignal);
    listButtons->addStretch(1);
    listLayout->addWidget(signalList, 1);
    listLayout->addLayout(listButtons);
    form->addRow(tr("Signals:"), listRow);
    rows["signals"] = listRow;

    //a cell grid's signals by pattern
    auto *patternRow = new QWidget(this);
    auto *patternLayout = new QHBoxLayout(patternRow);
    patternLayout->setContentsMargins(0, 0, 0, 0);
    patternEdit = new QLineEdit(config.signalPattern(), patternRow);
    patternEdit->setPlaceholderText(tr("Cell_V_*  or  BMS_Cells.*"));
    patternEdit->setToolTip(tr("Signal names with * and ? wildcards; Message.* takes every signal of a message"));
    auto *findButton = new QPushButton(tr("Find"), patternRow);
    patternLabel = new QLabel(patternRow);
    patternLayout->addWidget(patternEdit, 1);
    patternLayout->addWidget(findButton);
    patternLayout->addWidget(patternLabel);
    form->addRow(tr("Pattern:"), patternRow);
    rows["pattern"] = patternRow;
    connect(findButton, &QPushButton::clicked, this, [this]() { applyPattern(patternEdit->text()); });
    connect(patternEdit, &QLineEdit::returnPressed, this, [this]() { applyPattern(patternEdit->text()); });
    connect(addSignal, &QPushButton::clicked, this, [this]() {
        SignalPickerDialog picker(dbcHandler, this);
        picker.setDerivedSignals(derivedList);
        if (picker.exec() != QDialog::Accepted || !picker.selected().isValid()) return;
        SignalRef ref = picker.selected();
        if (!graphSignals.contains(ref)) graphSignals.append(ref);
        updateSignalList();
    });
    connect(removeSignal, &QPushButton::clicked, this, [this]() {
        int row = signalList->currentRow();
        if (row < 0 || row >= graphSignals.count()) return;
        graphSignals.removeAt(row);
        updateSignalList();
    });

    busBox = new QComboBox(this);
    busBox->addItem(tr("Same as its DBC file"), -1);
    int buses = std::max(numBuses, 1);
    if (!config.signalRefs.isEmpty()) buses = std::max(buses, config.signalRefs.first().bus + 1);
    buses = std::max(buses, message.bus + 1);
    for (int b = 0; b < buses; b++) busBox->addItem(tr("Bus %1 only").arg(b), b);
    form->addRow(tr("Bus:"), busBox);
    rows["bus"] = busBox;

    titleEdit = new QLineEdit(config.title, this);
    form->addRow(tr("Title:"), titleEdit);
    rows["title"] = titleEdit;

    //a gauge's second and third needles
    auto *needlesBox = new QWidget(this);
    auto *needlesLayout = new QVBoxLayout(needlesBox);
    needlesLayout->setContentsMargins(0, 0, 0, 0);
    for (int i = 0; i < 2; i++)
    {
        if (config.type == "gauge" && config.signalRefs.size() > i + 1)
        {
            needleRefs[i] = config.signalRefs[i + 1];
            needleRefs[i].bus = -1; //the bus box sets it
        }
        auto *line = new QWidget(needlesBox);
        auto *lineLayout = new QHBoxLayout(line);
        lineLayout->setContentsMargins(0, 0, 0, 0);
        auto *swatch = new QLabel(line);
        swatch->setFixedSize(12, 12);
        swatch->setStyleSheet(QString("background: %1;").arg(GaugeWidget::extraNeedleColour(i + 1).name()));
        needleLabels[i] = new QLabel(line);
        auto *choose = new QPushButton(tr("Choose..."), line);
        auto *clear = new QPushButton(tr("Clear"), line);
        lineLayout->addWidget(swatch);
        lineLayout->addWidget(needleLabels[i], 1);
        lineLayout->addWidget(choose);
        lineLayout->addWidget(clear);
        needlesLayout->addWidget(line);
        connect(choose, &QPushButton::clicked, this, [this, i]() {
            SignalPickerDialog picker(dbcHandler, this);
            picker.setDerivedSignals(derivedList);
            picker.setWindowTitle(tr("Choose a Signal for Needle %1").arg(i + 2));
            if (needleRefs[i].isValid()) picker.setCurrent(needleRefs[i]);
            if (picker.exec() == QDialog::Accepted && picker.selected().isValid()) setExtraNeedle(i, picker.selected());
        });
        connect(clear, &QPushButton::clicked, this, [this, i]() { setExtraNeedle(i, SignalRef()); });
    }
    form->addRow(tr("More needles:"), needlesBox);
    rows["needles"] = needlesBox;

    //a label's text and how it looks
    labelTextEdit = new QPlainTextEdit(this);
    labelTextEdit->setPlaceholderText(tr("A heading, or a note for whoever reads the page"));
    labelTextEdit->setPlainText(config.labelText());
    labelTextEdit->setMaximumHeight(90);
    form->addRow(tr("Text:"), labelTextEdit);
    rows["text"] = labelTextEdit;
    textSizeSpin = new QSpinBox(this);
    textSizeSpin->setRange(0, 400);
    textSizeSpin->setSuffix(tr(" px"));
    textSizeSpin->setSpecialValueText(tr("Fit the widget"));
    textSizeSpin->setValue(config.textSize());
    form->addRow(tr("Text size:"), textSizeSpin);
    rows["textSize"] = textSizeSpin;
    alignBox = new QComboBox(this);
    alignBox->addItem(tr("Left"), "left");
    alignBox->addItem(tr("Centre"), "center");
    alignBox->addItem(tr("Right"), "right");
    alignBox->setCurrentIndex(std::max(0, alignBox->findData(config.textAlign())));
    form->addRow(tr("Alignment:"), alignBox);
    rows["align"] = alignBox;
    auto *colourRow = new QWidget(this);
    auto *colourLayout = new QHBoxLayout(colourRow);
    colourLayout->setContentsMargins(0, 0, 0, 0);
    labelColourButton = new QPushButton(colourRow);
    auto *themeColour = new QPushButton(tr("Theme's"), colourRow);
    themeColour->setToolTip(tr("The text colour of the light or dark theme"));
    colourLayout->addWidget(labelColourButton);
    colourLayout->addWidget(themeColour);
    colourLayout->addStretch(1);
    form->addRow(tr("Text colour:"), colourRow);
    rows["textColour"] = colourRow;
    auto showLabelColour = [this]() {
        if (labelCol.isValid()) paintSwatch(labelColourButton, labelCol);
        else
        {
            labelColourButton->setStyleSheet(QString());
            labelColourButton->setText(tr("Theme's"));
        }
    };
    showLabelColour();
    connect(labelColourButton, &QPushButton::clicked, this, [this, showLabelColour]() {
        const QColor chosen = QColorDialog::getColor(labelCol.isValid() ? labelCol : palette().color(QPalette::Text), this,
                                                     tr("Text Colour"));
        if (!chosen.isValid()) return;
        labelCol = chosen;
        showLabelColour();
    });
    connect(themeColour, &QPushButton::clicked, this, [this, showLabelColour]() {
        labelCol = QColor();
        showLabelColour();
    });

    decimalsSpin = new QSpinBox(this);
    decimalsSpin->setRange(-1, 6);
    decimalsSpin->setSpecialValueText(tr("Auto (from the DBC scale)"));
    decimalsSpin->setValue(config.decimals());
    form->addRow(tr("Decimal places:"), decimalsSpin);
    rows["decimals"] = decimalsSpin;

    auto *unitRow = new QWidget(this);
    auto *unitLayout = new QHBoxLayout(unitRow);
    unitLayout->setContentsMargins(0, 0, 0, 0);
    unitCheck = new QCheckBox(tr("Show"), unitRow);
    unitCheck->setChecked(config.showUnit());
    unitEdit = new QLineEdit(config.unitOverride(), unitRow);
    unitLayout->addWidget(unitCheck);
    unitLayout->addWidget(unitEdit, 1);
    form->addRow(tr("Unit:"), unitRow);
    rows["unit"] = unitRow;
    connect(unitCheck, &QCheckBox::toggled, unitEdit, &QWidget::setEnabled);
    unitEdit->setEnabled(unitCheck->isChecked());

    auto *rangeRow = new QWidget(this);
    auto *rangeLayout = new QHBoxLayout(rangeRow);
    rangeLayout->setContentsMargins(0, 0, 0, 0);
    rangeAuto = new QCheckBox(tr("From the DBC"), rangeRow);
    rangeAuto->setChecked(!config.hasRange());
    minSpin = numberSpin(rangeRow, config.hasRange() ? config.rangeMin() : 0.0);
    maxSpin = numberSpin(rangeRow, config.hasRange() ? config.rangeMax() : 100.0);
    rangeLayout->addWidget(rangeAuto);
    rangeLayout->addWidget(new QLabel(tr("Min"), rangeRow));
    rangeLayout->addWidget(minSpin, 1);
    rangeLayout->addWidget(new QLabel(tr("Max"), rangeRow));
    rangeLayout->addWidget(maxSpin, 1);
    form->addRow(tr("Range:"), rangeRow);
    rows["range"] = rangeRow;

    auto *xRangeRow = new QWidget(this);
    auto *xRangeLayout = new QHBoxLayout(xRangeRow);
    xRangeLayout->setContentsMargins(0, 0, 0, 0);
    xRangeAuto = new QCheckBox(tr("Auto (fit the data)"), xRangeRow);
    xRangeAuto->setChecked(!config.hasXRange());
    xMinSpin = numberSpin(xRangeRow, config.hasXRange() ? config.xRangeMin() : 0.0);
    xMaxSpin = numberSpin(xRangeRow, config.hasXRange() ? config.xRangeMax() : 100.0);
    xRangeLayout->addWidget(xRangeAuto);
    xRangeLayout->addWidget(new QLabel(tr("Min"), xRangeRow));
    xRangeLayout->addWidget(xMinSpin, 1);
    xRangeLayout->addWidget(new QLabel(tr("Max"), xRangeRow));
    xRangeLayout->addWidget(xMaxSpin, 1);
    form->addRow(tr("X range:"), xRangeRow);
    rows["xRange"] = xRangeRow;
    connect(xRangeAuto, &QCheckBox::toggled, this, [this](bool autoRange) {
        xMinSpin->setEnabled(!autoRange);
        xMaxSpin->setEnabled(!autoRange);
    });
    xMinSpin->setEnabled(!xRangeAuto->isChecked());
    xMaxSpin->setEnabled(!xRangeAuto->isChecked());

    binSpin = numberSpin(this, config.binWidth());
    binSpin->setRange(0.0, 1e9);
    binSpin->setDecimals(4);
    binSpin->setSpecialValueText(tr("Auto (fit the values)"));
    form->addRow(tr("Bin width:"), binSpin);
    rows["binWidth"] = binSpin;
    connect(rangeAuto, &QCheckBox::toggled, this, [this](bool autoRange) {
        minSpin->setEnabled(!autoRange);
        maxSpin->setEnabled(!autoRange);
        if (autoRange) updateSignal(); //show the DBC's range in the boxes
    });
    minSpin->setEnabled(!rangeAuto->isChecked());
    maxSpin->setEnabled(!rangeAuto->isChecked());

    sparklineCheck = new QCheckBox(tr("A small line of the last seconds under the number"), this);
    sparklineCheck->setChecked(config.sparkline());
    form->addRow(tr("Sparkline:"), sparklineCheck);
    rows["sparkline"] = sparklineCheck;

    secondsSpin = new QSpinBox(this);
    secondsSpin->setRange(1, 3600);
    secondsSpin->setSuffix(tr(" s"));
    secondsSpin->setValue(config.windowSeconds());
    form->addRow(tr("Time shown:"), secondsSpin);
    rows["seconds"] = secondsSpin;
    connect(sparklineCheck, &QCheckBox::toggled, this, [this](bool on) {
        if (currentType() == "value") secondsSpin->setEnabled(on);
    });

    compassPointsCheck = new QCheckBox(tr("N, E, S and W round the ring (else degrees)"), this);
    compassPointsCheck->setChecked(config.compassPoints());
    form->addRow(tr("Scale:"), compassPointsCheck);
    rows["compassPoints"] = compassPointsCheck;

    sweepSpin = new QSpinBox(this);
    sweepSpin->setRange(90, 330);
    sweepSpin->setSingleStep(10);
    sweepSpin->setSuffix(QStringLiteral("°"));
    sweepSpin->setValue(config.sweep());
    form->addRow(tr("Dial sweep:"), sweepSpin);
    rows["sweep"] = sweepSpin;

    orientationBox = new QComboBox(this);
    orientationBox->addItem(tr("Horizontal"), false);
    orientationBox->addItem(tr("Vertical"), true);
    orientationBox->setCurrentIndex(config.vertical() ? 1 : 0);
    form->addRow(tr("Orientation:"), orientationBox);
    rows["orientation"] = orientationBox;

    smoothCheck = new QCheckBox(tr("Slide to new values instead of jumping"), this);
    smoothCheck->setChecked(config.smooth());
    form->addRow(tr("Motion:"), smoothCheck);
    rows["smooth"] = smoothCheck;

    litButton = new QPushButton(this);
    paintSwatch(litButton, lit);
    form->addRow(tr("Lit colour:"), litButton);
    rows["lit"] = litButton;
    connect(litButton, &QPushButton::clicked, this, &DashWidgetDialog::chooseLitColour);

    showValueCheck = new QCheckBox(tr("Write the value under the lamp"), this);
    showValueCheck->setChecked(config.showValue());
    form->addRow(tr("Value:"), showValueCheck);
    rows["showValue"] = showValueCheck;

    presentOnlyCheck = new QCheckBox(tr("Only codes still present"), this);
    presentOnlyCheck->setChecked(config.presentOnly());
    form->addRow(tr("Show:"), presentOnlyCheck);
    rows["presentOnly"] = presentOnlyCheck;
    dtcSourceBox = new QComboBox(this);
    dtcSourceBox->addItem(tr("All (OBD-II, UDS, KWP2000, J1939)"), "all");
    dtcSourceBox->addItem(tr("OBD-II only (Mode 03, 07, 0A)"), "obd");
    dtcSourceBox->addItem(tr("UDS only (19 02)"), "uds");
    dtcSourceBox->addItem(tr("KWP2000 only (18)"), "kwp");
    dtcSourceBox->addItem(tr("J1939 only (DM1, DM2)"), "j1939");
    dtcSourceBox->addItem(tr("Broadcast codes only (DTC Settings)"), "broadcast");
    dtcSourceBox->setCurrentIndex(std::max(0, dtcSourceBox->findData(config.dtcSource())));
    form->addRow(tr("Codes from:"), dtcSourceBox);
    rows["dtcSource"] = dtcSourceBox;

    triggerEventsCheck = new QCheckBox(tr("Triggers acting"), this);
    triggerEventsCheck->setChecked(config.showTriggerEvents());
    form->addRow(tr("List:"), triggerEventsCheck);
    rows["triggerEvents"] = triggerEventsCheck;
    dtcEventsCheck = new QCheckBox(tr("DTCs appearing and going"), this);
    dtcEventsCheck->setChecked(config.showDtcEvents());
    form->addRow(QString(), dtcEventsCheck);
    rows["dtcEvents"] = dtcEventsCheck;
    controlEventsCheck = new QCheckBox(tr("Frames the controls send, and arming"), this);
    controlEventsCheck->setChecked(config.showControlEvents());
    form->addRow(QString(), controlEventsCheck);
    rows["controlEvents"] = controlEventsCheck;

    //button and toggle: a number in the signal's unit, or a name from its value table
    const QString valueTip = tr("A number in the signal's unit (12.5), or a name from its value table (On)");
    pressEdit = new QLineEdit(config.pressValue(), this);
    pressEdit->setToolTip(valueTip);
    form->addRow(tr("Sends:"), pressEdit);
    rows["pressValue"] = pressEdit;
    releaseEdit = new QLineEdit(config.releaseValue(), this);
    releaseEdit->setPlaceholderText(tr("nothing: one frame per click"));
    releaseEdit->setToolTip(tr("With a value here the button is held: it sends its value when pressed and this one "
                               "when let go"));
    form->addRow(tr("When let go:"), releaseEdit);
    rows["releaseValue"] = releaseEdit;
    onEdit = new QLineEdit(config.onValue(), this);
    onEdit->setToolTip(valueTip);
    form->addRow(tr("On value:"), onEdit);
    rows["onValue"] = onEdit;
    offEdit = new QLineEdit(config.offValue(), this);
    offEdit->setToolTip(valueTip);
    form->addRow(tr("Off value:"), offEdit);
    rows["offValue"] = offEdit;
    //slider and number box
    stepSpin = new QDoubleSpinBox(this);
    stepSpin->setRange(0.0, 1e9);
    stepSpin->setDecimals(6);
    stepSpin->setSpecialValueText(tr("The DBC's factor"));
    stepSpin->setValue(config.step());
    form->addRow(tr("Step:"), stepSpin);
    rows["step"] = stepSpin;
    sendModeBox = new QComboBox(this);
    sendModeBox->addItem(tr("Once, when let go"), false);
    sendModeBox->addItem(tr("Again and again while held"), true);
    sendModeBox->setCurrentIndex(config.sendWhileHeld() ? 1 : 0);
    form->addRow(tr("Sends:"), sendModeBox);
    rows["sendMode"] = sendModeBox;
    holdRateSpin = new QSpinBox(this);
    holdRateSpin->setRange(1, DashSender::ControlRate);
    holdRateSpin->setSuffix(tr(" times a second"));
    holdRateSpin->setValue(config.holdRate());
    form->addRow(tr("While held:"), holdRateSpin);
    rows["holdRate"] = holdRateSpin;
    connect(sendModeBox, &QComboBox::currentIndexChanged, this,
            [this]() { holdRateSpin->setEnabled(sendModeBox->currentData().toBool()); });
    holdRateSpin->setEnabled(config.sendWhileHeld());
    //keep-alive
    intervalSpin = new QSpinBox(this);
    intervalSpin->setRange(1000 / DashSender::ControlRate, 60000);
    intervalSpin->setSingleStep(100);
    intervalSpin->setSuffix(tr(" ms"));
    intervalSpin->setValue(config.intervalMs());
    form->addRow(tr("Every:"), intervalSpin);
    rows["interval"] = intervalSpin;
    valuesTable = new QTableWidget(0, 2, this);
    valuesTable->setHorizontalHeaderLabels({tr("Signal"), tr("Value")});
    valuesTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    valuesTable->verticalHeader()->hide();
    valuesTable->setMaximumHeight(130);
    valuesTable->setToolTip(tr("A number or a value name for each signal; leave one blank to keep it as the base has "
                               "it, or write counter for one that goes up by one step each frame"));
    form->addRow(tr("Values:"), valuesTable);
    rows["values"] = valuesTable;
    for (int i = 0; i < config.signalRefs.size(); i++)
    {
        SignalRef plain = config.signalRefs[i];
        plain.bus = -1;
        keptValues[plain.fullName()] = config.sendValues().value(i);
    }

    confirmCheck = new QCheckBox(tr("Ask before sending (held controls: once each time the controls are armed; a "
                                    "keep-alive: each time it starts)"), this);
    confirmCheck->setChecked(config.confirmSend());
    form->addRow(QString(), confirmCheck);
    rows["confirm"] = confirmCheck;
    otherSignalsLabel = new QLabel(this);
    otherSignalsLabel->setWordWrap(true);
    form->addRow(tr("Other signals:"), otherSignalsLabel);
    rows["otherSignals"] = otherSignalsLabel;

    viewBox = new QComboBox(this);
    viewBox->addItem(tr("Bits (a row per byte)"), false);
    viewBox->addItem(tr("Hex bytes"), true);
    viewBox->setCurrentIndex(config.hexView() ? 1 : 0);
    form->addRow(tr("Show as:"), viewBox);
    rows["view"] = viewBox;
    fadeSpin = new QSpinBox(this);
    fadeSpin->setRange(0, 10000);
    fadeSpin->setSingleStep(250);
    fadeSpin->setSuffix(tr(" ms"));
    fadeSpin->setSpecialValueText(tr("Off"));
    fadeSpin->setValue(config.fadeMs());
    fadeSpin->setToolTip(tr("How long a bit that changed stays lit"));
    form->addRow(tr("Changes fade over:"), fadeSpin);
    rows["fade"] = fadeSpin;
    bitOrderBox = new QComboBox(this);
    bitOrderBox->addItem(tr("Bit 7 on the left"), false);
    bitOrderBox->addItem(tr("Bit 0 on the left"), true);
    bitOrderBox->setCurrentIndex(config.lsbFirst() ? 1 : 0);
    form->addRow(tr("Bit order:"), bitOrderBox);
    rows["bitOrder"] = bitOrderBox;

    periodsSpin = new QSpinBox(this);
    periodsSpin->setRange(1, 100);
    periodsSpin->setSuffix(tr(" periods"));
    periodsSpin->setValue(config.missingPeriods());
    form->addRow(tr("Missing after:"), periodsSpin);
    rows["missingPeriods"] = periodsSpin;
    expectedSpin = new QSpinBox(this);
    expectedSpin->setRange(0, 3600000);
    expectedSpin->setSingleStep(10);
    expectedSpin->setSuffix(tr(" ms"));
    expectedSpin->setSpecialValueText(tr("Auto (the average seen)"));
    expectedSpin->setValue(config.expectedMs());
    form->addRow(tr("Period:"), expectedSpin);
    rows["expectedMs"] = expectedSpin;

    labelsEdit = new QPlainTextEdit(this);
    labelsEdit->setPlaceholderText(tr("One label per line: bit 0 first (or the first signal). "
                                      "Leave a line empty for the DBC's name."));
    labelsEdit->setPlainText(config.bitLabels().join("\n"));
    labelsEdit->setMaximumHeight(110);
    form->addRow(tr("Labels:"), labelsEdit);
    rows["labels"] = labelsEdit;
    activeLowCheck = new QCheckBox(tr("Lit when the bit is 0 (active low)"), this);
    activeLowCheck->setChecked(config.activeLow());
    form->addRow(tr("Active:"), activeLowCheck);
    rows["activeLow"] = activeLowCheck;
    columnsSpin = new QSpinBox(this);
    columnsSpin->setRange(0, 32);
    columnsSpin->setSpecialValueText(tr("Auto"));
    columnsSpin->setValue(config.flagColumns());
    form->addRow(tr("Lamps per row:"), columnsSpin);
    rows["columns"] = columnsSpin;

    auto *zoneBox = new QWidget(this);
    auto *zoneLayout = new QVBoxLayout(zoneBox);
    zoneLayout->setContentsMargins(0, 0, 0, 0);
    zoneHint = new QLabel(zoneBox);
    zoneHint->setWordWrap(true);
    zoneEdit = new DashZoneEditor(zoneBox);
    zoneEdit->setZones(config.zones());
    zoneLayout->addWidget(zoneHint);
    zoneLayout->addWidget(zoneEdit);
    form->addRow(tr("Colour zones:"), zoneBox);
    rows["zones"] = zoneBox;

    staleSpin = new QSpinBox(this);
    staleSpin->setRange(0, 600000);
    staleSpin->setSingleStep(500);
    staleSpin->setSuffix(tr(" ms"));
    staleSpin->setSpecialValueText(tr("Never"));
    staleSpin->setValue(config.staleMs);
    staleSpin->setToolTip(tr("Grey the widget out when no new value has come for this long"));
    form->addRow(tr("Stale after:"), staleSpin);
    rows["stale"] = staleSpin;

    auto makeSpin = [this](QWidget *parent, int min, int max, int value) {
        auto *spin = new QSpinBox(parent);
        spin->setRange(min, max);
        spin->setValue(value);
        return spin;
    };
    auto *placeRow = new QWidget(this);
    auto *placeLayout = new QHBoxLayout(placeRow);
    placeLayout->setContentsMargins(0, 0, 0, 0);
    xSpin = makeSpin(placeRow, 0, pageColumns - 1, config.x);
    ySpin = makeSpin(placeRow, 0, 999, config.y);
    wSpin = makeSpin(placeRow, 1, pageColumns, config.w);
    hSpin = makeSpin(placeRow, 1, 99, config.h);
    placeLayout->addWidget(new QLabel(tr("Column"), placeRow));
    placeLayout->addWidget(xSpin);
    placeLayout->addWidget(new QLabel(tr("Row"), placeRow));
    placeLayout->addWidget(ySpin);
    placeLayout->addWidget(new QLabel(tr("Width"), placeRow));
    placeLayout->addWidget(wSpin);
    placeLayout->addWidget(new QLabel(tr("Height"), placeRow));
    placeLayout->addWidget(hSpin);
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
    connect(typeBox, &QComboBox::currentIndexChanged, this, &DashWidgetDialog::updateRows);
    connect(busBox, &QComboBox::currentIndexChanged, this, &DashWidgetDialog::updateSignal);
    connect(busBox, &QComboBox::currentIndexChanged, this, [this]() { otherSignalsLabel->setText(otherSignalsText()); });

    signal = config.signalRefs.isEmpty() ? SignalRef() : config.signalRefs.first();
    for (SignalRef ref : config.signalRefs)
    {
        ref.bus = -1; //the bus box sets it for all of them
        if (!graphSignals.contains(ref)) graphSignals.append(ref);
    }
    updateSignalList();
    busBox->setCurrentIndex(std::max(0, busBox->findData(config.type == "rawmessage" || config.type == "msgrate" ? message.bus : signal.bus)));
    typeBox->setCurrentIndex(std::max(0, typeBox->findData(config.type)));
    updateSignal();
    updateRows();
}

QString DashWidgetDialog::currentType() const
{
    return typeBox->currentData().toString();
}

void DashWidgetDialog::setType(const QString &type)
{
    int idx = typeBox->findData(type);
    if (idx >= 0) typeBox->setCurrentIndex(idx);
}

bool DashWidgetDialog::isRowShown(const QString &setting) const
{
    QWidget *field = rows.value(setting);
    return field && form->isRowVisible(field);
}

void DashWidgetDialog::updateRows()
{
    const QString type = currentType();
    const bool dial = type == "gauge" || type == "bar";
    const bool graph = type == "graph";
    const bool multi = DashWidget::takesSignalList(type);
    const bool msg = type == "rawmessage" || type == "msgrate";
    //a graph, table, cell grid ... shows a list of signals; carry the signal across when switching to or from one
    if (multi && graphSignals.isEmpty() && signal.isValid())
    {
        SignalRef plain = signal;
        plain.bus = -1;
        graphSignals.append(plain);
        updateSignalList();
    }
    if (!multi && !signal.isValid() && !graphSignals.isEmpty()) signal = graphSignals.first();
    const bool isLabel = type == "label";
    const bool dtc = type == "dtclist" || type == "eventlog" || isLabel; //no signal
    form->setRowVisible(rows["signal"], !multi && !dtc && !msg);
    form->setRowVisible(rows["title"], !isLabel);
    form->setRowVisible(rows["text"], isLabel);
    form->setRowVisible(rows["textSize"], isLabel);
    form->setRowVisible(rows["align"], isLabel);
    form->setRowVisible(rows["textColour"], isLabel);
    form->setRowVisible(rows["needles"], type == "gauge");
    form->setRowVisible(rows["sparkline"], type == "value");
    form->setRowVisible(rows["compassPoints"], type == "compass");
    form->setRowVisible(rows["signals"], multi);
    form->setRowVisible(rows["message"], msg);
    form->setRowVisible(rows["bus"], !dtc);
    busBox->setItemText(0, msg ? tr("Any bus") : tr("Same as its DBC file"));
    form->setRowVisible(rows["pattern"], type == "cells");
    if (type == "cells" && patternEdit->text().isEmpty() && !graphSignals.isEmpty()) //a starting point to edit
        patternEdit->setText(patternFor(graphSignals.first()));
    form->setRowVisible(rows["seconds"], DashWidget::keepsHistory(type) || type == "msgrate" || type == "value");
    secondsSpin->setEnabled(type != "value" || sparklineCheck->isChecked());
    if (auto *secondsLabel = qobject_cast<QLabel *>(form->labelForField(rows["seconds"])))
        secondsLabel->setText(type == "xy"      ? tr("Trail:")
                              : type == "value" ? tr("Sparkline over:")
                              : type == "histogram" || type == "stats" || type == "msgrate" ? tr("Over the last:")
                                                                                            : tr("Time shown:"));
    if (!original.extra.contains("seconds")) //each type's default
    {
        DashWidgetConfig defaults;
        defaults.type = type;
        secondsSpin->setValue(defaults.windowSeconds());
    }
    form->setRowVisible(rows["decimals"], !dtc && type != "rawmessage" && type != "flags");
    form->setRowVisible(rows["unit"], !graph && !dtc && !msg && type != "flags" && type != "xy" && type != "timeline");
    form->setRowVisible(rows["zones"], !graph && !dtc && !msg && type != "flags" && type != "xy");
    form->setRowVisible(rows["view"], type == "rawmessage");
    form->setRowVisible(rows["fade"], type == "rawmessage");
    form->setRowVisible(rows["bitOrder"], type == "rawmessage");
    form->setRowVisible(rows["missingPeriods"], type == "msgrate");
    form->setRowVisible(rows["expectedMs"], type == "msgrate");
    form->setRowVisible(rows["labels"], type == "flags");
    form->setRowVisible(rows["activeLow"], type == "flags");
    form->setRowVisible(rows["columns"], type == "flags" || type == "cells");
    if (auto *label = qobject_cast<QLabel *>(form->labelForField(rows["columns"])))
        label->setText(type == "cells" ? tr("Cells per row:") : tr("Lamps per row:"));
    form->setRowVisible(rows["xRange"], type == "xy");
    form->setRowVisible(rows["binWidth"], type == "histogram");
    form->setRowVisible(rows["stale"], !dtc);
    form->setRowVisible(rows["presentOnly"], type == "dtclist");
    form->setRowVisible(rows["dtcSource"], type == "dtclist");
    form->setRowVisible(rows["triggerEvents"], type == "eventlog");
    form->setRowVisible(rows["dtcEvents"], type == "eventlog");
    form->setRowVisible(rows["controlEvents"], type == "eventlog");
    const bool control = DashWidgetConfig::isControlType(type);
    const bool valueControl = type == "slider" || type == "numberbox";
    form->setRowVisible(rows["step"], valueControl);
    form->setRowVisible(rows["sendMode"], valueControl);
    form->setRowVisible(rows["holdRate"], valueControl);
    form->setRowVisible(rows["interval"], type == "periodic");
    form->setRowVisible(rows["values"], type == "periodic");
    form->setRowVisible(rows["pressValue"], type == "button");
    form->setRowVisible(rows["releaseValue"], type == "button");
    form->setRowVisible(rows["onValue"], type == "toggle");
    form->setRowVisible(rows["offValue"], type == "toggle");
    form->setRowVisible(rows["confirm"], control);
    form->setRowVisible(rows["otherSignals"], control);
    if (control)
    {
        form->setRowVisible(rows["zones"], false);
        form->setRowVisible(rows["stale"], false);
        form->setRowVisible(rows["decimals"], type != "button" && type != "periodic"); //the values it shows
        form->setRowVisible(rows["unit"], type != "button" && type != "periodic");
        if (auto *label = qobject_cast<QLabel *>(form->labelForField(rows["bus"])))
            label->setText(tr("Sends on bus:"));
        otherSignalsLabel->setText(otherSignalsText());
    }
    else if (auto *label = qobject_cast<QLabel *>(form->labelForField(rows["bus"])))
        label->setText(tr("Bus:"));
    form->setRowVisible(rows["range"], dial || graph || type == "cells" || type == "xy" || valueControl);
    if (auto *label = qobject_cast<QLabel *>(form->labelForField(rows["range"])))
        label->setText(type == "xy" ? tr("Y range:") : tr("Range:"));
    form->setRowVisible(rows["sweep"], type == "gauge");
    form->setRowVisible(rows["orientation"], type == "bar");
    form->setRowVisible(rows["smooth"], dial || type == "compass");
    form->setRowVisible(rows["lit"], type == "indicator" || type == "flags");
    form->setRowVisible(rows["showValue"], type == "indicator");
    if (type == "indicator")
        zoneHint->setText(tr("Without zones the lamp lights in the lit colour whenever the value isn't 0. With zones "
                             "it lights in the colour of the zone the value is in, and stays dark outside them. "
                             "For a single value, make From and To the same."));
    else if (dial)
        zoneHint->setText(tr("Coloured bands on the scale; the value takes the colour of the zone it's in."));
    else if (type == "cells")
        zoneHint->setText(tr("Each cell's bar takes the colour of the zone its value is in."));
    else if (type == "timeline")
        zoneHint->setText(tr("A state takes the colour of the zone its value is in; without one, a colour of its own."));
    else if (type == "histogram")
        zoneHint->setText(tr("Each bar takes the colour of the zone its middle is in."));
    else if (type == "compass")
        zoneHint->setText(tr("Bands on the ring in degrees, clockwise from the top (350 to 370 crosses 0); the needle "
                             "takes the colour of the zone the value is in."));
    else
        zoneHint->setText(tr("The value takes the colour of the zone it's in."));
    updateSignal();
    adjustSize();
}

void DashWidgetDialog::setExtraNeedle(int index, const SignalRef &ref)
{
    if (index < 0 || index > 1) return;
    needleRefs[index] = ref;
    needleRefs[index].bus = -1;
    updateSignal();
}

QList<SignalRef> DashWidgetDialog::extraNeedles() const
{
    QList<SignalRef> list;
    for (const SignalRef &ref : needleRefs)
        if (ref.isValid()) list.append(ref);
    return list;
}

void DashWidgetDialog::setLabelText(const QString &text)
{
    labelTextEdit->setPlainText(text);
}

int DashWidgetDialog::applyPattern(const QString &pattern)
{
    patternEdit->setText(pattern);
    const QList<SignalRef> found = matchSignals(pattern, dbcHandler);
    if (found.isEmpty())
    {
        patternLabel->setText(tr("none match"));
        return 0;
    }
    graphSignals = found;
    patternLabel->setText(found.size() == 1 ? tr("1 signal") : tr("%1 signals").arg(found.size()));
    updateSignalList();
    return int(found.size());
}

void DashWidgetDialog::updateSignalList()
{
    signalList->clear();
    for (const SignalRef &ref : graphSignals) signalList->addItem(ref.fullName());
    updateValuesTable();
    updateSignal();
}

void DashWidgetDialog::updateValuesTable()
{
    if (!valuesTable) return;
    for (int row = 0; row < valuesTable->rowCount(); row++) //what was typed, before the rows change
    {
        const QTableWidgetItem *name = valuesTable->item(row, 0);
        const QTableWidgetItem *value = valuesTable->item(row, 1);
        if (name) keptValues[name->text()] = value ? value->text().trimmed() : QString();
    }
    valuesTable->setRowCount(0);
    for (const SignalRef &ref : graphSignals)
    {
        const int row = valuesTable->rowCount();
        valuesTable->insertRow(row);
        auto *name = new QTableWidgetItem(ref.fullName());
        name->setFlags(name->flags() & ~Qt::ItemIsEditable);
        valuesTable->setItem(row, 0, name);
        valuesTable->setItem(row, 1, new QTableWidgetItem(keptValues.value(ref.fullName())));
    }
}

QStringList DashWidgetDialog::sendValueList() const
{
    QStringList values;
    for (int row = 0; row < valuesTable->rowCount(); row++)
    {
        const QTableWidgetItem *value = valuesTable->item(row, 1);
        values << (value ? value->text().trimmed() : QString());
    }
    return values;
}

void DashWidgetDialog::setSendValue(int row, const QString &value)
{
    if (row < 0 || row >= valuesTable->rowCount()) return;
    valuesTable->setItem(row, 1, new QTableWidgetItem(value));
}

QList<SignalRef> DashWidgetDialog::graphSignalList() const
{
    return graphSignals;
}

void DashWidgetDialog::setSignal(const SignalRef &ref)
{
    signal = ref;
    updateSignal();
}

void DashWidgetDialog::chooseSignal()
{
    SignalPickerDialog picker(dbcHandler, this);
    picker.setDerivedSignals(derivedList);
    picker.setCurrent(signal);
    if (picker.exec() != QDialog::Accepted) return;
    SignalRef chosen = picker.selected();
    if (!chosen.isValid()) return;
    setSignal(chosen);
}

void DashWidgetDialog::chooseLitColour()
{
    QColor chosen = QColorDialog::getColor(lit, this, tr("Lit Colour"));
    if (!chosen.isValid()) return;
    lit = chosen;
    paintSwatch(litButton, lit);
}

bool DashWidgetDialog::usesMessage() const
{
    return currentType() == "rawmessage" || currentType() == "msgrate";
}

void DashWidgetDialog::setMessage(const MessageRef &ref)
{
    message = ref;
    if (ref.isValid() && ref.bus >= 0)
    {
        if (busBox->findData(ref.bus) < 0) busBox->addItem(tr("Bus %1 only").arg(ref.bus), ref.bus);
        busBox->setCurrentIndex(busBox->findData(ref.bus));
    }
    else if (ref.isValid()) busBox->setCurrentIndex(0);
    updateSignal();
}

MessageRef DashWidgetDialog::currentMessage() const
{
    if (!message.isValid()) return MessageRef();
    return MessageRef::of(message.id, busBox->currentData().toInt());
}

void DashWidgetDialog::chooseMessage()
{
    MessagePickerDialog picker(dbcHandler, seenMessages, numBuses, this);
    picker.setCurrent(currentMessage());
    if (picker.exec() != QDialog::Accepted || !picker.selected().isValid()) return;
    setMessage(picker.selected());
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
    for (int i = 0; i < 2; i++)
        needleLabels[i]->setText(needleRefs[i].isValid() ? needleRefs[i].fullName().toHtmlEscaped() : tr("<i>none</i>"));
    const MessageRef msgNow = currentMessage();
    messageLabel->setText(!msgNow.isValid() ? tr("<i>none</i>")
                          : (hub ? hub->messageTitle(msgNow) : msgNow.fullName()).toHtmlEscaped());
    if (usesMessage()) titleEdit->setPlaceholderText(hub ? hub->messageTitle(msgNow) : msgNow.fullName());

    //the DBC's unit and range, when the hub knows the signal (it does for the widget's own signal)
    SignalInfo info;
    if (hub && signal.isValid())
    {
        SignalRef current = signal;
        current.bus = busBox->currentData().toInt();
        SignalValue v = hub->value(current);
        if (!v.found) v = hub->value(signal);
        info = v.info;
    }
    unitEdit->setPlaceholderText(info.unit.isEmpty() ? tr("from the DBC") : info.unit);

    DashWidgetConfig noRange;
    double lo, hi;
    DashFormat::range(noRange, info, &lo, &hi);
    const bool graph = currentType() == "graph" || currentType() == "cells" || currentType() == "xy";
    rangeAuto->setText(graph ? tr("Auto (fit the data)") : tr("From the DBC (%1 to %2)").arg(lo).arg(hi));
    if (rangeAuto->isChecked() && !graph)
    {
        minSpin->setValue(lo);
        maxSpin->setValue(hi);
    }
    zoneEdit->setRangeHint(lo, hi);
    const bool multi = DashWidget::takesSignalList(currentType());
    const bool needsNone = currentType() == "dtclist" || currentType() == "eventlog" || currentType() == "label";
    bool ok = needsNone || (multi ? !graphSignals.isEmpty() : signal.isValid());
    if (currentType() == "xy") ok = graphSignals.size() == 2;
    if (usesMessage()) ok = message.isValid();
    buttons->button(QDialogButtonBox::Ok)->setEnabled(ok);
}

DashWidgetConfig DashWidgetDialog::config() const
{
    DashWidgetConfig cfg = original;
    const QString type = currentType();
    cfg.type = type;
    const int bus = busBox->currentData().toInt();
    cfg.signalRefs.clear();
    if (type == "label")
    {
        cfg.setLabelText(labelTextEdit->toPlainText());
        cfg.setTextSize(textSizeSpin->value());
        cfg.setTextAlign(alignBox->currentData().toString());
        cfg.setLabelColour(labelCol);
    }
    else if (type == "eventlog")
    {
        cfg.setShowTriggerEvents(triggerEventsCheck->isChecked());
        cfg.setShowDtcEvents(dtcEventsCheck->isChecked());
        cfg.setShowControlEvents(controlEventsCheck->isChecked());
    }
    else if (type == "periodic")
    {
        for (SignalRef ref : graphSignals)
        {
            if (!ref.derived) ref.bus = bus;
            cfg.signalRefs.append(ref);
        }
        cfg.setSendValues(sendValueList());
        cfg.setIntervalMs(intervalSpin->value());
        cfg.setConfirmSend(confirmCheck->isChecked());
    }
    else if (type == "slider" || type == "numberbox")
    {
        SignalRef ref = signal;
        if (!ref.derived) ref.bus = bus;
        if (ref.isValid()) cfg.signalRefs.append(ref);
        if (rangeAuto->isChecked()) cfg.clearRange();
        else cfg.setRange(minSpin->value(), maxSpin->value());
        cfg.setStep(stepSpin->value());
        cfg.setSendWhileHeld(sendModeBox->currentData().toBool());
        cfg.setHoldRate(holdRateSpin->value());
        cfg.setConfirmSend(confirmCheck->isChecked());
    }
    else if (type == "button" || type == "toggle")
    {
        SignalRef ref = signal;
        if (!ref.derived) ref.bus = bus;
        if (ref.isValid()) cfg.signalRefs.append(ref);
        if (type == "button")
        {
            cfg.setPressValue(pressEdit->text());
            cfg.setReleaseValue(releaseEdit->text());
        }
        else
        {
            cfg.setOnValue(onEdit->text());
            cfg.setOffValue(offEdit->text());
        }
        cfg.setConfirmSend(confirmCheck->isChecked());
    }
    else if (type == "dtclist")
    {
        cfg.setPresentOnly(presentOnlyCheck->isChecked());
        cfg.setDtcSource(dtcSourceBox->currentData().toString());
    }
    else if (type == "rawmessage" || type == "msgrate")
    {
        cfg.setMessageRef(currentMessage());
        if (type == "rawmessage")
        {
            cfg.setHexView(viewBox->currentData().toBool());
            cfg.setFadeMs(fadeSpin->value());
            cfg.setLsbFirst(bitOrderBox->currentData().toBool());
        }
        else
        {
            cfg.setMissingPeriods(periodsSpin->value());
            cfg.setExpectedMs(expectedSpin->value());
        }
    }
    else if (DashWidget::takesSignalList(type))
    {
        for (SignalRef ref : graphSignals)
        {
            if (!ref.derived) ref.bus = bus;
            cfg.signalRefs.append(ref);
        }
    }
    else
    {
        SignalRef ref = signal;
        if (!ref.derived) ref.bus = bus;
        if (ref.isValid()) cfg.signalRefs.append(ref);
        if (type == "gauge" && ref.isValid())
        {
            for (SignalRef needle : extraNeedles())
            {
                if (!needle.derived) needle.bus = bus;
                if (!cfg.signalRefs.contains(needle)) cfg.signalRefs.append(needle);
            }
        }
    }
    if (type == "value")
    {
        cfg.setSparkline(sparklineCheck->isChecked());
        if (sparklineCheck->isChecked()) cfg.setWindowSeconds(secondsSpin->value());
    }
    if (type == "compass")
    {
        cfg.setSmooth(smoothCheck->isChecked());
        cfg.setCompassPoints(compassPointsCheck->isChecked());
    }
    if (type == "graph" || type == "cells" || type == "xy")
    {
        if (rangeAuto->isChecked()) cfg.clearRange();
        else cfg.setRange(minSpin->value(), maxSpin->value());
    }
    if (type == "xy")
    {
        if (xRangeAuto->isChecked()) cfg.clearXRange();
        else cfg.setXRange(xMinSpin->value(), xMaxSpin->value());
    }
    if (type == "cells")
    {
        cfg.setSignalPattern(patternEdit->text());
        cfg.setFlagColumns(columnsSpin->value());
    }
    if (type == "histogram") cfg.setBinWidth(binSpin->value());
    if (DashWidget::keepsHistory(type) || type == "msgrate") cfg.setWindowSeconds(secondsSpin->value());
    if (type == "flags")
    {
        cfg.setLitColour(lit);
        cfg.setBitLabels(labelsEdit->toPlainText().split('\n'));
        cfg.setActiveLow(activeLowCheck->isChecked());
        cfg.setFlagColumns(columnsSpin->value());
    }
    cfg.title = titleEdit->text().trimmed();
    cfg.setDecimals(decimalsSpin->value());
    cfg.setShowUnit(unitCheck->isChecked());
    cfg.setUnitOverride(unitEdit->text().trimmed());
    cfg.setZones(zoneEdit->zones());
    cfg.staleMs = staleSpin->value();
    cfg.setRect(QRect(xSpin->value(), ySpin->value(), wSpin->value(), hSpin->value()));
    if (type == "gauge" || type == "bar")
    {
        if (rangeAuto->isChecked()) cfg.clearRange();
        else cfg.setRange(minSpin->value(), maxSpin->value());
        cfg.setSmooth(smoothCheck->isChecked());
    }
    if (type == "gauge") cfg.setSweep(sweepSpin->value());
    if (type == "bar") cfg.setVertical(orientationBox->currentData().toBool());
    if (type == "indicator")
    {
        cfg.setLitColour(lit);
        cfg.setShowValue(showValueCheck->isChecked());
    }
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
    const QString type = currentType();
    if ((type == "gauge" || type == "bar" || type == "graph" || type == "cells" || type == "xy" || type == "slider"
         || type == "numberbox") && !rangeAuto->isChecked()
        && !(maxSpin->value() > minSpin->value()))
        return tr("Max must be more than Min.");
    if (type == "xy" && !xRangeAuto->isChecked() && !(xMaxSpin->value() > xMinSpin->value()))
        return tr("X range: Max must be more than Min.");
    if (type == "xy" && graphSignals.size() != 2)
        return tr("An XY plot takes two signals: the first for X, the second for Y.");
    if (type == "button" || type == "toggle")
    {
        const DashWidgetConfig cfg = config();
        const SignalRef ref = cfg.signalRefs.isEmpty() ? SignalRef() : cfg.signalRefs.first();
        if (ref.derived) return tr("A control sends a DBC signal: a derived signal can't be sent.");
        if (ref.bus < 0) return tr("Choose the bus the control sends on.");
        //each value has to be one the signal can hold
        DashSender check(hub, dbcHandler);
        const QStringList values = type == "button" ? QStringList{cfg.pressValue(), cfg.releaseValue()}
                                                    : QStringList{cfg.onValue(), cfg.offValue()};
        for (int i = 0; i < values.size(); i++)
        {
            if (values[i].isEmpty())
            {
                if (type == "button" && i == 1) continue; //no release value: sends once per click
                return tr("Fill in the value to send.");
            }
            ControlSend request;
            request.ref = ref;
            request.valueText = values[i];
            const ControlFrame built = check.build(request);
            if (!built.ok) return built.error;
        }
    }
    if (type == "slider" || type == "numberbox")
    {
        const DashWidgetConfig cfg = config();
        const SignalRef ref = cfg.signalRefs.isEmpty() ? SignalRef() : cfg.signalRefs.first();
        if (ref.derived) return tr("A control sends a DBC signal: a derived signal can't be sent.");
        if (ref.bus < 0) return tr("Choose the bus the control sends on.");
        //both ends of the range have to be values the signal can hold
        double lo = minSpin->value(), hi = maxSpin->value();
        if (cfg.hasRange())
        {
            lo = cfg.rangeMin();
            hi = cfg.rangeMax();
        }
        DashSender check(hub, dbcHandler);
        for (double end : {lo, hi})
        {
            ControlSend request;
            request.ref = ref;
            request.valueText = QString::number(end, 'g', 12);
            const ControlFrame built = check.build(request);
            if (!built.ok) return tr("The range doesn't fit the signal: %1").arg(built.error);
        }
    }
    if (type == "periodic")
    {
        const DashWidgetConfig cfg = config();
        if (cfg.signalRefs.isEmpty()) return tr("Add a signal of the message to send.");
        for (const SignalRef &ref : cfg.signalRefs)
            if (ref.derived) return tr("A keep-alive sends DBC signals: a derived signal can't be sent.");
        if (cfg.signalRefs.first().bus < 0) return tr("Choose the bus the keep-alive sends on.");
        const ResolvedSignal first = resolveSignal(cfg.signalRefs.first(), dbcHandler);
        for (const SignalRef &ref : cfg.signalRefs)
        {
            const ResolvedSignal resolved = resolveSignal(ref, dbcHandler);
            if (!resolved.ok()) return tr("%1 isn't in the loaded DBC files.").arg(ref.signal);
            if (first.ok() && resolved.message != first.message)
                return tr("All the signals have to be in one message: %1 is in %2, not %3.")
                    .arg(ref.signal, resolved.message->name, first.message->name);
        }
        DashSender check(hub, dbcHandler);
        ControlSend request;
        request.ref = cfg.signalRefs.first();
        request.blankKeepsBase = true;
        QStringList values = cfg.sendValues();
        for (int i = 0; i < cfg.signalRefs.size(); i++)
        {
            if (!KeepAliveWidget::isCounter(values.value(i))) continue;
            //a counter: an integer signal, checked at its lowest value
            const SignalValue v = hub ? hub->value(cfg.signalRefs[i]) : SignalValue();
            if (v.found && (v.info.isFloat || v.info.isString))
                return tr("%1 can't be a counter: it isn't a whole-number signal.").arg(cfg.signalRefs[i].signal);
            values[i].clear(); //the base's value, which is always one the signal can hold
        }
        request.valueText = values.value(0);
        for (int i = 1; i < cfg.signalRefs.size(); i++) request.more.append({cfg.signalRefs[i].signal, values.value(i)});
        const ControlFrame built = check.build(request);
        if (!built.ok) return built.error;
    }
    return QString();
}

QString DashWidgetDialog::otherSignalsText() const
{
    SignalRef ref = currentType() == "periodic" ? graphSignals.value(0) : signal;
    if (!ref.derived) ref.bus = busBox->currentData().toInt();
    if (!ref.isValid() || ref.derived || ref.bus < 0) return QString();
    DashSender check(hub, dbcHandler);
    const QString base = check.baseText(ref);
    if (base.isEmpty()) return tr("The signal isn't in the loaded DBC files.");
    return tr("Kept from %1 (the last frame of this message on the bus, once one has been seen).").arg(base);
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
