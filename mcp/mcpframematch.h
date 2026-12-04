#ifndef MCPFRAMEMATCH_H
#define MCPFRAMEMATCH_H

#include <QByteArray>
#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QString>

#include "can_structs.h"

/*
 * Which frames an agent is waiting for (wait_for_frame): bus, IDs with an optional mask, a data
 * pattern with wildcards, and "only once the data has changed". QtCore only, so it can be unit tested.
 */
class McpFrameMatch
{
public:
    //Reads the arguments "bus", "ids", "id_mask", "data" and "changed". Returns false with *error
    //set if one of them does not make sense.
    bool parse(const QJsonObject &args, QString *error);

    //Parses a data pattern such as "02 41 0C ?? ?? xx 4?": two hex digits per byte, ? or x for
    //any nibble, spaces optional. Bytes past the end of the pattern are not checked.
    static bool parseDataPattern(const QString &pattern, QByteArray *value, QByteArray *mask, QString *error);

    //Remember the last payload of each ID, for "changed". Call it with what each ID last carried
    //before the wait started.
    void setBaseline(const CommFrame &frame);

    //Whether the frame is one we wait for. Not const: "changed" compares against the payload
    //before, which it learns from frames that pass the other tests.
    bool matches(const CommFrame &frame);

    bool wantsChange() const { return mChanged; }
    QString describe() const; //"bus 0, ID 7E8, data 02 41 ..", for the reply

private:
    static quint64 key(const CommFrame &frame);
    bool matchesIgnoringChange(const CommFrame &frame) const;

    bool mHasBus = false;
    int mBus = 0;
    QList<quint32> mIds;
    quint32 mIdMask = 0x1FFFFFFF;
    QByteArray mDataValue;
    QByteArray mDataMask;
    QString mDataText;
    bool mChanged = false;
    QHash<quint64, QByteArray> mBaseline;
};

#endif // MCPFRAMEMATCH_H
