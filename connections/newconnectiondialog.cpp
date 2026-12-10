#include <QCanBus>
#include <QListWidget>
#include <QPushButton>
#include <QGroupBox>
#include <QLabel>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QApplication>
#include <QPointer>
#include <QThreadPool>
#include "newconnectiondialog.h"
#include "ui_newconnectiondialog.h"
#include "picoflexray.h"
#include "kvasercanlib.h"
#include "connections/devicescanner.h"
#ifdef GS_USB_DRIVER_ENABLED
#include "connections/gs_usb_driver/gs_usb.h"
#endif

NewConnectionDialog::NewConnectionDialog(QVector<QString>* gvretips, QVector<QString>* kayakhosts, QVector<candle_handle>* gsusbIDs, QWidget *parent) :
    QDialog(parent),
    ui(new Ui::NewConnectionDialog),
    remoteDeviceIPGVRET(gvretips),
    remoteBusKayak(kayakhosts),
    remoteDeviceGSUSB(gsusbIDs)
{
    ui->setupUi(this);
    if (isSerialBusAvailable())
    {
        ui->rbSocketCAN->setEnabled(true);
    }
    else
    {
        ui->rbSocketCAN->setEnabled(false);
        QString errorString;
        const QList<QCanBusDeviceInfo> devices = QCanBus::instance()->availableDevices(QStringLiteral("socketcan"), &errorString);
        if (!errorString.isEmpty()) ui->rbSocketCAN->setToolTip(errorString);
    }


    connect(ui->rbGVRET, &QAbstractButton::clicked, this, &NewConnectionDialog::handleConnTypeChanged);
    connect(ui->rbSocketCAN, &QAbstractButton::clicked, this, &NewConnectionDialog::handleConnTypeChanged);
    connect(ui->rbRemote, &QAbstractButton::clicked, this, &NewConnectionDialog::handleConnTypeChanged);
    connect(ui->rbKayak, &QAbstractButton::clicked, this, &NewConnectionDialog::handleConnTypeChanged);
    connect(ui->rbMQTT, &QAbstractButton::clicked, this, &NewConnectionDialog::handleConnTypeChanged);
    connect(ui->rbLawicel, &QAbstractButton::clicked, this, &NewConnectionDialog::handleConnTypeChanged);
    connect(ui->rbCANserver, &QAbstractButton::clicked, this, &NewConnectionDialog::handleConnTypeChanged);
    connect(ui->rbCanlogserver, &QAbstractButton::clicked, this, &NewConnectionDialog::handleConnTypeChanged);
    connect(ui->rbPicoFlexRay, &QAbstractButton::clicked, this, &NewConnectionDialog::handleConnTypeChanged);
    if (!PicoFlexRay::isAvailable())
    {
        ui->rbPicoFlexRay->setEnabled(false);
        ui->rbPicoFlexRay->setToolTip(tr("This SavvyCAN was built without libusb"));
    }
    connect(ui->rbKvaser, &QAbstractButton::clicked, this, &NewConnectionDialog::handleConnTypeChanged);
    if (!KvaserCanlib::isAvailable())
    {
        ui->rbKvaser->setEnabled(false);
        ui->rbKvaser->setToolTip(tr("The Kvaser drivers (CANlib) aren't installed on this computer"));
    }
#ifdef GS_USB_DRIVER_ENABLED
    connect(ui->rbGSUSB, &QAbstractButton::clicked, this, &NewConnectionDialog::handleConnTypeChanged);
#else
    ui->rbGSUSB->setVisible(false); //gs_usb backend not compiled in (non-Windows build)
#endif

    connect(ui->cbDeviceType, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &NewConnectionDialog::handleDeviceTypeChanged);
    connect(ui->cbPort, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &NewConnectionDialog::handlePortChanged);
    connect(ui->btnOK, &QPushButton::clicked, this, &NewConnectionDialog::handleCreateButton);

    ui->lblDeviceType->setHidden(true);
    ui->cbDeviceType->setHidden(true);
    ui->cbCANSpeed->setHidden(true);
    ui->cbSerialSpeed->setHidden(true);
    ui->lblCANSpeed->setHidden(true);
    ui->lblSerialSpeed->setHidden(true);
    ui->cbCanFd->setHidden(true);
    ui->cbDataRate->setHidden(true);
    ui->lblDataRate->setHidden(true);

    selectSerial();

    buildDetectPanel(); //detected devices are the primary way to connect; manual setup collapses below

    qDebug() << "Was passed " << remoteDeviceIPGVRET->count() << " remote GVRET IPs";
    qDebug() << "Was passed " << remoteBusKayak->count() << " remote Kayak Busses";
}

