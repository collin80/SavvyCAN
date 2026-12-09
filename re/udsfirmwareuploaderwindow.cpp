#include "udsfirmwareuploaderwindow.h"
#include "ui_udsfirmwareuploaderwindow.h"
#include "mainwindow.h"
#include "connections/canconmanager.h"
#include "utility.h"

#include <QFile>
#include <QFileDialog>
#include <QTextStream>
#include <QDateTime>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>

UDSFirmwareUploaderWindow::UDSFirmwareUploaderWindow(const QVector<CommFrame> *frames, QWidget *parent) :
    QDialog(parent),
    ui(new Ui::UDSFirmwareUploaderWindow)
{
    ui->setupUi(this);
    setWindowFlags(Qt::Window);

    modelFrames = frames;
    currentState = STATE_IDLE;
    firmwareSize = 0;
    firmwareSize2 = 0;
    blockSequenceCounter = 0;
    maxBlockLength = 0;
    currentDataPos = 0;
    busId = 0;
    targetId = 0x7E0;
    responseId = 0x7E8;
    sessionType = 0x02;
    securityLevel = 1;
    protocolVer = -1;
    flashAddr = 0x08000000;
    flashAddr2 = 0x08000000;
    useSecurity = true;
    uploadingSecondCpu = false;
    numFastTP = 0;

    // The uploader builds its own handlers instead of using HandlerFactory. The factory's
    // ISO-TP handler gets its frames from CANConManager's 20 ms frame batches, so every ECU
    // reply (flow control, block acknowledgement) would wait for the next batch - two waits
    // per TransferData block. Here the replies come straight from the connection's thread
    // as targetted frames (see gotTargettedFrame), so the ISO-TP handler must not be
    // connected to the batches as well or it would see every reply twice.
    isoHandler = new ISOTP_HANDLER(*modelFrames,
        [](const CommFrame &frame) { CANConManager::getInstance()->sendFrame(frame); },
        []() { return CANConManager::getInstance()->getNumBuses(); },
        ISOTP_HANDLER::PendingConnection<ISOTP_HANDLER>());
    ISOTP_HANDLER *iso = isoHandler;
    udsHandler = new UDS_HANDLER(isoHandler, //the UDS handler owns and deletes the ISO-TP handler
        []() { return CANConManager::getInstance()->getNumBuses(); },
        [iso](UDS_HANDLER *handler) -> QMetaObject::Connection {
            return QObject::connect(iso, &ISOTP_HANDLER::newISOMessage, handler,
                                    [handler](ISOTP_MESSAGE msg) { handler->gotISOTPFrame(msg); });
        });
    udsHandler->setReception(true);

    timeoutTimer = new QTimer();
    timeoutTimer->setInterval(1000);
    testerTimer = new QTimer();
    testerTimer->setInterval(2000);
    progressTimer = new QElapsedTimer();

    int numBuses = CANConManager::getInstance()->getNumBuses();
    ui->spinBus->setMaximum(numBuses > 0 ? numBuses - 1 : 0);

    connect(ui->btnLoadFile, &QPushButton::clicked, this, &UDSFirmwareUploaderWindow::handleLoadFile);
    connect(ui->btnStartStop, &QPushButton::clicked, this, &UDSFirmwareUploaderWindow::handleStartStop);
    connect(ui->btnAbort, &QPushButton::clicked, this, &UDSFirmwareUploaderWindow::handleAbort);
    connect(ui->btnReadBuildID, &QPushButton::clicked, this, &UDSFirmwareUploaderWindow::handleReadBuildID);
    connect(ui->btnLookupVersion, &QPushButton::clicked, this, &UDSFirmwareUploaderWindow::handleLookupVersion);
    connect(ui->btnBrowseTeslaDir, &QPushButton::clicked, this, &UDSFirmwareUploaderWindow::handleBrowseTeslaDir);
    connect(ui->btnReloadNodes, &QPushButton::clicked, this, &UDSFirmwareUploaderWindow::handleReloadNodes);
    connect(udsHandler, &UDS_HANDLER::newUDSMessage, this, &UDSFirmwareUploaderWindow::gotUDSReply);
    connect(timeoutTimer, &QTimer::timeout, this, &UDSFirmwareUploaderWindow::timeoutTriggered);
    connect(testerTimer, &QTimer::timeout, this, &UDSFirmwareUploaderWindow::testerPresentTick);
    connect(ui->cmbTeslaNode, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &UDSFirmwareUploaderWindow::handleNodeChanged);

    loadTeslaNodes();
}

UDSFirmwareUploaderWindow::~UDSFirmwareUploaderWindow()
{
    stopUpload();
    delete testerTimer;
    delete timeoutTimer;
    delete udsHandler;
    delete progressTimer;
    delete ui;
}

// Asks the connection to hand us the ECU's replies as soon as they arrive.
void UDSFirmwareUploaderWindow::registerReplyFilter()
{
    unregisterReplyFilter(); //never register twice: every reply would then be delivered twice
    udsHandler->addFilter(busId, responseId, 0x7FF);
    CANConManager::getInstance()->addTargettedFrame(busId, responseId, 0x7FF, this);
}

void UDSFirmwareUploaderWindow::unregisterReplyFilter()
{
    CANConManager::getInstance()->removeAllTargettedFrames(this);
    udsHandler->clearAllFilters();
}

