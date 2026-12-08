#include "obd2window.h"
#include "utility.h"
#include "bus_protocols/obd2_dbc.h"

#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QTableWidget>
#include <QTabWidget>
#include <QThread>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

namespace
{
    const char *POLL_SET_FORMAT = "SavvyCAN OBD-II poll set";
    const int POLL_SET_VERSION = 1;
    const int ROLE_ECU = Qt::UserRole;
    const int ROLE_PID = Qt::UserRole + 1;

    QString hex(quint32 value, int digits)
    {
        return "0x" + QString::number(value, 16).toUpper().rightJustified(digits, '0');
    }

    QString formatNumber(double value, double scale)
    {
        int decimals = 0;
        if (scale < 1.0) decimals = qMin(4, int(std::ceil(-std::log10(scale))) + 1);
        QString text = QString::number(value, 'f', decimals);
        if (text.contains('.'))
        {
            while (text.endsWith('0')) text.chop(1);
            if (text.endsWith('.')) text.chop(1);
        }
        if (text == "-0") text = "0";
        return text;
    }
}

Obd2Window::Obd2Window(Obd2Poller *poller, int numBuses, QWidget *parent)
    : QDialog(parent), poller(poller)
{
    setWindowFlags(Qt::Window);
    setWindowTitle(tr("OBD-II Poller"));
    poller->setParent(this);

    buildLayout(numBuses);

    connect(poller, &Obd2Poller::ecuFound, this, &Obd2Window::ecuFound);
    connect(poller, &Obd2Poller::discoveryFinished, this, &Obd2Window::discoveryFinished);
    connect(poller, &Obd2Poller::pidUpdated, this, &Obd2Window::pidUpdated);
    connect(poller, &Obd2Poller::pidUnsupported, this, &Obd2Window::pidUnsupported);
    connect(poller, &Obd2Poller::requestTimedOut, this, &Obd2Window::requestTimedOut);
    connect(poller, &Obd2Poller::vehicleInfoRead, this, &Obd2Window::vehicleInfoRead);
    connect(poller, &Obd2Poller::dtcsRead, this, &Obd2Window::dtcsRead);
    connect(poller, &Obd2Poller::dtcsCleared, this, &Obd2Window::dtcsCleared);
    connect(poller, &Obd2Poller::stateChanged, this, &Obd2Window::stateUpdated);

    state = poller->state();
    int bus = currentBus();
    int rate = spinRate->value();
    call([p = poller, bus, rate]() {
        p->setBus(bus);
        p->setMaxRequestRate(rate);
    });

    rebuildTable();
    updateControls();
    updateWarning();
    statsChanged();
}

Obd2Window::~Obd2Window()
{
    if (workerThread)
    {
        //the poller goes in its own thread (its filter hook and timers belong to it), then the thread
        Obd2Poller *p = poller;
        QMetaObject::invokeMethod(p, [p]() { delete p; }, Qt::BlockingQueuedConnection);
        workerThread->quit();
        workerThread->wait();
    }
    else poller->stop();
}

void Obd2Window::runPollerInThread()
{
    if (workerThread) return;
    workerThread = new QThread(this);
    workerThread->setObjectName("OBD-II poller");
    poller->setParent(nullptr); //an object with a parent can't change threads
    poller->moveToThread(workerThread);
    workerThread->start();
}

void Obd2Window::stateUpdated(const Obd2Poller::State &newState)
{
    //stats change with every reply: the dashboard only hears of what it shows
    bool linkChanged = newState.running != state.running || newState.ecus.size() != state.ecus.size();
    for (int i = 0; !linkChanged && i < newState.ecus.size(); i++)
        linkChanged = newState.ecus[i].replyId != state.ecus[i].replyId;
    state = newState;
    if (linkChanged) scheduleLinkUpdate();
    updateControls();
    statsChanged();
    updateDtcStatus(); //an ECU may have refused a DTC mode
}

Obd2Poller::Addressing Obd2Window::addressingMode() const
{
    return cbAddressing->currentIndex() == 1 ? Obd2Poller::Addressing::Extended29Bit
                                             : Obd2Poller::Addressing::Standard11Bit;
}

int Obd2Window::currentBus() const
{
    return qMax(0, cbBus->currentIndex());
}

