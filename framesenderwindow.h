#ifndef FRAMESENDERWINDOW_H
#define FRAMESENDERWINDOW_H

#include <QDialog>
#include <QTimer>
#include <QElapsedTimer>
#include <QTime>
#include <QMutex>
#include <QTableWidgetItem>
#include "can_structs.h"
#include "can_trigger_structs.h"
#include "dbc/dbchandler.h"
#include "triggerdialog.h"

namespace Ui {
class FrameSenderWindow;
}

enum ST_COLS
{
    SENDTAB_COL_EN = 0,
    SENDTAB_COL_BUS = 1,
    SENDTAB_COL_ID = 2,
    SENDTAB_COL_MSGNAME = 3,
    SENDTAB_COL_LEN = 4,
    SENDTAB_COL_EXT = 5,
    SENDTAB_COL_REM = 6,
    SENDTAB_COL_FD = 7,     //CAN FD frame (up to 64 bytes)
    SENDTAB_COL_BRS = 8,    //CAN FD bit rate switch
    SENDTAB_COL_DATA = 9,
    SENDTAB_COL_TRIGGER = 10,
    SENDTAB_COL_MODS = 11,
    SENDTAB_COL_COUNT = 12,
};

class FrameSenderWindow : public QDialog
{
    Q_OBJECT

public:
    explicit FrameSenderWindow(const QVector<CommFrame> *frames, QWidget *parent = 0);
    ~FrameSenderWindow();

private slots:
    void onCellChanged(int, int);
    void onCellDoubleTap(int, int);
    void handleTick();
    void enableAll();
    void disableAll();
    void clearGrid();
    void saveGrid();
    void loadGrid();
    void updatedFrames(int);

private:
    Ui::FrameSenderWindow *ui;
    QList<FrameSendData> sendingData;
    QHash<int, CommFrame> frameCache; //hash with frame ID as the key and the most recent frame as the value
    const QVector<CommFrame> *modelFrames;
    QTimer *intervalTimer;
    QElapsedTimer elapsedTimer;
    bool inhibitChanged = false;
    QMutex mutex;
    DBCHandler *dbcHandler;
    TriggerDialog *td;
    FrameSendData *sendData;

    void createBlankRow();
    void doModifiers(int);
    int fetchOperand(int, ModifierOperand);
    CommFrame* lookupFrame(int, int);
    void processModifierText(int);
    void processTriggerText(int);
    void parseOperandString(QStringList tokens, ModifierOperand&);
    ModifierOperationType parseOperation(QString);
    void saveSenderFile(QString filename);
    void loadSenderFile(QString filename);
    void updateGridRow(int idx);
    void processCellChange(int line, int col);
    void buildFrameCache();
    void processIncomingFrame(CommFrame *frame);
    bool eventFilter(QObject *obj, QEvent *event);
    void setupGrid();
    void finishedTriggerDialog(int result);
    static bool isCheckBoxColumn(int col);
    QTableWidgetItem *makeCheckBoxItem(bool checked);
    bool rowIsFD(int line);
    void setCheckState(int line, int col, bool checked);
    void fitPayloadToFrameType(int line);
    void editSignalValues(int row); //double-click on the message name: set the data by signal value
};

#endif // FRAMESENDERWINDOW_H