//Build the "Detected devices" group at the top of the dialog and a collapsible toggle for the
//original manual controls. Picking a detected device drives the same manual controls, so the
//existing getConnectionType()/getPortName()/… path (and the Create button) are unchanged.
void NewConnectionDialog::buildDetectPanel()
{
    mManualWidgets = { ui->gbType, ui->lblDeviceType, ui->cbDeviceType, ui->lPort, ui->cbPort,
                       ui->lblSerialSpeed, ui->cbSerialSpeed, ui->lblCANSpeed, ui->cbCANSpeed,
                       ui->cbCanFd, ui->lblDataRate, ui->cbDataRate };

    QGroupBox *box = new QGroupBox(tr("Detected devices"), this);
    QVBoxLayout *v = new QVBoxLayout(box);
    QLabel *hint = new QLabel(tr("Pick a detected device to connect (double-click to connect at once), "
                                 "or open Manual setup below."), box);
    hint->setWordWrap(true);
    v->addWidget(hint);
    mDetectedList = new QListWidget(box);
    mDetectedList->setSelectionMode(QAbstractItemView::SingleSelection);
    v->addWidget(mDetectedList);
    QHBoxLayout *btnRow = new QHBoxLayout();
    mRescanButton = new QPushButton(tr("Rescan"), box);
    connect(mRescanButton, &QPushButton::clicked, this, &NewConnectionDialog::rescanDevices);
    btnRow->addWidget(mRescanButton);
    QPushButton *identify = new QPushButton(tr("Identify selected"), box);
    identify->setToolTip(tr("Probe the selected serial device with the GVRET handshake to confirm it's a GVRET adapter"));
    connect(identify, &QPushButton::clicked, this, &NewConnectionDialog::onIdentifyClicked);
    btnRow->addWidget(identify);
    btnRow->addStretch(1);
    v->addLayout(btnRow);
    connect(mDetectedList, &QListWidget::itemClicked, this, &NewConnectionDialog::onDetectedClicked);
    connect(mDetectedList, &QListWidget::itemActivated, this, &NewConnectionDialog::onDetectedActivated);

    mManualToggle = new QPushButton(tr("Manual setup ▸"), this);
    mManualToggle->setCheckable(true);
    connect(mManualToggle, &QPushButton::toggled, this, [this](bool on){
        mManualToggle->setText(on ? tr("Manual setup ▾") : tr("Manual setup ▸"));
        setManualVisible(on);
    });

    ui->verticalLayout->insertWidget(0, box);            //detected group at the very top
    ui->verticalLayout->insertWidget(1, mManualToggle);  //toggle above the manual block

    setManualVisible(false); //collapsed by default
    rescanDevices();
}

void NewConnectionDialog::setManualVisible(bool show)
{
    if (!show) {
        for (QWidget *w : mManualWidgets) if (w) w->setVisible(false);
        return;
    }
    //reveal the type picker + port, then let the per-type logic set the rest of the fields' visibility
    ui->gbType->setVisible(true);
    ui->lPort->setVisible(true);
    ui->cbPort->setVisible(true);
    handleConnTypeChanged();
}

//Scan on worker threads, one per QtSerialBus plugin plus one for the other sources: a plugin can take seconds
//to enumerate its devices (e.g. a network browse), which would freeze the UI, and the other devices shouldn't
//wait for it. Each result is added to the list when it comes in, unless the dialog is gone by then.
void NewConnectionDialog::rescanDevices()
{
    if (!mDetectedList || mScansRunning > 0) return;
    const QStringList plugins = QCanBus::instance()->plugins();
    mScansRunning = plugins.size() + 1;
    mRescanButton->setEnabled(false);
    mDetected.clear();
    mPluginDevices.clear();
    mDetectedList->clear(); //no note yet: most plugins answer within milliseconds

    QPointer<NewConnectionDialog> self(this);
    const QVector<QString> gvretIps = *remoteDeviceIPGVRET;
    const QVector<QString> kayakHosts = *remoteBusKayak;
    QThreadPool::globalInstance()->start([self, gvretIps, kayakHosts]() {
        const QList<DetectedDevice> found = DeviceScanner::scan(gvretIps, kayakHosts);
        QMetaObject::invokeMethod(qApp, [self, found]() {
            if (self) self->addScanResult(found, QString(), QStringList());
        }, Qt::QueuedConnection);
    });
    for (const QString &plugin : plugins) {
        QThreadPool::globalInstance()->start([self, plugin]() {
            QStringList names;
            const QList<DetectedDevice> found = DeviceScanner::scanPlugin(plugin, &names);
            QMetaObject::invokeMethod(qApp, [self, found, plugin, names]() {
                if (self) self->addScanResult(found, plugin, names);
            }, Qt::QueuedConnection);
        });
    }
}