void Obd2Window::buildLayout(int numBuses)
{
    cbBus = new QComboBox;
    cbBus->setObjectName("busCombo");
    for (int b = 0; b < numBuses; b++) cbBus->addItem(QString::number(b));

    cbAddressing = new QComboBox;
    cbAddressing->setObjectName("addressingCombo");
    cbAddressing->addItem(tr("11-bit (0x7DF, 0x7E0-0x7EF)"));
    cbAddressing->addItem(tr("29-bit (0x18DB33F1, 0x18DAxxF1)"));

    spinRate = new QSpinBox;
    spinRate->setRange(1, 100);
    spinRate->setValue(Obd2Poller::DEFAULT_MAX_REQUEST_RATE);
    spinRate->setSuffix(tr(" requests/s"));
    spinRate->setToolTip(tr("The most requests sent a second. Many gateways answer only 10 to 30 a second in all."));

    btnDiscover = new QPushButton(tr("Discover ECUs"));
    btnDiscover->setToolTip(tr("Ask every ECU which PIDs it supports"));
    ckShowAll = new QCheckBox(tr("Show unsupported PIDs"));
    ckShowAll->setObjectName("showAllCheck");
    ckShowAll->setToolTip(tr("After discovery, also list the PIDs the ECUs didn't report as supported"));

    cbVinEcu = new QComboBox;
    btnVin = new QPushButton(tr("Read VIN"));

    QGridLayout *setup = new QGridLayout;
    setup->addWidget(new QLabel(tr("Bus:")), 0, 0);
    setup->addWidget(cbBus, 0, 1);
    setup->addWidget(new QLabel(tr("Addressing:")), 0, 2);
    setup->addWidget(cbAddressing, 0, 3);
    setup->addWidget(new QLabel(tr("Rate limit:")), 0, 4);
    setup->addWidget(spinRate, 0, 5);
    setup->addWidget(btnDiscover, 1, 0, 1, 2);
    setup->addWidget(ckShowAll, 1, 2, 1, 2);
    setup->addWidget(new QLabel(tr("VIN from:")), 1, 4);
    QHBoxLayout *vinRow = new QHBoxLayout;
    vinRow->addWidget(cbVinEcu, 1);
    vinRow->addWidget(btnVin);
    setup->addLayout(vinRow, 1, 5);
    setup->setColumnStretch(3, 1);

    lblWarning = new QLabel;
    lblWarning->setWordWrap(true);
    Utility::setSemanticTextColor(lblWarning, SemanticColor::Error);
    QFont warnFont = lblWarning->font();
    warnFont.setBold(true);
    lblWarning->setFont(warnFont);
    lblWarning->hide();

    pidTable = new QTableWidget(0, COL_COUNT);
    pidTable->setHorizontalHeaderLabels({tr("Poll"), tr("ECU"), tr("PID"), tr("Name"), tr("Value"),
                                         tr("Interval (ms)"), tr("Answers"), tr("Timeouts")});
    pidTable->verticalHeader()->hide();
    pidTable->verticalHeader()->setDefaultSectionSize(pidTable->fontMetrics().height() + 6);
    pidTable->setWordWrap(false);
    pidTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    pidTable->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed
                              | QAbstractItemView::AnyKeyPressed);
    pidTable->horizontalHeader()->setSectionResizeMode(COL_NAME, QHeaderView::Stretch);
    pidTable->horizontalHeader()->setSectionResizeMode(COL_VALUE, QHeaderView::Stretch);
    pidTable->setColumnWidth(COL_POLL, 40);
    pidTable->setColumnWidth(COL_ECU, 110);
    pidTable->setColumnWidth(COL_PID, 50);
    pidTable->setColumnWidth(COL_INTERVAL, 90);
    pidTable->setColumnWidth(COL_UPDATES, 70);
    pidTable->setColumnWidth(COL_TIMEOUTS, 70);

    //DTCs: read-only, from the ECUs found by discovery
    ckDtcPolling = new QCheckBox(tr("Read DTCs while polling, every"));
    ckDtcPolling->setToolTip(tr("Ask each ECU found for its stored (Mode 03), pending (07) and permanent (0A) codes"));
    spinDtcSeconds = new QSpinBox;
    spinDtcSeconds->setRange(1, 600);
    spinDtcSeconds->setValue(5);
    spinDtcSeconds->setSuffix(tr(" s"));
    btnReadDtcs = new QPushButton(tr("Read DTCs Now"));
    btnReadDtcs->setToolTip(tr("Ask each ECU found for its codes once (discover the ECUs first)"));
    btnClearDtcs = new QPushButton(tr("Clear List"));
    btnClearDtcs->setToolTip(tr("Empty this list. Nothing is sent: the codes stay in the ECUs."));
    btnClearCodes = new QPushButton(tr("Clear Codes in ECU..."));
    btnClearCodes->setToolTip(tr("Erase the trouble codes in an ECU (Mode 04, or UDS 14). Asks which ECU, and to "
                                 "confirm, first."));
    dtcTableWidget = new QTableWidget(0, DTC_COL_COUNT);
    dtcTableWidget->setHorizontalHeaderLabels({tr("ECU"), tr("Code"), tr("Kind"), tr("Present"), tr("Times"),
                                               tr("First seen"), tr("Last seen")});
    dtcTableWidget->verticalHeader()->hide();
    dtcTableWidget->verticalHeader()->setDefaultSectionSize(dtcTableWidget->fontMetrics().height() + 6);
    dtcTableWidget->setEditTriggers(QAbstractItemView::NoEditTriggers);
    dtcTableWidget->setSelectionBehavior(QAbstractItemView::SelectRows);
    dtcTableWidget->horizontalHeader()->setStretchLastSection(true);
    lblDtcStatus = new QLabel;
    lblDtcStatus->setWordWrap(true);
    QWidget *dtcPage = new QWidget;
    QVBoxLayout *dtcLayout = new QVBoxLayout(dtcPage);
    QHBoxLayout *dtcControls = new QHBoxLayout;
    dtcControls->addWidget(ckDtcPolling);
    dtcControls->addWidget(spinDtcSeconds);
    dtcControls->addSpacing(16);
    dtcControls->addWidget(btnReadDtcs);
    dtcControls->addStretch(1);
    dtcControls->addWidget(btnClearDtcs);
    dtcControls->addWidget(btnClearCodes);
    dtcLayout->addLayout(dtcControls);
    dtcLayout->addWidget(dtcTableWidget, 1);
    dtcLayout->addWidget(lblDtcStatus);
    QLabel *dtcNote = new QLabel(tr("Stored codes (Mode 03), pending codes (07) and permanent codes (0A) from the "
                                     "OBD-II ECUs found, and 19 02 from the UDS ECUs listed, read only. "
                                     "Clear Codes in ECU... is the one thing here that erases them, after asking."));
    dtcNote->setWordWrap(true);
    dtcNote->setStyleSheet("color: gray;");
    //UDS ECUs: their DTCs come from ReadDTCInformation (19 02), asked of each at its own request ID
    udsTableWidget = new QTableWidget(0, 3);
    udsTableWidget->setObjectName("udsTable");
    udsTableWidget->setHorizontalHeaderLabels({tr("UDS ECU"), tr("Request ID"), tr("Reply ID")});
    udsTableWidget->verticalHeader()->hide();
    udsTableWidget->verticalHeader()->setDefaultSectionSize(udsTableWidget->fontMetrics().height() + 6);
    udsTableWidget->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    udsTableWidget->setMaximumHeight(udsTableWidget->fontMetrics().height() * 7);
    udsTableWidget->setToolTip(tr("Other ECUs to read DTCs from with UDS (19 02), each by its own request and reply "
                                     "IDs in hex, such as 7A0 and 7A8. Normal addressing only."));
    QPushButton *addUds = new QPushButton(tr("Add UDS ECU"));
    QPushButton *removeUds = new QPushButton(tr("Remove"));
    udsMaskEdit = new QLineEdit("FF");
    udsMaskEdit->setObjectName("udsMaskEdit");
    udsMaskEdit->setMaximumWidth(udsMaskEdit->fontMetrics().horizontalAdvance("MMMM"));
    udsMaskEdit->setToolTip(tr("The DTC status mask sent with 19 02, in hex: FF reports every code the ECU has stored, "
                               "09 only those failing now or confirmed"));
    QHBoxLayout *udsButtons = new QHBoxLayout;
    udsButtons->addWidget(addUds);
    udsButtons->addWidget(removeUds);
    udsButtons->addSpacing(16);
    udsButtons->addWidget(new QLabel(tr("Status mask:")));
    udsButtons->addWidget(udsMaskEdit);
    udsButtons->addStretch(1);
    dtcLayout->addWidget(udsTableWidget);
    dtcLayout->addLayout(udsButtons);
    connect(addUds, &QPushButton::clicked, this, [this]() {
        updatingUds = true;
        const int row = udsTableWidget->rowCount();
        udsTableWidget->insertRow(row);
        for (int c = 0; c < 3; c++) udsTableWidget->setItem(row, c, new QTableWidgetItem);
        updatingUds = false;
        udsTableWidget->setCurrentCell(row, 0);
        udsTableWidget->editItem(udsTableWidget->item(row, 0));
    });
    connect(removeUds, &QPushButton::clicked, this, [this]() {
        const int row = udsTableWidget->currentRow();
        if (row < 0) return;
        udsTableWidget->removeRow(row);
        udsEcusChanged();
    });
    connect(udsTableWidget, &QTableWidget::itemChanged, this, [this]() { if (!updatingUds) udsEcusChanged(); });
    connect(udsMaskEdit, &QLineEdit::editingFinished, this, &Obd2Window::udsEcusChanged);
    dtcLayout->addWidget(dtcNote);

    tabs = new QTabWidget;
    tabs->addTab(pidTable, tr("PIDs"));
    tabs->addTab(dtcPage, tr("DTCs"));

    btnStart = new QPushButton(tr("Start Polling"));
    btnStop = new QPushButton(tr("Stop"));
    btnSave = new QPushButton(tr("Save Poll Set..."));
    btnLoad = new QPushButton(tr("Load Poll Set..."));
    btnHelp = new QPushButton(tr("Help"));
    btnMakeDbc = new QPushButton(tr("Make DBC..."));
    btnMakeDbc->setToolTip(tr("Write a DBC file describing the answers and attach it to this bus, so graphs and the "
                              "frame view decode them"));
    btnGraph = new QPushButton(tr("Graph Polled PIDs"));
    btnGraph->setToolTip(tr("Open a graph of the ticked PIDs (needs the DBC from Make DBC...)"));

    QHBoxLayout *buttons = new QHBoxLayout;
    buttons->addWidget(btnStart);
    buttons->addWidget(btnStop);
    buttons->addSpacing(16);
    buttons->addWidget(btnMakeDbc);
    buttons->addWidget(btnGraph);
    buttons->addStretch(1);
    buttons->addWidget(btnLoad);
    buttons->addWidget(btnSave);
    buttons->addWidget(btnHelp);

    lblStatus = new QLabel;
    lblVin = new QLabel;
    lblVin->setTextInteractionFlags(Qt::TextSelectableByMouse);

    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->addLayout(setup);
    layout->addWidget(lblWarning);
    layout->addWidget(tabs, 1);
    layout->addWidget(lblVin);
    layout->addWidget(lblStatus);
    layout->addLayout(buttons);

    resize(900, 600);

    connect(cbBus, &QComboBox::currentIndexChanged, this, &Obd2Window::busChanged);
    connect(cbAddressing, &QComboBox::currentIndexChanged, this, &Obd2Window::addressingChanged);
    connect(spinRate, &QSpinBox::valueChanged, this, &Obd2Window::rateChanged);
    connect(btnDiscover, &QPushButton::clicked, this, &Obd2Window::discover);
    connect(ckShowAll, &QCheckBox::toggled, this, &Obd2Window::rebuildTable);
    connect(btnVin, &QPushButton::clicked, this, &Obd2Window::readVin);
    connect(btnStart, &QPushButton::clicked, this, &Obd2Window::startPolling);
    connect(btnStop, &QPushButton::clicked, this, &Obd2Window::stopPolling);
    connect(btnSave, &QPushButton::clicked, this, &Obd2Window::savePollSetDialog);
    connect(btnLoad, &QPushButton::clicked, this, &Obd2Window::loadPollSetDialog);
    connect(btnHelp, &QPushButton::clicked, this, [this]() { if (helpCallback) helpCallback(); });
    connect(btnMakeDbc, &QPushButton::clicked, this, &Obd2Window::makeDbcDialog);
    connect(btnGraph, &QPushButton::clicked, this, &Obd2Window::graphPolledPids);
    connect(pidTable, &QTableWidget::itemChanged, this, &Obd2Window::tableChanged);
    connect(ckDtcPolling, &QCheckBox::toggled, this, &Obd2Window::dtcSettingsChanged);
    connect(spinDtcSeconds, &QSpinBox::valueChanged, this, &Obd2Window::dtcSettingsChanged);
    connect(btnReadDtcs, &QPushButton::clicked, this, &Obd2Window::readDtcs);
    connect(btnClearDtcs, &QPushButton::clicked, this, &Obd2Window::clearDtcList);
    connect(btnClearCodes, &QPushButton::clicked, this, &Obd2Window::clearCodesDialog);
}

