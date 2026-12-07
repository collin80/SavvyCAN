#include "dashtriggerdialog.h"
#include "dashexpr.h"
#include "deriveddialog.h"
#include "messagepickerdialog.h"
#include "signalpickerdialog.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QSet>
#include <QSpinBox>
#include <QVBoxLayout>
#include <algorithm>

namespace {
QWidget *fileRow(QWidget *parent, QLineEdit *edit, const QString &title, bool save)
{
    auto *row = new QWidget(parent);
    auto *layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);
    auto *browse = new QPushButton(QObject::tr("Browse..."), row);
    layout->addWidget(edit, 1);
    layout->addWidget(browse);
    QObject::connect(browse, &QPushButton::clicked, row, [edit, title, save, row]() {
        QString path = save ? QFileDialog::getSaveFileName(row, title, edit->text(), QObject::tr("CSV files (*.csv)"))
                            : QFileDialog::getOpenFileName(row, title, edit->text());
        if (!path.isEmpty()) edit->setText(path);
    });
    return row;
}

//the formula's names tied to signals, as the Derived Signals dialog does it
bool bind(DashTrigger &t, DBCHandler *handler, QString *error)
{
    DerivedSignal d;
    d.expression = t.expression;
    d.inputs = t.inputs;
    if (!DerivedSignalsDialog::bindInputs(d, handler, error)) return false;
    t.inputs = d.inputs;
    return true;
}
}