//One scan finished (plugin is empty for the sources other than QtSerialBus)
void NewConnectionDialog::addScanResult(const QList<DetectedDevice> &found, const QString &plugin, const QStringList &names)
{
    mScansRunning--;
    mRescanButton->setEnabled(mScansRunning == 0);
    mDetected += found;
    DeviceScanner::labelAndSort(mDetected);
    if (!plugin.isEmpty()) {
        mPluginDevices[plugin] = names;
        //this plugin was picked in Manual setup while it was scanning: show its devices now
        if (ui->rbSocketCAN->isChecked() && ui->cbDeviceType->currentText() == plugin && ui->cbPort->currentText().isEmpty())
            handleDeviceTypeChanged();
    }
    showDetected();
}

//(Re)fill the detected list, keeping the selected device selected
void NewConnectionDialog::showDetected()
{
    const QString selected = mDetectedList->currentItem() ? mDetectedList->currentItem()->text() : QString();
    mDetectedList->clear();
    if (mDetected.isEmpty() && mScansRunning == 0) {
        QListWidgetItem *none = new QListWidgetItem(tr("No devices detected — use Manual setup"), mDetectedList);
        none->setFlags(Qt::NoItemFlags);
        return;
    }
    for (int i = 0; i < mDetected.size(); i++) {
        const DetectedDevice &d = mDetected.at(i);
        const QString conf = d.confidence == DetectedDevice::Certain ? QString()
                           : d.confidence == DetectedDevice::Likely  ? tr("  (likely)")
                           :                                           tr("  (confirm type)");
        QListWidgetItem *it = new QListWidgetItem(
            QStringLiteral("%1 — %2%3").arg(d.displayName, d.location, conf), mDetectedList);
        it->setData(Qt::UserRole, i);
        if (!d.detail.isEmpty()) it->setToolTip(d.detail);
        if (it->text() == selected) mDetectedList->setCurrentItem(it);
    }
    if (mScansRunning > 0) { //a small note at the end while a slower plugin is still scanning
        QListWidgetItem *busy = new QListWidgetItem(tr("Scanning for devices…"), mDetectedList);
        busy->setFlags(Qt::NoItemFlags);
    }
}

//Drive the manual controls from a detected device so the existing create path connects to it.
void NewConnectionDialog::applyDetected(const DetectedDevice &d)
{
    if (d.type == CANCon::NONE) return;
    setPortName(d.type, d.portArg, d.driver); //checks the right connection-type radio
    handleConnTypeChanged();                   //populate cbPort / cbDeviceType for that type
    if (d.type == CANCon::SERIALBUS && !d.driver.isEmpty()) {
        int idx = ui->cbDeviceType->findText(d.driver);
        if (idx >= 0) { ui->cbDeviceType->setCurrentIndex(idx); handleDeviceTypeChanged(); }
    }
    int idx = ui->cbPort->findText(d.portArg);
    if (idx >= 0) ui->cbPort->setCurrentIndex(idx);
    else if (ui->cbPort->isEditable()) ui->cbPort->setCurrentText(d.portArg);
    //a generic serial chip is only a guess - open manual so the user can confirm/change the protocol
    if (d.confidence == DetectedDevice::Unknown && mManualToggle && !mManualToggle->isChecked())
        mManualToggle->setChecked(true);
}

void NewConnectionDialog::onDetectedClicked(QListWidgetItem *item)
{
    if (!item) return;
    const int i = item->data(Qt::UserRole).toInt();
    if (i < 0 || i >= mDetected.size()) return;
    applyDetected(mDetected.at(i));
}

void NewConnectionDialog::onDetectedActivated(QListWidgetItem *item)
{
    if (!item) return;
    const int i = item->data(Qt::UserRole).toInt();
    if (i < 0 || i >= mDetected.size()) return;
    const DetectedDevice d = mDetected.at(i);
    applyDetected(d);
    if (d.confidence != DetectedDevice::Unknown) accept(); //confident match: connect straight away
}