void Obd2Window::setListenOnlyCheck(std::function<bool(int bus)> check)
{
    listenOnlyCheck = check;
    updateWarning();
}

void Obd2Window::setHelpCallback(std::function<void()> callback)
{
    helpCallback = callback;
}

void Obd2Window::setDbcLoader(DbcLoader loader)
{
    dbcLoader = loader;
}

void Obd2Window::setGraphOpener(GraphOpener opener)
{
    graphOpener = opener;
}

void Obd2Window::setClockCheck(std::function<bool()> check)
{
    clockCheck = check;
    updateWarning();
}

QList<quint32> Obd2Window::dbcEcus() const
{
    QList<quint32> ecus;
    for (const Obd2Poller::Ecu &ecu : state.ecus) ecus.append(ecu.replyId);
    if (ecus.isEmpty()) //the usual reply IDs: 0x7E8-0x7EF, or source addresses 0x10-0x17
    {
        for (quint32 i = 0; i < 8; i++)
            ecus.append(addressingMode() == Obd2Poller::Addressing::Standard11Bit ? 0x7E8 + i : 0x18DAF110 + i);
    }
    std::sort(ecus.begin(), ecus.end());
    return ecus;
}

bool Obd2Window::makeDbc(const QString &path, QString *error)
{
    return makeDbc(path, currentBus(), dbcEcus(), error);
}

bool Obd2Window::makeDbc(const QString &path, int bus, const QList<quint32> &ecus, QString *error)
{
    if (ecus.isEmpty())
    {
        if (error) *error = tr("No ECUs to write the DBC for.");
        return false;
    }
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        if (error) *error = file.errorString();
        return false;
    }
    file.write(OBD2::makeDbc(ecus).toUtf8());
    file.close();
    if (dbcLoader && !dbcLoader(path, bus, ecus, error)) return false;
    lblStatus->setText(tr("DBC written to %1 and attached to bus %2").arg(path).arg(bus));
    return true;
}

QList<Obd2Window::GraphSignal> Obd2Window::polledSignals() const
{
    QList<GraphSignal> sigs;
    for (int row = 0; row < pidTable->rowCount(); row++)
    {
        QTableWidgetItem *poll = pidTable->item(row, COL_POLL);
        if (poll->checkState() != Qt::Checked) continue;
        quint32 ecu = poll->data(ROLE_ECU).toUInt();
        quint8 pid = static_cast<quint8>(poll->data(ROLE_PID).toUInt());
        const OBD2::PidInfo *info = OBD2::findMode01Pid(pid);
        if (!info) continue;
        QList<quint32> ecus = ecu ? QList<quint32>{ecu} : dbcEcus();
        for (quint32 e : ecus)
        {
            for (const OBD2::Field &field : info->fields) sigs.append({e, OBD2::dbcSignalName(pid, field)});
        }
    }
    return sigs;
}

void Obd2Window::graphPolledPids()
{
    QList<GraphSignal> sigs = polledSignals();
    if (sigs.isEmpty())
    {
        lblStatus->setText(tr("Tick the PIDs to graph first."));
        return;
    }
    QString error;
    if (!graphOpener || !graphOpener(currentBus(), sigs, &error))
        lblStatus->setText(error.isEmpty() ? tr("Graphs can't be opened here.") : error);
}

void Obd2Window::makeDbcDialog()
{
    QSettings settings;
    QString folder = settings.value("OBD2/LastDbcFolder").toString();
    QString suggested = QString("OBD2_bus%1%2.dbc").arg(currentBus())
                            .arg(addressingMode() == Obd2Poller::Addressing::Extended29Bit ? "_29bit" : "");
    QString filename = QFileDialog::getSaveFileName(this, tr("Make OBD-II DBC File"),
                                                    folder.isEmpty() ? suggested : folder + "/" + suggested,
                                                    tr("DBC files (*.dbc)"));
    if (filename.isEmpty()) return;
    if (!filename.endsWith(".dbc", Qt::CaseInsensitive)) filename += ".dbc";
    settings.setValue("OBD2/LastDbcFolder", QFileInfo(filename).absolutePath());
    QString error;
    if (!makeDbc(filename, &error)) QMessageBox::warning(this, tr("Make DBC"), error);
}

QString Obd2Window::ecuText(quint32 ecuReplyId) const
{
    if (ecuReplyId == 0)
        return tr("All (%1)").arg(addressingMode() == Obd2Poller::Addressing::Standard11Bit ? QString("0x7DF")
                                                                                            : QString("0x18DB33F1"));
    for (int r = 0; r < udsTableWidget->rowCount(); r++) //a UDS ECU listed with a name
    {
        QTableWidgetItem *reply = udsTableWidget->item(r, 2), *name = udsTableWidget->item(r, 0);
        if (reply && name && !name->text().trimmed().isEmpty() && reply->text().toUInt(nullptr, 16) == ecuReplyId)
            return QString("%1 (%2)").arg(name->text().trimmed(), hex(ecuReplyId, ecuReplyId > 0x7FF ? 8 : 3));
    }
    return hex(ecuReplyId, ecuReplyId > 0x7FF ? 8 : 3);
}

QString Obd2Window::formatValues(const QList<OBD2::Value> &values)
{
    QStringList parts;
    for (const OBD2::Value &v : values)
    {
        QString text = v.text.isEmpty() ? formatNumber(v.value, v.field->scale) : v.text;
        if (v.text.isEmpty() && !v.field->unit.isEmpty()) text += " " + v.field->unit;
        if (values.size() > 1) text = v.field->name + " " + text;
        parts.append(text);
    }
    return parts.join(", ");
}

int Obd2Window::rowFor(quint32 ecuReplyId, quint8 pid) const
{
    return rows.value({ecuReplyId, pid}, -1);
}

int Obd2Window::addRow(quint32 ecuReplyId, quint8 pid, bool polled, int intervalMs)
{
    const OBD2::PidInfo *info = OBD2::findMode01Pid(pid);
    int row = pidTable->rowCount();
    pidTable->insertRow(row);

    QTableWidgetItem *poll = new QTableWidgetItem;
    poll->setFlags(Qt::ItemIsUserCheckable | Qt::ItemIsEnabled | Qt::ItemIsSelectable);
    poll->setCheckState(polled ? Qt::Checked : Qt::Unchecked);
    poll->setData(ROLE_ECU, ecuReplyId);
    poll->setData(ROLE_PID, pid);
    pidTable->setItem(row, COL_POLL, poll);

    auto readOnly = [](const QString &text) {
        QTableWidgetItem *item = new QTableWidgetItem(text);
        item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
        return item;
    };
    pidTable->setItem(row, COL_ECU, readOnly(ecuText(ecuReplyId)));
    pidTable->setItem(row, COL_PID, readOnly(hex(pid, 2)));
    pidTable->setItem(row, COL_NAME, readOnly(info ? info->name : tr("Unknown PID")));
    pidTable->setItem(row, COL_VALUE, readOnly(QString()));
    QTableWidgetItem *interval = new QTableWidgetItem(QString::number(intervalMs));
    interval->setToolTip(tr("Time between requests for this PID; 0 polls it as often as the others allow"));
    pidTable->setItem(row, COL_INTERVAL, interval);
    pidTable->setItem(row, COL_UPDATES, readOnly("0"));
    pidTable->setItem(row, COL_TIMEOUTS, readOnly("0"));

    rows.insert({ecuReplyId, pid}, row);
    return row;
}

void Obd2Window::rebuildTable()
{
    //keep what's ticked, and the intervals, across the rebuild
    QHash<RowKey, int> polled;
    for (auto it = rows.constBegin(); it != rows.constEnd(); ++it)
    {
        if (pidTable->item(it.value(), COL_POLL)->checkState() == Qt::Checked)
            polled.insert(it.key(), pidTable->item(it.value(), COL_INTERVAL)->text().toInt());
    }

    updatingTable = true;
    pidTable->setRowCount(0);
    rows.clear();

    auto addFor = [&](quint32 ecu, quint8 pid) {
        if (rows.contains({ecu, pid})) return;
        addRow(ecu, pid, polled.contains({ecu, pid}), polled.value({ecu, pid}, 0));
    };

    const QList<Obd2Poller::Ecu> &ecus = state.ecus;
    if (ecus.isEmpty())
    {
        for (const OBD2::PidInfo &info : OBD2::mode01Pids())
        {
            if (!OBD2::isSupportBitmapPid(info.pid)) addFor(0, info.pid);
        }
    }
    else
    {
        for (const Obd2Poller::Ecu &ecu : ecus)
        {
            for (quint8 pid : ecu.supportedPids) addFor(ecu.replyId, pid);
            if (ckShowAll->isChecked())
            {
                for (const OBD2::PidInfo &info : OBD2::mode01Pids())
                {
                    if (!OBD2::isSupportBitmapPid(info.pid)) addFor(ecu.replyId, info.pid);
                }
            }
        }
    }
    //rows ticked before (for all ECUs, or from a poll set) stay
    for (auto it = polled.constBegin(); it != polled.constEnd(); ++it) addFor(it.key().ecu, it.key().pid);

    updatingTable = false;
    applyPollList();
}