// A reply from the connection's thread, delivered through this window's event queue.
// The frame carries the connection's own bus number; the filter is only registered
// for busId, so put that back before the ISO-TP handler compares it with its filter.
void UDSFirmwareUploaderWindow::gotTargettedFrame(const CommFrame &frame)
{
    CommFrame global = frame;
    global.setBus(busId);
    isoHandler->rapidFrames(QVector<CommFrame>{global});
}

void UDSFirmwareUploaderWindow::logMessage(const QString &msg)
{
    QString timestamp = QDateTime::currentDateTime().toString("hh:mm:ss.zzz");
    ui->txtLog->append("[" + timestamp + "] " + msg);
}

void UDSFirmwareUploaderWindow::setState(UPLOAD_STATE newState)
{
    currentState = newState;
    if (newState == STATE_ERROR || newState == STATE_COMPLETE || newState == STATE_IDLE)
    {
        timeoutTimer->stop();
        testerTimer->stop();
        unregisterReplyFilter();
        ui->btnStartStop->setEnabled(true);
        ui->btnAbort->setEnabled(false);
        ui->btnLoadFile->setEnabled(true);
        ui->btnReadBuildID->setEnabled(true);
    }
}

void UDSFirmwareUploaderWindow::handleLoadFile()
{
    QFileDialog dialog;
    QStringList filters;
    filters.append("Firmware Images (*.bhx *.bin)");
    filters.append("Tesla BHX Firmware (*.bhx)");
    filters.append("Binary Firmware (*.bin)");
    filters.append("All Files (*)");
    dialog.setFileMode(QFileDialog::ExistingFile);
    dialog.setNameFilters(filters);

    if (dialog.exec() == QDialog::Accepted)
    {
        QString filename = dialog.selectedFiles().constFirst();

        // Peek at the first four bytes: a Tesla BHX image begins with the
        // "GHDR" global-header magic. Everything else is treated as a raw
        // binary whose flash address comes from the UI field.
        QFile probe(filename);
        if (!probe.open(QIODevice::ReadOnly))
        {
            logMessage("ERROR: Could not open file: " + filename);
            return;
        }
        QByteArray magic = probe.read(4);
        probe.close();

        if (magic == QByteArray("GHDR"))
        {
            uint32_t bhxAddr = 0;
            if (!loadBhxFile(filename, firmwareData, bhxAddr))
                return; // loadBhxFile already logged the reason
            firmwareSize = firmwareData.length();
            flashAddr = bhxAddr;
            ui->txtFlashAddr->setText(QString("0x%1").arg(flashAddr, 8, 16, QChar('0')));
            ui->lblFilename->setText(filename + QString(" (BHX, %1 bytes @ 0x%2)")
                                     .arg(firmwareSize).arg(flashAddr, 0, 16));
            logMessage(QString("Loaded BHX firmware: %1 (%2 bytes, flash addr 0x%3)")
                       .arg(filename).arg(firmwareSize).arg(flashAddr, 0, 16));
        }
        else
        {
            QFile inFile(filename);
            if (!inFile.open(QIODevice::ReadOnly))
            {
                logMessage("ERROR: Could not open file: " + filename);
                return;
            }
            firmwareData = inFile.readAll();
            firmwareSize = firmwareData.length();
            inFile.close();
            ui->lblFilename->setText(filename + QString(" (%1 bytes)").arg(firmwareSize));
            logMessage("Loaded raw firmware: " + filename + " (" + QString::number(firmwareSize) + " bytes)");
        }
    }
}

void UDSFirmwareUploaderWindow::handleStartStop()
{
    if (currentState != STATE_IDLE && currentState != STATE_COMPLETE && currentState != STATE_ERROR)
    {
        stopUpload();
        return;
    }
    startUpload();
}

void UDSFirmwareUploaderWindow::handleAbort()
{
    stopUpload();
    logMessage("Upload aborted by user");
    setState(STATE_IDLE);
}

void UDSFirmwareUploaderWindow::startUpload()
{
    if (firmwareData.isEmpty())
    {
        logMessage("ERROR: No firmware file loaded");
        return;
    }

    busId = ui->spinBus->value();
    targetId = Utility::ParseStringToNum(ui->txtTargetID->text());
    responseId = Utility::ParseStringToNum(ui->txtResponseID->text());
    flashAddr = Utility::ParseStringToNum(ui->txtFlashAddr->text());
    securityLevel = ui->spinSecurityLevel->value();
    useSecurity = ui->ckUseSecurity->isChecked();

    if (ui->cbSessionType->currentIndex() == 0) sessionType = 0x02;
    else sessionType = 0x03;

    blockSequenceCounter = 1; // TransferData sequence counter starts at 0x01
    currentDataPos = 0;
    uploadingSecondCpu = false;

    ui->progressBar->setValue(0);
    ui->btnStartStop->setEnabled(false);
    ui->btnAbort->setEnabled(true);
    ui->btnLoadFile->setEnabled(false);
    ui->btnReadBuildID->setEnabled(false);

    udsHandler->setReception(true);
    registerReplyFilter();
    udsHandler->setFlowCtrl(true);;

    logMessage("Starting UDS firmware upload...");
    logMessage(QString("Target: 0x%1, Response: 0x%2, Bus: %3")
               .arg(targetId, 0, 16).arg(responseId, 0, 16).arg(busId));
    logMessage(QString("Flash Address: 0x%1, Size: %2 bytes")
               .arg(flashAddr, 0, 16).arg(firmwareSize));

    sendPreReset();
}

