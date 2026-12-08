#include "signalvaluesdialog.h"
#include <QDialogButtonBox>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>
#include <algorithm>
#include "can_structs.h"
#include "dbc_classes.h"
#include "dbc_encode.h"
#include "dbchandler.h"

namespace
{
    enum Columns { ColSignal = 0, ColValue, ColUnit, ColAllowed, ColCount };

    CommFrame frameOf(const DBC_MESSAGE *msg, const QByteArray &payload)
    {
        CommFrame frame;
        frame.setFrameId(msg ? msg->ID : 0);
        frame.setExtendedFrameFormat(msg && msg->extendedID);
        frame.setPayload(payload);
        return frame;
    }

    QString allowedText(const DBC_SIGNAL *sig)
    {
        if (!sig->valList.isEmpty())
        {
            QStringList names;
            for (const DBC_VAL_ENUM_ENTRY &entry : sig->valList) names << entry.descript;
            return names.join(", ");
        }
        if (sig->max > sig->min) return QObject::tr("%1 to %2").arg(sig->min).arg(sig->max);
        return QString();
    }

    //multiplexors before what they multiplex, then by start bit
    int muxDepth(const DBC_SIGNAL *sig)
    {
        int depth = 0;
        for (const DBC_SIGNAL *s = sig; s && s->isMultiplexed && s->multiplexParent && depth < 16; s = s->multiplexParent)
            depth++;
        return depth;
    }
}