//Opt-in: actively probe the selected serial device with the GVRET handshake to confirm it (and whether
//it does CAN FD), promoting a "likely" guess to "certain". Only serial ports can be probed.
void NewConnectionDialog::onIdentifyClicked()
{
    QListWidgetItem *item = mDetectedList ? mDetectedList->currentItem() : nullptr;
    if (!item) return;
    const int i = item->data(Qt::UserRole).toInt();
    if (i < 0 || i >= mDetected.size()) return;
    DetectedDevice &d = mDetected[i];
    if (d.type != CANCon::GVRET_SERIAL && d.type != CANCon::LAWICEL) {
        item->setToolTip(tr("Only a serial device can be probed for GVRET."));
        return;
    }

    QApplication::setOverrideCursor(Qt::WaitCursor);
    QString probeDetails; bool fd = false;
    const bool isGvret = DeviceScanner::probeGvret(d.portArg, probeDetails, fd);
    QApplication::restoreOverrideCursor();

    if (isGvret) {
        d.type = CANCon::GVRET_SERIAL;
        d.confidence = DetectedDevice::Certain;
        if (!d.hasUserLabel) //keep the user's own label if they set one
            d.displayName = fd ? tr("GVRET device (CAN FD)") : tr("GVRET device");
        //probeDetails already reads like "GVRET build 345, 2 buses (bus0 CAN FD @ 5000k, bus1 classic)"
        d.detail = d.detail.isEmpty() ? probeDetails : (probeDetails + " — " + d.detail);
    } else {
        d.detail = d.detail.isEmpty() ? tr("no GVRET reply") : (tr("no GVRET reply") + " — " + d.detail);
    }

    const QString conf = d.confidence == DetectedDevice::Certain ? QString()
                       : d.confidence == DetectedDevice::Likely  ? tr("  (likely)")
                       :                                           tr("  (confirm type)");
    item->setText(QStringLiteral("%1 — %2%3").arg(d.displayName, d.location, conf));
    if (!d.detail.isEmpty()) item->setToolTip(d.detail);
    //reflect the (now certain) pick into the manual controls too
    applyDetected(d);
}

NewConnectionDialog::~NewConnectionDialog()
{
    delete ui;
}

void NewConnectionDialog::handleCreateButton()
{
    accept();
}

void NewConnectionDialog::handleConnTypeChanged()
{
    if (ui->rbGVRET->isChecked()) selectSerial();
    if (ui->rbSocketCAN->isChecked()) selectSocketCan();
    if (ui->rbLawicel->isChecked()) selectLawicel();
    if (ui->rbRemote->isChecked()) selectRemote();
    if (ui->rbKayak->isChecked()) selectKayak();
    if (ui->rbMQTT->isChecked()) selectMQTT();
    if (ui->rbCANserver->isChecked()) selectCANserver();
    if (ui->rbCanlogserver->isChecked()) selectCANlogserver();
    if (ui->rbPicoFlexRay->isChecked()) selectPicoFlexRay();
    if (ui->rbGSUSB->isChecked()) selectGSUSB();
    if (ui->rbKvaser->isChecked()) selectKvaser();
    updateFdControls();
}

void NewConnectionDialog::handleDeviceTypeChanged()
{
    //devices from the last scan: asking the plugin here would block the UI, and some take seconds
    ui->cbPort->clear();
    ui->cbPort->addItems(mPluginDevices.value(ui->cbDeviceType->currentText()));
}

void NewConnectionDialog::selectLawicel()
{
    ui->lPort->setText("Serial Port:");

    ui->lblDeviceType->setHidden(true);
    ui->cbDeviceType->setHidden(true);

    ui->cbCANSpeed->setHidden(false);
    ui->cbSerialSpeed->setHidden(false);
    ui->lblCANSpeed->setHidden(false);
    ui->lblSerialSpeed->setHidden(false);
    ui->cbCanFd->setHidden(false);
    ui->cbDataRate->setHidden(false);
    ui->lblDataRate->setHidden(false);

    ui->cbPort->clear();
    ports = QSerialPortInfo::availablePorts();

    for (int i = 0; i < ports.count(); i++)
        ui->cbPort->addItem(ports[i].portName());

    fillBusSpeedLists();
    if (ui->cbSerialSpeed->count() == 0)
    {
        ui->cbSerialSpeed->addItem("115200");
        ui->cbSerialSpeed->addItem("150000");
        ui->cbSerialSpeed->addItem("250000");
        ui->cbSerialSpeed->addItem("500000");
        ui->cbSerialSpeed->addItem("1000000");
        ui->cbSerialSpeed->addItem("2000000");
        ui->cbSerialSpeed->addItem("3000000");
    }

}

void NewConnectionDialog::selectSerial()
{
    ui->lPort->setText("Serial Port:");

    ui->lblDeviceType->setHidden(true);
    ui->cbDeviceType->setHidden(true);
    ui->cbCANSpeed->setHidden(true);
    ui->cbSerialSpeed->setHidden(true);
    ui->lblCANSpeed->setHidden(true);
    ui->lblSerialSpeed->setHidden(true);
    ui->cbCanFd->setHidden(true);
    ui->cbDataRate->setHidden(true);
    ui->lblDataRate->setHidden(true);

    ui->cbPort->clear();
    ports = QSerialPortInfo::availablePorts();

    for (int i = 0; i < ports.count(); i++)
        ui->cbPort->addItem(ports[i].portName());
}

