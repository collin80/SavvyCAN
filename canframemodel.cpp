#include "canframemodel.h"

#include <QFile>
#include <QApplication>
#include <QPalette>
#include <QColor>
#include <QBrush>
#include <QDateTime>
#include <QSettings>
#include <algorithm>
#include "utility.h"

CommFrameModel::~CommFrameModel()
{
    frames.clear();
    filteredFrames.clear();
    filters.clear();
    busFilters.clear();
}

int CommFrameModel::rowCount(const QModelIndex &parent) const
{
    Q_UNUSED(parent);
    if (filteredFrames.data())
    {
        return qMin(m_viewRowCount, (int)filteredFrames.count());
    }

     //just in case somehow data is invalid which I have seen before.
    //But, this should not happen so issue a debugging message too
    qDebug() << "Invalid data for filteredFrames. Returning 0.";
    return 0;
}

int CommFrameModel::totalFrameCount()
{
    int count;
    count = frames.count();
    return count;
}

int CommFrameModel::columnCount(const QModelIndex &index) const
{
    Q_UNUSED(index);

    if(useHexAndDecMode)
        return (int)Column::NUM_COLUMN;
    else
        return (int)Column::NUM_COLUMN-1;
}

CommFrameModel::CommFrameModel(QObject *parent)
    : QAbstractTableModel(parent)
{
    int maxFramesDefault;
    if (QSysInfo::WordSize > 32)
    {
        qDebug() << "64 bit OS detected. Requesting a large preallocation";
        // Keep the startup footprint bounded. CommFrame data is stored in both
        // the capture and filtered vectors (~112 bytes/frame), so the old 10
        // million default consumed over a gigabyte before the first frame
        // arrived. Now that the buffer actually rolls over at this limit (see
        // trimToFrameLimit) the default is the 5 million safety ceiling
        // (~560 MB), still user-configurable down for constrained machines.
        maxFramesDefault = 5000000;
    }
    else //if compiling for 32 bit you can't ask for gigabytes of preallocation so tone it down.
    {
        qDebug() << "32 bit OS detected. Requesting a much restricted prealloc";
        maxFramesDefault = 2000000;
    }

    QSettings settings;
    // A corrupt or legacy setting must not turn startup into a multi-gigabyte
    // allocation. The vectors remain bounded at this value and roll over.
    preallocSize = qBound(100000, settings.value("Main/MaximumFrames", maxFramesDefault).toInt(), 5000000);

    //Each CommFrame object takes up 56 bytes and we're allocating two arrays here so take the
    //# of pre-alloc frames and multiply by 112 to get the RAM usage. This is around 1GiB for the default.

    //the goal is to prevent a reallocation from ever happening
    frames.reserve(preallocSize);
    //this is pretty wasteful. We're storing all frames twice. It may be better for filteredFrames to be a list of pointers.
    //Pointers take up 8 bytes instead of 56 so this is quite a savings for RAM usage. But, then filteredFrames would
    //work differently from frames above so the two could not be used interchangeably. Still think about what can be done.
    filteredFrames.reserve(preallocSize);

    dbcHandler = DBCHandler::getReference();
    interpretFrames = false;
    overwriteDups = false;
    changingOnly = false;
    filtersPersistDuringClear = false;
    useHexMode = true;
    useColorsByCanId = false;
    useHexAndDecMode = false;
    timeStyle = TS_MICROS;
    timeOffset = 0;
    needFilterRefresh = false;
    lastUpdateNumFrames = 0;
    timeFormat =  "MMM-dd HH:mm:ss.zzz";
    sortDirAsc = false;
    bytesPerLine = 8;
    nextCaptureOrder = 0;
    m_highlightEnabled = true;
    m_viewRowCount = 0;
}

// Called by endResetModel() just before views re-query the model, so every reset path
// automatically brings the announced row count back in sync with filteredFrames.
void CommFrameModel::resetInternalData()
{
    m_viewRowCount = filteredFrames.count();
}

// Tell the views about rows that were appended to filteredFrames since the last announcement.
// Using row insertion instead of a full model reset keeps per-row heights (expanded rows),
// selection and an in-progress mouse click intact while frames stream in.
void CommFrameModel::announcePendingRows()
{
    const int total = filteredFrames.count();
    if (total > m_viewRowCount)
    {
        beginInsertRows(QModelIndex(), m_viewRowCount, total - 1);
        m_viewRowCount = total;
        endInsertRows();
    }
    else if (total < m_viewRowCount)
    {
        // Rows vanished without notification; fall back to a full reset.
        beginResetModel();
        endResetModel();
    }
}

void CommFrameModel::setBytesPerLine(int bpl)
{
    bytesPerLine = bpl;
}

void CommFrameModel::setHexMode(bool mode)
{
    if (useHexMode != mode)
    {
        this->beginResetModel();
        useHexMode = mode;
        Utility::decimalMode = !useHexMode;
        this->endResetModel();
    }
}

void CommFrameModel::setUseColorsByCanId(bool mode)
{
    if (useColorsByCanId != mode)
    {
        this->beginResetModel();
        useColorsByCanId = mode;
        this->endResetModel();
    }
}

void CommFrameModel::setHexAndDecMode(bool mode)
{
    if (useHexAndDecMode != mode)
    {
        this->beginResetModel();
        useHexAndDecMode = mode;
        this->endResetModel();
    }
}

void CommFrameModel::setTimeStyle(TimeStyle newStyle)
{
    if (timeStyle != newStyle)
    {
        this->beginResetModel();
        timeStyle = newStyle;
        Utility::timeStyle = newStyle;
        this->endResetModel();
    }
}

void CommFrameModel::setInterpretMode(bool mode)
{
    //if the state of interpretFrames changes then we need to reset the model
    //so that QT will refresh the view properly
    if (interpretFrames != mode)
    {
        this->beginResetModel();
        interpretFrames = mode;
        this->endResetModel();
    }
}

bool CommFrameModel::getInterpretMode()
{
    return interpretFrames;
}

void CommFrameModel::setTimeFormat(QString format)
{
    Utility::timeFormat = format;
    timeFormat = format;
    beginResetModel(); //reset model to show new time format
    endResetModel();
}

void CommFrameModel::setIgnoreDBCColors(bool mode)
{
    if(ignoreDBCColors != mode)
    {
        beginResetModel(); //reset model to update the view
        ignoreDBCColors = mode;
        endResetModel();
    }
}

