#include "mcpactivitywindow.h"

#include <QDateTime>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonDocument>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSplitter>
#include <QTableWidget>
#include <QVBoxLayout>

#include "utility.h"

McpActivityWindow::McpActivityWindow(QWidget *parent)
    : QDialog(parent, Qt::Window)
{
    setWindowTitle(tr("AI Agent Activity"));
    resize(900, 520);

    mState = new QLabel(this);
    mState->setWordWrap(true);

    mTable = new QTableWidget(0, 5, this);
    mTable->setHorizontalHeaderLabels({tr("Time"), tr("Tool"), tr("Arguments"), tr("Result"), tr("ms")});
    mTable->verticalHeader()->setVisible(false);
    mTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    mTable->setSelectionMode(QAbstractItemView::SingleSelection);
    mTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    mTable->setWordWrap(false);
    mTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    mTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    mTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Interactive);
    mTable->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Stretch);
    mTable->horizontalHeader()->setSectionResizeMode(4, QHeaderView::ResizeToContents);
    mTable->setColumnWidth(2, 260);

    mDetails = new QPlainTextEdit(this);
    mDetails->setReadOnly(true);
    mDetails->setPlaceholderText(tr("Select a call to see its full arguments and result."));
    mDetails->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));

    auto *split = new QSplitter(Qt::Vertical, this);
    split->addWidget(mTable);
    split->addWidget(mDetails);
    split->setStretchFactor(0, 3);
    split->setStretchFactor(1, 2);

    auto *btnClear = new QPushButton(tr("Clear"), this);
    auto *btnOff = new QPushButton(tr("Turn Off AI Agent Access"), this);
    btnOff->setToolTip(tr("Stops the server at once and disconnects every agent. Turn it on again in Preferences."));
    mStopSending = new QPushButton(tr("Stop Agent Sending"), this);
    mStopSending->setToolTip(tr("Stops every periodic send agents have started. Agents may still send again; "
                                "to stop that, turn sending off in Preferences or turn agent access off."));
    mStopSending->setEnabled(false);
    auto *btnClose = new QPushButton(tr("Close"), this);

    auto *buttons = new QHBoxLayout;
    buttons->addWidget(btnClear);
    buttons->addStretch(1);
    buttons->addWidget(mStopSending);
    buttons->addWidget(btnOff);
    buttons->addWidget(btnClose);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(mState);
    layout->addWidget(split, 1);
    layout->addLayout(buttons);

    connect(mTable, &QTableWidget::itemSelectionChanged, this, &McpActivityWindow::showDetails);
    connect(btnClear, &QPushButton::clicked, this, &McpActivityWindow::clearCalls);
    connect(btnOff, &QPushButton::clicked, this, &McpActivityWindow::turnOffRequested);
    connect(mStopSending, &QPushButton::clicked, this, &McpActivityWindow::stopSendingRequested);
    connect(btnClose, &QPushButton::clicked, this, &QWidget::close);
}

void McpActivityWindow::setServerState(const QString &text)
{
    mState->setText(text);
}

void McpActivityWindow::setSending(int periodic)
{
    mStopSending->setEnabled(periodic > 0);
    mStopSending->setText(periodic > 0 ? tr("Stop Agent Sending (%1)").arg(periodic) : tr("Stop Agent Sending"));
}

static QString oneLine(const QString &s, int max)
{
    QString t = s;
    t.replace('\n', QStringLiteral(" | "));
    if (t.size() > max) t = t.left(max - 1) + QChar(0x2026);
    return t;
}

void McpActivityWindow::addRow(const Entry &e)
{
    const int row = mTable->rowCount();
    mTable->insertRow(row);
    const QString args = e.call.arguments.isEmpty()
                             ? QString()
                             : QString::fromUtf8(QJsonDocument(e.call.arguments).toJson(QJsonDocument::Compact));
    QString result = e.call.cancelled ? tr("(cancelled by the agent)") : e.call.resultText;

    auto *time = new QTableWidgetItem(e.when.toString("HH:mm:ss"));
    auto *tool = new QTableWidgetItem(e.call.tool);
    auto *argItem = new QTableWidgetItem(oneLine(args, 200));
    auto *resItem = new QTableWidgetItem(oneLine(result, 300));
    auto *ms = new QTableWidgetItem(QString::number(e.call.durationMs));
    ms->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
    if (!e.call.ok)
    {
        const QColor err = Utility::semanticTextColor(SemanticColor::Error);
        for (QTableWidgetItem *it : {time, tool, argItem, resItem, ms}) it->setForeground(err);
    }
    mTable->setItem(row, 0, time);
    mTable->setItem(row, 1, tool);
    mTable->setItem(row, 2, argItem);
    mTable->setItem(row, 3, resItem);
    mTable->setItem(row, 4, ms);
}

void McpActivityWindow::addCall(const McpCallRecord &call)
{
    Entry e{QDateTime::currentDateTime(), call};
    mCalls.append(e);

    //follow the newest call unless the user is looking at an older one
    const bool atBottom = mTable->currentRow() < 0 || mTable->currentRow() == mTable->rowCount() - 1;
    if (mCalls.size() > MaxCalls)
    {
        mCalls.removeFirst();
        mTable->removeRow(0);
    }
    addRow(e);
    if (atBottom && isVisible()) mTable->scrollToBottom();
}

void McpActivityWindow::showDetails()
{
    const int row = mTable->currentRow();
    if (row < 0 || row >= mCalls.size())
    {
        mDetails->clear();
        return;
    }
    const Entry &e = mCalls.at(row);
    QString text = QString("%1  %2  %3 ms%4\n\n").arg(e.when.toString("yyyy-MM-dd HH:mm:ss"), e.call.tool)
                       .arg(e.call.durationMs)
                       .arg(e.call.cancelled ? tr("  (cancelled)") : (e.call.ok ? QString() : tr("  (failed)")));
    text += tr("Arguments:") + "\n"
            + (e.call.arguments.isEmpty() ? QString("(none)")
                                          : QString::fromUtf8(QJsonDocument(e.call.arguments).toJson(QJsonDocument::Indented)))
            + "\n" + tr("Result:") + "\n" + e.call.resultText;
    mDetails->setPlainText(text);
}

void McpActivityWindow::clearCalls()
{
    mCalls.clear();
    mTable->setRowCount(0);
    mDetails->clear();
}
