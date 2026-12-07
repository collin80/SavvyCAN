#include "flexrayscheduleanalysis.h"

#include <QSet>
#include <QStringList>
#include <cstdlib> // std::abs(long)
#include <numeric> // std::gcd

QMap<quint8, FrChannelSchedule> FrScheduleAnalysis::aggregate(const QVector<CommFrame> &frames)
{
    QMap<quint8, FrChannelSchedule> result;
    for (const CommFrame &frame : frames)
        mergeFrame(result, frame); //aggregate() is just the incremental merge folded over the whole list
    return result;
}

void FrScheduleAnalysis::mergeFrame(QMap<quint8, FrChannelSchedule> &schedules, const CommFrame &frame)
{
    if (!frame.isFlexRay()) return; //only FlexRay traffic lands in the matrix

    const int cycle = frame.flexRayCycle();
    if (cycle < 0 || cycle >= FR_NUM_CYCLES) return; //defensive: cycle is a 6-bit field (0..63)

    const quint8 channel = frame.getBus();
    const quint32 slotId = frame.frameId(); //11-bit FlexRay slot ID

    FrChannelSchedule &sched = schedules[channel];
    FrSlotRow &row = sched.slotRows[slotId];
    row.slotId = slotId;
    FrSlotCycleCell &cell = row.cells[cycle];

    const QByteArray payload = frame.payload();
    if (cell.count > 0 && payload != cell.lastPayload)
        cell.payloadVaries = true; //a different payload on the same (slot, cycle) => not cycle-stable

    cell.count++;
    cell.lastPayload = payload;
    cell.lastTimeUs = static_cast<quint64>(frame.timeStamp().microSeconds());
    if (frame.hasFlexRayCrcError()) cell.anyCrcFail = true;
    if (frame.isFlexRayNullFrame())
    {
        cell.anyNull = true;
        cell.nullCount++;
    }
}

FrCellState FrScheduleAnalysis::classifyCell(const FrSlotCycleCell &cell)
{
    if (!cell.present())    return FrCellState::Empty;
    if (cell.anyCrcFail)    return FrCellState::Error;   //a genuine CRC failure (red)
    if (!cell.hasData())    return FrCellState::Null;    //only null frames - normal, not an error (grey)
    if (cell.payloadVaries) return FrCellState::Changing;
    return FrCellState::Static;
}

int FrScheduleAnalysis::inferRepetition(const QVector<int> &activeCyclesSorted, int &baseCycleOut)
{
    if (activeCyclesSorted.isEmpty())
    {
        baseCycleOut = -1;
        return 0;
    }
    baseCycleOut = activeCyclesSorted.first();
    if (activeCyclesSorted.size() < 2)
        return 0; //single occurrence - no period to infer

    int g = 0;
    for (int i = 1; i < activeCyclesSorted.size(); ++i)
        g = std::gcd(g, activeCyclesSorted.at(i) - activeCyclesSorted.at(i - 1));
    if (g <= 0) return 0;

    //snap the gcd of the gaps to the nearest FlexRay-legal period (1/2/4/8/16/32/64)
    int best = FR_LEGAL_PERIODS[0];
    long bestDiff = -1;
    for (int p : FR_LEGAL_PERIODS)
    {
        const long d = std::abs(static_cast<long>(p) - static_cast<long>(g));
        if (bestDiff < 0 || d < bestDiff)
        {
            bestDiff = d;
            best = p;
        }
    }
    return best;
}

FrSlotSummary FrScheduleAnalysis::summarizeSlot(const FrSlotRow &row)
{
    FrSlotSummary s;
    s.slotId = row.slotId;

    QVector<int> activeCycles;
    QSet<QByteArray> dataPayloads; //distinct payloads across data-bearing cells -> cross-cycle multiplex

    for (int c = 0; c < FR_NUM_CYCLES; ++c)
    {
        const FrSlotCycleCell &cell = row.cells[c];
        if (!cell.present()) continue;

        activeCycles.append(c);
        s.totalCount += cell.count;
        s.nullTotal  += cell.nullCount;
        if (cell.payloadVaries) s.anyChanging = true;
        if (cell.anyCrcFail)    s.anyError = true;
        if (cell.nullCount > 0) s.anyNull = true;
        if (cell.hasData())     dataPayloads.insert(cell.lastPayload);
    }

    s.activeCycleCount = activeCycles.size();
    //cycle-multiplexed = the (non-null) payload differs between cycles
    s.cycleMultiplexed = dataPayloads.size() > 1;
    s.period = inferRepetition(activeCycles, s.baseCycle); //activeCycles is ascending by construction
    return s;
}