void Obd2Window::setPolled(quint32 ecuReplyId, quint8 pid, bool polled, int intervalMs)
{
    pollChanged();
    int row = rowFor(ecuReplyId, pid);
    updatingTable = true;
    if (row < 0) row = addRow(ecuReplyId, pid, polled, intervalMs);
    else
    {
        pidTable->item(row, COL_POLL)->setCheckState(polled ? Qt::Checked : Qt::Unchecked);
        pidTable->item(row, COL_INTERVAL)->setText(QString::number(intervalMs));
    }
    updatingTable = false;
    applyPollList();
}

void Obd2Window::applyPollList()
{
    QList<Obd2Poller::PollItem> items;
    for (int row = 0; row < pidTable->rowCount(); row++)
    {
        QTableWidgetItem *poll = pidTable->item(row, COL_POLL);
        if (poll->checkState() != Qt::Checked) continue;
        int interval = qMax(0, pidTable->item(row, COL_INTERVAL)->text().toInt());
        items.append({poll->data(ROLE_ECU).toUInt(), static_cast<quint8>(poll->data(ROLE_PID).toUInt()), interval});
    }
    call([p = poller, items]() { p->setPollList(items); });
}

void Obd2Window::tableChanged()
{
    if (updatingTable) return;
    applyPollList();
    pollChanged();
}

void Obd2Window::updateControls()
{
    bool running = state.running;
    bool discovering = state.discovering;
    cbBus->setEnabled(!running && !discovering);
    cbAddressing->setEnabled(!running && !discovering);
    btnDiscover->setEnabled(!running && !discovering);
    btnStart->setEnabled(!running);
    btnStop->setEnabled(running);
    btnLoad->setEnabled(!running);
}

void Obd2Window::updateWarning()
{
    QString text;
    if (cbBus->count() == 0) text = tr("No bus is open. Open a connection first (Connection > Open Connection Window).");
    else if (listenOnlyCheck && listenOnlyCheck(cbBus->currentIndex()))
        text = tr("Bus %1 is listen-only, so no requests can be sent. Turn listen-only off in the connection "
                  "settings.").arg(cbBus->currentIndex());
    if (clockCheck && clockCheck())
    {
        if (!text.isEmpty()) text += "\n";
        text += tr("More than one adapter is open and each stamps its frames with its own clock, so this bus won't "
                   "line up with the others in a log. Pick \"Use system clock\" in the preferences.");
    }
    lblWarning->setText(text);
    lblWarning->setVisible(!text.isEmpty());
}

QString Obd2Window::statusText() const
{
    return lblStatus->text();
}

QString Obd2Window::vinText() const
{
    return lblVin->text();
}

QString Obd2Window::warningText() const
{
    return lblWarning->isHidden() ? QString() : lblWarning->text();
}

void Obd2Window::busChanged()
{
    int bus = currentBus();
    call([p = poller, bus]() { p->setBus(bus); });
    state.ecus.clear(); //the poller forgets them too
    clearDtcList(); //another bus or addressing: other ECUs
    cbVinEcu->clear();
    rebuildTable();
    updateWarning();
    pollChanged();
}

void Obd2Window::addressingChanged()
{
    Obd2Poller::Addressing mode = addressingMode();
    call([p = poller, mode]() { p->setAddressing(mode); });
    state.ecus.clear();
    clearDtcList(); //another bus or addressing: other ECUs
    cbVinEcu->clear();
    rebuildTable();
    pollChanged();
}

void Obd2Window::rateChanged(int perSecond)
{
    call([p = poller, perSecond]() { p->setMaxRequestRate(perSecond); });
}

void Obd2Window::discover()
{
    cbVinEcu->clear();
    state.discovering = true; //until the poller says otherwise
    updateControls();
    lblStatus->setText(tr("Discovering ECUs..."));
    call([p = poller]() { p->discover(); });
}

void Obd2Window::ecuFound(quint32 ecuReplyId)
{
    if (cbVinEcu->findData(ecuReplyId) < 0) cbVinEcu->addItem(ecuText(ecuReplyId), ecuReplyId);
}

void Obd2Window::discoveryFinished()
{
    rebuildTable();
    updateControls();
    if (readAfterDiscovery || startAfterDiscovery)
    {
        const bool read = readAfterDiscovery, start = startAfterDiscovery;
        readAfterDiscovery = startAfterDiscovery = false;
        if (state.ecus.isEmpty()) setDtcStatus(tr("No ECU answered on bus %1.").arg(currentBus()));
        else
        {
            if (read) readDtcs();
            if (start && startPollingFor(startAfterDiscoveryFor))
                setDtcStatus(tr("Reading DTCs every %1 s.").arg(spinDtcSeconds->value()));
        }
    }
    int count = state.ecus.size();
    if (count == 0) lblStatus->setText(tr("No ECU answered. Check the bus, its speed and the addressing."));
    else
    {
        QStringList found;
        for (const Obd2Poller::Ecu &ecu : state.ecus)
            found.append(tr("%1 (%2 PIDs)").arg(ecuText(ecu.replyId)).arg(ecu.supportedPids.size()));
        lblStatus->setText(tr("Found %n ECU(s): ", "", count) + found.join(", "));
    }
}

void Obd2Window::startPolling()
{
    pollStartedBy.clear(); //started here: the user's
    askPollerToStart();
    scheduleLinkUpdate();
}

bool Obd2Window::startPollingFor(const QString &dashboardPath)
{
    const bool started = askPollerToStart();
    if (started) pollStartedBy = dashboardPath;
    scheduleLinkUpdate();
    return started;
}

bool Obd2Window::askPollerToStart()
{
    applyPollList();
    bool any = false;
    for (int row = 0; row < pidTable->rowCount(); row++)
    {
        if (pidTable->item(row, COL_POLL)->checkState() == Qt::Checked) any = true;
    }
    if (!any && !ckDtcPolling->isChecked())
    {
        lblStatus->setText(tr("Tick the PIDs to poll, or Read DTCs while polling, first."));
        return false;
    }
    call([p = poller]() { p->start(); });
    updateControls();
    return true;
}

void Obd2Window::stopPolling()
{
    call([p = poller]() { p->stop(); });
    pollStartedBy.clear();
    updateControls();
    scheduleLinkUpdate();
}

void Obd2Window::pollChanged()
{
    pollStartedBy.clear(); //the user has made it their own
    scheduleLinkUpdate();
}

void Obd2Window::scheduleLinkUpdate()
{
    if (linkUpdatePending) return;
    linkUpdatePending = true;
    QTimer::singleShot(0, this, [this]() {
        linkUpdatePending = false;
        emit linkStateChanged();
    });
}

void Obd2Window::setDtcStatus(const QString &text)
{
    if (lblDtcStatus->text() == text) return;
    lblDtcStatus->setText(text);
    scheduleLinkUpdate();
}

QString Obd2Window::cantSendReason() const
{
    if (cbBus->count() == 0) return tr("No bus is open.");
    if (listenOnlyCheck && listenOnlyCheck(currentBus()))
        return tr("Bus %1 is listen-only, so no requests can be sent.").arg(currentBus());
    return QString();
}

bool Obd2Window::anyPidTicked() const
{
    for (int row = 0; row < pidTable->rowCount(); row++)
        if (pidTable->item(row, COL_POLL)->checkState() == Qt::Checked) return true;
    return false;
}

QString Obd2Window::readDtcsForDashboard()
{
    const QString problem = cantSendReason();
    if (!problem.isEmpty())
    {
        setDtcStatus(problem);
        return problem;
    }
    if (!state.ecus.isEmpty() || !udsEcus().isEmpty())
    {
        readDtcs();
        return dtcStatusText();
    }
    readAfterDiscovery = true;
    discover();
    setDtcStatus(tr("Finding the ECUs on bus %1 first...").arg(currentBus()));
    return dtcStatusText();
}