/*
 * Scan all frames for the smallest timestamp and offset all timestamps so that smallest one is at 0
*/
void CommFrameModel::normalizeTiming()
{
    mutex.lock();
    if (frames.count() == 0) 
    {
        mutex.unlock();
        return;
    }
    timeOffset = frames[0].timeStamp().microSeconds();
    qint64 prevStamp = 0;

    //find the absolute lowest timestamp in the whole time. Needed because maybe timestamp was reset in the middle.
    for (int j = 0; j < frames.count(); j++)
    {
        if (frames[j].timeStamp().microSeconds() < timeOffset) timeOffset = frames[j].timeStamp().microSeconds();
    }

    for (int i = 0; i < frames.count(); i++)
    {
        qint64 thisStamp = frames[i].timeStamp().microSeconds() - timeOffset;
        if (thisStamp <= prevStamp)
        {
            timeOffset -= prevStamp;
        }
        frames[i].setTimeStamp(CommFrame::TimeStamp(0, thisStamp));
    }

    this->beginResetModel();
    for (int i = 0; i < filteredFrames.count(); i++)
    {
        filteredFrames[i].setTimeStamp(CommFrame::TimeStamp(0, filteredFrames[i].timeStamp().microSeconds() - timeOffset));
    }
    this->endResetModel();

    mutex.unlock();
}

void CommFrameModel::setOverwriteMode(bool mode)
{
    overwriteDups = mode;
    recalcOverwrite();
}

void CommFrameModel::setClearMode(bool mode)
{
    filtersPersistDuringClear = mode;
}

void CommFrameModel::setFilterState(unsigned int ID, bool state)
{
    if (!filters.contains(ID)) return;
    filters[ID] = state;
    sendRefresh();
}

void CommFrameModel::setFilterStatesBatch(const QList<QPair<int,bool>> &updates)
{
    bool anyChanged = false;
    for (const auto &pair : updates)
    {
        if (filters.contains(pair.first))
        {
            filters[pair.first] = pair.second;
            anyChanged = true;
        }
    }
    if (anyChanged) sendRefresh();
}

void CommFrameModel::setBusFilterState(unsigned int BusID, bool state)
{
    if (!busFilters.contains(BusID)) return;
    busFilters[BusID] = state;
    sendRefresh();
}

void CommFrameModel::setAllFilters(bool state)
{
    QMap<int, bool>::iterator it;
    for (it = filters.begin(); it != filters.end(); ++it)
    {
        it.value() = state;
    }
    sendRefresh();
}

void CommFrameModel::toggleHighlight(int id)
{
    if (m_highlightedIds.contains(id))
        m_highlightedIds.remove(id);
    else
        m_highlightedIds.insert(id);

    // One bulk dataChanged over the whole visible range — much faster than per-row signals.
    if (!filteredFrames.isEmpty())
        emit dataChanged(index(0, 0),
                         index(filteredFrames.count() - 1, columnCount(QModelIndex()) - 1),
                         {Qt::BackgroundRole});
    emit highlightChanged();
}

void CommFrameModel::clearAllHighlights()
{
    m_highlightedIds.clear();
    beginResetModel();
    endResetModel();
    emit highlightChanged();
}

bool CommFrameModel::isHighlighted(int id) const
{
    return m_highlightEnabled && m_highlightedIds.contains(id);
}

const QSet<int>& CommFrameModel::getHighlightedIds() const
{
    return m_highlightedIds;
}

int CommFrameModel::getFrameCountForId(int id) const
{
    return m_idCounts.value(id, 0);
}

void CommFrameModel::setSearchFilter(const QString &text)
{
    // strip leading "0x" or "0X" to keep comparison clean
    QString stripped = text;
    if (stripped.startsWith("0x", Qt::CaseInsensitive))
        stripped = stripped.mid(2);
    m_searchFilter = stripped;
    sendRefresh();
}

void CommFrameModel::setHighlightEnabled(bool enabled)
{
    m_highlightEnabled = enabled;
    if (!enabled) {
        m_highlightedIds.clear();
        emit highlightChanged();
    }
    beginResetModel();
    endResetModel();
}

/*
 * There is probably a more correct way to have done this but below are several functions that collectively implement
 * quicksort on the columns and interpret the columns numerically. But, correct or not, this implementation is quite fast
 * and sorts the columns properly.
*/
uint64_t CommFrameModel::getCommFrameVal(QVector<CommFrame> *frames, int row, Column col)
{
    uint64_t temp = 0;
    if (row >= frames->count()) return 0;
    CommFrame frame = frames->at(row);
    switch (col)
    {
    case Column::TimeStamp:
        if (overwriteDups) return frame.getTimeDelta();
        return frame.timeStamp().microSeconds();
    case Column::FrameId:
        return frame.frameId();
    case Column::Type:
        if (frame.hasExtendedFrameFormat())  temp |= 1;
        temp = temp | ((int)frame.frameType() * 2);
        return 0;
    case Column::FrameCount:
        if (overwriteDups) return frame.getFrameCount();
        return 0;
    case Column::Direction:
        if (frame.isReceived()) return 1;
        return 0;
    case Column::Bus:
        return static_cast<uint64_t>(frame.getBus());
    case Column::Length:
        return static_cast<uint64_t>(frame.payload().length());
    case Column::ASCII: //sort both the same for now
    case Column::Data:
        for (int i = 0; i < std::min(static_cast<int>(frame.payload().length()), 8); i++)
            temp += (static_cast<uint64_t>(frame.payload()[i]) << (56 - (8 * i)));
        //qDebug() << temp;
        return temp;
    case Column::Slot:
        return frame.isFlexRay() ? frame.frameId() : 0;
    case Column::Cycle:
        return frame.isFlexRay() ? frame.flexRayCycle() : 0;
    case Column::NUM_COLUMN:
        return 0;
    }
    return 0;
}

void CommFrameModel::qSortCommFrameAsc(QVector<CommFrame> *frames, Column column, int lowerBound, int upperBound)
{
    int p, i, j;
    qDebug() << "Lower " << lowerBound << " Upper" << upperBound;
    if (lowerBound < upperBound)
    {
        uint64_t piv = getCommFrameVal(frames, lowerBound + (upperBound - lowerBound) / 2, column);
        i = lowerBound - 1;
        j = upperBound + 1;
        for (;;){
            do {
                i++;
            } while ((i < upperBound) && getCommFrameVal(frames, i, column) < piv);

            do
            {
                j--;
            } while ((j > lowerBound) && getCommFrameVal(frames, j, column) > piv);
            if (i < j) {
                CommFrame temp = frames->at(i);
                frames->replace(i, frames->at(j));
                frames->replace(j, temp);
            }
            else {p = j; break;}
        }

        qSortCommFrameAsc(frames, column, lowerBound, p);
        qSortCommFrameAsc(frames, column, p+1, upperBound);
    }
}

