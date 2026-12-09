#ifndef UDSFIRMWAREUPLOADERWINDOW_H
#define UDSFIRMWAREUPLOADERWINDOW_H

#include <QDialog>
#include <QTimer>
#include <QElapsedTimer>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QVector>
#include "can_structs.h"
#include "bus_protocols/handler_factory.h"
#include "bus_protocols/uds_handler.h"

struct TeslaNodeInfo
{
    QString name;
    uint32_t requestId;
    uint32_t responseId;
    int securityLevel;
    bool useSecurity;
    QString securityAlgorithm;
    int securityBufferSize;
    QString dataUpload;
};

namespace Ui {
class UDSFirmwareUploaderWindow;
}

enum UPLOAD_STATE
{
    STATE_IDLE,
    STATE_SEND_PRE_ECU_RESET,
    STATE_SEND_TP_AVALANCHE,
    STATE_SEND_DIAG_SESSION,
    STATE_WAIT_DIAG_RESP,
    STATE_CONFIRM_BOOTLOADER,
    STATE_WAIT_CONFIRM_BOOTLOADER,
    STATE_SEND_SECURITY_SEED,
    STATE_WAIT_SEED,
    STATE_SEND_SECURITY_KEY,
    STATE_WAIT_KEY_RESP,
    STATE_SEND_MODULE_PRGM,
    STATE_WAIT_MODULE_PRGM,
    STATE_SEND_ERASE_ROUTINE,
    STATE_WAIT_ERASE_ROUTINE,
    STATE_SEND_REQUEST_DOWNLOAD,
    STATE_WAIT_DOWNLOAD_RESP,
    STATE_SEND_DATA,
    STATE_WAIT_DATA_RESP,
    STATE_SEND_TRANSFER_EXIT,
    STATE_WAIT_EXIT_RESP,
    STATE_SEND_ROUTINE_201,
    STATE_WAIT_ROUTINE_201,
    STATE_SEND_ROUTINE_202,
    STATE_WAIT_ROUTINE_202,
    STATE_SEND_ECU_RESET,
    STATE_WAIT_RESET_RESP,
    STATE_WAIT_BUILD_ID_RESP,
    STATE_COMPLETE,
    STATE_ERROR
};

class UDSFirmwareUploaderWindow : public QDialog
{
    Q_OBJECT

public:
    explicit UDSFirmwareUploaderWindow(const QVector<CommFrame> *frames, QWidget *parent = 0);
    ~UDSFirmwareUploaderWindow();

private slots:
    void handleLoadFile();
    void handleStartStop();
    void handleAbort();
    void handleReadBuildID();
    void handleLookupVersion();
    void handleBrowseTeslaDir();
    void handleReloadNodes();
    void handleNodeChanged(int index);
    void gotUDSReply(UDS_MESSAGE msg);
    void timeoutTriggered();
    void testerPresentTick();
    //A reply from the connection's thread (CANConnection's targetted frames, invoked by name)
    void gotTargettedFrame(const CommFrame &frame);

private:
    void loadTeslaNodes();
    void populateNodeCombo();
    void autoFillFromNode(int index);
    void logMessage(const QString &msg);
    void setState(UPLOAD_STATE newState);
    void startUpload();
    void stopUpload(bool resetState = true);
    void registerReplyFilter();
    void unregisterReplyFilter();
    void sendDiagSession();
    void sendSecuritySeed();
    void sendSecurityKey(const QByteArray &seed);
    void sendRequestDownload();
    void sendDataBlock();
    void sendTransferExit();
    void sendECUReset();
    void sendTesterPresent();
    void sendReadBuildID();
    void sendPreReset();
    void sendRead0101();
    void sendErase();
    void sendModuleToProgram(uint8_t module);
    void sendRoutine0201();
    void sendRoutine0202();

    void lookupVersionMap();
    bool loadBhxFile(const QString &path, QByteArray &outData, uint32_t &outAddr);
    void handleNRC(int nrc);
    void advanceState();

    Ui::UDSFirmwareUploaderWindow *ui;
    const QVector<CommFrame> *modelFrames;
    UDS_HANDLER *udsHandler;
    ISOTP_HANDLER *isoHandler; //owned by udsHandler
    UPLOAD_STATE currentState;
    QTimer *timeoutTimer;
    QTimer *testerTimer;
    QElapsedTimer *progressTimer;

    QByteArray firmwareData;
    QByteArray firmwareData2;
    int firmwareSize;
    int firmwareSize2;
    int busId;
    uint32_t targetId;
    uint32_t responseId;
    int sessionType;
    int securityLevel;
    int protocolVer;
    uint32_t flashAddr;
    uint32_t flashAddr2;
    int blockSequenceCounter;
    int maxBlockLength;
    int currentDataPos;
    bool useSecurity;
    bool uploadingSecondCpu;
    uint32_t numFastTP;

    QString teslaDir;
    QString lastBuildId;
    QVector<TeslaNodeInfo> teslaNodes;
    QMap<QString, uint32_t> messageIdMap;
};

#endif // UDSFIRMWAREUPLOADERWINDOW_H