SignalValuesDialog::SignalValuesDialog(DBC_MESSAGE *message, const QByteArray &payload, QWidget *parent)
    : QDialog(parent), msg(message), original(payload), result(payload)
{
    setWindowTitle(message ? tr("Signal Values: %1").arg(message->name) : tr("Signal Values"));
    auto *layout = new QVBoxLayout(this);
    auto *hint = new QLabel(tr("Type a value for any signal: a number in its unit or one of its value names. The "
                               "signals you don't change keep what the frame has. Setting a multiplexed signal "
                               "also sets its multiplexor."), this);
    hint->setWordWrap(true);
    layout->addWidget(hint);
    table = new QTableWidget(0, ColCount, this);
    table->setHorizontalHeaderLabels({tr("Signal"), tr("Value"), tr("Unit"), tr("Allowed")});
    table->horizontalHeader()->setSectionResizeMode(ColSignal, QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode(ColValue, QHeaderView::Stretch);
    table->horizontalHeader()->setSectionResizeMode(ColUnit, QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode(ColAllowed, QHeaderView::Stretch);
    table->verticalHeader()->hide();
    layout->addWidget(table, 1);
    dataLabel = new QLabel(this);
    dataLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(dataLabel);
    problemLabel = new QLabel(this);
    problemLabel->setWordWrap(true);
    layout->addWidget(problemLabel);
    buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    auto *reset = buttons->addButton(tr("Reset"), QDialogButtonBox::ResetRole);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(reset, &QPushButton::clicked, this, [this]() {
        result = original;
        fillRows();
        rebuild();
    });
    connect(table, &QTableWidget::itemChanged, this, [this](QTableWidgetItem *item) {
        if (filling || item->column() != ColValue) return;
        changed[item->row()] = true;
        rebuild();
    });

    if (msg && msg->sigHandler) sigs = msg->sigHandler->getSignalsAsList();
    std::stable_sort(sigs.begin(), sigs.end(), [](const DBC_SIGNAL *a, const DBC_SIGNAL *b) {
        const int da = muxDepth(a), db = muxDepth(b);
        if (da != db) return da < db;
        if (a->isMultiplexor != b->isMultiplexor) return a->isMultiplexor;
        return a->startBit < b->startBit;
    });
    fillRows();
    rebuild();
    resize(620, std::min(560, 160 + 26 * int(sigs.size())));
}

QString SignalValuesDialog::decodedText(DBC_SIGNAL *sig, const QByteArray &payload)
{
    if (!sig) return QString();
    const CommFrame frame = frameOf(sig->parentMessage, payload);
    if (sig->valType == STRING)
    {
        QString text;
        sig->processAsText(frame, text, false, false);
        return text;
    }
    double value = 0.0;
    if (!sig->processAsDouble(frame, value)) return QString();
    if (!sig->valList.isEmpty())
    {
        for (const DBC_VAL_ENUM_ENTRY &entry : sig->valList)
            if (double(entry.value) == (value - sig->bias) / (sig->factor == 0.0 ? 1.0 : sig->factor))
                return entry.descript;
    }
    return QString::number(value, 'g', 12);
}

void SignalValuesDialog::fillRows()
{
    filling = true;
    table->setRowCount(0);
    changed = QList<bool>(sigs.size(), false);
    for (int row = 0; row < sigs.size(); row++)
    {
        DBC_SIGNAL *sig = sigs[row];
        table->insertRow(row);
        QString name = sig->name;
        if (sig->isMultiplexor) name += tr(" (multiplexor)");
        else if (sig->isMultiplexed && sig->multiplexParent)
            name += tr(" (when %1 = %2)").arg(sig->multiplexParent->name, sig->multiplexDbcString(DBC_SIGNAL::MuxStringFormat_UI));
        auto *nameItem = new QTableWidgetItem(name);
        nameItem->setFlags(nameItem->flags() & ~Qt::ItemIsEditable);
        if (!sig->comment.isEmpty()) nameItem->setToolTip(sig->comment);
        table->setItem(row, ColSignal, nameItem);
        auto *valueItem = new QTableWidgetItem();
        if (sig->valType == STRING) valueItem->setFlags(valueItem->flags() & ~Qt::ItemIsEditable);
        table->setItem(row, ColValue, valueItem);
        auto *unitItem = new QTableWidgetItem(sig->unitName);
        unitItem->setFlags(unitItem->flags() & ~Qt::ItemIsEditable);
        table->setItem(row, ColUnit, unitItem);
        auto *allowedItem = new QTableWidgetItem(sig->valType == STRING ? tr("text: can't be set here")
                                                                         : allowedText(sig));
        allowedItem->setFlags(allowedItem->flags() & ~Qt::ItemIsEditable);
        allowedItem->setToolTip(allowedItem->text());
        table->setItem(row, ColAllowed, allowedItem);
    }
    filling = false;
}

void SignalValuesDialog::showDecoded(int row)
{
    DBC_SIGNAL *sig = sigs[row];
    filling = true;
    QTableWidgetItem *item = table->item(row, ColValue);
    item->setText(decodedText(sig, result));
    //a multiplexed signal its multiplexor doesn't select now: greyed
    const bool inFrame = sig->isSignalInMessage(frameOf(msg, result));
    item->setForeground(inFrame ? palette().color(QPalette::Text) : palette().color(QPalette::PlaceholderText));
    item->setToolTip(inFrame ? QString() : tr("Not in the frame now: its multiplexor has another value"));
    filling = false;
}

void SignalValuesDialog::rebuild()
{
    result = original;
    QStringList errorLines, warningLines;
    for (int row = 0; row < sigs.size(); row++)
    {
        if (!changed[row]) continue;
        DBC_SIGNAL *sig = sigs[row];
        const QString text = table->item(row, ColValue)->text().trimmed();
        QString error, warning;
        bool ok = false;
        quint64 raw = 0;
        if (text.isEmpty()) error = tr("no value");
        else if (!sig->valList.isEmpty() && DbcEncode::rawForName(*sig, text, raw, nullptr))
            ok = DbcEncode::encodeRaw(*sig, raw, result, &error);
        else
        {
            bool number = false;
            double value = QLocale::c().toDouble(text, &number);
            if (!number) value = QLocale().toDouble(text, &number);
            if (!number)
                error = sig->valList.isEmpty() ? tr("\"%1\" isn't a number").arg(text)
                                               : tr("\"%1\" isn't a number or one of its value names").arg(text);
            else ok = DbcEncode::encode(*sig, value, result, &error, &warning);
        }
        if (!ok) errorLines << tr("%1: %2").arg(sig->name, error);
        if (!warning.isEmpty()) warningLines << tr("%1: %2").arg(sig->name, warning);
    }
    errors = errorLines.join("\n");
    warnings = warningLines.join("\n");
    //what the frame now holds for the rest (a multiplexor set by a signal it selects, say)
    for (int row = 0; row < sigs.size(); row++)
    {
        if (!changed[row]) showDecoded(row);
        else
        {
            const bool inFrame = sigs[row]->isSignalInMessage(frameOf(msg, result));
            QTableWidgetItem *item = table->item(row, ColValue);
            filling = true;
            item->setForeground(palette().color(QPalette::Text));
            QFont font = item->font();
            font.setBold(true);
            item->setFont(font);
            item->setToolTip(inFrame ? tr("Changed") : tr("Changed, but not in the frame: another value set its "
                                                          "multiplexor to something else"));
            filling = false;
        }
    }
    QStringList bytes;
    for (char b : result) bytes << QString("%1").arg(quint8(b), 2, 16, QChar('0')).toUpper();
    dataLabel->setText(result.size() == 1 ? tr("Data (1 byte): %1").arg(bytes.join(' '))
                                          : tr("Data (%1 bytes): %2").arg(result.size()).arg(bytes.join(' ')));
    QStringList problems;
    if (!errors.isEmpty()) problems << "<span style='color:#c03c3c'>" + errors.toHtmlEscaped().replace("\n", "<br>") + "</span>";
    if (!warnings.isEmpty()) problems << "<span style='color:#b07800'>" + warnings.toHtmlEscaped().replace("\n", "<br>") + "</span>";
    problemLabel->setText(problems.join("<br>"));
    problemLabel->setVisible(!problems.isEmpty());
    buttons->button(QDialogButtonBox::Ok)->setEnabled(errors.isEmpty());
}

int SignalValuesDialog::rowCount() const
{
    return int(sigs.size());
}

int SignalValuesDialog::rowOf(const QString &signal) const
{
    for (int row = 0; row < sigs.size(); row++)
        if (sigs[row]->name == signal) return row;
    return -1;
}

QString SignalValuesDialog::signalName(int row) const
{
    return row >= 0 && row < sigs.size() ? sigs[row]->name : QString();
}

QString SignalValuesDialog::valueText(int row) const
{
    return row >= 0 && row < sigs.size() ? table->item(row, ColValue)->text() : QString();
}

void SignalValuesDialog::setValueText(int row, const QString &text)
{
    if (row < 0 || row >= sigs.size()) return;
    table->item(row, ColValue)->setText(text); //itemChanged marks it changed and rebuilds
}

bool SignalValuesDialog::isChanged(int row) const
{
    return row >= 0 && row < changed.size() && changed[row];
}