void UDSFirmwareUploaderWindow::stopUpload(bool resetState)
{
    timeoutTimer->stop();
    testerTimer->stop();
    unregisterReplyFilter();
    udsHandler->setReception(false);

    ui->btnStartStop->setEnabled(true);
    ui->btnAbort->setEnabled(false);
    ui->btnLoadFile->setEnabled(true);

    if (resetState)
    {
        currentState = STATE_IDLE;
        ui->btnStartStop->setText("Start Upload");
    }
}

void UDSFirmwareUploaderWindow::sendPreReset()
{
    UDS_MESSAGE msg;
    msg.setBus(busId);
    msg.setFrameId(targetId);
    msg.service = UDS_SERVICES::ECU_RESET;
    msg.subFuncLen = 1;
    msg.subFunc = 0x81; //soft reset with no reply

    logMessage("Sending ECU Reset - Sub: 0x" + QString::number(sessionType, 16));
    udsHandler->sendUDSFrame(msg);

    //on tesla you need to start sending TP very quickly after sending the ecu reset. So, do it right away
    msg.service = UDS_SERVICES::TESTER_PRESENT;
    msg.subFuncLen = 1;
    msg.subFunc = 0x80; //don't reply back to me
    udsHandler->sendUDSFrame(msg);

    //then set the TP timer to 10ms and let 'er fly!
    testerTimer->stop();
    testerTimer->setInterval(10);
    testerTimer->start();
    numFastTP = 0;
    setState(STATE_SEND_TP_AVALANCHE); //about to spam the bus!
}

void UDSFirmwareUploaderWindow::sendRead0101()
{
    UDS_MESSAGE msg;
    msg.setBus(busId);
    msg.setFrameId(targetId);
    msg.service = UDS_SERVICES::READ_BY_ID;
    msg.subFuncLen = 2;
    msg.subFunc = 0x0101;

    logMessage("Requesting running app type from 0x0101");
    udsHandler->sendUDSFrame(msg);
    setState(STATE_WAIT_CONFIRM_BOOTLOADER);
    timeoutTimer->start();
}

void UDSFirmwareUploaderWindow::sendErase()
{
    QByteArray payload;
    UDS_MESSAGE msg;
    msg.setBus(busId);
    msg.setFrameId(targetId);
    msg.service = UDS_SERVICES::ROUTINE_CTRL;
    msg.subFuncLen = 2;
    msg.subFunc = 0x01FF;
    payload.append((char)0x00);
    msg.setPayload(payload);

    logMessage("Initializing download and erasing flash");
    udsHandler->sendUDSFrame(msg);
    setState(STATE_WAIT_ERASE_ROUTINE);
    timeoutTimer->start();
}

void UDSFirmwareUploaderWindow::sendModuleToProgram(uint8_t module)
{
    QByteArray payload;
    UDS_MESSAGE msg;
    msg.setBus(busId);
    msg.setFrameId(targetId);
    msg.service = UDS_SERVICES::WRITE_BY_ID;
    msg.subFuncLen = 2;
    msg.subFunc = 0x0102;
    payload.append(module);
    msg.setPayload(payload);

    logMessage("Writing the module program: " + QString::number(module));
    udsHandler->sendUDSFrame(msg);
    setState(STATE_WAIT_MODULE_PRGM);
    timeoutTimer->start();
}

void UDSFirmwareUploaderWindow::sendRoutine0201()
{
    QByteArray payload;
    UDS_MESSAGE msg;
    msg.setBus(busId);
    msg.setFrameId(targetId);
    msg.service = UDS_SERVICES::ROUTINE_CTRL;
    msg.subFuncLen = 2;
    msg.subFunc = 0x0102; //1 = start the routine
    payload.append(0x01);
    msg.setPayload(payload);

    logMessage("Running routine 0x0201");
    udsHandler->sendUDSFrame(msg);
    setState(STATE_WAIT_ROUTINE_201);
    timeoutTimer->start();
}

void UDSFirmwareUploaderWindow::sendRoutine0202()
{
    QByteArray payload;
    UDS_MESSAGE msg;
    msg.setBus(busId);
    msg.setFrameId(targetId);
    msg.service = UDS_SERVICES::ROUTINE_CTRL;
    msg.subFuncLen = 2;
    msg.subFunc = 0x0102; //1 = start the routine
    payload.append(0x02);
    msg.setPayload(payload);

    logMessage("Running routine 0x0202");
    udsHandler->sendUDSFrame(msg);
    setState(STATE_WAIT_ROUTINE_202);
    timeoutTimer->start();
}

void UDSFirmwareUploaderWindow::sendDiagSession()
{
    UDS_MESSAGE msg;
    msg.setBus(busId);
    msg.setFrameId(targetId);
    msg.service = UDS_SERVICES::DIAG_CONTROL;
    msg.subFuncLen = 1;
    msg.subFunc = 2;

    logMessage("Sending Diagnostic Session Control (0x10) - Sub: 0x2");
    udsHandler->sendUDSFrame(msg);
    setState(STATE_WAIT_DIAG_RESP);
    timeoutTimer->start();
}

void UDSFirmwareUploaderWindow::sendSecuritySeed()
{
    UDS_MESSAGE msg;
    msg.setBus(busId);
    msg.setFrameId(targetId);
    msg.service = UDS_SERVICES::SECURITY_ACCESS;
    msg.subFuncLen = 1;
    // Seed level for the common tesla_hash path is 0x05, but drops to 0x01 when
    // the ECU reported protocol_ver < 3 (byte read from DID 0x0101).
    int seedLevel = (protocolVer >= 0 && protocolVer < 3) ? 0x01 : 0x05;
    msg.subFunc = seedLevel;

    logMessage(QString("Requesting Security Seed (0x27 %1) - proto %2")
               .arg(seedLevel, 2, 16, QChar('0')).arg(protocolVer));
    udsHandler->sendUDSFrame(msg);
    setState(STATE_WAIT_SEED);
    timeoutTimer->start();
}