void NewConnectionDialog::selectSocketCan()
{
    ui->lPort->setText("Port:");
    ui->lblDeviceType->setHidden(false);
    ui->cbDeviceType->setHidden(false);
    //CAN speed, CAN FD and the CAN FD data rate are passed to the QtSerialBus driver. Drivers that can't set
    //bit rates themselves (e.g. socketcan, configured with "ip link") ignore the speeds but still need CAN FD
    //enabled to receive and send CAN FD frames.
    ui->cbCANSpeed->setHidden(false);
    ui->cbSerialSpeed->setHidden(true);
    ui->lblCANSpeed->setHidden(false);
    ui->lblSerialSpeed->setHidden(true);
    ui->cbCanFd->setHidden(false);
    ui->cbDataRate->setHidden(false);
    ui->lblDataRate->setHidden(false);
    fillBusSpeedLists();

    ui->cbDeviceType->clear();
    QStringList plugins;
    plugins = QCanBus::instance()->plugins();
    for (int i = 0; i < plugins.count(); i++)
        ui->cbDeviceType->addItem(plugins[i]);

}

void NewConnectionDialog::selectRemote()
{
    ui->lPort->setText("IP Address:");

    ui->lblDeviceType->setHidden(true);
    ui->cbDeviceType->setHidden(true);
    ui->cbCANSpeed->setHidden(true);
    ui->cbSerialSpeed->setHidden(true);
    ui->lblCANSpeed->setHidden(true);
    ui->lblSerialSpeed->setHidden(true);
    ui->cbCanFd->setHidden(true);
    ui->cbDataRate->setHidden(true);
    ui->lblDataRate->setHidden(true);

    ui->cbPort->clear();
    foreach(QString pName, *remoteDeviceIPGVRET)
    {
        ui->cbPort->addItem(pName);
    }
}

void NewConnectionDialog::selectKayak()
{
    ui->lPort->setText("Available Bus(<bus,...>@can://<ip>:<port>):");

    ui->lblDeviceType->setHidden(true);
    ui->cbDeviceType->setHidden(true);
    ui->cbCANSpeed->setHidden(true);
    ui->cbSerialSpeed->setHidden(true);
    ui->lblCANSpeed->setHidden(true);
    ui->lblSerialSpeed->setHidden(true);
    ui->cbCanFd->setHidden(true);
    ui->cbDataRate->setHidden(true);
    ui->lblDataRate->setHidden(true);

    ui->cbPort->clear();
    foreach(QString pName, *remoteBusKayak)
    {
        ui->cbPort->addItem(pName);
    }
}

void NewConnectionDialog::selectMQTT()
{
    ui->lPort->setText("Topic Name:");

    ui->lblDeviceType->setHidden(true);
    ui->cbDeviceType->setHidden(true);
    ui->cbCANSpeed->setHidden(true);
    ui->cbSerialSpeed->setHidden(true);
    ui->lblCANSpeed->setHidden(true);
    ui->lblSerialSpeed->setHidden(true);
    ui->cbCanFd->setHidden(true);
    ui->cbDataRate->setHidden(true);
    ui->lblDataRate->setHidden(true);

    ui->cbPort->clear();
}

void NewConnectionDialog::selectCANserver()
{
    ui->lPort->setText("CANserver IP Address:");

    ui->lblDeviceType->setHidden(true);
    ui->cbDeviceType->setHidden(true);
    ui->cbCANSpeed->setHidden(true);
    ui->cbSerialSpeed->setHidden(true);
    ui->lblCANSpeed->setHidden(true);
    ui->lblSerialSpeed->setHidden(true);
    ui->cbCanFd->setHidden(true);
    ui->cbDataRate->setHidden(true);
    ui->lblDataRate->setHidden(true);

    ui->cbPort->clear();
}

void NewConnectionDialog::selectCANlogserver()
{
    ui->lPort->setText("CANlogserver IP Address:");

    ui->lblDeviceType->setHidden(true);
    ui->cbDeviceType->setHidden(true);
    ui->cbCANSpeed->setHidden(true);
    ui->cbSerialSpeed->setHidden(true);
    ui->lblCANSpeed->setHidden(true);
    ui->lblSerialSpeed->setHidden(true);
    ui->cbCanFd->setHidden(true);
    ui->cbDataRate->setHidden(true);
    ui->lblDataRate->setHidden(true);

    ui->cbPort->clear();
}

void NewConnectionDialog::selectPicoFlexRay()
{
    ui->lPort->setText("Device serial number (empty: first one found):");

    ui->lblDeviceType->setHidden(true);
    ui->cbDeviceType->setHidden(true);
    ui->cbCANSpeed->setHidden(true);
    ui->cbSerialSpeed->setHidden(true);
    ui->lblCANSpeed->setHidden(true);
    ui->lblSerialSpeed->setHidden(true);
    ui->cbCanFd->setHidden(true);
    ui->cbDataRate->setHidden(true);
    ui->lblDataRate->setHidden(true);

    ui->cbPort->clear();
    ui->cbPort->addItems(PicoFlexRay::availableDevices());
}

