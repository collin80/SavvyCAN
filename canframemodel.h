#ifndef COMMFRAMEMODEL_H
#define COMMFRAMEMODEL_H

#include <QAbstractTableModel>
#include <QList>
#include <QSet>
#include <QVector>
#include <QDebug>
#include <QMutex>
#include "can_structs.h"
#include "dbc/dbchandler.h"
#include "connections/canconnection.h"
#include "utility.h"

enum class Column {
    TimeStamp = 0, ///< The timestamp when the frame was transmitted or received
    FrameId   = 1, ///< The frames CAN identifier (Standard: 11 or Extended: 29 bit)
    Type      = 2, ///< Type of packet (CAN, RemoteReq, Err, CANFD, LIN, FlexRay) + X if extended (CAN/FD)
    FrameCount= 3, ///< Number of frames of this ID that have come in (only when in overwrite mode)
    Direction = 4, ///< Whether the frame was transmitted or received
    Bus       = 5, ///< The bus where the frame was transmitted or received
    Length    = 6, ///< The frames payload data length
    Slot      = 7, ///< FlexRay slot ID (blank for non-FlexRay frames)
    Cycle     = 8, ///< FlexRay communication cycle 0-63 (blank for non-FlexRay frames)
    ASCII     = 9, ///< The payload interpreted as ASCII characters
    Data      = 10,///< The frames payload data
    DataDec   = 11,///< The payload interpreted as decimal bytes (only in hex+dec mode; kept last: the view stretches the last column)
    NUM_COLUMN
};

class CommFrameModel: public QAbstractTableModel
{
    Q_OBJECT

public:
    CommFrameModel(QObject *parent = 0);
    virtual ~CommFrameModel();

    int rowCount(const QModelIndex &parent = QModelIndex()) const;
    QVariant data(const QModelIndex &index, int role) const;
    QVariant headerData(int section, Qt::Orientation orientation,
                        int role = Qt::DisplayRole) const;
    int columnCount(const QModelIndex &) const;
    int totalFrameCount();

    void sendRefresh();
    void sendRefresh(int);
    int  sendBulkRefresh();
    void clearFrames();
    void setInterpretMode(bool);
    bool getInterpretMode();
    void setOverwriteMode(bool);
    void setHexMode(bool);
    void setUseColorsByCanId(bool);
    void setHexAndDecMode(bool);
    void setClearMode(bool mode);
    void setTimeStyle(TimeStyle newStyle);
    void setIgnoreDBCColors(bool mode);
    void setFilterState(unsigned int ID, bool state);
    void setFilterStatesBatch(const QList<QPair<int,bool>> &updates);
    void setBusFilterState(unsigned int BusID, bool state);
    void setDirFilterState(int dir, bool state);
    void setLengthFilterState(int length, bool state);
    void setAllFilters(bool state);
    void setChangingOnly(bool state);
    bool getChangingOnly() const;
    void setTimeFormat(QString);
    void setBytesPerLine(int bpl);
    void loadFilterFile(QString filename);
    void saveFilterFile(QString filename);
    void toggleHighlight(int id);
    void clearAllHighlights();
    bool isHighlighted(int id) const;
    const QSet<int>& getHighlightedIds() const;
    int getFrameCountForId(int id) const;
    void setSearchFilter(const QString &text);
    void setHighlightEnabled(bool enabled);
    void normalizeTiming();
    void recalcOverwrite();
    bool needsFilterRefresh();
    void insertFrames(const QVector<CommFrame> &newFrames);
    void sortByColumn(int column);
    int getIndexFromTimeID(unsigned int ID, double timestamp);
    int64_t getTimeOffset() const { return timeOffset; } //taken off each new frame's timestamp as it's added
    const QVector<CommFrame> *getListReference() const; //thou shalt not modify these frames externally!
    const QVector<CommFrame> *getFilteredListReference() const; //Thus saith the Lord, NO.
    const QMap<int, bool> *getFiltersReference() const; //this neither
    const QMap<int, bool> *getBusFiltersReference() const; //this neither
    const QMap<int, bool> *getDirFiltersReference() const;
    const QMap<int, bool> *getLengthFiltersReference() const;
    bool passesFrameFilters(const CommFrame &frame);
    bool getHexMode() const;
    bool getOverwriteMode() const;
    int  getBytesPerLine() const;

    // Custom data() roles used by CanDataItemDelegate to highlight changed payload bytes in overwrite mode.
    static constexpr int ChangedBytesRole = Qt::UserRole + 42;
    static constexpr int PayloadRole      = Qt::UserRole + 43;

public slots:
    void addFrame(const CommFrame&, bool);
    void addFrames(const CANConnection*, const QVector<CommFrame>&);

signals:
    void updatedFiltersList();
    void highlightChanged();

private:
    void qSortCommFrameAsc(QVector<CommFrame>* frames, Column column, int lowerBound, int upperBound);
    void qSortCommFrameDesc(QVector<CommFrame>* frames, Column column, int lowerBound, int upperBound);
    uint64_t getCommFrameVal(QVector<CommFrame> *frames, int row, Column col);
    quint64 changingKey(const CommFrame &frame) const;
    bool any_filters_are_configured(void);
    bool any_busfilters_are_configured(void);
    bool any_dirfilters_are_configured(void);
    bool any_lengthfilters_are_configured(void);
    void trimToFrameLimit(int incomingCount = 0); //roll capture buffer over at preallocSize; call with 'mutex' held

    QVector<CommFrame> frames;
    QVector<CommFrame> filteredFrames;
    QMap<int, bool> filters;
    QMap<int, bool> busFilters;
    QMap<int, bool> dirFilters;
    QMap<int, bool> lengthFilters;
    DBCHandler *dbcHandler;
    QMutex mutex;
    bool interpretFrames; //should we use the dbcHandler?
    bool overwriteDups; //should we display all frames or only the newest for each ID?
    bool filtersPersistDuringClear;
    uint64_t nextCaptureOrder; //monotonic counter stamped onto each added frame (capture order tie-breaker)
    QString timeFormat;
    TimeStyle timeStyle;
    bool useHexMode;
    bool useColorsByCanId;
    bool useHexAndDecMode;
    bool changingOnly;
    QHash<quint64, QByteArray> lastSeenData;
    bool needFilterRefresh;
    bool ignoreDBCColors;
    int64_t timeOffset;
    int lastUpdateNumFrames;
    uint32_t preallocSize;
    bool sortDirAsc;
    int bytesPerLine;
    QSet<int> m_highlightedIds;
    QString m_searchFilter;
    bool m_highlightEnabled;
    QHash<int,int> m_idCounts;
    // Number of rows the attached views have been told about. Incoming frames are appended to
    // filteredFrames silently and only announced (via beginInsertRows) at the next GUI tick, so
    // rowCount() must report this rather than filteredFrames.count().
    int m_viewRowCount;
    void announcePendingRows();

protected slots:
    void resetInternalData() override;
};


#endif // CommFrameMODEL_H