void UDSFirmwareUploaderWindow::sendSecurityKey(const QByteArray &key)
{
    UDS_MESSAGE msg;
    msg.setBus(busId);
    msg.setFrameId(targetId);
    msg.service = UDS_SERVICES::SECURITY_ACCESS;
    msg.subFuncLen = 1;
    // sendKey sub-function is the seed level + 1 (see sendSecuritySeed()).
    int seedLevel = (protocolVer >= 0 && protocolVer < 3) ? 0x01 : 0x05;
    msg.subFunc = seedLevel + 1;
    msg.setPayload(key);

    logMessage("Sending Security Key (0x27) - " + key.toHex(' '));
    udsHandler->sendUDSFrame(msg);
    setState(STATE_WAIT_KEY_RESP);
    timeoutTimer->start();
}

void UDSFirmwareUploaderWindow::sendRequestDownload()
{
    UDS_MESSAGE msg;
    msg.setBus(busId);
    msg.setFrameId(targetId);
    msg.service = UDS_SERVICES::REQUEST_DOWNLOAD;
    msg.subFuncLen = 0;
    msg.subFunc = 0;

    QByteArray data;
    data.append(static_cast<char>(0x00));
    data.append(static_cast<char>(0x00));
    uint32_t addr = flashAddr;
    uint32_t size = firmwareSize;

    int addrLen = 4;
    int sizeLen = 4;
    data[1] = (addrLen << 4) | sizeLen;

    for (int i = addrLen - 1; i >= 0; i--)
        data.append((addr >> (i * 8)) & 0xFF);
    for (int i = sizeLen - 1; i >= 0; i--)
        data.append((size >> (i * 8)) & 0xFF);

    msg.setPayload(data);

    logMessage(QString("Sending Request Download (0x34) - Addr: 0x%1, Size: %2")
               .arg(addr, 0, 16).arg(size));
    udsHandler->sendUDSFrame(msg);
    setState(STATE_WAIT_DOWNLOAD_RESP);
    timeoutTimer->start();
}

void UDSFirmwareUploaderWindow::sendDataBlock()
{
    UDS_MESSAGE msg;
    msg.setBus(busId);
    msg.setFrameId(targetId);
    msg.service = UDS_SERVICES::TRANSFER_DATA;
    msg.subFuncLen = 0;
    msg.subFunc = 0;

    QByteArray data;
    data.append(blockSequenceCounter & 0xFF);

    // maxBlockLength is the ECU-advertised maximum message length, which counts
    // the TransferData service byte and the block sequence counter. The firmware
    // bytes we may carry per block are therefore maxBlockLength - 2.
    int blockDataLen = maxBlockLength > 2 ? maxBlockLength - 2 : maxBlockLength;

    int bytesToSend = firmwareSize - currentDataPos;
    if (blockDataLen > 0 && bytesToSend > blockDataLen)
        bytesToSend = blockDataLen;

    data.append(firmwareData.constData() + currentDataPos, bytesToSend);
    msg.setPayload(data);

    udsHandler->sendUDSFrame(msg);
    setState(STATE_WAIT_DATA_RESP);
    timeoutTimer->start();
}

void UDSFirmwareUploaderWindow::sendTransferExit()
{
    UDS_MESSAGE msg;
    msg.setBus(busId);
    msg.setFrameId(targetId);
    msg.service = UDS_SERVICES::REQ_TRANS_EXIT;
    msg.subFuncLen = 0;
    msg.subFunc = 0;

    logMessage("Sending Request Transfer Exit (0x37)");
    udsHandler->sendUDSFrame(msg);
    setState(STATE_WAIT_EXIT_RESP);
    timeoutTimer->start();
}

void UDSFirmwareUploaderWindow::sendECUReset()
{
    UDS_MESSAGE msg;
    msg.setBus(busId);
    msg.setFrameId(targetId);
    msg.service = UDS_SERVICES::ECU_RESET;
    msg.subFuncLen = 1;
    msg.subFunc = 0x01;

    logMessage("Sending ECU Reset (0x11)");
    udsHandler->sendUDSFrame(msg);
    setState(STATE_WAIT_RESET_RESP);
    timeoutTimer->start();
}

void UDSFirmwareUploaderWindow::sendTesterPresent()
{
    // Only the pre-session avalanche sends TesterPresent. It must NOT be sent while
    // RequestDownload / TransferData are in flight: those are multi-frame ISO-TP
    // messages on the same CAN ID, and a single frame dropped into the middle of
    // one aborts the ECU's reassembly (it answers NRC 0x13 and then rejects every
    // remaining consecutive frame). The transfer requests themselves keep the
    // session alive, so no keep-alive is needed there.
    if (currentState != STATE_SEND_TP_AVALANCHE)
        return;

    UDS_MESSAGE msg;
    msg.setBus(busId);
    msg.setFrameId(targetId);
    msg.service = UDS_SERVICES::TESTER_PRESENT;
    msg.subFuncLen = 1;
    msg.subFunc = 0x80;

    udsHandler->sendUDSFrame(msg);

    if (currentState == STATE_SEND_TP_AVALANCHE)
    {
        numFastTP++;
        if (numFastTP > 200)
        {
            testerTimer->stop();
            testerTimer->setInterval(2000);
            sendDiagSession();
        }
    }
}