//Kvaser interfaces through CANlib: the port is the device's serial number and every channel of the
//device becomes a bus. The speed chosen here is for the first bus; the others are set up (and
//enabled) per bus in the connection window.
void NewConnectionDialog::selectKvaser()
{
    ui->lPort->setText("Device serial number:");

    ui->lblDeviceType->setHidden(true);
    ui->cbDeviceType->setHidden(true);
    ui->cbCANSpeed->setHidden(false);
    ui->cbSerialSpeed->setHidden(true);
    ui->lblCANSpeed->setHidden(false);
    ui->lblSerialSpeed->setHidden(true);
    ui->cbCanFd->setHidden(false);
    ui->cbDataRate->setHidden(false);
    ui->lblDataRate->setHidden(false);
    fillBusSpeedLists();

    ui->cbPort->clear();
    const QList<KvaserCanlib::DeviceInfo> devices = KvaserCanlib::availableDevices();
    for (const KvaserCanlib::DeviceInfo &d : devices)
    {
        ui->cbPort->addItem(d.port);
        ui->cbPort->setItemData(ui->cbPort->count() - 1,
                                QStringLiteral("%1, %2 channel(s), %3").arg(d.description).arg(d.channels.size())
                                    .arg(d.canFd ? tr("CAN FD") : tr("classic CAN only")),
                                Qt::ToolTipRole);
        ui->cbPort->setItemData(ui->cbPort->count() - 1, d.canFd, Qt::UserRole); //for updateFdControls()
    }
}

//gs_usb (candleLight) devices: the bitrate list is per-device (read from the device's supported bit
//timings), so cbPort drives cbCANSpeed via handlePortChanged(). Ported from collin80/SavvyCAN#835.
void NewConnectionDialog::selectGSUSB()
{
    ui->lPort->setText("Port:");
    ui->lblDeviceType->setHidden(true);
    ui->cbDeviceType->setHidden(true);
    ui->cbCANSpeed->setHidden(false);
    ui->cbSerialSpeed->setHidden(true);
    ui->lblCANSpeed->setHidden(false);
    ui->lblSerialSpeed->setHidden(true);
    ui->cbCanFd->setHidden(true);
    ui->cbDataRate->setHidden(true);
    ui->lblDataRate->setHidden(true);

    ui->cbCANSpeed->clear();
    ui->cbPort->clear();
#ifdef GS_USB_DRIVER_ENABLED
    if (remoteDeviceGSUSB) {
        foreach(candle_handle handle, *remoteDeviceGSUSB) {
            ui->cbPort->addItem(GSUSBDevice::handleToDeviceIDString(handle));
        }
    }
    handlePortChanged(); //fill cbCANSpeed for the first device
#endif
}

//When a gs_usb device is picked, repopulate the CAN-speed list from that device's supported timings.
void NewConnectionDialog::handlePortChanged()
{
#ifdef GS_USB_DRIVER_ENABLED
    if (ui->rbGSUSB->isChecked() && remoteDeviceGSUSB) {
        ui->cbCANSpeed->clear();
        int currentIndex = ui->cbPort->currentIndex();
        if ((currentIndex >= 0) && (currentIndex < remoteDeviceGSUSB->length())) {
            QList<GSUSB_timing_t> supportedTiming;
            candle_handle handle = remoteDeviceGSUSB->at(currentIndex);
            GSUSBDevice::getSupportedTimings(handle, supportedTiming);
            foreach (const GSUSB_timing_t timing, supportedTiming) {
                ui->cbCANSpeed->addItem(GSUSBDevice::timingToString(timing));
            }
        }
    }
#endif
    updateFdControls();
}

//A device known not to do CAN FD (CANlib says so for each Kvaser channel) gets its CAN FD choices
//greyed out and cleared. Every other connection type, and a port typed in by hand, keeps them:
//there SavvyCAN can't know before connecting.
void NewConnectionDialog::updateFdControls()
{
    bool fdPossible = true;
    if (ui->rbKvaser->isChecked())
    {
        const int idx = ui->cbPort->findText(ui->cbPort->currentText());
        const QVariant canFd = idx >= 0 ? ui->cbPort->itemData(idx, Qt::UserRole) : QVariant();
        if (canFd.isValid()) fdPossible = canFd.toBool();
    }
    const QString why = fdPossible ? QString() : tr("This interface can't do CAN FD");
    if (!fdPossible) ui->cbCanFd->setChecked(false);
    ui->cbCanFd->setEnabled(fdPossible);
    ui->cbCanFd->setToolTip(why);
    ui->cbDataRate->setEnabled(fdPossible);
    ui->cbDataRate->setToolTip(why);
    ui->lblDataRate->setEnabled(fdPossible);
}