QString Obd2Window::setDtcPollingForDashboard(bool on, int seconds, const QString &dashboardPath)
{
    seconds = qBound(spinDtcSeconds->minimum(), seconds, spinDtcSeconds->maximum());
    if (!on)
    {
        startAfterDiscovery = false;
        setDtcPolling(false, spinDtcSeconds->value());
        if (state.running && !anyPidTicked()) stopPolling(); //nothing left to ask
        setDtcStatus(tr("DTCs are no longer read while polling."));
        return dtcStatusText();
    }
    const QString problem = cantSendReason();
    if (!problem.isEmpty())
    {
        setDtcStatus(problem);
        return problem;
    }
    setDtcPolling(true, seconds);
    if (state.running)
    {
        setDtcStatus(tr("Reading DTCs every %1 s.").arg(seconds));
        return dtcStatusText();
    }
    if (state.ecus.isEmpty() && udsEcus().isEmpty())
    {
        startAfterDiscovery = true;
        startAfterDiscoveryFor = dashboardPath;
        discover();
        setDtcStatus(tr("Finding the ECUs on bus %1 first...").arg(currentBus()));
        return dtcStatusText();
    }
    if (startPollingFor(dashboardPath)) setDtcStatus(tr("Reading DTCs every %1 s.").arg(seconds));
    return dtcStatusText();
}

PollerStatus Obd2Window::linkState() const
{
    PollerStatus s;
    s.exists = true;
    s.running = state.running;
    s.bus = currentBus();
    s.addressing29 = addressingMode() == Obd2Poller::Addressing::Extended29Bit;
    for (int row = 0; row < pidTable->rowCount(); row++)
    {
        QTableWidgetItem *poll = pidTable->item(row, COL_POLL);
        if (poll->checkState() != Qt::Checked) continue;
        PollerStatus::Item item;
        item.ecuReplyId = poll->data(ROLE_ECU).toUInt();
        item.pid = quint8(poll->data(ROLE_PID).toUInt());
        item.intervalMs = qMax(0, pidTable->item(row, COL_INTERVAL)->text().toInt());
        s.items.append(item);
    }
    for (const Obd2Poller::Ecu &ecu : state.ecus) s.ecus.append(ecu.replyId);
    s.dtcIntervalMs = ckDtcPolling->isChecked() ? spinDtcSeconds->value() * 1000 : 0;
    for (const Obd2Poller::UdsEcu &ecu : udsEcus()) s.udsEcus.append({ecu.name, ecu.requestId, ecu.replyId});
    s.udsStatusMask = quint8(udsMaskEdit->text().toUInt(nullptr, 16) & 0xFF);
    s.startedBy = pollStartedBy;
    s.dtcStatus = lblDtcStatus->text();
    if (cbBus->count() == 0) s.problem = tr("No bus is open.");
    else if (listenOnlyCheck && listenOnlyCheck(s.bus)) s.problem = tr("Bus %1 is listen-only.").arg(s.bus);
    return s;
}

void Obd2Window::readVin()
{
    quint32 ecu = cbVinEcu->currentData().toUInt();
    if (ecu == 0) //nothing discovered yet: the engine ECU's usual address
        ecu = (addressingMode() == Obd2Poller::Addressing::Standard11Bit) ? 0x7E8 : 0x18DAF110;
    lblVin->setText(tr("Reading the VIN from %1...").arg(ecuText(ecu)));
    call([p = poller, ecu]() { p->readVin(ecu); });
}

void Obd2Window::pidUpdated(quint32 ecuReplyId, quint8 pid, const QByteArray &data, const QList<OBD2::Value> &values)
{
    if (OBD2::isSupportBitmapPid(pid)) return;
    int row = rowFor(ecuReplyId, pid);
    bool fromAll = false;
    if (row < 0)
    {
        row = rowFor(0, pid); //an answer to a request for all ECUs
        fromAll = true;
    }
    if (row < 0) return;

    QString text = values.isEmpty() ? QString(data.toHex(' ').toUpper()) : formatValues(values);
    if (fromAll) text += QString(" (%1)").arg(ecuText(ecuReplyId));

    updatingTable = true;
    pidTable->item(row, COL_VALUE)->setText(text);
    QTableWidgetItem *updates = pidTable->item(row, COL_UPDATES);
    updates->setText(QString::number(updates->text().toInt() + 1));
    updatingTable = false;
}

void Obd2Window::pidUnsupported(quint32 ecuReplyId, quint8 pid)
{
    int row = rowFor(ecuReplyId, pid);
    if (row < 0) return;
    updatingTable = true;
    pidTable->item(row, COL_VALUE)->setText(tr("Not supported by this ECU"));
    updatingTable = false;
}

void Obd2Window::requestTimedOut(quint32 ecuReplyId, const QByteArray &request)
{
    if (!request.isEmpty() && (quint8(request[0]) == OBD2::CLEAR_DTCS || Obd2Poller::isUdsClearRequest(request)))
    {
        clearAnswers << (ecuReplyId == 0 ? tr("no ECU answered") : tr("no answer from %1").arg(ecuText(ecuReplyId)));
        setClearNote(tr("Clear: %1; codes may not be cleared.").arg(clearAnswers.join("; ")));
        return;
    }
    if (request.size() < 2 || static_cast<quint8>(request[0]) != OBD2::SHOW_CURRENT_DATA) return;
    int row = rowFor(ecuReplyId, static_cast<quint8>(request[1]));
    if (row < 0) return;
    updatingTable = true;
    QTableWidgetItem *timeouts = pidTable->item(row, COL_TIMEOUTS);
    timeouts->setText(QString::number(timeouts->text().toInt() + 1));
    updatingTable = false;
}

void Obd2Window::vehicleInfoRead(quint32 ecuReplyId, quint8 pid, const QString &text)
{
    if (pid == OBD2::VIN_PID) lblVin->setText(tr("VIN (%1): %2").arg(ecuText(ecuReplyId), text));
}

void Obd2Window::statsChanged()
{
    if (state.discovering) return;
    const Obd2Poller::Stats &s = state.stats;
    lblStatus->setText(tr("Requests: %1   Answers: %2   Timeouts: %3   Refused: %4   Answers in the last second: %5")
                           .arg(s.requests).arg(s.replies).arg(s.timeouts).arg(s.negativeReplies)
                           .arg(s.repliesLastSecond));
}

OBD2PollSet::PollSet Obd2Window::currentPollSet() const
{
    OBD2PollSet::PollSet set;
    set.bus = currentBus();
    set.addressing29 = cbAddressing->currentIndex() == 1;
    set.maxRequestRate = spinRate->value();
    for (int row = 0; row < pidTable->rowCount(); row++)
    {
        QTableWidgetItem *poll = pidTable->item(row, COL_POLL);
        if (poll->checkState() != Qt::Checked) continue;
        set.items.append({poll->data(ROLE_ECU).toUInt(), quint8(poll->data(ROLE_PID).toUInt()),
                          qMax(0, pidTable->item(row, COL_INTERVAL)->text().toInt())});
    }
    set.dtcIntervalMs = ckDtcPolling->isChecked() ? spinDtcSeconds->value() * 1000 : 0;
    for (const Obd2Poller::UdsEcu &ecu : udsEcus()) set.udsEcus.append({ecu.name, ecu.requestId, ecu.replyId});
    set.udsStatusMask = int(udsMaskEdit->text().toUInt(nullptr, 16) & 0xFF);
    return set;
}

QJsonObject Obd2Window::pollSetToJson() const
{
    QJsonObject json = currentPollSet().toJson();
    json["format"] = POLL_SET_FORMAT;
    json["version"] = POLL_SET_VERSION;
    return json;
}

bool Obd2Window::pollSetFromJson(const QJsonObject &json, QString *error)
{
    auto fail = [error](const QString &message) {
        if (error) *error = message;
        return false;
    };
    if (json["format"].toString() != POLL_SET_FORMAT) return fail(tr("This isn't a SavvyCAN OBD-II poll set."));
    if (json["version"].toInt() > POLL_SET_VERSION)
        return fail(tr("This poll set was saved by a newer SavvyCAN (version %1).").arg(json["version"].toInt()));
    OBD2PollSet::PollSet set; //read all of it before changing anything
    if (!OBD2PollSet::PollSet::fromJson(json, &set, error)) return false;
    applyPollSet(set, error);
    return true;
}