void UDSFirmwareUploaderWindow::handleReadBuildID()
{
    if (currentState != STATE_IDLE && currentState != STATE_COMPLETE && currentState != STATE_ERROR)
        return;

    busId = ui->spinBus->value();
    targetId = Utility::ParseStringToNum(ui->txtTargetID->text());
    responseId = Utility::ParseStringToNum(ui->txtResponseID->text());

    ui->btnReadBuildID->setEnabled(false);

    udsHandler->setReception(true);
    registerReplyFilter();

    logMessage(QString("Reading build ID from 0x%1 (response 0x%2, bus %3)...")
               .arg(targetId, 0, 16).arg(responseId, 0, 16).arg(busId));

    sendReadBuildID();
}

void UDSFirmwareUploaderWindow::sendReadBuildID()
{
    UDS_MESSAGE msg;
    msg.setBus(busId);
    msg.setFrameId(targetId);
    msg.service = UDS_SERVICES::READ_BY_ID;
    msg.subFuncLen = 2;
    msg.subFunc = 0xF180;

    udsHandler->setFlowCtrl(true); //we need to generate flow control messages for this read request.
    udsHandler->sendUDSFrame(msg);
    setState(STATE_WAIT_BUILD_ID_RESP);
    timeoutTimer->start();
}

void UDSFirmwareUploaderWindow::handleNRC(int nrc)
{
    QString desc = udsHandler->getNegativeResponseLong(nrc);
    logMessage(QString("NEGATIVE RESPONSE: 0x%1 - %2").arg(nrc, 0, 16).arg(desc));
    setState(STATE_ERROR);
    stopUpload();
}

