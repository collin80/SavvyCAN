#ifndef CONNECTIONWINDOW_H
#define CONNECTIONWINDOW_H



#include <QDialog>
#include <QSerialPortInfo>
#include <QDebug>
#include <QSettings>
#include <QTimer>
#include <QItemSelection>
#include <QCanBusDeviceInfo>
#include <QUdpSocket>
#include "canconnectionmodel.h"
#include "connections/canconnection.h"
#include "connections/gs_usb_driver/gs_usb_definitions.h" //candle_handle (platform-neutral void*)


class CANConnectionModel;
class QPushButton;

namespace Ui {
class ConnectionWindow;
}


class ConnectionWindow : public QDialog
{
    Q_OBJECT

public:
    explicit ConnectionWindow(QWidget *parent = 0);

    //for the dashboard's connection bar: the connections are set up here once and saved
    int savedConnectionCount() const; //how many the saved settings hold
    void connectSaved();              //makes the saved connections, when there are none now
    void disconnectAll();             //stops and removes every connection; the saved set stays for connectSaved()
    //technician mode: the connections are saved on exit even with Save/Restore connections turned off, so a
    //connection set up from the dashboard is there at the next start
    void setAlwaysSave(bool on) { alwaysSave = on; }
    ~ConnectionWindow();

signals:
    void updateBusSettings(CANBus *bus);
    void updatePortName(QString port);
    void sendDebugData(QByteArray bytes);

public slots:
    void getDebugText(QString debugText);
    void setSuspendAll(bool pSuspend);


private slots:
    void currentRowChanged(const QModelIndex &current, const QModelIndex &previous);
    void currentTabChanged(int newIdx);
    void consoleEnableChanged(bool checked);
    void handleRemoveConn();
    void handleNewConn();
    void handleResetConn();
    void handleClearDebugText();
    void handleSendHex();
    void handleSendText();
    void saveBusSettings();
    void moveConnUp();
    void moveConnDown();
    void connectionStatus(CANConStatus);
    void readPendingDatagrams();
    void handlePiFlexConfig(); //open the PiFlex injection/generator editor for the selected connection
    void handleConnDoubleClicked(const QModelIndex &index); //double-click a pico-flexray row -> open its config

private:
    Ui::ConnectionWindow *ui;
    QPushButton *btnPiFlexConfig = nullptr; //added in code; only enabled for a PicoFlexRay connection
    QSettings *settings;
    CANConnectionModel *connModel;
    bool alwaysSave = false;
    bool keepSavedSet = false; //disconnectAll() emptied the list: closing mustn't save that over the saved set
    QUdpSocket *rxBroadcastGVRET;
    QUdpSocket *rxBroadcastKayak;
    QVector<QString> remoteDeviceIPGVRET;
    QVector<QString> remoteDeviceKayak;
    QVector<candle_handle> remoteDeviceGSUSB;

    CANConnection* create(CANCon::type pTye, QString pPortName, QString pDriver, int pSerialSpeed, int pBusSpeed, bool pCanFd, int pDataRate, bool pListenOnly = false, bool pActive = true, int pSamplePoint = -1);
    void populateBusDetails(int offset);
    void populateStandardBusSpeeds(); // fill cbBusSpeed with the standard static bitrate list
    void loadConnections();
    void saveConnections(bool always = false); //always: even with Save/Restore connections turned off
    void showEvent(QShowEvent *);
    void closeEvent(QCloseEvent *event);
    bool eventFilter(QObject *obj, QEvent *event);
    void readSettings();
    void writeSettings();
};

#endif // CONNECTIONWINDOW_H