void CommFrameModel::qSortCommFrameDesc(QVector<CommFrame> *frames, Column column, int lowerBound, int upperBound)
{
    int p, i, j;
    qDebug() << "Lower " << lowerBound << " Upper" << upperBound;
    if (lowerBound < upperBound)
    {
        uint64_t piv = getCommFrameVal(frames, lowerBound + (upperBound - lowerBound) / 2, column);
        i = lowerBound - 1;
        j = upperBound + 1;
        for (;;){
            do {
                i++;
            } while ((i < upperBound) && getCommFrameVal(frames, i, column) > piv);

            do
            {
                j--;
            } while ((j > lowerBound) && getCommFrameVal(frames, j, column) < piv);
            if (i < j) {
                CommFrame temp = frames->at(i);
                frames->replace(i, frames->at(j));
                frames->replace(j, temp);
            }
            else {p = j; break;}
        }

        qSortCommFrameDesc(frames, column, lowerBound, p);
        qSortCommFrameDesc(frames, column, p+1, upperBound);
    }
}

void CommFrameModel::sortByColumn(int column)
{
    sortDirAsc = !sortDirAsc;
    if (Column(column) == Column::TimeStamp && !overwriteDups)
    {
        //Equal timestamps must keep capture order instead of inheriting the previous sort. The custom
        //quicksort below is not stable, so sort on (timestamp, captureOrder) here. (adapted from upstream #1164)
        const bool asc = sortDirAsc;
        std::sort(filteredFrames.begin(), filteredFrames.end(), [asc](const CommFrame &a, const CommFrame &b) {
            const uint64_t at = static_cast<uint64_t>(a.timeStamp().microSeconds());
            const uint64_t bt = static_cast<uint64_t>(b.timeStamp().microSeconds());
            if (at == bt) return a.getCaptureOrder() < b.getCaptureOrder();
            return asc ? at < bt : at > bt;
        });
    }
    else if (sortDirAsc) qSortCommFrameAsc(&filteredFrames, Column(column), 0, filteredFrames.count()-1);
    else qSortCommFrameDesc(&filteredFrames, Column(column), 0, filteredFrames.count()-1);

    mutex.lock();
    beginResetModel();
    endResetModel();
    mutex.unlock();
}

//End of custom sorting code

void CommFrameModel::recalcOverwrite()
{
    if (!overwriteDups) return; //no need to do a thing if mode is disabled

    qDebug() << "recalcOverwrite called in model";

    mutex.lock();
    beginResetModel();

    //Look at the current list of frames and turn it into just a list of unique IDs
    QHash<uint64_t, CommFrame> overWriteFrames;
    uint64_t idAugmented; //id in lower 29 bits, bus number shifted up 29 bits
    foreach(CommFrame frame, frames)
    {
        //CAN, CAN FD and FlexRay frames (FlexRay null frames too: a slot that only sends null frames still exists)
        if (!frame.isDataFrame() && !frame.isFlexRay()) continue;

        idAugmented = frame.frameId();
        idAugmented = idAugmented + (frame.getBus() << 29ull);
        if (passesFrameFilters(frame))
        {
            if (!overWriteFrames.contains(idAugmented))
            {
                frame.setTimeDelta(0);
                frame.setFrameCount(1);
                overWriteFrames.insert(idAugmented, frame);
            }
            else
            {
                frame.setTimeDelta(frame.timeStamp().microSeconds() - overWriteFrames[idAugmented].timeStamp().microSeconds());
                frame.setFrameCount(overWriteFrames[idAugmented].getFrameCount() + 1);
                overWriteFrames[idAugmented] = frame;
            }
        }
    }
    //Then replace the old list of frames with just the unique list

    filteredFrames.clear();
    filteredFrames.append(overWriteFrames.values());
    filteredFrames.reserve(preallocSize);

    if (changingOnly)
    {
        QVector<CommFrame> changingFiltered;
        QHash<quint64, QByteArray> newSeen;
        for (const CommFrame &f : filteredFrames)
        {
            quint64 ckey = changingKey(f);
            if (!lastSeenData.contains(ckey) || lastSeenData[ckey] != f.payload())
                changingFiltered.append(f);
            newSeen[ckey] = f.payload();
        }
        filteredFrames = changingFiltered;
        lastSeenData = newSeen;
    }

    /*for (int i = 0; i < frames.count(); i++)
    {
        if (filters[frames[i].frameId()] && busFilters[frames[i].bus])
        {
            filteredFrames.append(frames[i]);
        }
    }*/

    endResetModel();
    mutex.unlock();
}