void Obd2Window::applyPollSet(const OBD2PollSet::PollSet &set, QString *note)
{
    if (set.bus < cbBus->count()) cbBus->setCurrentIndex(set.bus);
    cbAddressing->setCurrentIndex(set.addressing29 ? 1 : 0);
    if (set.maxRequestRate > 0) spinRate->setValue(set.maxRequestRate);
    setDtcPolling(set.dtcIntervalMs > 0,
                  set.dtcIntervalMs > 0 ? qMax(1, set.dtcIntervalMs / 1000) : spinDtcSeconds->value());
    QList<Obd2Poller::UdsEcu> uds;
    for (const OBD2PollSet::UdsEcu &e : set.udsEcus)
    {
        Obd2Poller::UdsEcu ecu;
        ecu.name = e.name;
        ecu.requestId = e.request;
        ecu.replyId = e.reply;
        uds.append(ecu);
    }
    udsMaskEdit->setText(QString::number(set.udsStatusMask & 0xFF, 16).toUpper().rightJustified(2, '0'));
    setUdsEcus(uds);

    updatingTable = true;
    for (int row = 0; row < pidTable->rowCount(); row++) pidTable->item(row, COL_POLL)->setCheckState(Qt::Unchecked);
    updatingTable = false;
    for (const OBD2PollSet::Item &item : set.items) setPolled(item.ecu, item.pid, true, item.intervalMs);
    applyPollList(); //also when the set has no PIDs: none are polled now

    if (set.bus >= cbBus->count() && note)
        *note = tr("Bus %1 isn't open; using bus %2.").arg(set.bus).arg(cbBus->currentIndex());
}

QString Obd2Window::usePollSetForDashboard(const QJsonObject &obd2, PollerLink::Use use, const QString &dashboardPath)
{
    OBD2PollSet::PollSet set;
    QString error;
    if (!OBD2PollSet::PollSet::fromJson(obd2, &set, &error)) return error;
    if (use == PollerLink::Use::Start && state.running) use = PollerLink::Use::Replace; //Start is offered when stopped
    if (use == PollerLink::Use::Add && !state.running) use = PollerLink::Use::Start;

    QString note;
    if (use == PollerLink::Use::Add)
    {
        const OBD2PollSet::PollSet now = currentPollSet();
        if (!OBD2PollSet::sameBus(now, set)) return tr("The poll runs on another bus or addressing; use Replace.");
        applyPollSet(OBD2PollSet::merged(now, set), &note);
        pollStartedBy = dashboardPath; //after applying, which made it the user's
        scheduleLinkUpdate();
        lblStatus->setText(tr("Added a dashboard's poll set: %1.").arg(currentPollSet().describe()));
        return tr("Added to the poll: now %1.").arg(currentPollSet().describe());
    }
    startAfterDiscovery = false;
    if (use == PollerLink::Use::Replace && state.running) stopPolling();
    applyPollSet(set, &note);
    const QString prefix = note.isEmpty() ? QString() : note + " ";
    if (use == PollerLink::Use::Load) return prefix + tr("Loaded %1; not started.").arg(set.describe());

    const QString problem = cantSendReason();
    if (!problem.isEmpty()) return prefix + problem;
    //DTCs alone need the ECUs found first, as Read DTCs while polling does
    if (!anyPidTicked() && state.ecus.isEmpty() && udsEcus().isEmpty() && ckDtcPolling->isChecked())
    {
        startAfterDiscovery = true;
        startAfterDiscoveryFor = dashboardPath;
        discover();
        return prefix + tr("Finding the ECUs on bus %1 first...").arg(currentBus());
    }
    if (!startPollingFor(dashboardPath)) return prefix + lblStatus->text();
    lblStatus->setText(tr("Polling for a dashboard: %1.").arg(set.describe()));
    return prefix + tr("Polling %1.").arg(set.describe());
}

QString Obd2Window::stopPollingForDashboard(const QString &dashboardPath)
{
    if (!dashboardPath.isEmpty())
    {
        startAfterDiscovery = startAfterDiscovery && startAfterDiscoveryFor != dashboardPath;
        if (pollStartedBy != dashboardPath) return QString(); //the user's, or another file's
    }
    if (!state.running) return QString();
    stopPolling();
    lblStatus->setText(dashboardPath.isEmpty() ? tr("Stopped from the dashboard.")
                                               : tr("Stopped: the dashboard that started it closed."));
    return tr("Polling stopped.");
}

void Obd2Window::renamePollOwner(const QString &from, const QString &to)
{
    if (pollStartedBy.isEmpty() || pollStartedBy != from) return;
    pollStartedBy = to;
    scheduleLinkUpdate();
}

bool Obd2Window::savePollSet(const QString &filename, QString *error) const
{
    QFile file(filename);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        if (error) *error = file.errorString();
        return false;
    }
    file.write(QJsonDocument(pollSetToJson()).toJson());
    return true;
}

bool Obd2Window::loadPollSet(const QString &filename, QString *error)
{
    QFile file(filename);
    if (!file.open(QIODevice::ReadOnly))
    {
        if (error) *error = file.errorString();
        return false;
    }
    QJsonParseError parseError;
    QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (!doc.isObject())
    {
        if (error) *error = tr("Not a JSON file: %1").arg(parseError.errorString());
        return false;
    }
    return pollSetFromJson(doc.object(), error);
}

void Obd2Window::savePollSetDialog()
{
    QSettings settings;
    QString filename = QFileDialog::getSaveFileName(this, tr("Save OBD-II Poll Set"),
                                                    settings.value("OBD2/LastPollSetPath").toString(),
                                                    tr("OBD-II poll sets (*.obd)"));
    if (filename.isEmpty()) return;
    if (!filename.endsWith(".obd", Qt::CaseInsensitive)) filename += ".obd";
    QString error;
    if (!savePollSet(filename, &error)) QMessageBox::warning(this, tr("Save Poll Set"), error);
    else settings.setValue("OBD2/LastPollSetPath", filename);
}

void Obd2Window::loadPollSetDialog()
{
    QSettings settings;
    QString filename = QFileDialog::getOpenFileName(this, tr("Load OBD-II Poll Set"),
                                                    settings.value("OBD2/LastPollSetPath").toString(),
                                                    tr("OBD-II poll sets (*.obd);;All files (*)"));
    if (filename.isEmpty()) return;
    QString error;
    bool ok = loadPollSet(filename, &error);
    if (!ok) QMessageBox::warning(this, tr("Load Poll Set"), error);
    else
    {
        settings.setValue("OBD2/LastPollSetPath", filename);
        if (!error.isEmpty()) QMessageBox::information(this, tr("Load Poll Set"), error);
    }
}

void Obd2Window::closeEvent(QCloseEvent *event)
{
    stopPolling(); //nothing keeps asking the car once the window is gone
    event->accept();
}

void Obd2Window::showEvent(QShowEvent *event)
{
    updateWarning(); //connections or the clock setting may have changed while the window was closed
    QDialog::showEvent(event);
}

void Obd2Window::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_F1)
    {
        if (helpCallback) helpCallback();
        return;
    }
    QDialog::keyPressEvent(event);
}

// ---------- DTCs ----------

void Obd2Window::setDtcPolling(bool on, int seconds)
{
    spinDtcSeconds->setValue(seconds);
    ckDtcPolling->setChecked(on);
    dtcSettingsChanged();
}

bool Obd2Window::isDtcPolling() const
{
    return ckDtcPolling->isChecked();
}

void Obd2Window::dtcSettingsChanged()
{
    const int ms = ckDtcPolling->isChecked() ? spinDtcSeconds->value() * 1000 : 0;
    call([p = poller, ms]() { p->setDtcInterval(ms); });
    pollChanged();
}

void Obd2Window::readDtcs()
{
    if (state.ecus.isEmpty() && udsEcus().isEmpty())
    {
        setDtcStatus(tr("Discover the ECUs first, or list UDS ECUs: DTCs are asked of each ECU."));
        return;
    }
    setDtcStatus(tr("Reading DTCs..."));
    call([p = poller]() { p->readDtcs(); });
}

void Obd2Window::clearDtcList()
{
    dtcRows.clear();
    lastDtcRead = QDateTime();
    rebuildDtcTable();
    setDtcStatus(QString());
}

void Obd2Window::dtcsRead(quint32 ecuReplyId, const QByteArray &payload)
{
    DtcDecode::Reply reply;
    if (!DtcDecode::decode(payload, &reply)) return;
    const QDateTime now = QDateTime::currentDateTime();
    lastDtcRead = now;
    //the latest reply of a kind from an ECU says what's present now
    for (DtcRow &row : dtcRows)
        if (row.ecu == ecuReplyId && row.dtc.kind == reply.kind) row.present = false;
    for (const DtcDecode::Dtc &dtc : reply.dtcs)
    {
        auto it = std::find_if(dtcRows.begin(), dtcRows.end(), [&](const DtcRow &row) {
            return row.ecu == ecuReplyId && row.dtc.kind == dtc.kind && row.dtc.code == dtc.code;
        });
        if (it == dtcRows.end())
        {
            DtcRow row;
            row.ecu = ecuReplyId;
            row.dtc = dtc;
            row.first = now;
            dtcRows.append(row);
            it = dtcRows.end() - 1;
        }
        it->last = now;
        it->count++;
        it->dtc.status = dtc.status;
        it->present = DtcDecode::isActive(dtc);
    }
    rebuildDtcTable();
}

