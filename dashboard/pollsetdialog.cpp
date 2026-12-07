#include "pollsetdialog.h"
#include "bus_protocols/obd2_pids.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QTableWidget>
#include <QVBoxLayout>

namespace
{
    enum ItemColumn { COL_ECU, COL_PID, COL_NAME, COL_INTERVAL };
    enum UdsColumn { COL_UDS_NAME, COL_UDS_REQUEST, COL_UDS_REPLY };
    const QStringList pollSetKeys = {"bus", "addressing", "maxRequestRate", "items", "dtcIntervalMs", "udsEcus",
                                     "udsStatusMask", "onOpen"};

    QString cellText(const QTableWidget *table, int row, int column)
    {
        const QTableWidgetItem *item = table->item(row, column);
        return item ? item->text().trimmed() : QString();
    }
}

PollSetDialog::PollSetDialog(const QJsonObject &obd2, QWidget *parent) : QDialog(parent), original(obd2)
{
    setWindowTitle(tr("OBD-II Polling"));
    auto *vbox = new QVBoxLayout(this);
    auto *intro = new QLabel(tr("What the OBD-II Poller should poll for this dashboard. Saved in the file; offered when "
                                "it opens, never started without your say-so. Only PIDs (Mode 01), reading DTCs and "
                                "UDS ECUs to read codes from: nothing here can clear codes or send anything else."),
                             this);
    intro->setWordWrap(true);
    vbox->addWidget(intro);

    auto *form = new QFormLayout;
    busSpin = new QSpinBox(this);
    busSpin->setObjectName("busSpin");
    busSpin->setRange(0, 31);
    form->addRow(tr("Bus:"), busSpin);
    addressingCombo = new QComboBox(this);
    addressingCombo->setObjectName("addressingCombo");
    addressingCombo->addItems({tr("11-bit (0x7DF, replies 0x7E8-0x7EF)"), tr("29-bit (0x18DB33F1, replies 0x18DAF1xx)")});
    form->addRow(tr("Addressing:"), addressingCombo);
    rateSpin = new QSpinBox(this);
    rateSpin->setObjectName("rateSpin");
    rateSpin->setRange(0, 100);
    rateSpin->setSpecialValueText(tr("the poller's own"));
    rateSpin->setSuffix(tr(" requests/s"));
    form->addRow(tr("At most:"), rateSpin);
    vbox->addLayout(form);

    vbox->addWidget(new QLabel(tr("PIDs (ECU: a reply ID such as 0x7E8, or \"all\"; interval 0: as often as the rate "
                                  "allows):"), this));
    itemTable = new QTableWidget(0, 4, this);
    itemTable->setObjectName("itemTable");
    itemTable->setHorizontalHeaderLabels({tr("ECU"), tr("PID"), tr("Name"), tr("Interval (ms)")});
    itemTable->horizontalHeader()->setSectionResizeMode(COL_NAME, QHeaderView::Stretch);
    itemTable->verticalHeader()->hide();
    connect(itemTable, &QTableWidget::cellChanged, this, [this](int row, int column) {
        if (column == COL_PID) updateName(row);
    });
    vbox->addWidget(itemTable, 1);
    auto *itemButtons = new QHBoxLayout;
    auto *addItem = new QPushButton(tr("Add PID"), this);
    auto *removeItem = new QPushButton(tr("Remove"), this);
    connect(addItem, &QPushButton::clicked, this, [this]() {
        addItemRow(0, 0x0C, 0);
        itemTable->setCurrentCell(itemTable->rowCount() - 1, COL_PID);
    });
    connect(removeItem, &QPushButton::clicked, this, [this]() {
        if (itemTable->currentRow() >= 0) itemTable->removeRow(itemTable->currentRow());
    });
    itemButtons->addWidget(addItem);
    itemButtons->addWidget(removeItem);
    itemButtons->addStretch(1);
    vbox->addLayout(itemButtons);

    auto *dtcRow = new QHBoxLayout;
    dtcCheck = new QCheckBox(tr("Read DTCs every"), this);
    dtcCheck->setObjectName("dtcCheck");
    dtcSpin = new QSpinBox(this);
    dtcSpin->setObjectName("dtcSpin");
    dtcSpin->setRange(1, 3600);
    dtcSpin->setValue(5);
    dtcSpin->setSuffix(tr(" s"));
    dtcRow->addWidget(dtcCheck);
    dtcRow->addWidget(dtcSpin);
    dtcRow->addStretch(1);
    vbox->addLayout(dtcRow);

    vbox->addWidget(new QLabel(tr("UDS ECUs to read codes from (19 02):"), this));
    udsTable = new QTableWidget(0, 3, this);
    udsTable->setObjectName("udsTable");
    udsTable->setHorizontalHeaderLabels({tr("Name"), tr("Request ID"), tr("Reply ID")});
    udsTable->horizontalHeader()->setSectionResizeMode(COL_UDS_NAME, QHeaderView::Stretch);
    udsTable->verticalHeader()->hide();
    udsTable->setMaximumHeight(110);
    vbox->addWidget(udsTable);
    auto *udsButtons = new QHBoxLayout;
    auto *addUds = new QPushButton(tr("Add ECU"), this);
    auto *removeUds = new QPushButton(tr("Remove"), this);
    connect(addUds, &QPushButton::clicked, this, [this]() { addUdsRow(QString(), 0x7E0, 0x7E8); });
    connect(removeUds, &QPushButton::clicked, this, [this]() {
        if (udsTable->currentRow() >= 0) udsTable->removeRow(udsTable->currentRow());
    });
    udsButtons->addWidget(addUds);
    udsButtons->addWidget(removeUds);
    udsButtons->addWidget(new QLabel(tr("Status mask:"), this));
    maskEdit = new QLineEdit("FF", this);
    maskEdit->setObjectName("maskEdit");
    maskEdit->setMaximumWidth(50);
    udsButtons->addWidget(maskEdit);
    udsButtons->addStretch(1);
    vbox->addLayout(udsButtons);

    auto *openForm = new QFormLayout;
    onOpenCombo = new QComboBox(this);
    onOpenCombo->setObjectName("onOpenCombo");
    onOpenCombo->addItem(tr("Offer it in a bar"), "ask");
    onOpenCombo->addItem(tr("Don't offer it"), "off");
    openForm->addRow(tr("When the file opens:"), onOpenCombo);
    auto *alwaysRow = new QHBoxLayout;
    alwaysLabel = new QLabel(this);
    forgetButton = new QPushButton(tr("Forget \"Always Start\""), this);
    forgetButton->setObjectName("forgetButton");
    connect(forgetButton, &QPushButton::clicked, this, [this]() {
        forget = true;
        forgetButton->setEnabled(false);
        alwaysLabel->setText(tr("Forgotten when you click OK: it'll ask again."));
    });
    alwaysRow->addWidget(alwaysLabel, 1);
    alwaysRow->addWidget(forgetButton);
    openForm->addRow(QString(), alwaysRow);
    alwaysLabel->hide();
    forgetButton->hide();
    vbox->addLayout(openForm);

    auto *sourceRow = new QHBoxLayout;
    fromPollerButton = new QPushButton(tr("From Poller"), this);
    fromPollerButton->setToolTip(tr("Copy what the OBD-II Poller is set to now"));
    fromPollerButton->setEnabled(false);
    connect(fromPollerButton, &QPushButton::clicked, this, [this]() {
        OBD2PollSet::PollSet set;
        if (fromPoller && OBD2PollSet::PollSet::fromJson(fromPoller(), &set)) showPollSet(set);
    });
    fromLayoutButton = new QPushButton(tr("From Layout"), this);
    fromLayoutButton->setObjectName("fromLayoutButton");
    fromLayoutButton->setToolTip(tr("The PIDs this dashboard's OBD-II signals show (from a DBC made by the poller's "
                                    "Make DBC), and DTC reading when it shows codes; the UDS ECUs stay"));
    fromLayoutButton->setEnabled(false);
    connect(fromLayoutButton, &QPushButton::clicked, this, &PollSetDialog::useLayout);
    auto *importButton = new QPushButton(tr("Import .obd..."), this);
    importButton->setToolTip(tr("Read a poll set saved from the OBD-II Poller"));
    connect(importButton, &QPushButton::clicked, this, &PollSetDialog::importFile);
    auto *clearButton = new QPushButton(tr("Clear"), this);
    clearButton->setToolTip(tr("Poll nothing: the poll set leaves the file"));
    connect(clearButton, &QPushButton::clicked, this, [this]() { showPollSet(OBD2PollSet::PollSet()); });
    sourceRow->addWidget(fromPollerButton);
    sourceRow->addWidget(fromLayoutButton);
    sourceRow->addWidget(importButton);
    sourceRow->addWidget(clearButton);
    sourceRow->addStretch(1);
    vbox->addLayout(sourceRow);
    layoutNote = new QLabel(this);
    layoutNote->setObjectName("layoutNote");
    layoutNote->setWordWrap(true);
    layoutNote->hide();
    vbox->addWidget(layoutNote);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    QPushButton *start = buttons->addButton(tr("Start Polling"), QDialogButtonBox::ActionRole);
    start->setToolTip(tr("OK, then offer it to the OBD-II Poller and start it (or ask, when it's polling already)"));
    QPushButton *load = buttons->addButton(tr("Load into Poller"), QDialogButtonBox::ActionRole);
    load->setToolTip(tr("OK, then load it into the OBD-II Poller without starting it"));
    connect(start, &QPushButton::clicked, this, [this]() { chosen = Action::Start; accept(); });
    connect(load, &QPushButton::clicked, this, [this]() { chosen = Action::Load; accept(); });
    connect(buttons, &QDialogButtonBox::accepted, this, &PollSetDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    vbox->addWidget(buttons);

    OBD2PollSet::PollSet set;
    QString error;
    if (!obd2.isEmpty() && !OBD2PollSet::PollSet::fromJson(obd2, &set, &error))
    {
        auto *problem = new QLabel(tr("The file's poll set can't be read (%1); OK replaces it.").arg(error), this);
        problem->setWordWrap(true);
        vbox->insertWidget(1, problem);
    }
    showPollSet(set);
    onOpenCombo->setCurrentIndex(obd2.value("onOpen").toString() == "off" ? 1 : 0);
    resize(560, 620);
}

void PollSetDialog::setFromPoller(std::function<QJsonObject()> current)
{
    fromPoller = std::move(current);
    fromPollerButton->setEnabled(bool(fromPoller));
}

void PollSetDialog::setFromLayout(std::function<OBD2PollSet::PollSet(QStringList *)> derive)
{
    fromLayout = std::move(derive);
    fromLayoutButton->setEnabled(bool(fromLayout));
}

void PollSetDialog::useLayout()
{
    if (!fromLayout) return;
    QStringList leftOut;
    OBD2PollSet::PollSet set = fromLayout(&leftOut);
    if (set.items.isEmpty())
    {
        layoutNote->setText(tr("This dashboard shows no OBD-II PIDs (signals PID_xx_... of OBD2_ECU_... messages, from "
                               "a DBC made by the poller's Make DBC)."));
        layoutNote->show();
        return;
    }
    //the UDS ECUs and mask can't come from signals: the form's stay
    QJsonObject form;
    OBD2PollSet::PollSet now;
    if (readForm(&form) && OBD2PollSet::PollSet::fromJson(form, &now))
    {
        set.udsEcus = now.udsEcus;
        set.udsStatusMask = now.udsStatusMask;
        if (set.maxRequestRate <= 0) set.maxRequestRate = now.maxRequestRate;
    }
    showPollSet(set);
    layoutNote->setText(leftOut.join(" "));
    layoutNote->setVisible(!leftOut.isEmpty());
}

void PollSetDialog::setAlwaysStart(bool remembered, bool hasFile)
{
    alwaysLabel->setVisible(hasFile);
    forgetButton->setVisible(hasFile);
    forgetButton->setEnabled(remembered);
    alwaysLabel->setText(remembered ? tr("This computer starts this file's polling when it opens.")
                                    : tr("This computer asks before starting this file's polling."));
}

void PollSetDialog::showPollSet(const OBD2PollSet::PollSet &set)
{
    busSpin->setValue(set.bus);
    addressingCombo->setCurrentIndex(set.addressing29 ? 1 : 0);
    rateSpin->setValue(set.maxRequestRate);
    itemTable->setRowCount(0);
    for (const OBD2PollSet::Item &item : set.items) addItemRow(item.ecu, item.pid, item.intervalMs);
    dtcCheck->setChecked(set.dtcIntervalMs > 0);
    if (set.dtcIntervalMs > 0) dtcSpin->setValue(qMax(1, set.dtcIntervalMs / 1000));
    udsTable->setRowCount(0);
    for (const OBD2PollSet::UdsEcu &ecu : set.udsEcus) addUdsRow(ecu.name, ecu.request, ecu.reply);
    maskEdit->setText(QString::number(set.udsStatusMask & 0xFF, 16).toUpper().rightJustified(2, '0'));
}

void PollSetDialog::addItemRow(quint32 ecu, quint8 pid, int intervalMs)
{
    const int row = itemTable->rowCount();
    const QSignalBlocker blocker(itemTable);
    itemTable->insertRow(row);
    itemTable->setItem(row, COL_ECU, new QTableWidgetItem(ecu == 0 ? QString("all") : OBD2PollSet::hexId(ecu)));
    itemTable->setItem(row, COL_PID, new QTableWidgetItem("0x" + QString::number(pid, 16).toUpper().rightJustified(2, '0')));
    auto *name = new QTableWidgetItem;
    name->setFlags(name->flags() & ~Qt::ItemIsEditable);
    itemTable->setItem(row, COL_NAME, name);
    itemTable->setItem(row, COL_INTERVAL, new QTableWidgetItem(QString::number(intervalMs)));
    updateName(row);
}

void PollSetDialog::addUdsRow(const QString &name, quint32 request, quint32 reply)
{
    const int row = udsTable->rowCount();
    udsTable->insertRow(row);
    udsTable->setItem(row, COL_UDS_NAME, new QTableWidgetItem(name));
    udsTable->setItem(row, COL_UDS_REQUEST, new QTableWidgetItem(OBD2PollSet::hexId(request)));
    udsTable->setItem(row, COL_UDS_REPLY, new QTableWidgetItem(OBD2PollSet::hexId(reply)));
}

void PollSetDialog::updateName(int row)
{
    QTableWidgetItem *name = itemTable->item(row, COL_NAME);
    if (!name) return;
    QString text = cellText(itemTable, row, COL_PID);
    if (text.startsWith("0x", Qt::CaseInsensitive)) text = text.mid(2);
    bool ok = false;
    const uint pid = text.toUInt(&ok, 16);
    const OBD2::PidInfo *info = ok && pid <= 0xFF ? OBD2::findMode01Pid(quint8(pid)) : nullptr;
    const QSignalBlocker blocker(itemTable);
    name->setText(info ? info->name : (ok && pid <= 0xFF ? tr("(not in the PID table: asked as it is)") : QString()));
}

bool PollSetDialog::readForm(QJsonObject *out, QString *error) const
{
    QJsonObject json;
    json["bus"] = busSpin->value();
    json["addressing"] = addressingCombo->currentIndex() == 1 ? "29-bit" : "11-bit";
    if (rateSpin->value() > 0) json["maxRequestRate"] = rateSpin->value();
    QJsonArray items;
    for (int row = 0; row < itemTable->rowCount(); row++)
    {
        QJsonObject o;
        o["ecu"] = cellText(itemTable, row, COL_ECU);
        o["pid"] = cellText(itemTable, row, COL_PID);
        o["intervalMs"] = cellText(itemTable, row, COL_INTERVAL).toInt();
        items.append(o);
    }
    json["items"] = items;
    json["dtcIntervalMs"] = dtcCheck->isChecked() ? dtcSpin->value() * 1000 : 0;
    QJsonArray uds;
    for (int row = 0; row < udsTable->rowCount(); row++)
    {
        QJsonObject o;
        o["name"] = cellText(udsTable, row, COL_UDS_NAME);
        o["request"] = cellText(udsTable, row, COL_UDS_REQUEST);
        o["reply"] = cellText(udsTable, row, COL_UDS_REPLY);
        uds.append(o);
    }
    json["udsEcus"] = uds;
    json["udsStatusMask"] = maskEdit->text().trimmed();

    OBD2PollSet::PollSet set;
    if (!OBD2PollSet::PollSet::fromJson(json, &set, error)) return false;
    if (set.isEmpty())
    {
        *out = QJsonObject(); //nothing to poll: the key leaves the file
        return true;
    }
    //keys this version doesn't know stay; the rest as SavvyCAN writes them
    QJsonObject result = original;
    for (const QString &key : pollSetKeys) result.remove(key);
    const QJsonObject written = set.toJson();
    for (auto it = written.constBegin(); it != written.constEnd(); ++it) result[it.key()] = it.value();
    if (onOpenCombo->currentData().toString() == "off") result["onOpen"] = "off";
    *out = result;
    return true;
}

void PollSetDialog::accept()
{
    QString error;
    if (!readForm(&result, &error))
    {
        chosen = Action::None;
        QMessageBox::warning(this, tr("OBD-II Polling"), error);
        return;
    }
    QDialog::accept();
}

void PollSetDialog::importFile()
{
    QSettings settings;
    const QString path = QFileDialog::getOpenFileName(this, tr("Import OBD-II Poll Set"),
                                                      settings.value("OBD2/LastPollSetPath").toString(),
                                                      tr("OBD-II poll sets (*.obd);;All files (*)"));
    if (path.isEmpty()) return;
    QFile file(path);
    QString error;
    OBD2PollSet::PollSet set;
    if (!file.open(QIODevice::ReadOnly)) error = file.errorString();
    else
    {
        QJsonParseError parseError;
        const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
        if (!doc.isObject()) error = tr("Not a JSON file: %1").arg(parseError.errorString());
        else OBD2PollSet::PollSet::fromJson(doc.object(), &set, &error);
    }
    if (!error.isEmpty())
    {
        QMessageBox::warning(this, tr("Import OBD-II Poll Set"), error);
        return;
    }
    showPollSet(set);
}