QVariant CommFrameModel::data(const QModelIndex &index, int role) const
{
    QString tempString;
    CommFrame thisFrame;
    QVariant ts;

    if (!index.isValid())
        return QVariant();

    if (index.row() >= (filteredFrames.count()))
        return QVariant();

    thisFrame = filteredFrames.at(index.row());

    // Custom roles for CanDataItemDelegate (changed-byte highlighting in overwrite mode).
    if (role == ChangedBytesRole) return (qulonglong) thisFrame.getChangedPayloadBytes();
    if (role == PayloadRole)      return thisFrame.payload();

    const unsigned char *data = reinterpret_cast<const unsigned char *>(thisFrame.payload().constData());
    int dataLen = thisFrame.payload().length();

    if (role == Qt::BackgroundRole)
    {
        if (m_highlightEnabled && m_highlightedIds.contains((int)thisFrame.frameId()))
        {
            return QBrush(QApplication::palette().color(QPalette::Highlight));
        }

        if (dbcHandler != nullptr && interpretFrames && !ignoreDBCColors)
        {
            DBC_MESSAGE *msg = dbcHandler->findMessage(thisFrame);
            //An invalid color means the message follows the theme, so fall through to the normal row colors
            if (msg != nullptr && msg->bgColor.isValid())
            {
                return QBrush(msg->bgColor);
            }
        }

        if (useColorsByCanId)
        {
            QString frameStr = Utility::formatCANID(thisFrame.frameId(), thisFrame.hasExtendedFrameFormat());
            // Color rows by the value in the "category" column
            return QBrush(Utility::colorForString(frameStr));
        }

        return (index.row() % 2) ?
            QApplication::palette().color(QPalette::Base) :
            QApplication::palette().color(QPalette::AlternateBase);
    }

    if (role == Qt::ForegroundRole)
    {
        const QPalette pal = QApplication::palette();

        if (m_highlightEnabled && m_highlightedIds.contains((int)thisFrame.frameId()))
        {
            return QBrush(pal.color(QPalette::HighlightedText));
        }

        if (dbcHandler != nullptr && interpretFrames && !ignoreDBCColors)
        {
            DBC_MESSAGE *msg = dbcHandler->findMessage(thisFrame);
            if (msg != nullptr)
            {
                QColor bg, fg;
                msg->resolveDisplayColors(pal, bg, fg);
                return QBrush(fg);
            }
        }

        return QBrush(pal.color(QPalette::Text));
    }

    if (role == Qt::TextAlignmentRole)
    {
        switch(Column(index.column()))
        {
        case Column::TimeStamp:
            return Qt::AlignRight;
        case Column::FrameId:
        case Column::Direction:
        case Column::Type:
        case Column::Bus:
        case Column::FrameCount:
        case Column::Length:
        case Column::Slot:
        case Column::Cycle:
            return Qt::AlignHCenter;
        default:
            return Qt::AlignLeft;
        }
    }

    if (role == Qt::DisplayRole) {
        switch (Column(index.column()))
        {
        case Column::TimeStamp:
            //Reformatting the output a bit with custom code
            if (overwriteDups)
            {
                if (timeStyle == TS_SECONDS) return QString::number(thisFrame.getTimeDelta() / 1000000.0, 'f', 5);
                return QString::number(thisFrame.getTimeDelta());
            }
            else ts = Utility::formatTimestamp(thisFrame.timeStamp().microSeconds());
            if (ts.typeId() == QMetaType::Double) return QString::number(ts.toDouble(), 'f', 5); //never scientific notation, 5 decimal places
            if (ts.typeId() == QMetaType::LongLong) return QString::number(ts.toLongLong()); //never scientific notion, all digits shown
            if (ts.typeId() == QMetaType::QDateTime) return ts.toDateTime().toString(timeFormat); //custom set format for dates and times
            return Utility::formatTimestamp(thisFrame.timeStamp().microSeconds());
        case Column::FrameId:
            return Utility::formatCANID(thisFrame.frameId(), thisFrame.hasExtendedFrameFormat());
        case Column::Type:
            switch (thisFrame.frameType())
            {
            case CommFrame::FrameType::CANDataFrame:
                tempString = "C";
                break;
            case CommFrame::FrameType::CANFDDataFrame:
                tempString = "D";
                if (thisFrame.hasBitrateSwitch()) tempString.append("B");       //bit rate switch (fast data phase)
                if (thisFrame.hasErrorStateIndicator()) tempString.append("E"); //sender was error passive
                break;
            case CommFrame::FrameType::FLEXRAYDataFrame:
                tempString = "F";
                if (thisFrame.isFlexRayNullFrame()) tempString.append("N");  //null frame: no valid data
                if (thisFrame.hasFlexRayCrcError()) tempString.append("!");  //the device found a CRC error
                break;
            case CommFrame::FrameType::LINDataFrame:
                tempString = "L";
                break;
            case CommFrame::FrameType::ErrorFrame:
                tempString = "E";
                break;
            case CommFrame::FrameType::RemoteRequestFrame:
                tempString = "R";
                break;
            case CommFrame::FrameType::InvalidFrame:
                tempString = "I";
                break;
            }
            if (thisFrame.hasExtendedFrameFormat()) tempString.append('X');
            return tempString;
        case Column::FrameCount:
            return QString::number(thisFrame.getFrameCount());
        case Column::Direction:
            if (thisFrame.isReceived()) return QString(tr("Rx"));
            return QString(tr("Tx"));
        case Column::Bus:
            return QString::number(thisFrame.getBus());
        case Column::Length:
            return QString::number(dataLen);
        case Column::ASCII:
            if (thisFrame.frameId() >= 0x7FFFFFF0ull)
            {
                tempString.append("MARK ");
                tempString.append(QString::number(thisFrame.frameId() & 0x7));
                return tempString;
            }
            if (thisFrame.isDataFrame()) { //CAN, CAN FD and FlexRay data frames
                if (dataLen < 0) dataLen = 0;
                //if (dLen > 8) dLen = 8;
                for (int i = 0; i < dataLen; i++)
                {
                    char byt = thisFrame.payload()[i];
                    //0x20 through 0x7E are printable characters. Outside of that range they aren't. So use dots instead
                    if (byt < 0x20) byt = 0x2E; //dot character
                    if (byt > 0x7E) byt = 0x2E;
                    tempString.append(QString::fromUtf8(&byt, 1));
                    if (!((i+1) % bytesPerLine) && (i != (dataLen - 1))) tempString.append("\n");
                }
            }
            if (thisFrame.frameType() == CommFrame::ErrorFrame)
            {
                 tempString = "ERROR";
            }
            return tempString;
        case Column::Data:
            if (dataLen < 0) dataLen = 0;
            //if (useHexMode) tempString.append("0x ");
            if (thisFrame.frameType() == CommFrame::RemoteRequestFrame) {
                return tempString;
            }
            for (int i = 0; i < dataLen; i++)
            {
                if (useHexMode) tempString.append( QString::number(data[i], 16).toUpper().rightJustified(2, '0'));
                else tempString.append(QString::number(data[i], 10));
                if (!((i+1) % bytesPerLine) && (i != (dataLen - 1))) tempString.append("\n");
                else tempString.append(" ");
            }
            if (thisFrame.frameType() == thisFrame.ErrorFrame)
            {
                if (thisFrame.error() & thisFrame.TransmissionTimeoutError) tempString.append("\nTX Timeout");
                if (thisFrame.error() & thisFrame.LostArbitrationError) tempString.append("\nLost Arbitration");
                if (thisFrame.error() & thisFrame.ControllerError) tempString.append("\nController Error");
                if (thisFrame.error() & thisFrame.ProtocolViolationError) tempString.append("\nProtocol Violation");
                if (thisFrame.error() & thisFrame.TransceiverError) tempString.append("\nTransceiver Error");
                if (thisFrame.error() & thisFrame.MissingAcknowledgmentError) tempString.append("\nMissing ACK");
                if (thisFrame.error() & thisFrame.BusOffError) tempString.append("\nBus OFF");
                if (thisFrame.error() & thisFrame.BusError) tempString.append("\nBus ERR");
                if (thisFrame.error() & thisFrame.ControllerRestartError) tempString.append("\nController restart err");
                if (thisFrame.error() & thisFrame.UnknownError) tempString.append("\nUnknown error type");
            }
            //TODO: technically the actual returned bytes for an error frame encode some more info. Not interpreting it yet.

            //now, if we're supposed to interpret the data and the DBC handler is loaded then use it
            if ( (dbcHandler != nullptr) && interpretFrames && thisFrame.isDataFrame() )
            {
                DBC_MESSAGE *msg = dbcHandler->findMessage(thisFrame);
                if (msg != nullptr)
                {
                    tempString.append("   <" + msg->name + ">\n");
                    if (msg->comment.length() > 1) tempString.append(msg->comment + "\n");

                    QList<DBC_SIGNAL *> sigs = msg->sigHandler->getSignalsAsList();

                    for (int j = 0; j < msg->sigHandler->getCount(); j++)
                    {                        
                        QString sigString;
                        DBC_SIGNAL* sig = sigs[j];

                        if ( (sig->multiplexParent == nullptr) && sig->processAsText(thisFrame, sigString))
                        {
                            tempString.append(sigString);
                            tempString.append("\n");
                            if (sig->isMultiplexor)
                            {
                                qDebug() << "Multiplexor. Diving into the tree";
                                tempString.append(sig->processSignalTree(thisFrame));
                            }
                        }
                        else if (sig->isMultiplexed && overwriteDups) //wasn't in this exact frame but is in the message. Use cached value
                        {
                            bool isInteger = false;
                            if (sig->valType == UNSIGNED_INT || sig->valType == SIGNED_INT) isInteger = true;
                            tempString.append(sig->makePrettyOutput(sig->cachedValue.toDouble(), sig->cachedValue.toLongLong(), true, isInteger));
                            tempString.append("\n");
                        }
                    }
                }
            }
            return tempString;

        case Column::DataDec:
            if (!useHexAndDecMode)
                return tempString;

            if (dataLen < 0)
                dataLen = 0;

            if (thisFrame.frameType() == QCanBusFrame::RemoteRequestFrame)
                return tempString;

            for (int i = 0; i < dataLen; i++)
            {
                tempString.append(QString::number(data[i], 10));

                if (!((i+1) % bytesPerLine) && (i != (dataLen - 1)))
                    tempString.append("\n");
                else
                    tempString.append(" ");
            }
            return tempString;

        case Column::Slot:
            if (thisFrame.isFlexRay())
                return QString::number(thisFrame.frameId(), 16).toUpper().rightJustified(3, '0');
            return tempString;
        case Column::Cycle:
            if (thisFrame.isFlexRay())
                return QString::number(thisFrame.flexRayCycle());
            return tempString;
            default:
            return tempString;
        }
    }

    return QVariant();
}