DashTriggerDialog::DashTriggerDialog(const QList<DashTrigger> &triggers, DBCHandler *handler, const QStringList &pageNames,
                             QWidget *parent)
    : QDialog(parent), rows(triggers), dbcHandler(handler)
{
    setWindowTitle(tr("Triggers"));
    auto *layout = new QVBoxLayout(this);
    auto *top = new QHBoxLayout();
    layout->addLayout(top, 1);

    auto *left = new QVBoxLayout();
    list = new QListWidget(this);
    list->setMinimumWidth(170);
    left->addWidget(list, 1);
    auto *listButtons = new QHBoxLayout();
    auto *add = new QPushButton(tr("New"), this);
    auto *remove = new QPushButton(tr("Delete"), this);
    listButtons->addWidget(add);
    listButtons->addWidget(remove);
    left->addLayout(listButtons);
    top->addLayout(left);

    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    editor = new QWidget(scroll);
    scroll->setWidget(editor);
    top->addWidget(scroll, 1);
    auto *editorLayout = new QVBoxLayout(editor);
    editorLayout->setContentsMargins(0, 0, 0, 0);

    //---- condition ----
    auto *conditionBox = new QGroupBox(tr("When"), editor);
    auto *form = new QFormLayout(conditionBox);
    auto *nameRow = new QWidget(conditionBox);
    auto *nameLayout = new QHBoxLayout(nameRow);
    nameLayout->setContentsMargins(0, 0, 0, 0);
    nameEdit = new QLineEdit(nameRow);
    nameEdit->setPlaceholderText(tr("Pack too hot"));
    enabledCheck = new QCheckBox(tr("On"), nameRow);
    nameLayout->addWidget(nameEdit, 1);
    nameLayout->addWidget(enabledCheck);
    form->addRow(tr("Name:"), nameRow);

    auto *kindRow = new QWidget(conditionBox);
    auto *kindLayout = new QHBoxLayout(kindRow);
    kindLayout->setContentsMargins(0, 0, 0, 0);
    formulaRadio = new QRadioButton(tr("A formula is true"), kindRow);
    dtcRadio = new QRadioButton(tr("A DTC appears"), kindRow);
    missingRadio = new QRadioButton(tr("A message goes missing"), kindRow);
    kindLayout->addWidget(formulaRadio);
    kindLayout->addWidget(dtcRadio);
    kindLayout->addWidget(missingRadio);
    kindLayout->addStretch(1);
    form->addRow(tr("Condition:"), kindRow);

    formulaRow = new QWidget(conditionBox);
    auto *formulaLayout = new QHBoxLayout(formulaRow);
    formulaLayout->setContentsMargins(0, 0, 0, 0);
    formulaEdit = new QLineEdit(formulaRow);
    formulaEdit->setPlaceholderText(tr("Pack_Temp > 55 && Contactor == 1"));
    formulaEdit->setMinimumWidth(300);
    auto *insert = new QPushButton(tr("Insert Signal..."), formulaRow);
    formulaLayout->addWidget(formulaEdit, 1);
    formulaLayout->addWidget(insert);
    form->addRow(tr("Formula:"), formulaRow);
    statusLabel = new QLabel(conditionBox);
    statusLabel->setWordWrap(true);
    form->addRow(QString(), statusLabel);

    dtcRow = new QWidget(conditionBox);
    auto *dtcLayout = new QHBoxLayout(dtcRow);
    dtcLayout->setContentsMargins(0, 0, 0, 0);
    patternEdit = new QLineEdit(dtcRow);
    patternEdit->setPlaceholderText(tr("any code; or P03*, U0100"));
    patternEdit->setToolTip(tr("Codes to watch, separated by commas; * and ? are wildcards. Empty watches every code."));
    newOnlyCheck = new QCheckBox(tr("Only codes not seen before"), dtcRow);
    dtcLayout->addWidget(patternEdit, 1);
    dtcLayout->addWidget(newOnlyCheck);
    form->addRow(tr("Codes:"), dtcRow);

    missingRow = new QWidget(conditionBox);
    auto *missingLayout = new QHBoxLayout(missingRow);
    missingLayout->setContentsMargins(0, 0, 0, 0);
    missingIdEdit = new QLineEdit(missingRow);
    missingIdEdit->setPlaceholderText(tr("ID in hex, such as 1A0"));
    missingBusBox = new QComboBox(missingRow);
    auto *chooseMessage = new QPushButton(tr("Choose..."), missingRow);
    missingLayout->addWidget(missingIdEdit, 1);
    missingLayout->addWidget(missingBusBox);
    missingLayout->addWidget(chooseMessage);
    form->addRow(tr("Message:"), missingRow);
    missingTimeRow = new QWidget(conditionBox);
    auto *missingTimeLayout = new QHBoxLayout(missingTimeRow);
    missingTimeLayout->setContentsMargins(0, 0, 0, 0);
    missingPeriodsSpin = new QSpinBox(missingTimeRow);
    missingPeriodsSpin->setRange(1, 100);
    missingPeriodsSpin->setSuffix(tr(" periods"));
    missingExpectedSpin = new QSpinBox(missingTimeRow);
    missingExpectedSpin->setRange(0, 3600000);
    missingExpectedSpin->setSingleStep(10);
    missingExpectedSpin->setSuffix(tr(" ms"));
    missingExpectedSpin->setSpecialValueText(tr("the average seen"));
    missingTimeLayout->addWidget(new QLabel(tr("No frame for"), missingTimeRow));
    missingTimeLayout->addWidget(missingPeriodsSpin);
    missingTimeLayout->addWidget(new QLabel(tr("of"), missingTimeRow));
    missingTimeLayout->addWidget(missingExpectedSpin, 1);
    form->addRow(tr("Missing:"), missingTimeRow);
    fillBusBox(1);
    connect(chooseMessage, &QPushButton::clicked, this, &DashTriggerDialog::pickMessage);

    whenBox = new QComboBox(conditionBox);
    whenBox->addItem(tr("Once, as it becomes true"), false);
    whenBox->addItem(tr("Again and again while true (at most once a second)"), true);
    form->addRow(tr("Act:"), whenBox);
    holdSpin = new QSpinBox(conditionBox);
    holdSpin->setRange(0, 3600000);
    holdSpin->setSingleStep(100);
    holdSpin->setSuffix(tr(" ms"));
    holdSpin->setSpecialValueText(tr("at once"));
    holdSpin->setToolTip(tr("The condition has to stay true this long first, so a glitch doesn't set it off"));
    form->addRow(tr("True for:"), holdSpin);
    cooldownSpin = new QSpinBox(conditionBox);
    cooldownSpin->setRange(0, 86400000);
    cooldownSpin->setSingleStep(1000);
    cooldownSpin->setSuffix(tr(" ms"));
    cooldownSpin->setSpecialValueText(tr("none"));
    cooldownSpin->setToolTip(tr("Not again for this long after acting"));
    form->addRow(tr("Then wait:"), cooldownSpin);
    editorLayout->addWidget(conditionBox);

    //---- actions ----
    auto *actionBox = new QGroupBox(tr("Then"), editor);
    auto *actions = new QFormLayout(actionBox);
    auto *alertRow = new QWidget(actionBox);
    auto *alertLayout = new QHBoxLayout(alertRow);
    alertLayout->setContentsMargins(0, 0, 0, 0);
    alertCheck = new QCheckBox(tr("Show an alert"), alertRow);
    severityBox = new QComboBox(alertRow);
    severityBox->addItem(tr("Info"), "info");
    severityBox->addItem(tr("Warning"), "warning");
    severityBox->addItem(tr("Alarm"), "alarm");
    soundCheck = new QCheckBox(tr("with a sound"), alertRow);
    alertLayout->addWidget(alertCheck);
    alertLayout->addWidget(severityBox);
    alertLayout->addWidget(soundCheck);
    alertLayout->addStretch(1);
    actions->addRow(tr("Alert:"), alertRow);
    messageEdit = new QLineEdit(actionBox);
    messageEdit->setPlaceholderText(tr("the trigger's name"));
    actions->addRow(tr("Text:"), messageEdit);
    alertSecondsSpin = new QSpinBox(actionBox);
    alertSecondsSpin->setRange(0, 86400);
    alertSecondsSpin->setSuffix(tr(" s"));
    alertSecondsSpin->setSpecialValueText(tr("until acknowledged"));
    actions->addRow(tr("Show it:"), alertSecondsSpin);
    flashCheck = new QCheckBox(tr("Flash the widgets showing its signals (or the DTC lists)"), actionBox);
    actions->addRow(tr("Flash:"), flashCheck);
    markerCheck = new QCheckBox(tr("Add a marker to the log notes"), actionBox);
    actions->addRow(tr("Marker:"), markerCheck);
    pageBox = new QComboBox(actionBox);
    pageBox->addItem(tr("Stay on the page shown"), QString());
    for (const QString &page : pageNames) pageBox->addItem(page, page);
    actions->addRow(tr("Show page:"), pageBox);
    snapshotEdit = new QLineEdit(actionBox);
    snapshotEdit->setPlaceholderText(tr("none"));
    snapshotEdit->setToolTip(tr("Each time, every signal on the dashboard is added to this CSV file"));
    actions->addRow(tr("Snapshot to:"), fileRow(actionBox, snapshotEdit, tr("Snapshot File"), true));
    auto *logRow = new QWidget(actionBox);
    auto *logLayout = new QHBoxLayout(logRow);
    logLayout->setContentsMargins(0, 0, 0, 0);
    loggingBox = new QComboBox(logRow);
    loggingBox->addItem(tr("Leave it"), QString());
    loggingBox->addItem(tr("Start logging to"), "start");
    loggingBox->addItem(tr("Stop logging"), "stop");
    logFileEdit = new QLineEdit(logRow);
    logFileEdit->setPlaceholderText(tr("a CSV log file (a number is added if it exists)"));
    logLayout->addWidget(loggingBox);
    logLayout->addWidget(fileRow(logRow, logFileEdit, tr("Continuous Log File"), true), 1);
    actions->addRow(tr("Continuous log:"), logRow);
    editorLayout->addWidget(actionBox);

    //---- find in log ----
    auto *findBox = new QGroupBox(tr("Try it on the loaded log"), editor);
    auto *findLayout = new QVBoxLayout(findBox);
    auto *findRow = new QHBoxLayout();
    auto *find = new QPushButton(tr("Find in Log"), findBox);
    resultsLabel = new QLabel(tr("Lists every time this trigger would have acted in the frames loaded now. "
                                 "Double-click one to see the dashboard at that moment."), findBox);
    resultsLabel->setWordWrap(true);
    findRow->addWidget(find);
    findRow->addWidget(resultsLabel, 1);
    findLayout->addLayout(findRow);
    resultsList = new QListWidget(findBox);
    resultsList->setMaximumHeight(110);
    findLayout->addWidget(resultsList);
    editorLayout->addWidget(findBox);
    editorLayout->addStretch(1);

    errorLabel = new QLabel(this);
    errorLabel->setStyleSheet("color: #c03c3c;");
    errorLabel->setWordWrap(true);
    errorLabel->hide();
    layout->addWidget(errorLabel);
    buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    layout->addWidget(buttons);

    connect(buttons, &QDialogButtonBox::accepted, this, &DashTriggerDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(add, &QPushButton::clicked, this, &DashTriggerDialog::addTrigger);
    connect(remove, &QPushButton::clicked, this, &DashTriggerDialog::removeCurrent);
    connect(insert, &QPushButton::clicked, this, &DashTriggerDialog::pickSignal);
    connect(find, &QPushButton::clicked, this, &DashTriggerDialog::findInLog);
    connect(resultsList, &QListWidget::itemDoubleClicked, this,
            [this](QListWidgetItem *item) { reviewResult(resultsList->row(item)); });
    connect(list, &QListWidget::currentRowChanged, this, [this](int row) {
        store();
        load(row);
    });
    for (QLineEdit *edit : {nameEdit, formulaEdit, patternEdit, missingIdEdit, messageEdit, snapshotEdit, logFileEdit})
        connect(edit, &QLineEdit::textChanged, this, &DashTriggerDialog::edited);
    for (QCheckBox *check : {enabledCheck, newOnlyCheck, alertCheck, soundCheck, flashCheck, markerCheck})
        connect(check, &QCheckBox::toggled, this, &DashTriggerDialog::edited);
    for (QRadioButton *radio : {formulaRadio, dtcRadio, missingRadio}) connect(radio, &QRadioButton::toggled, this, &DashTriggerDialog::edited);
    for (QComboBox *box : {whenBox, severityBox, pageBox, loggingBox, missingBusBox})
        connect(box, &QComboBox::currentIndexChanged, this, &DashTriggerDialog::edited);
    for (QSpinBox *spin : {holdSpin, cooldownSpin, alertSecondsSpin, missingPeriodsSpin, missingExpectedSpin})
        connect(spin, &QSpinBox::valueChanged, this, &DashTriggerDialog::edited);

    for (const DashTrigger &t : rows) list->addItem(t.name);
    if (!rows.isEmpty()) list->setCurrentRow(0);
    else load(-1);
    resize(860, 640);
}

// ---------- editing ----------

QString DashTriggerDialog::uniqueName(const QString &base) const
{
    auto taken = [this](const QString &name) {
        for (const DashTrigger &t : rows)
            if (t.name == name) return true;
        return false;
    };
    if (!taken(base)) return base;
    for (int n = 2;; n++)
        if (!taken(QString("%1 %2").arg(base).arg(n))) return QString("%1 %2").arg(base).arg(n);
}

void DashTriggerDialog::addTrigger()
{
    store();
    DashTrigger t;
    t.name = uniqueName(tr("Trigger"));
    rows.append(t);
    list->addItem(t.name);
    list->setCurrentRow(rows.count() - 1);
    nameEdit->setFocus();
    nameEdit->selectAll();
}

void DashTriggerDialog::removeCurrent()
{
    if (currentRow < 0 || currentRow >= rows.count()) return;
    const int row = currentRow;
    rows.removeAt(row);
    currentRow = -1; //nothing to store from the row that's gone
    delete list->takeItem(row);
    if (rows.isEmpty()) load(-1);
    else list->setCurrentRow(std::min(row, int(rows.count()) - 1));
}

int DashTriggerDialog::count() const
{
    return rows.count();
}

void DashTriggerDialog::selectRow(int row)
{
    list->setCurrentRow(row);
}

DashTrigger DashTriggerDialog::current() const
{
    return currentRow >= 0 && currentRow < rows.count() ? rows[currentRow] : DashTrigger();
}

void DashTriggerDialog::setCurrent(const DashTrigger &t)
{
    if (currentRow < 0) addTrigger();
    rows[currentRow] = t;
    list->item(currentRow)->setText(t.name);
    load(currentRow);
}

void DashTriggerDialog::setFormula(const QString &formula)
{
    formulaRadio->setChecked(true);
    formulaEdit->setText(formula);
}

void DashTriggerDialog::setMissingMessage(const MessageRef &ref, int periods, int expectedMs)
{
    missingRadio->setChecked(true);
    if (ref.bus >= 0 && missingBusBox->findData(ref.bus) < 0) fillBusBox(ref.bus + 1);
    missingBusBox->setCurrentIndex(std::max(0, missingBusBox->findData(ref.bus)));
    missingPeriodsSpin->setValue(periods);
    missingExpectedSpin->setValue(expectedMs);
    missingIdEdit->setText(ref.isValid() ? ref.idText().mid(2) : QString());
}

void DashTriggerDialog::setMessageSources(const QList<MessageRef> &seen, int numBuses)
{
    seenMessages = seen;
    int buses = std::max(numBuses, 1);
    for (const MessageRef &ref : seen) buses = std::max(buses, ref.bus + 1);
    fillBusBox(buses);
}

void DashTriggerDialog::fillBusBox(int buses)
{
    const bool wasLoading = loading;
    loading = true;
    const int current = missingBusBox->currentIndex() >= 0 ? missingBusBox->currentData().toInt() : -1;
    busCount = std::max(buses, busCount);
    missingBusBox->clear();
    missingBusBox->addItem(tr("Any bus"), -1);
    for (int b = 0; b < busCount; b++) missingBusBox->addItem(tr("Bus %1 only").arg(b), b);
    missingBusBox->setCurrentIndex(std::max(0, missingBusBox->findData(current)));
    loading = wasLoading;
}

MessageRef DashTriggerDialog::missingMessageFromEditor() const
{
    quint32 id = 0;
    if (!MessagePickerDialog::parseId(missingIdEdit->text(), &id)) return MessageRef();
    return MessageRef::of(id, missingBusBox->currentData().toInt());
}

void DashTriggerDialog::pickMessage()
{
    if (currentRow < 0) return;
    MessagePickerDialog picker(dbcHandler, seenMessages, busCount, this);
    picker.setWindowTitle(tr("The Message That Goes Missing"));
    picker.setCurrent(missingMessageFromEditor());
    if (picker.exec() != QDialog::Accepted || !picker.selected().isValid()) return;
    setMissingMessage(picker.selected(), missingPeriodsSpin->value(), missingExpectedSpin->value());
}

void DashTriggerDialog::load(int row)
{
    currentRow = row >= 0 && row < rows.count() ? row : -1;
    editor->setEnabled(currentRow >= 0);
    const DashTrigger t = currentRow >= 0 ? rows[currentRow] : DashTrigger();
    loading = true;
    nameEdit->setText(t.name);
    enabledCheck->setChecked(t.enabled);
    (t.onDtc ? dtcRadio : t.onMissing ? missingRadio : formulaRadio)->setChecked(true);
    if (t.missingMessage.bus >= 0 && missingBusBox->findData(t.missingMessage.bus) < 0) fillBusBox(t.missingMessage.bus + 1);
    missingIdEdit->setText(t.missingMessage.isValid() ? t.missingMessage.idText().mid(2) : QString());
    missingBusBox->setCurrentIndex(std::max(0, missingBusBox->findData(t.missingMessage.isValid() ? t.missingMessage.bus : -1)));
    missingPeriodsSpin->setValue(t.missingPeriods);
    missingExpectedSpin->setValue(t.missingExpectedMs);
    formulaEdit->setText(t.expression);
    patternEdit->setText(t.dtcPattern);
    newOnlyCheck->setChecked(t.dtcNewOnly);
    whenBox->setCurrentIndex(t.whileTrue ? 1 : 0);
    holdSpin->setValue(t.holdMs);
    cooldownSpin->setValue(t.cooldownMs);
    alertCheck->setChecked(t.alert);
    severityBox->setCurrentIndex(std::max(0, severityBox->findData(t.severity)));
    soundCheck->setChecked(t.sound);
    messageEdit->setText(t.message);
    alertSecondsSpin->setValue(t.alertSeconds);
    flashCheck->setChecked(t.flash);
    markerCheck->setChecked(t.marker);
    int page = pageBox->findData(t.showPage);
    if (page < 0 && !t.showPage.isEmpty())
    {
        pageBox->addItem(tr("%1 (not in this dashboard)").arg(t.showPage), t.showPage);
        page = pageBox->count() - 1;
    }
    pageBox->setCurrentIndex(std::max(0, page));
    snapshotEdit->setText(t.snapshotFile);
    loggingBox->setCurrentIndex(std::max(0, loggingBox->findData(t.logging)));
    logFileEdit->setText(t.logFile);
    found.clear();
    resultsList->clear();
    loading = false;
    updateRows();
    updateStatus();
}

void DashTriggerDialog::store()
{
    if (loading || currentRow < 0 || currentRow >= rows.count()) return;
    DashTrigger &t = rows[currentRow];
    t.name = nameEdit->text().trimmed();
    t.enabled = enabledCheck->isChecked();
    t.onDtc = dtcRadio->isChecked();
    t.onMissing = missingRadio->isChecked();
    t.missingMessage = missingMessageFromEditor();
    t.missingPeriods = missingPeriodsSpin->value();
    t.missingExpectedMs = missingExpectedSpin->value();
    if (t.expression != formulaEdit->text())
    {
        t.expression = formulaEdit->text();
        bind(t, dbcHandler, nullptr);
    }
    t.dtcPattern = patternEdit->text().trimmed();
    t.dtcNewOnly = newOnlyCheck->isChecked();
    t.whileTrue = whenBox->currentData().toBool();
    t.holdMs = holdSpin->value();
    t.cooldownMs = cooldownSpin->value();
    t.alert = alertCheck->isChecked();
    t.severity = severityBox->currentData().toString();
    t.sound = soundCheck->isChecked();
    t.message = messageEdit->text().trimmed();
    t.alertSeconds = alertSecondsSpin->value();
    t.flash = flashCheck->isChecked();
    t.marker = markerCheck->isChecked();
    t.showPage = pageBox->currentData().toString();
    t.snapshotFile = snapshotEdit->text().trimmed();
    t.logging = loggingBox->currentData().toString();
    t.logFile = logFileEdit->text().trimmed();
    list->item(currentRow)->setText(t.name);
}

void DashTriggerDialog::edited()
{
    if (loading) return;
    store();
    updateRows();
    updateStatus();
    errorLabel->hide();
}

void DashTriggerDialog::updateRows()
{
    const bool dtc = dtcRadio->isChecked();
    const bool missing = missingRadio->isChecked();
    formulaRow->setEnabled(!dtc && !missing);
    statusLabel->setVisible(!dtc);
    dtcRow->setEnabled(dtc);
    missingRow->setEnabled(missing);
    missingTimeRow->setEnabled(missing);
    whenBox->setEnabled(!dtc); //each code appearing is one event
    holdSpin->setEnabled(!dtc);
    const bool alert = alertCheck->isChecked();
    severityBox->setEnabled(alert);
    soundCheck->setEnabled(alert);
    messageEdit->setEnabled(alert);
    alertSecondsSpin->setEnabled(alert);
    logFileEdit->setEnabled(loggingBox->currentData().toString() == "start");
}

void DashTriggerDialog::pickSignal()
{
    if (currentRow < 0) return;
    SignalPickerDialog picker(dbcHandler, this);
    picker.setWindowTitle(tr("Insert a Signal"));
    if (picker.exec() != QDialog::Accepted || !picker.selected().isValid()) return;
    SignalRef ref = picker.selected();
    ref.bus = -1;
    DashTrigger &t = rows[currentRow];
    //the shortest name that's free or already means this signal
    QString name = ref.message + "." + ref.signal;
    auto bound = std::find_if(t.inputs.cbegin(), t.inputs.cend(), [&](const DerivedInput &in) { return in.name == ref.signal; });
    if ((bound != t.inputs.cend() && bound->ref == ref)
        || (bound == t.inputs.cend() && DerivedSignalsDialog::findSignals(ref.signal, dbcHandler).count() <= 1))
        name = ref.signal;
    t.inputs.erase(std::remove_if(t.inputs.begin(), t.inputs.end(), [&](const DerivedInput &in) { return in.name == name; }),
                   t.inputs.end());
    t.inputs.append({name, ref});
    formulaRadio->setChecked(true);
    formulaEdit->insert(DashExpression::quoteName(name));
    formulaEdit->setFocus();
}

QString DashTriggerDialog::statusText() const
{
    return statusLabel->text();
}

void DashTriggerDialog::updateStatus()
{
    if (currentRow < 0)
    {
        statusLabel->setText(QString());
        return;
    }
    DashTrigger t = rows[currentRow];
    if (t.onDtc)
    {
        statusLabel->setText(dtcNote);
        statusLabel->setStyleSheet(QString());
        return;
    }
    if (t.onMissing)
    {
        if (!t.missingMessage.isValid())
        {
            statusLabel->setText(tr("Choose the message, or type its ID in hex. It acts when the message stops while "
                                    "other frames keep coming."));
            statusLabel->setStyleSheet(missingIdEdit->text().trimmed().isEmpty() ? QString() : "color: #c03c3c;");
            return;
        }
        const QString period = t.missingExpectedMs > 0 ? tr("%1 ms").arg(t.missingExpectedMs)
                                                       : tr("the average period it came at");
        statusLabel->setText(tr("Acts when %1 has had no frame for %2 periods of %3.")
                                 .arg(t.missingMessage.fullName()).arg(t.missingPeriods).arg(period));
        statusLabel->setStyleSheet(QString());
        return;
    }
    if (t.expression.trimmed().isEmpty())
    {
        statusLabel->setText(tr("Write a formula that is true (not 0) when the trigger should act, for example "
                                "Pack_Temp > 55."));
        statusLabel->setStyleSheet(QString());
        return;
    }
    QString error;
    if (!bind(t, dbcHandler, &error))
    {
        statusLabel->setText(error);
        statusLabel->setStyleSheet("color: #c03c3c;");
        return;
    }
    QStringList uses;
    for (const DerivedInput &in : t.inputs) uses << QString("%1 = %2").arg(in.name, in.ref.fullName());
    statusLabel->setText(uses.isEmpty() ? tr("The formula uses no signals.") : tr("Uses %1").arg(uses.join("; ")));
    statusLabel->setStyleSheet(uses.isEmpty() ? "color: #c03c3c;" : QString());
}

// ---------- find in log ----------

int DashTriggerDialog::findInLog()
{
    store();
    found.clear();
    resultsList->clear();
    if (currentRow < 0 || !findFunction) return 0;
    DashTrigger t = rows[currentRow];
    QString error;
    if (t.onFormula() && !bind(t, dbcHandler, &error))
    {
        resultsLabel->setText(tr("Fix the formula first: %1").arg(error));
        return 0;
    }
    found = findFunction(t);
    for (qint64 us : found)
        resultsList->addItem(tr("%1 s").arg(double(us) / 1e6, 0, 'f', 3));
    resultsLabel->setText(found.isEmpty() ? tr("It wouldn't have acted anywhere in the loaded frames.")
                                          : tr("It would have acted %n time(s). Double-click one to see that moment.",
                                               nullptr, int(found.size())));
    return int(found.size());
}

QStringList DashTriggerDialog::findResults() const
{
    QStringList list;
    for (int i = 0; i < resultsList->count(); i++) list << resultsList->item(i)->text();
    return list;
}

void DashTriggerDialog::reviewResult(int row)
{
    if (row < 0 || row >= found.size() || !reviewFunction) return;
    reviewFunction(double(found[row]) / 1e6);
}

// ---------- results ----------

QList<DashTrigger> DashTriggerDialog::triggers() const
{
    QList<DashTrigger> out = rows;
    for (DashTrigger &t : out)
        if (t.onFormula()) bind(t, dbcHandler, nullptr);
    return out;
}

QString DashTriggerDialog::errorText() const
{
    QSet<QString> names;
    for (const DashTrigger &row : rows)
    {
        if (row.name.isEmpty()) return tr("Every trigger needs a name.");
        if (names.contains(row.name)) return tr("Two triggers are called \"%1\".").arg(row.name);
        names.insert(row.name);
        if (row.onMissing && !row.missingMessage.isValid())
            return tr("%1: choose the message that goes missing (its ID in hex).").arg(row.name);
        if (row.onFormula())
        {
            DashTrigger check = row;
            QString error;
            if (!bind(check, dbcHandler, &error)) return tr("%1: %2").arg(row.name, error);
            if (check.inputs.isEmpty()) return tr("%1: the formula uses no signals.").arg(row.name);
        }
        if (row.logging == "start" && row.logFile.isEmpty())
            return tr("%1: choose the file to start logging to.").arg(row.name);
        if (!row.alert && !row.flash && !row.marker && row.showPage.isEmpty() && row.snapshotFile.isEmpty()
            && row.logging.isEmpty())
            return tr("%1: it does nothing. Tick at least one thing under Then.").arg(row.name);
    }
    return QString();
}

void DashTriggerDialog::accept()
{
    store();
    const QString error = errorText();
    if (!error.isEmpty())
    {
        errorLabel->setText(error);
        errorLabel->show();
        return;
    }
    QDialog::accept();
}