void NewConnectionDialog::setPortName(CANCon::type pType, QString pPortName, QString pDriver)
{

    switch(pType)
    {
        case CANCon::GVRET_SERIAL:
            ui->rbGVRET->setChecked(true);
            break;
        case CANCon::SERIALBUS:
            ui->rbSocketCAN->setChecked(true);
            break;
        case CANCon::REMOTE:
            ui->rbRemote->setChecked(true);
            break;
        case CANCon::KAYAK:
            ui->rbKayak->setChecked(true);
            break;
        case CANCon::MQTT:
            ui->rbMQTT->setChecked(true);
            break;
        case CANCon::LAWICEL:
            ui->rbLawicel->setChecked(true);
            break;
        case CANCon::CANSERVER:
          ui->rbCANserver->setChecked(true);
          break;
        case CANCon::CANLOGSERVER:
          ui->rbCanlogserver->setChecked(true);
          break;
        case CANCon::PICOFLEXRAY:
          ui->rbPicoFlexRay->setChecked(true);
          break;
        case CANCon::GSUSB:
          ui->rbGSUSB->setChecked(true);
          break;
        case CANCon::KVASER:
          ui->rbKvaser->setChecked(true);
          break;
        default: {}
    }

    /* refresh names whenever needed */
    //handleConnTypeChanged();

    switch(pType)
    {
        case CANCon::GVRET_SERIAL:
        case CANCon::LAWICEL:
        {
            int idx = ui->cbPort->findText(pPortName);
            if( idx<0 ) idx=0;
            ui->cbPort->setCurrentIndex(idx);
            break;
        }
        case CANCon::SERIALBUS:
        {
            int idx = ui->cbDeviceType->findText(pDriver);
            if (idx < 0) idx = 0;
            ui->cbDeviceType->setCurrentIndex(idx);
            idx = ui->cbPort->findText(pPortName);
            if( idx < 0 ) idx = 0;
            ui->cbPort->setCurrentIndex(idx);
            break;
        }
        case CANCon::REMOTE:
        {
            int idx = ui->cbPort->findText(pPortName);
            if (idx > -1) ui->cbPort->setCurrentIndex(idx);
            else ui->cbPort->addItem(pPortName);
            break;
        }
        case CANCon::KAYAK:
        {
            int idx = ui->cbPort->findText(pPortName);
            if (idx > -1) ui->cbPort->setCurrentIndex(idx);
            else ui->cbPort->addItem(pPortName);
            break;
        }
        case CANCon::MQTT:
            ui->cbPort->setCurrentText(pPortName);
            break;
        case CANCon::CANSERVER:
        case CANCon::CANLOGSERVER:
        case CANCon::PICOFLEXRAY:
        case CANCon::GSUSB:
        case CANCon::KVASER:
        {
            ui->cbPort->setCurrentText(pPortName);
            break;
        }
        default: {}
    }
}

QString NewConnectionDialog::getPortName()
{
    switch( getConnectionType() ) {
    case CANCon::GVRET_SERIAL:
    case CANCon::SERIALBUS:
    case CANCon::REMOTE:
    case CANCon::MQTT:
    case CANCon::LAWICEL:
        return ui->cbPort->currentText();
    case CANCon::KAYAK:
        return ui->cbPort->currentText();
    case CANCon::CANSERVER:
    case CANCon::CANLOGSERVER:
    case CANCon::PICOFLEXRAY:
    case CANCon::GSUSB:
    case CANCon::KVASER:
        return ui->cbPort->currentText();

    default:
        qDebug() << "getPortName: can't get port";
    }

    return "";
}

QString NewConnectionDialog::getDriverName()
{
    if (getConnectionType() == CANCon::SERIALBUS)
    {
        return ui->cbDeviceType->currentText();
    }
    return "N/A";
}

int NewConnectionDialog::getSerialSpeed()
{
    if (getConnectionType() == CANCon::LAWICEL)
    {
        return ui->cbSerialSpeed->currentText().toInt();
    }
    else return 0;
}

//connection types whose CAN speed / CAN FD / data rate are chosen in this dialog
bool NewConnectionDialog::hasBusSettings()
{
    return getConnectionType() == CANCon::LAWICEL || getConnectionType() == CANCon::SERIALBUS
        || getConnectionType() == CANCon::KVASER;
}