QVariant CommFrameModel::headerData(int section, Qt::Orientation orientation,
                                     int role) const
{
    if (role != Qt::DisplayRole)
        return QVariant();

    if (orientation == Qt::Horizontal)
    {
        switch (Column(section))
        {
        case Column::TimeStamp:
            if (overwriteDups) return QString(tr("Time Delta"));
            return QString(tr("Timestamp"));
        case Column::FrameId:
            return QString(tr("ID"));
        case Column::Type:
            return QString(tr("Type"));
        case Column::FrameCount:
            return QString(tr("Cnt"));
        case Column::Direction:
            return QString(tr("Dir"));
        case Column::Bus:
            return QString(tr("Bus"));
        case Column::Length:
            return QString(tr("Len"));
        case Column::ASCII:
            return QString(tr("ASCII"));
        case Column::Data:
            return QString(tr("Data"));
        case Column::DataDec:
            if(useHexAndDecMode)
                return QString(tr("DataDec"));
            else
                return QString("");
        case Column::Slot:
            return QString(tr("Slot"));
        case Column::Cycle:
            return QString(tr("Cycle"));
        default:
            return QString("");
        }
    }

    else
        return QString::number(section + 1);

    return QVariant();
}

bool CommFrameModel::any_filters_are_configured(void)
{
    for (auto const &val : std::as_const(filters))
    {
        if (val == true)
            continue;
        else
            return true;
    }
    return false;
}

bool CommFrameModel::any_busfilters_are_configured(void)
{
    for (auto const &val : std::as_const(busFilters))
    {
        if (val == true)
            continue;
        else
            return true;
    }
    return false;
}

bool CommFrameModel::any_dirfilters_are_configured(void)
{
    for (auto const &val : std::as_const(dirFilters))
        if (val == false) return true;
    return false;
}

bool CommFrameModel::any_lengthfilters_are_configured(void)
{
    for (auto const &val : std::as_const(lengthFilters))
        if (val == false) return true;
    return false;
}

// Returns true if the frame passes ALL active filters (ID, bus, type, dir, length, search).
// Uses value(key, true) for type/dir/length so unknown entries default to visible.
bool CommFrameModel::passesFrameFilters(const CommFrame &frame)
{
    if (!filters.value((int)frame.frameId(), false)) return false;
    if (!busFilters.value((int)frame.getBus(), false)) return false;
    int dir = frame.isReceived() ? 1 : 0;
    if (!dirFilters.value(dir, true)) return false;
    if (!lengthFilters.value(frame.payload().length(), true)) return false;
    if (!m_searchFilter.isEmpty())
    {
        // Match the search text against the frame ID (hex) OR the payload bytes (hex).
        // The ID-only search already existed; the payload match is from upstream #1113.
        const bool idMatch   = QString::number(frame.frameId(), 16).contains(m_searchFilter, Qt::CaseInsensitive);
        const bool dataMatch = QString(frame.payload().toHex(' ')).contains(m_searchFilter, Qt::CaseInsensitive);
        if (!idMatch && !dataMatch) return false;
    }
    return true;
}

quint64 CommFrameModel::changingKey(const CommFrame &frame) const
{
    quint64 key  = (quint64)(frame.frameId()         & 0x1FFFFFFF);        // bits  0-28: frame ID
    key         |= (quint64)((int)frame.frameType()  & 0x07)        << 29; // bits 29-31: frame type
    key         |= (quint64)(frame.isReceived() ? 1 : 0)           << 32; // bit  32:    direction
    key         |= (quint64)(frame.getBus()          & 0xFF)        << 33; // bits 33-40: bus
    key         |= (quint64)(frame.payload().length() & 0xFF)       << 41; // bits 41-48: length
    return key;
}

void CommFrameModel::setDirFilterState(int dir, bool state)
{
    if (!dirFilters.contains(dir)) return;
    dirFilters[dir] = state;
    sendRefresh();
}