void Obd2Window::rebuildDtcTable()
{
    QList<DtcRow> sorted = dtcRows;
    //present ones first, then by ECU and code
    std::stable_sort(sorted.begin(), sorted.end(), [](const DtcRow &a, const DtcRow &b) {
        if (a.present != b.present) return a.present;
        if (a.ecu != b.ecu) return a.ecu < b.ecu;
        if (a.dtc.kind != b.dtc.kind) return int(a.dtc.kind) < int(b.dtc.kind);
        return a.dtc.code < b.dtc.code;
    });
    dtcTableWidget->setRowCount(sorted.size());
    const QColor gone = palette().color(QPalette::Disabled, QPalette::Text);
    for (int r = 0; r < sorted.size(); r++)
    {
        const DtcRow &row = sorted[r];
        QString kind = DtcDecode::kindName(row.dtc.kind);
        const QString words = DtcDecode::statusText(row.dtc);
        if (!words.isEmpty()) kind += ": " + words;
        const QStringList texts = {ecuText(row.ecu), row.dtc.text(), kind,
                                   row.present ? tr("yes") : tr("cleared"), QString::number(row.count),
                                   row.first.toString("HH:mm:ss"), row.last.toString("HH:mm:ss")};
        for (int c = 0; c < texts.size(); c++)
        {
            auto *item = new QTableWidgetItem(texts[c]);
            if (!row.present) item->setForeground(gone);
            dtcTableWidget->setItem(r, c, item);
        }
    }
    updateDtcStatus();
}

void Obd2Window::updateDtcStatus()
{
    if (!lastDtcRead.isValid()) return;
    int present = 0;
    for (const DtcRow &row : dtcRows) present += row.present ? 1 : 0;
    QString text = present == 0 ? tr("No DTCs present (read at %1).").arg(lastDtcRead.toString("HH:mm:ss"))
                       : present == 1 ? tr("1 DTC present (read at %1).").arg(lastDtcRead.toString("HH:mm:ss"))
                                      : tr("%1 DTCs present (read at %2).").arg(present).arg(lastDtcRead.toString("HH:mm:ss"));
    //the modes an ECU refused, so a missing kind isn't mistaken for "no codes"
    QStringList refused;
    for (const Obd2Poller::Ecu &ecu : state.ecus)
    {
        QStringList modes;
        if (ecu.unsupportedServices.contains(OBD2::SHOW_STORED_DTCS)) modes << tr("stored (03)");
        if (ecu.unsupportedServices.contains(OBD2::SHOW_PENDING_DTCS)) modes << tr("pending (07)");
        if (ecu.unsupportedServices.contains(OBD2::PERMANENT_DTCS)) modes << tr("permanent (0A)");
        if (!modes.isEmpty()) refused << tr("%1 doesn't report %2 codes").arg(ecuText(ecu.replyId), modes.join(", "));
    }
    for (quint32 id : state.udsRefused) refused << tr("%1 doesn't support 19 02").arg(ecuText(id));
    refused.sort();
    if (!refused.isEmpty()) text += " " + refused.join("; ") + ".";
    if (!clearNote.isEmpty()) text += " " + clearNote;
    setDtcStatus(text);
}

QString Obd2Window::dtcStatusText() const
{
    return lblDtcStatus->text();
}

// ---------- UDS ECUs ----------

void Obd2Window::setUdsEcus(const QList<Obd2Poller::UdsEcu> &ecus)
{
    updatingUds = true;
    udsTableWidget->setRowCount(ecus.size());
    for (int r = 0; r < ecus.size(); r++)
    {
        const Obd2Poller::UdsEcu &ecu = ecus[r];
        udsTableWidget->setItem(r, 0, new QTableWidgetItem(ecu.name));
        udsTableWidget->setItem(r, 1, new QTableWidgetItem(QString::number(ecu.requestId, 16).toUpper()));
        udsTableWidget->setItem(r, 2, new QTableWidgetItem(QString::number(ecu.replyId, 16).toUpper()));
    }
    updatingUds = false;
    udsEcusChanged();
}

QList<Obd2Poller::UdsEcu> Obd2Window::udsEcus() const
{
    QList<Obd2Poller::UdsEcu> list;
    for (int r = 0; r < udsTableWidget->rowCount(); r++)
    {
        auto text = [this, r](int c) {
            QTableWidgetItem *item = udsTableWidget->item(r, c);
            return item ? item->text().trimmed() : QString();
        };
        bool okRequest = false, okReply = false;
        QString request = text(1), reply = text(2);
        if (request.startsWith("0x", Qt::CaseInsensitive)) request = request.mid(2);
        if (reply.startsWith("0x", Qt::CaseInsensitive)) reply = reply.mid(2);
        Obd2Poller::UdsEcu ecu;
        ecu.name = text(0);
        ecu.requestId = request.toUInt(&okRequest, 16);
        ecu.replyId = reply.toUInt(&okReply, 16);
        if (!okRequest || !okReply || ecu.requestId == 0 || ecu.replyId == 0 || ecu.requestId == ecu.replyId
            || ecu.requestId > 0x1FFFFFFF || ecu.replyId > 0x1FFFFFFF)
            continue;
        bool taken = false;
        for (const Obd2Poller::UdsEcu &other : list) taken = taken || other.replyId == ecu.replyId;
        if (!taken) list.append(ecu);
    }
    return list;
}

void Obd2Window::udsEcusChanged()
{
    //say which rows can't be used, so a typo doesn't just quietly do nothing
    QStringList problems;

    QSet<QString> replies;
    for (int r = 0; r < udsTableWidget->rowCount(); r++)
    {
        auto text = [this, r](int c) {
            QTableWidgetItem *item = udsTableWidget->item(r, c);
            return item ? item->text().trimmed() : QString();
        };
        if (text(1).isEmpty() && text(2).isEmpty()) continue; //still being filled in
        QString request = text(1), reply = text(2);
        if (request.startsWith("0x", Qt::CaseInsensitive)) request = request.mid(2);
        if (reply.startsWith("0x", Qt::CaseInsensitive)) reply = reply.mid(2);
        bool okRequest = false, okReply = false;
        const uint requestId = request.toUInt(&okRequest, 16), replyId = reply.toUInt(&okReply, 16);
        const QString which = text(0).isEmpty() ? tr("Row %1").arg(r + 1) : text(0);
        if (!okRequest || !okReply || requestId == 0 || replyId == 0 || requestId > 0x1FFFFFFF || replyId > 0x1FFFFFFF)
            problems << tr("%1: the IDs must be in hex, such as 7A0 and 7A8").arg(which);
        else if (requestId == replyId) problems << tr("%1: the request and reply IDs must differ").arg(which);
        else if (replies.contains(reply.toUpper())) problems << tr("%1: another UDS ECU has that reply ID").arg(which);
        else
        {
            replies.insert(reply.toUpper());
        }
    }
    bool okMask = false;
    const uint mask = udsMaskEdit->text().trimmed().toUInt(&okMask, 16);
    if (!okMask || mask > 0xFF)
    {
        problems << tr("The status mask must be one byte in hex, such as FF");
        udsMaskEdit->setText("FF");
    }
    udsError = problems.join("; ");
    if (!udsError.isEmpty()) setDtcStatus(udsError + ".");

    const QList<Obd2Poller::UdsEcu> ecus = udsEcus();
    const quint8 statusMask = quint8(udsMaskEdit->text().toUInt(nullptr, 16) & 0xFF);
    call([p = poller, ecus, statusMask]() {
        p->setUdsStatusMask(statusMask);
        p->setUdsEcus(ecus);
    });
    pollChanged();

}

// ---------- clearing DTCs ----------

QString Obd2Window::functionalText() const
{
    return addressingMode() == Obd2Poller::Addressing::Standard11Bit ? QString("0x7DF") : QString("0x18DB33F1");
}

bool Obd2Window::isObdReplyId(quint32 id) const
{
    if (addressingMode() == Obd2Poller::Addressing::Standard11Bit) return id >= 0x7E8 && id <= 0x7EF;
    return (id & 0x1FFFFF00) == 0x18DAF100;
}