void UDSFirmwareUploaderWindow::gotUDSReply(UDS_MESSAGE msg)
{
    if (msg.frameId() != responseId) return;
    if (msg.getBus() != busId) return;

    const unsigned char *data = reinterpret_cast<const unsigned char *>(msg.payload().constData());
    int dataLen = msg.payload().size();
    uint8_t firmwareType;

    if (msg.isErrorReply)
    {
        qDebug() << "UDS FW Upload: NRC service=" << msg.service << " subfunc=" << msg.subFunc;
        // 0x78 = requestCorrectlyReceived-ResponsePending: the ECU is still
        // working (common during erase). Keep waiting, don't abort.
        if (msg.subFunc == 0x78)
        {
            logMessage("ECU busy (response pending)...");
            timeoutTimer->start();
            return;
        }
        // 0x35 = requestSequenceError at the seed step means the ECU is already
        // unlocked; treat as success and move on to module selection.
        if (currentState == STATE_WAIT_SEED && msg.subFunc == 0x35)
        {
            logMessage("Security already unlocked (NRC 0x35) - continuing");
            sendModuleToProgram(0);
            return;
        }
        handleNRC(msg.subFunc);
        return;
    }

    timeoutTimer->stop();

    switch (currentState)
    {
    case STATE_WAIT_DIAG_RESP:
    {
        logMessage("Diagnostic Session Control response received");
        sendRead0101();
        break;
    }

    case STATE_WAIT_SEED:
    {
        logMessage("Security seed received (" + QString::number(dataLen) + " bytes)");
        QByteArray seed;
        seed.append(reinterpret_cast<const char *>(&data[2]), dataLen - 2);
        // NOTE: Tesla's real seed->key transform ("tesla_hash") is proprietary
        // and is NOT included here, exactly as in the tm3diag reference, which
        // delegates it to a user-supplied security provider. The placeholder
        // below will NOT satisfy a real ECU; supply the correct algorithm for
        // hardware you are authorized to service.
        QByteArray key = seed;
        for (int i = 0; i < key.size(); i++)
            key[i] = 0x35 ^ key[i];
        logMessage("WARNING: using placeholder seed->key transform - real Tesla "
                   "security algorithm not supplied; the key will be rejected.");
        sendSecurityKey(key);
        break;
    }

    case STATE_WAIT_KEY_RESP:
    {
        logMessage("Security access granted");
        sendModuleToProgram(0); //most all of them write to module 0, dual CPU needs either 4 or C as well.
        break;
    }

    case STATE_WAIT_DOWNLOAD_RESP:
    {
        // Positive response layout: 74 <lengthFormat> <maxBlockLen ...>
        //   data[0] = 0x74 (service id, stripped-nothing: payload keeps it)
        //   data[1] = lengthFormat; high nibble = number of maxBlockLen bytes
        //   data[2..] = maxBlockLen, big-endian
        if (dataLen > 2)
        {
            int sizeLen = data[1] >> 4;
            maxBlockLength = 0;
            for (int i = 0; i < sizeLen && (i + 2) < dataLen; i++)
            {
                maxBlockLength = (maxBlockLength << 8) | data[2 + i];
            }
            // The ECU bootloader accepts larger advertised values but our
            // ISO-TP sender tops out well below that; cap to 512 like tm3diag.
            if (maxBlockLength > 512) maxBlockLength = 512;
            if (maxBlockLength <= 2) maxBlockLength = 512;
            logMessage(QString("Download accepted. Max block size: %1 bytes").arg(maxBlockLength));
        }
        else
        {
            maxBlockLength = 512;
            logMessage("Download accepted (no block size limit advertised, using 512)");
        }
        testerTimer->start();
        sendDataBlock();
        break;
    }

    case STATE_WAIT_DATA_RESP:
    {
        progressTimer->start();
        // Must mirror sendDataBlock()'s accounting: data bytes per block are
        // maxBlockLength minus the service + sequence overhead.
        {
            int blockDataLen = maxBlockLength > 2 ? maxBlockLength - 2 : maxBlockLength;
            currentDataPos += blockDataLen > 0 ?
                qMin(blockDataLen, firmwareSize - currentDataPos) :
                (firmwareSize - currentDataPos);
        }
        // Sequence counter is one byte and wraps 0xFF -> 0x00.
        blockSequenceCounter = (blockSequenceCounter + 1) & 0xFF;

        int progress = (currentDataPos * 100) / firmwareSize;
        ui->progressBar->setValue(progress);

        if (currentDataPos >= firmwareSize)
        {
            logMessage("All data blocks transferred");
            testerTimer->stop();
            sendTransferExit();
        }
        else
        {
            sendDataBlock();
        }
        break;
    }

    case STATE_WAIT_EXIT_RESP:
    {
        if (!uploadingSecondCpu && !firmwareData2.isEmpty())
        {
            logMessage("CPU1 transfer complete, starting CPU2 upload...");
            firmwareData = firmwareData2;
            firmwareSize = firmwareSize2;
            flashAddr = flashAddr2;
            blockSequenceCounter = 1;
            currentDataPos = 0;
            uploadingSecondCpu = true;
            sendModuleToProgram(0x04); //maybe 0x0C sometimes? When?
        }
        else
        {
            logMessage("Transfer exit confirmed");
            sendRoutine0201();
        }
        break;
    }

    case STATE_WAIT_RESET_RESP:
    {
        logMessage("ECU reset acknowledged");
        setState(STATE_COMPLETE);
        stopUpload();
        logMessage("*** Firmware upload complete! ***");
        ui->progressBar->setValue(100);
        break;
    }

    case STATE_WAIT_BUILD_ID_RESP:
    {
        // READ_BY_ID (0x22) positive response (0x62): service byte stripped by UDS handler.
        // msg.payload() = [0xF1, 0x80, ..., buildId at indices 6-9]
        // This corresponds to bytes 6-10 of the raw ISOTP assembled frame.
        if (dataLen >= 10)
        {
            quint32 buildId = (data[6] << 24) + (data[7] << 16) + (data[8] << 8) + data[9];
            QString buildIdStr = QString::number(buildId);
            lastBuildId = buildIdStr;
            logMessage("Build ID: " + buildIdStr);
            ui->lblBuildID->setText(buildIdStr);
        }
        else
        {
            logMessage(QString("Build ID response too short (%1 bytes in payload)").arg(dataLen));
        }
        unregisterReplyFilter();
        udsHandler->setReception(false);
        setState(STATE_IDLE);
        break;
    }

    case STATE_WAIT_CONFIRM_BOOTLOADER:
        // DID 0x0101 response: 62 01 01 <component_key> <fw_type> <protocol_ver>
        firmwareType = data[4];
        protocolVer = (dataLen > 5) ? data[5] : -1;
        if (firmwareType == 1)
        {
            logMessage(QString("We are in the bootloader! (protocol_ver %1)").arg(protocolVer));
            if (useSecurity)
                sendSecuritySeed();
            else
            {
                logMessage("Security disabled for this node - skipping SecurityAccess");
                sendModuleToProgram(0);
            }
        }
        else
        {
            setState(STATE_IDLE);
            logMessage("Failed to enter bootloader!");
        }
        break;
    case STATE_WAIT_MODULE_PRGM:
        logMessage("Module to program was accepted.");
        sendErase();
        break;
    case STATE_WAIT_ERASE_ROUTINE:
        logMessage("Module ready for firmware! Starting the upload.");
        sendRequestDownload();
        break;
    case STATE_WAIT_ROUTINE_201:
        logMessage("Routine 0x0201 accepted.");
        sendRoutine0202();
        break;
    case STATE_WAIT_ROUTINE_202:
        logMessage("Routine 0x0202 accepted. Rebooting the ECU.");
        sendECUReset();
        break;
    default:
        break;
    }
}