void CommFrameModel::setLengthFilterState(int length, bool state)
{
    if (!lengthFilters.contains(length)) return;
    lengthFilters[length] = state;
    sendRefresh();
}

void CommFrameModel::setChangingOnly(bool state)
{
    changingOnly = state;
    lastSeenData.clear();
    sendRefresh();
}

const QMap<int, bool> *CommFrameModel::getDirFiltersReference() const
{
    return &dirFilters;
}

const QMap<int, bool> *CommFrameModel::getLengthFiltersReference() const
{
    return &lengthFilters;
}

bool CommFrameModel::getHexMode() const { return useHexMode; }
bool CommFrameModel::getOverwriteMode() const { return overwriteDups; }
int  CommFrameModel::getBytesPerLine() const { return bytesPerLine; }


void CommFrameModel::addFrame(const CommFrame& frame, bool autoRefresh = false)
{
    /*TODO: remove mutex */
    mutex.lock();
    CommFrame tempFrame;
    tempFrame = frame;
    tempFrame.setCaptureOrder(nextCaptureOrder++); //stable tie-breaker so equal-timestamp rows keep capture order

    tempFrame.setTimeStamp(CommFrame::TimeStamp(0, tempFrame.timeStamp().microSeconds() - timeOffset));

    lastUpdateNumFrames++;

    //if this ID isn't found in the filters list then add it and show it enabled by default
    if (!filters.contains(tempFrame.frameId()))
    {
        filters.insert(tempFrame.frameId(), true);
        needFilterRefresh = true;
    }

    //if this BusID isn't found in the busFilters list then add it and show it by default
    if (!busFilters.contains(tempFrame.getBus()))
    {
        // if there are any busFilters already configured, leave the new filter disabled
        if (any_busfilters_are_configured())
            busFilters.insert(tempFrame.getBus(), false);
        else
            busFilters.insert(tempFrame.getBus(), true);
        needFilterRefresh = true;
    }

    // Register direction in dirFilters
    {
        int dir = tempFrame.isReceived() ? 1 : 0;
        if (!dirFilters.contains(dir))
        {
            dirFilters.insert(dir, any_dirfilters_are_configured() ? false : true);
            needFilterRefresh = true;
        }
    }

    // Register payload length in lengthFilters
    {
        int len = tempFrame.payload().length();
        if (!lengthFilters.contains(len))
        {
            lengthFilters.insert(len, any_lengthfilters_are_configured() ? false : true);
            needFilterRefresh = true;
        }
    }

    if (!overwriteDups)
    {
        try
        {
            frames.append(tempFrame);
            m_idCounts[(int)tempFrame.frameId()]++;

            if (passesFrameFilters(tempFrame))
            {
                bool show = true;
                if (changingOnly)
                {
                    quint64 ckey = changingKey(tempFrame);
                    if (lastSeenData.contains(ckey) && lastSeenData[ckey] == tempFrame.payload())
                        show = false;
                    else
                        lastSeenData[ckey] = tempFrame.payload();
                }
                if (show)
                {
                    tempFrame.setFrameCount(1);
                    filteredFrames.append(tempFrame);
                    if (autoRefresh) announcePendingRows();
                }
            }
        }
        catch (const std::exception& ex)
        {
            qDebug() << "addFrame failed to append. App is probably going to crash. frames.length(): " << frames.length() << " Exception: " << ex.what();
        }
    }
    else //yes, overwrite dups
    {
        bool found = false;
        bool dataChanged = true;
//        for (int i = 0; i < frames.count(); i++)
//        {
//            if ( (frames[i].frameId() == tempFrame.frameId()) && (frames[i].bus == tempFrame.bus) )
//            {
//                tempFrame.frameCount = frames[i].frameCount + 1;
//                tempFrame.timedelta = tempFrame.timeStamp().microSeconds() - frames[i].timeStamp().microSeconds();
//                frames.replace(i, tempFrame);
//                found = true;
//                break;
//            }
//        }
        for (int i = 0; i < filteredFrames.count(); i++)
        {
            if ( (filteredFrames[i].frameId() == tempFrame.frameId()) && (filteredFrames[i].getBus() == tempFrame.getBus()) )
            {
                tempFrame.setFrameCount(filteredFrames[i].getFrameCount() + 1);
                tempFrame.setTimeDelta(tempFrame.timeStamp().microSeconds() - filteredFrames[i].timeStamp().microSeconds());
                if (changingOnly)
                {
                    quint64 ckey = changingKey(tempFrame);
                    if (lastSeenData.contains(ckey) && lastSeenData[ckey] == tempFrame.payload())
                        dataChanged = false;
                    else
                        lastSeenData[ckey] = tempFrame.payload();
                }
                if (dataChanged)
                {
                    // Overwrite mode: record which payload bytes changed vs the frame being replaced,
                    // so CanDataItemDelegate can highlight them.
                    quint64 changedMask = 0;
                    const QByteArray oldPl = filteredFrames[i].payload();
                    const QByteArray newPl = tempFrame.payload();
                    const int cmpLen = qMin(newPl.size(), oldPl.size());
                    for (int b = 0; b < cmpLen && b < 64; b++)
                        if (newPl.at(b) != oldPl.at(b)) changedMask |= (1ull << b);
                    for (int b = oldPl.size(); b < newPl.size() && b < 64; b++)
                        changedMask |= (1ull << b); // bytes that newly appeared count as changed
                    tempFrame.setChangedPayloadBytes(changedMask);
                    filteredFrames.replace(i, tempFrame);
                }
                found = true;
                break;
            }
        }
        frames.append(tempFrame);
        m_idCounts[(int)tempFrame.frameId()]++;
        if (!found)
        {
            //frames.append(tempFrame);
            if (passesFrameFilters(tempFrame))
            {
                if (changingOnly)
                    lastSeenData[changingKey(tempFrame)] = tempFrame.payload();
                tempFrame.setFrameCount(1);
                tempFrame.setTimeDelta(0);
                filteredFrames.append(tempFrame);
                if (autoRefresh) announcePendingRows();
            }
        }
        else if (dataChanged)
        {
            for (int j = 0; j < filteredFrames.count(); j++)
            {
                if ( (filteredFrames[j].frameId() == tempFrame.frameId()) && (filteredFrames[j].getBus() == tempFrame.getBus()) )
                {
                    filteredFrames.replace(j, tempFrame);
                    if (autoRefresh && j < m_viewRowCount)
                        emit QAbstractItemModel::dataChanged(index(j, 0), index(j, columnCount(QModelIndex()) - 1));
                }
            }
        }
    }

    mutex.unlock();
}