QList<Obd2Window::ClearTarget> Obd2Window::clearTargets() const
{
    QList<ClearTarget> list;
    for (const Obd2Poller::Ecu &ecu : state.ecus) list.append({false, ecu.replyId});
    if (hasAskedTarget && !askedTarget.uds && !list.contains(askedTarget)) list.append(askedTarget);
    std::sort(list.begin(), list.end(), [](const ClearTarget &a, const ClearTarget &b) { return a.replyId < b.replyId; });
    list.append({false, 0});
    for (const Obd2Poller::UdsEcu &ecu : udsEcus()) list.append({true, ecu.replyId});
    return list;
}

QString Obd2Window::clearTargetName(const ClearTarget &t) const
{
    if (!t.uds && t.replyId == 0) return tr("All OBD-II ECUs (%1)").arg(functionalText());
    if (!t.uds) return tr("OBD-II ECU %1").arg(ecuText(t.replyId));
    for (const Obd2Poller::UdsEcu &ecu : udsEcus())
    {
        if (ecu.replyId != t.replyId) continue;
        const QString ids = tr("%1 to %2").arg(hex(ecu.requestId, ecu.requestId > 0x7FF ? 8 : 3),
                                               hex(ecu.replyId, ecu.replyId > 0x7FF ? 8 : 3));
        return ecu.name.trimmed().isEmpty() ? tr("UDS ECU %1").arg(ids) : tr("UDS ECU %1 (%2)").arg(ecu.name.trimmed(), ids);
    }
    return tr("UDS ECU %1").arg(hex(t.replyId, t.replyId > 0x7FF ? 8 : 3));
}

QString Obd2Window::clearWarning(const ClearTarget &t) const
{
    const QString name = clearTargetName(t).toHtmlEscaped();
    if (t.uds)
        return tr("<b>This erases every trouble code in %1.</b> It sends ClearDiagnosticInformation (14 FF FF FF), "
                  "which tells the ECU to delete all its codes with their snapshot and extended data. It can't be "
                  "undone.<br><br>Some ECUs only accept it with the engine off, or in an extended diagnostic session.")
            .arg(name);
    const QString who = t.replyId == 0 ? tr("every OBD-II ECU that answers %1").arg(functionalText())
                                       : name;
    return tr("<b>This erases the trouble codes in %1.</b> It sends Mode 04, which tells the ECU to delete its stored "
              "and pending codes, their freeze frames and test results, and to reset its readiness monitors: the car "
              "may fail an emissions or roadworthiness check until it has been driven enough to complete them again. "
              "Permanent codes stay until the ECU sees the fault gone. It can't be undone.<br><br>"
              "Do it with the ignition on and the engine off; most ECUs refuse otherwise.")
        .arg(who.toHtmlEscaped());
}

QString Obd2Window::nrcText(quint8 code)
{
    switch (code)
    {
    case 0x11: return tr("service not supported");
    case 0x12: return tr("sub-function not supported");
    case 0x13: return tr("wrong length");
    case 0x22: return tr("conditions not correct (is the engine running?)");
    case 0x31: return tr("request out of range");
    case 0x33: return tr("security access denied");
    case 0x72: return tr("general programming failure");
    case 0x7F: return tr("not in this diagnostic session");
    default: return tr("negative response 0x%1").arg(QString::number(code, 16).toUpper().rightJustified(2, '0'));
    }
}

bool Obd2Window::clearCodes(const ClearTarget &t)
{
    if (listenOnlyCheck && listenOnlyCheck(currentBus()))
    {
        setClearNote(tr("Bus %1 is listen-only, so the clear request can't be sent.").arg(currentBus()));
        return false;
    }
    if (t.uds)
    {
        bool listed = false;
        for (const Obd2Poller::UdsEcu &ecu : udsEcus()) listed = listed || ecu.replyId == t.replyId;
        if (!listed) return false;
        call([p = poller, id = t.replyId]() { p->clearUdsDtcs(id); });
    }
    else
    {
        if (t.replyId != 0 && !isObdReplyId(t.replyId)) return false;
        call([p = poller, id = t.replyId]() { p->clearDtcs(id); });
    }
    clearAnswers.clear();
    setClearNote(tr("Clearing the codes in %1...").arg(clearTargetName(t)));
    return true;
}

void Obd2Window::setClearNote(const QString &text)
{
    clearNote = text;
    if (lastDtcRead.isValid()) updateDtcStatus();
    else setDtcStatus(text);
}

void Obd2Window::dtcsCleared(quint32 ecuReplyId, bool cleared, quint8 code)
{
    clearAnswers << (cleared ? tr("%1 cleared its codes").arg(ecuText(ecuReplyId))
                             : tr("%1 refused: %2").arg(ecuText(ecuReplyId), nrcText(code)));
    setClearNote(tr("Clear: %1.").arg(clearAnswers.join("; ")));
    //read them again (read-only), so the list shows what's left
    if (cleared && (!state.ecus.isEmpty() || !udsEcus().isEmpty())) call([p = poller]() { p->readDtcs(); });
}

void Obd2Window::clearCodesDialog()
{
    openClearDialog(ClearTarget{false, state.ecus.size() == 1 ? state.ecus.first().replyId : 0});
}

void Obd2Window::askToClear(int bus, quint32 replyId, bool uds)
{
    tabs->setCurrentIndex(1); //DTCs
    if (bus != currentBus())
    {
        setClearNote(tr("That code came from bus %1, and the poller is on bus %2: choose bus %1 here to clear it.")
                         .arg(bus).arg(currentBus()));
        return;
    }
    if (uds)
    {
        bool listed = false;
        for (const Obd2Poller::UdsEcu &ecu : udsEcus()) listed = listed || ecu.replyId == replyId;
        if (!listed)
        {
            setClearNote(tr("List %1 under UDS ECUs, with its request ID, to clear its codes from here.")
                             .arg(hex(replyId, replyId > 0x7FF ? 8 : 3)));
            return;
        }
    }
    else if (!isObdReplyId(replyId))
    {
        setClearNote(tr("%1 isn't an OBD-II reply ID with this addressing, so its codes can't be cleared from here.")
                         .arg(hex(replyId, replyId > 0x7FF ? 8 : 3)));
        return;
    }
    else
    {
        hasAskedTarget = true;
        askedTarget = {false, replyId};
    }
    openClearDialog({uds, replyId});
}

void Obd2Window::openClearDialog(const ClearTarget &chosen)
{
    if (openDialog) openDialog->close();
    const QList<ClearTarget> targets = clearTargets();
    QStringList names, warnings;
    for (const ClearTarget &t : targets)
    {
        names << clearTargetName(t);
        warnings << clearWarning(t);
    }
    const int index = std::max(0, int(targets.indexOf(chosen)));
    openDialog = new Obd2ClearDialog(targets, names, warnings, index, this);
    openDialog->setAttribute(Qt::WA_DeleteOnClose);
    Obd2ClearDialog *d = openDialog;
    connect(d, &QDialog::accepted, this, [this, d]() { clearCodes(d->target()); });
    connect(d, &QDialog::finished, this, [this, d]() { if (openDialog == d) openDialog = nullptr; }); //closing deletes it
    d->open();
}

Obd2ClearDialog::Obd2ClearDialog(const QList<Obd2Window::ClearTarget> &targets, const QStringList &names,
                                 const QStringList &warnings, int chosen, QWidget *parent)
    : QDialog(parent), targetList(targets), warningList(warnings)
{
    setWindowTitle(tr("Clear Trouble Codes"));
    box = new QComboBox;
    box->addItems(names);
    warning = new QLabel;
    warning->setWordWrap(true);
    warning->setTextFormat(Qt::RichText);
    warning->setMinimumWidth(460);
    auto *buttons = new QDialogButtonBox;
    clearBtn = buttons->addButton(tr("Clear Codes"), QDialogButtonBox::AcceptRole);
    QPushButton *cancel = buttons->addButton(QDialogButtonBox::Cancel);
    clearBtn->setAutoDefault(false);
    cancel->setDefault(true); //Enter doesn't clear anything
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    auto *form = new QHBoxLayout;
    form->addWidget(new QLabel(tr("ECU:")));
    form->addWidget(box, 1);
    auto *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addWidget(warning);
    layout->addWidget(buttons);
    connect(box, &QComboBox::currentIndexChanged, this, [this](int i) { warning->setText(warningList.value(i)); });
    box->setCurrentIndex(qBound(0, chosen, int(targets.size()) - 1));
    warning->setText(warningList.value(box->currentIndex()));
}

Obd2Window::ClearTarget Obd2ClearDialog::target() const
{
    return targetList.value(box->currentIndex());
}

QString Obd2ClearDialog::warningText() const
{
    return warning->text();
}