//CAN speed and CAN FD data rate choices shared by LAWICEL and QtSerialBus. Defaults to 500k / 2M.
void NewConnectionDialog::fillBusSpeedLists()
{
    if (ui->cbCANSpeed->count() == 0)
    {
        ui->cbCANSpeed->addItem("10000");
        ui->cbCANSpeed->addItem("20000");
        ui->cbCANSpeed->addItem("50000");
        ui->cbCANSpeed->addItem("83333");
        ui->cbCANSpeed->addItem("100000");
        ui->cbCANSpeed->addItem("125000");
        ui->cbCANSpeed->addItem("250000");
        ui->cbCANSpeed->addItem("500000");
        ui->cbCANSpeed->addItem("1000000");
        ui->cbCANSpeed->setCurrentText("500000");
    }
    if (ui->cbDataRate->count() == 0)
    {
        ui->cbDataRate->addItem("1000000");
        ui->cbDataRate->addItem("2000000");
        ui->cbDataRate->addItem("4000000");
        ui->cbDataRate->addItem("5000000");
        ui->cbDataRate->setCurrentText("2000000");
    }
}

int NewConnectionDialog::getBusSpeed()
{
    if (hasBusSettings())
    {
        return ui->cbCANSpeed->currentText().toInt();
    }
#ifdef GS_USB_DRIVER_ENABLED
    else if (getConnectionType() == CANCon::GSUSB && remoteDeviceGSUSB)
    {
        QList<GSUSB_timing_t> supportedTiming;
        int currentDeviceIndex = ui->cbPort->currentIndex();
        int currentSpeedIndex = ui->cbCANSpeed->currentIndex();
        if ((currentDeviceIndex >= 0) && (currentDeviceIndex < remoteDeviceGSUSB->length()) && (currentSpeedIndex >= 0)) {
            candle_handle handle = remoteDeviceGSUSB->at(currentDeviceIndex);
            GSUSBDevice::getSupportedTimings(handle, supportedTiming);
            if (supportedTiming.length() > currentSpeedIndex) {
                return (int) supportedTiming.at(currentSpeedIndex).bitrate;
            }
        }
        return 0;
    }
#endif
    else return 0;
}

//gs_usb: the sample point that goes with the chosen bitrate (per-mille). Other backends: -1 (unset).
int NewConnectionDialog::getSamplePoint()
{
#ifdef GS_USB_DRIVER_ENABLED
    if (getConnectionType() == CANCon::GSUSB && remoteDeviceGSUSB)
    {
        QList<GSUSB_timing_t> supportedTiming;
        int currentDeviceIndex = ui->cbPort->currentIndex();
        int currentSpeedIndex = ui->cbCANSpeed->currentIndex();
        if ((currentDeviceIndex >= 0) && (currentDeviceIndex < remoteDeviceGSUSB->length()) && (currentSpeedIndex >= 0)) {
            candle_handle handle = remoteDeviceGSUSB->at(currentDeviceIndex);
            GSUSBDevice::getSupportedTimings(handle, supportedTiming);
            if (supportedTiming.length() > currentSpeedIndex) {
                return (int) supportedTiming.at(currentSpeedIndex).samplePoint;
            }
        }
    }
#endif
    return -1;
}

CANCon::type NewConnectionDialog::getConnectionType()
{
    if (ui->rbGVRET->isChecked()) return CANCon::GVRET_SERIAL;
    if (ui->rbSocketCAN->isChecked()) return CANCon::SERIALBUS;
    if (ui->rbRemote->isChecked()) return CANCon::REMOTE;
    if (ui->rbKayak->isChecked()) return CANCon::KAYAK;
    if (ui->rbMQTT->isChecked()) return CANCon::MQTT;
    if (ui->rbLawicel->isChecked()) return CANCon::LAWICEL;
    if (ui->rbCANserver->isChecked()) return CANCon::CANSERVER;
    if (ui->rbCanlogserver->isChecked()) return CANCon::CANLOGSERVER;
    if (ui->rbPicoFlexRay->isChecked()) return CANCon::PICOFLEXRAY;
    if (ui->rbGSUSB->isChecked()) return CANCon::GSUSB;
    if (ui->rbKvaser->isChecked()) return CANCon::KVASER;
    qDebug() << "getConnectionType: error";

    return CANCon::NONE;
}

bool NewConnectionDialog::isSerialBusAvailable()
{
    if (QCanBus::instance()->plugins().count() > 0) return true;
    return false;
}

int NewConnectionDialog::getDataRate()
{
    if (hasBusSettings())
    {
        return ui->cbDataRate->currentText().toInt();
    }
    else return 0;
}

bool NewConnectionDialog::isCanFd()
 {
     if (hasBusSettings())
     {
         return ui->cbCanFd->isChecked();
     }
     else return 0;
 }