void UDSFirmwareUploaderWindow::loadTeslaNodes()
{
    messageIdMap.clear();
    teslaNodes.clear();

    QStringList searchPaths;

    if (!teslaDir.isEmpty())
    {
        searchPaths.append(teslaDir + "/opt/odin/data/Model3/dej");
        searchPaths.append(teslaDir + "/opt/odin/data/Model3");
    }

    searchPaths.append(QCoreApplication::applicationDirPath());
    searchPaths.append(QDir::currentPath());
    searchPaths.append(QCoreApplication::applicationDirPath() + "/../");
    searchPaths.append(QDir::currentPath() + "/../");

    QString compactPath;
    QString nodesPath;
    for (const QString &path : searchPaths)
    {
        if (compactPath.isEmpty())
        {
            QString test = path + "/Model3_ETH.compact.json";
            if (QFile::exists(test)) compactPath = test;
        }
        if (nodesPath.isEmpty())
        {
            QString test = path + "/nodes.json";
            if (QFile::exists(test)) nodesPath = test;
        }
    }

    // Load Model3_ETH.compact.json first to build message name -> ID map
    if (!compactPath.isEmpty())
    {
        QFile compactFile(compactPath);
        if (compactFile.open(QIODevice::ReadOnly))
        {
            QByteArray data = compactFile.readAll();
            compactFile.close();
            QJsonDocument doc = QJsonDocument::fromJson(data);
            if (!doc.isNull())
            {
                QJsonObject root = doc.object();
                QJsonObject messages = root["messages"].toObject();
                for (auto it = messages.begin(); it != messages.end(); it++)
                {
                    QJsonObject msgObj = it->toObject();
                    int msgId = msgObj["message_id"].toInt(-1);
                    if (msgId >= 0)
                        messageIdMap[it.key()] = static_cast<uint32_t>(msgId);
                }
                logMessage("Loaded " + QString::number(messageIdMap.size()) +
                           " message IDs from Model3_ETH.compact.json");
            }
            else
                logMessage("ERROR: Failed to parse Model3_ETH.compact.json");
        }
        else
            logMessage("ERROR: Could not open Model3_ETH.compact.json");
    }
    else
        logMessage("WARNING: Model3_ETH.compact.json not found");

    // Load nodes.json
    if (!nodesPath.isEmpty())
    {
        QFile nodesFile(nodesPath);
        if (nodesFile.open(QIODevice::ReadOnly))
        {
            QByteArray data = nodesFile.readAll();
            nodesFile.close();
            QJsonDocument doc = QJsonDocument::fromJson(data);
            if (!doc.isNull())
            {
                QJsonObject root = doc.object();
                for (auto it = root.begin(); it != root.end(); it++)
                {
                    TeslaNodeInfo node;
                    node.name = it.key();
                    QJsonObject obj = it->toObject();

                    QString reqName = obj["request_message_name"].toString();
                    QString respName = obj["response_message_name"].toString();

                    node.requestId = messageIdMap.value(reqName, 0x7E0);
                    node.responseId = messageIdMap.value(respName, 0x7E8);
                    node.securityLevel = 1;
                    node.useSecurity = true;

                    QJsonObject sec = obj["security"].toObject();
                    if (!sec.isEmpty())
                    {
                        node.securityAlgorithm = sec["algorithm"].toString();
                        node.securityBufferSize = sec["buffer_size"].toInt();
                    }

                    node.dataUpload = obj["data_upload"].toString();

                    teslaNodes.append(node);
                }
                logMessage("Loaded " + QString::number(teslaNodes.size()) +
                           " Tesla nodes from nodes.json");
                populateNodeCombo();
            }
            else
                logMessage("ERROR: Failed to parse nodes.json");
        }
        else
            logMessage("ERROR: Could not open nodes.json");
    }
    else
        logMessage("WARNING: nodes.json not found");

    if (!teslaDir.isEmpty())
        ui->txtTeslaDir->setText(teslaDir);
    else if (!nodesPath.isEmpty())
    {
        QFileInfo info(nodesPath);
        teslaDir = info.absolutePath();
        ui->txtTeslaDir->setText(teslaDir);
    }
}

void UDSFirmwareUploaderWindow::populateNodeCombo()
{
    ui->cmbTeslaNode->clear();
    ui->cmbTeslaNode->addItem("-- Manual --");
    for (const TeslaNodeInfo &node : teslaNodes)
        ui->cmbTeslaNode->addItem(node.name);
}

void UDSFirmwareUploaderWindow::handleBrowseTeslaDir()
{
    QString dir = QFileDialog::getExistingDirectory(this, "Select Tesla Data Directory", teslaDir);
    if (!dir.isEmpty())
    {
        teslaDir = dir;
        ui->txtTeslaDir->setText(teslaDir);
        handleReloadNodes();
    }
}

void UDSFirmwareUploaderWindow::handleReloadNodes()
{
    teslaDir = ui->txtTeslaDir->text().trimmed();
    loadTeslaNodes();
}

void UDSFirmwareUploaderWindow::handleNodeChanged(int index)
{
    if (index <= 0)
        return;
    autoFillFromNode(index - 1);
}

void UDSFirmwareUploaderWindow::autoFillFromNode(int idx)
{
    if (idx < 0 || idx >= teslaNodes.size())
        return;

    const TeslaNodeInfo &node = teslaNodes[idx];
    ui->txtTargetID->setText("0x" + QString::number(node.requestId, 16).toUpper());
    ui->txtResponseID->setText("0x" + QString::number(node.responseId, 16).toUpper());
    if (!node.securityAlgorithm.isEmpty() && node.securityAlgorithm != "tesla_hash")
    {
        ui->ckUseSecurity->setChecked(false);
        logMessage("Node " + node.name + " uses " + node.securityAlgorithm +
                   " security; security disabled (unsupported)");
    }
    else
    {
        ui->ckUseSecurity->setChecked(node.useSecurity);
    }
    logMessage("Selected node: " + node.name +
               " (Req: 0x" + QString::number(node.requestId, 16) +
               ", Resp: 0x" + QString::number(node.responseId, 16) + ")");
}

void UDSFirmwareUploaderWindow::timeoutTriggered()
{
    logMessage("TIMEOUT - No response received");
    handleNRC(0x10);
}

void UDSFirmwareUploaderWindow::testerPresentTick()
{
    sendTesterPresent();
    logMessage("Tester Present keep-alive sent");
}