bool FrScheduleAnalysis::slotPassesFilters(const FrSlotSummary &summary, const FrFilterSettings &filters)
{
    if (summary.totalCount < filters.minCount) return false;
    if (filters.hideStatic && summary.isStatic()) return false;
    if (filters.onlyMultiplexed && !summary.cycleMultiplexed) return false;
    //hide slots whose entire traffic is null frames
    if (filters.hideNull && summary.totalCount > 0 && summary.nullTotal == summary.totalCount) return false;
    return true;
}

QString FrSlotSummary::repeatText() const
{
    if (activeCycleCount == 0) return QStringLiteral("-");
    if (activeCycleCount == 1 || period == 0)
        return QStringLiteral("once (c%1)").arg(baseCycle);
    return QStringLiteral("every %1 (base %2)").arg(period).arg(baseCycle);
}

QString FrScheduleAnalysis::cellStateCode(FrCellState state)
{
    switch (state)
    {
    case FrCellState::Static:   return QStringLiteral("s");
    case FrCellState::Changing: return QStringLiteral("c");
    case FrCellState::Null:     return QStringLiteral("n");
    case FrCellState::Error:    return QStringLiteral("e");
    case FrCellState::Empty:
    default:                    return QString();
    }
}

//Minimal RFC-4180 field escaping: quote only when the field carries a comma, quote or newline.
static QString frCsvField(const QString &s)
{
    if (s.contains(QLatin1Char(',')) || s.contains(QLatin1Char('"')) || s.contains(QLatin1Char('\n')))
    {
        QString escaped = s;
        escaped.replace(QLatin1Char('"'), QLatin1String("\"\""));
        return QLatin1Char('"') + escaped + QLatin1Char('"');
    }
    return s;
}

QString FrScheduleAnalysis::matrixToCsv(const FrChannelSchedule &sched, quint8 bus,
                                        const FrFilterSettings &filters)
{
    QStringList lines;

    //header: Bus, Slot, Cycle0..Cycle63, then the three grid summary columns (+ ActiveCycles context)
    QStringList header;
    header << QStringLiteral("Bus") << QStringLiteral("Slot");
    for (int c = 0; c < FR_NUM_CYCLES; ++c)
        header << QStringLiteral("Cycle%1").arg(c);
    header << QStringLiteral("TotalCount") << QStringLiteral("ActiveCycles")
           << QStringLiteral("Repeat") << QStringLiteral("Multiplexed");
    lines << header.join(QLatin1Char(','));

    //one row per slot that passes the current filters, ascending slot ID (QMap order == grid order)
    for (auto it = sched.slotRows.constBegin(); it != sched.slotRows.constEnd(); ++it)
    {
        const FrSlotRow &row = it.value();
        const FrSlotSummary sum = summarizeSlot(row);
        if (!slotPassesFilters(sum, filters)) continue;

        QStringList fields;
        fields << QString::number(bus);
        //"0x" + uppercase hex digits, e.g. 0x1AB (uppercasing the whole literal would give "0X1AB")
        fields << QStringLiteral("0x") + QStringLiteral("%1").arg(row.slotId, 3, 16, QChar('0')).toUpper();

        for (int c = 0; c < FR_NUM_CYCLES; ++c)
        {
            const FrSlotCycleCell &cell = row.cells[c];
            if (!cell.present())
                fields << QString();
            else
                fields << QStringLiteral("%1:%2")
                              .arg(cellStateCode(classifyCell(cell)))
                              .arg(cell.count);
        }

        fields << QString::number(sum.totalCount);
        fields << QString::number(sum.activeCycleCount);
        fields << frCsvField(sum.repeatText());
        fields << (sum.cycleMultiplexed ? QStringLiteral("yes") : QStringLiteral("no"));

        lines << fields.join(QLatin1Char(','));
    }

    return lines.join(QLatin1Char('\n')) + QLatin1Char('\n');
}