void CommFrameModel::addFrames(const CANConnection*, const QVector<CommFrame>& pFrames)
{
    if (pFrames.isEmpty()) return;

    // Trim against the configured logical limit (preallocSize), never
    // QVector::capacity(). capacity() doubles after an append, so the old
    // "length > capacity * 0.99" test kept chasing a moving target and let the
    // process grow without bound under sustained traffic.
    mutex.lock();
    trimToFrameLimit(pFrames.size());
    mutex.unlock();

    // A producer can hand us a single batch larger than the model is allowed to
    // retain. Keep only the newest portion so we never build a transient
    // oversized model that we'd immediately trim again.
    const int first = qMax(0, static_cast<int>(pFrames.size()) - static_cast<int>(preallocSize));
    for (int i = first; i < pFrames.size(); ++i)
    {
        addFrame(pFrames.at(i));
    }
    //In overwrite mode rows are updated in place; sendBulkRefresh() repaints them at the next GUI tick.
}

//Roll the capture buffer over once it reaches the configured limit (preallocSize).
//Called with 'mutex' already held. The whole model is reset-driven: the live
//bulk path (addFrames -> addFrame with autoRefresh == false) appends silently and
//the attached QSortFilterProxyModel is only reconciled by the periodic full reset
//in sendBulkRefresh(). There is no incremental beginRemoveRows() anywhere in this
//model, and emitting one here would reference proxy rows that haven't been synced
//since the last reset (the proxy's row count lags filteredFrames.count() between
//ticks), desyncing it and risking an out-of-bounds access during paint. So the
//shrink is wrapped in beginResetModel()/endResetModel(), matching how the rest of
//the model (and sendBulkRefresh) already signal the view.
void CommFrameModel::trimToFrameLimit(int incomingCount)
{
    const int limit = static_cast<int>(preallocSize);
    const int frameCount = static_cast<int>(frames.size()); //bounded by preallocSize (<=5M), fits in int
    const int excess = frameCount + qMax(0, incomingCount) - limit;
    if (excess <= 0) return;

    //Remove a chunk rather than one frame at a time so we don't pay a QVector
    //memmove on every incoming frame. Clear at least one batch worth of room.
    const int removeCount = qMin(frameCount, qMax(excess, limit / 20));
    if (removeCount <= 0) return;

    beginResetModel();

    //Per-ID counts are derived from the capture buffer; decrement for the frames
    //leaving it (cheaper and safer than an O(n) rebuild, and a no-op when the
    //counts weren't being tracked in this mode).
    for (int i = 0; i < removeCount; ++i)
    {
        auto it = m_idCounts.find((int)frames.at(i).frameId());
        if (it != m_idCounts.end() && --it.value() <= 0)
            m_idCounts.erase(it);
    }

    frames.remove(0, removeCount);

    if (frames.isEmpty())
    {
        //Trimmed everything (tiny limit vs. a huge batch): nothing to show.
        filteredFrames.clear();
    }
    else if (!overwriteDups)
    {
        //filteredFrames is an ordered subsequence of frames and each entry carries
        //the same monotonic captureOrder stamp as its source frame. Drop exactly
        //the leading filtered rows whose source frame was just trimmed. This stays
        //correct when filters or "changing only" make filteredFrames a strict
        //subset - we never blindly remove 'removeCount' rows from it.
        const quint64 oldestRetained = frames.first().getCaptureOrder();
        int k = 0;
        while (k < filteredFrames.size() &&
               filteredFrames.at(k).getCaptureOrder() < oldestRetained)
            ++k;
        if (k > 0) filteredFrames.remove(0, k);
    }
    //In overwrite mode filteredFrames is an aggregated one-row-per-ID view, not a
    //prefix of frames, so trimming the capture log leaves those rows in place; the
    //filtered view stays bounded by the number of distinct IDs. The user can force
    //a full recomputation via recalcOverwrite() if desired.

    endResetModel();
}

void CommFrameModel::sendRefresh()
{
    qDebug() << "Sending mass refresh";    

    if(overwriteDups)
    {
        recalcOverwrite();
    }
    else
    {
        QVector<CommFrame> tempContainer;
        int count = frames.count();
        for (int i = 0; i < count; i++)
        {
            if (passesFrameFilters(frames[i]))
            {
                tempContainer.append(frames[i]);
            }
        }

        if (changingOnly)
        {
            QVector<CommFrame> changingFiltered;
            QHash<quint64, QByteArray> newSeen;
            for (const CommFrame &f : tempContainer)
            {
                quint64 ckey = changingKey(f);
                if (!newSeen.contains(ckey) || newSeen[ckey] != f.payload())
                {
                    newSeen[ckey] = f.payload();
                    changingFiltered.append(f);
                }
            }
            tempContainer = changingFiltered;
            lastSeenData = newSeen;
        }

        // Rebuild per-ID count cache from all frames (not just filtered)
        m_idCounts.clear();
        int total = frames.count();
        for (int i = 0; i < total; ++i)
            m_idCounts[(int)frames[i].frameId()]++;

        mutex.lock();
        beginResetModel();
        filteredFrames.clear();
        filteredFrames.append(tempContainer);
        filteredFrames.reserve(preallocSize);
        lastUpdateNumFrames = 0;
        endResetModel();
        mutex.unlock();
    }
}

void CommFrameModel::sendRefresh(int pos)
{
    beginInsertRows(QModelIndex(), pos, pos);
    endInsertRows();
}

//issue a refresh for the last num entries in the model.
//used by the serial worker to do batch updates so it doesn't
//have to send thousands of messages per second
int CommFrameModel::sendBulkRefresh()
{
    //int num = filteredFrames.count() - lastUpdateNumFrames;
    if (lastUpdateNumFrames <= 0) return 0;

    if (lastUpdateNumFrames == 0 && !overwriteDups) return 0;
    //if (filteredFrames.count() == 0) return 0;

    //qDebug() << "Bulk refresh of " << lastUpdateNumFrames;

    //Announce newly appended rows instead of resetting the model. A reset wipes every custom
    //row height (expanded rows) and invalidates the view's pressed index, which silently eats
    //clicks that straddle the 250ms GUI tick.
    announcePendingRows();
    if (overwriteDups && m_viewRowCount > 0)
        emit dataChanged(index(0, 0), index(m_viewRowCount - 1, columnCount(QModelIndex()) - 1));

    int num = lastUpdateNumFrames;
    lastUpdateNumFrames = 0;

    return num;
}