bool UDSFirmwareUploaderWindow::loadBhxFile(const QString &path, QByteArray &outData, uint32_t &outAddr)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
    {
        logMessage("ERROR: Could not open BHX file: " + path);
        return false;
    }
    QByteArray raw = file.readAll();
    file.close();

    const auto *d = reinterpret_cast<const quint8 *>(raw.constData());

    if (raw.size() < 12 || d[0] != 'G' || d[1] != 'H' || d[2] != 'D' || d[3] != 'R')
    {
        logMessage("ERROR: BHX missing GHDR magic: " + path);
        return false;
    }

    quint32 ghdrVersion = ((quint32)d[4] << 24) | ((quint32)d[5] << 16) | ((quint32)d[6] << 8) | d[7];
    int shdrOffset = (ghdrVersion == 2) ? 16 : 12;

    if (raw.size() < shdrOffset + 20 || d[shdrOffset]   != 'S' || d[shdrOffset+1] != 'H'
                                     || d[shdrOffset+2] != 'D' || d[shdrOffset+3] != 'R')
    {
        logMessage("ERROR: BHX missing SHDR magic: " + path);
        return false;
    }

    quint32 targetAddr  = ((quint32)d[shdrOffset +  8] << 24) | ((quint32)d[shdrOffset +  9] << 16)
                        | ((quint32)d[shdrOffset + 10] <<  8) |  (quint32)d[shdrOffset + 11];
    quint32 payloadSize = ((quint32)d[shdrOffset + 12] << 24) | ((quint32)d[shdrOffset + 13] << 16)
                        | ((quint32)d[shdrOffset + 14] <<  8) |  (quint32)d[shdrOffset + 15];

    int payloadOffset = shdrOffset + 20;
    if (raw.size() - payloadOffset < (int)payloadSize)
    {
        logMessage(QString("ERROR: BHX payload truncated (expected %1, have %2): %3")
                   .arg(payloadSize).arg(raw.size() - payloadOffset).arg(path));
        return false;
    }

    outAddr = targetAddr;
    outData = raw.mid(payloadOffset, (int)payloadSize);
    logMessage(QString("BHX: addr=0x%1 size=%2").arg(targetAddr, 8, 16, QChar('0')).arg(payloadSize));
    return true;
}

void UDSFirmwareUploaderWindow::handleLookupVersion()
{
    lookupVersionMap();
}

void UDSFirmwareUploaderWindow::lookupVersionMap()
{
    int nodeIdx = ui->cmbTeslaNode->currentIndex();
    if (nodeIdx <= 0)
    {
        logMessage("Version lookup: select a target ECU node first");
        return;
    }
    if (lastBuildId.isEmpty())
    {
        logMessage("Version lookup: read the build ID first");
        return;
    }

    QString ecuName = ui->cmbTeslaNode->currentText().toLower();

    QStringList searchPaths;
    if (!teslaDir.isEmpty()) searchPaths.append(teslaDir + "/deploy/seed_artifacts_v2");
    searchPaths.append(QCoreApplication::applicationDirPath());
    searchPaths.append(QDir::currentPath());

    QString tsvPath;
    for (const QString &path : searchPaths)
    {
        QString candidate = path + "/version_map2.tsv";
        if (QFile::exists(candidate)) { tsvPath = candidate; break; }
    }

    if (tsvPath.isEmpty())
    {
        logMessage("Version lookup: version_map2.tsv not found");
        return;
    }

    QFile f(tsvPath);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        logMessage("Version lookup: could not open " + tsvPath);
        return;
    }

    logMessage(QString("Version lookup: ECU='%1' build='%2'").arg(ecuName).arg(lastBuildId));
    QString searchTerm = ecuName + ":" + lastBuildId.trimmed();

    //the 4th column has the firmware type. if it ends in bu it's a bootloader updater.
    //If it ends in bl it's the bootloader itself. Otherwise it is likely the main firmware
    //but pcs and some others have two cpus so then you get cpu2 at the end for the second processor
    QString tsvDir = QFileInfo(tsvPath).absolutePath();
    int matchCount = 0;
    bool cpu1Loaded = false;
    bool cpu2Loaded = false;
    QTextStream in(&f);
    while (!in.atEnd())
    {
        QString line = in.readLine();
        QStringList cols = line.split('\t');
        if (cols.size() < 4) continue;
        if (cols[0] != searchTerm) continue;

        QString fwType = cols[3];
        if (fwType.endsWith("bu") || fwType.endsWith("bl"))
            continue;

        bool isCpu2 = fwType.contains("cpu2");
        matchCount++;
        logMessage(QString("Match (%1): %2").arg(isCpu2 ? "cpu2" : "cpu1").arg(line));

        if (isCpu2 && !cpu2Loaded)
        {
            QString fwPath = tsvDir + "/" + cols[1];
            if (loadBhxFile(fwPath, firmwareData2, flashAddr2))
            {
                firmwareSize2 = firmwareData2.length();
                logMessage("Loaded CPU2 firmware: " + fwPath + " (" + QString::number(firmwareSize2) + " bytes)");
                cpu2Loaded = true;
            }
        }
        else if (!isCpu2 && !cpu1Loaded)
        {
            QString fwPath = tsvDir + "/" + cols[1];
            if (loadBhxFile(fwPath, firmwareData, flashAddr))
            {
                firmwareSize = firmwareData.length();
                ui->txtFlashAddr->setText(QString("0x%1").arg(flashAddr, 8, 16, QChar('0')));
                ui->lblFilename->setText(fwPath + QString(" (%1 bytes)").arg(firmwareSize));
                logMessage("Loaded firmware: " + fwPath + " (" + QString::number(firmwareSize) + " bytes)");
                cpu1Loaded = true;
            }
        }
    }
    f.close();

    if (matchCount == 0)
        logMessage("Version lookup: no main firmware matches found");
    else
        logMessage(QString("Version lookup: %1 main firmware match(es) found").arg(matchCount));
}

void UDSFirmwareUploaderWindow::advanceState()
{
}
