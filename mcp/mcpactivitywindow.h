#ifndef MCPACTIVITYWINDOW_H
#define MCPACTIVITYWINDOW_H

#include <QDialog>
#include <QVector>

#include "mcpdispatcher.h"

class QLabel;
class QPushButton;
class QPlainTextEdit;
class QTableWidget;

/*
 * What AI agents have done: one row per tool call (time, tool, arguments, result, duration), with
 * the full arguments and result of the selected call below. Keeps the most recent calls even while
 * it is closed, so it can be opened after the fact.
 */
class McpActivityWindow : public QDialog
{
    Q_OBJECT

public:
    explicit McpActivityWindow(QWidget *parent = nullptr);

    void addCall(const McpCallRecord &call);
    int callCount() const { return int(mCalls.size()); }
    void setServerState(const QString &text);
    //How many periodic sends agents have running (the Stop Agent Sending button is enabled while any are).
    void setSending(int periodic);

signals:
    //The user pressed the button that turns agent access off.
    void turnOffRequested();
    //The user pressed the button that stops every periodic send.
    void stopSendingRequested();

private:
    struct Entry
    {
        QDateTime when;
        McpCallRecord call;
    };

    void showDetails();
    void clearCalls();
    void addRow(const Entry &e);

    static constexpr int MaxCalls = 500;
    QVector<Entry> mCalls;
    QTableWidget *mTable;
    QPlainTextEdit *mDetails;
    QLabel *mState;
    QPushButton *mStopSending;
};

#endif // MCPACTIVITYWINDOW_H