void CommFrameModel::clearFrames()
{
    mutex.lock();
    this->beginResetModel();
    frames.clear();
    filteredFrames.clear();
    nextCaptureOrder = 0;
    m_idCounts.clear();
    if(filtersPersistDuringClear == false)
    {
        filters.clear();
        busFilters.clear();
        dirFilters.clear();
        lengthFilters.clear();
    }
    lastSeenData.clear();
    frames.reserve(preallocSize);
    filteredFrames.reserve(preallocSize);
    this->endResetModel();
    lastUpdateNumFrames = 0;
    mutex.unlock();

    emit updatedFiltersList();
}

/*
 * Since the getListReference function returns readonly
 * you can't insert frames with it. Instead this function
 * allows for a mass import of frames into the model
 */
void CommFrameModel::insertFrames(const QVector<CommFrame> &newFrames)
{
    //not resetting the model here because the serial worker automatically does a bulk refresh every 1/4 second
    //and that refresh will cause the view to update. If you do both it usually ends up thinking you have
    //double the number of frames.
    //beginResetModel();
    mutex.lock();
    // int insertedFiltered = 0;
    for (int i = 0; i < newFrames.count(); i++)
    {
        frames.append(newFrames[i]);
        m_idCounts[(int)newFrames[i].frameId()]++;
        if (!filters.contains(newFrames[i].frameId()))
        {
            filters.insert(newFrames[i].frameId(), true);
            needFilterRefresh = true;
        }
        if (filters[newFrames[i].frameId()])
        {
            busFilters.insert(newFrames[i].getBus(), true);
            needFilterRefresh = true;
        }
        {
            int dir = newFrames[i].isReceived() ? 1 : 0;
            if (!dirFilters.contains(dir)) { dirFilters.insert(dir, true); needFilterRefresh = true; }
            int len = newFrames[i].payload().length();
            if (!lengthFilters.contains(len)) { lengthFilters.insert(len, true); needFilterRefresh = true; }
        }
        if (passesFrameFilters(newFrames[i]))
        {
            // insertedFiltered++;
            filteredFrames.append(newFrames[i]);
        }
    }
    lastUpdateNumFrames = newFrames.count();
    mutex.unlock();
    //endResetModel();
    //beginInsertRows(QModelIndex(), filteredFrames.count() + 1, filteredFrames.count() + insertedFiltered);
    //endInsertRows();
    if (needFilterRefresh) emit updatedFiltersList();
}

int CommFrameModel::getIndexFromTimeID(unsigned int ID, double timestamp)
{
    int bestIndex = -1;
    int64_t intTimeStamp = static_cast<int64_t> (timestamp * 1000000l);
    for (int i = 0; i < frames.count(); i++)
    {
        if ((frames[i].frameId() == ID))
        {
            if (frames[i].timeStamp().microSeconds() <= intTimeStamp) bestIndex = i;
            else break; //drop out of loop as soon as we pass the proper timestamp
        }
    }
    return bestIndex;
}

void CommFrameModel::loadFilterFile(QString filename)
{
    QFile *inFile = new QFile(filename);
    QByteArray line;
    int ID;

    if (!inFile->open(QIODevice::ReadOnly | QIODevice::Text))
        return;

    filters.clear();
    busFilters.clear();
    dirFilters.clear();
    lengthFilters.clear();

    while (!inFile->atEnd()) {
        line = inFile->readLine().simplified();
        if (line.length() > 2)
        {
            QList<QByteArray> tokens = line.split(',');
            QByteArray prefix = tokens[0].toUpper();
            if (prefix == "BUS" && tokens.size() >= 3) {
                busFilters.insert(tokens[1].toInt(), tokens[2].toUpper() == "T");
            } else if (prefix == "DIR" && tokens.size() >= 3) {
                dirFilters.insert(tokens[1].toInt(), tokens[2].toUpper() == "T");
            } else if (prefix == "LEN" && tokens.size() >= 3) {
                lengthFilters.insert(tokens[1].toInt(), tokens[2].toUpper() == "T");
            } else if (prefix == "CHANGINGONLY") {
                // handled via QSettings now; skip
            } else {
                ID = tokens[0].toInt(nullptr, 16);
                if (tokens[1].toUpper() == "T") filters.insert(ID, true);
                    else filters.insert(ID, false);
            }
        }
    }
    inFile->close();

    sendRefresh();

    emit updatedFiltersList();
}

void CommFrameModel::saveFilterFile(QString filename)
{
    QFile *outFile = new QFile(filename);

    if (!outFile->open(QIODevice::WriteOnly | QIODevice::Text))
        return;

    QMap<int, bool>::const_iterator it;
    for (it = filters.cbegin(); it != filters.cend(); ++it)
    {
        outFile->write(QString::number(it.key(), 16).toUtf8());
        outFile->putChar(',');
        if (it.value()) outFile->putChar('T');
            else outFile->putChar('F');
        outFile->write("\n");
    }
    for (it = busFilters.cbegin(); it != busFilters.cend(); ++it)
        outFile->write(QString("BUS,%1,%2\n").arg(it.key()).arg(it.value() ? "T" : "F").toUtf8());
    for (it = dirFilters.cbegin(); it != dirFilters.cend(); ++it)
        outFile->write(QString("DIR,%1,%2\n").arg(it.key()).arg(it.value() ? "T" : "F").toUtf8());
    for (it = lengthFilters.cbegin(); it != lengthFilters.cend(); ++it)
        outFile->write(QString("LEN,%1,%2\n").arg(it.key()).arg(it.value() ? "T" : "F").toUtf8());
    outFile->close();
}

bool CommFrameModel::getChangingOnly() const
{
    return changingOnly;
}

bool CommFrameModel::needsFilterRefresh()
{
    bool temp = needFilterRefresh;
    needFilterRefresh = false;
    return temp;
}

/*
 *This used to not be const correct but it is now. So, there's little harm in
 * allowing external code to peek at our frames. There's just no touching.
 * This ability to get a direct read-only reference speeds up a variety of
 * external code that needs to access frames directly and doesn't care about
 * this model's normal output mechanism.
 */
const QVector<CommFrame>* CommFrameModel::getListReference() const
{
    return &frames;
}

const QVector<CommFrame>* CommFrameModel::getFilteredListReference() const
{
    return &filteredFrames;
}

const QMap<int, bool>* CommFrameModel::getFiltersReference() const
{
    return &filters;
}

const QMap<int, bool>* CommFrameModel::getBusFiltersReference() const
{
    return &busFilters;
}
