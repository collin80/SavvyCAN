#ifndef DBCHANDLER_H
#define DBCHANDLER_H

#include <QByteArray>
#include <QObject>
#include "dbc_classes.h"
#include "can_structs.h"

    typedef enum
    {
        EXACT,
        J1939,
        GMLAN
    } MatchingCriteria_t;

/*
 * TODO:
 * Finish coding up the decoupled design
 *
*/
//The text of a DBC file. DBC has no encoding of its own: most tools write UTF-8 or plain ASCII, but files from
//Chinese tools are GBK (a "degrees Celsius" unit is the two bytes A1 E6), and older Western ones Latin-1 (a degree
//sign is the one byte B0). Read as UTF-8 those bytes became two "unknown character" marks in every unit.
namespace DbcText
{
enum Encoding
{
    Utf8,  //valid UTF-8, plain ASCII included
    Gbk,   //not UTF-8, and every byte above ASCII is one of a pair of such bytes, as GB2312 text is
    Latin1 //not UTF-8, and not that: one byte is one character
};
Encoding detect(const QByteArray &file);
QString decode(const QByteArray &bytes, Encoding encoding);
//GBK without any codec: the symbols, full-width characters and Greek letters that units use; other characters
//(Chinese text in comments) come out as U+FFFD. What decode() falls back on.
QString decodeGbkSymbols(const QByteArray &bytes);
}

class DBCSignalHandler: public QObject
{
    Q_OBJECT
public:
    DBC_SIGNAL* findSignalByName(QString name);
    QList<DBC_SIGNAL*> getSignalsAsList();
    bool addSignal(DBC_SIGNAL *sig);
    bool removeSignal(QString name);
    void removeAllSignals();
    int getCount();

private:
    QMap<QString, DBC_SIGNAL *> sigs; //signals is a reserved word or I'd have used that
};

class DBCMessageHandler: public QObject
{
    Q_OBJECT
public:
    DBC_MESSAGE *findMsgByID(quint32 id);
    DBC_MESSAGE *findMsgByName(QString name);
    DBC_MESSAGE *findMsgByPartialName(QString name);
    QList<DBC_MESSAGE*> findMsgsByNode(DBC_NODE *node);
    QList<DBC_MESSAGE*> getMsgsAsList();
    bool addMessage(DBC_MESSAGE *msg);
    bool changeMessageID(DBC_MESSAGE *msg, quint32 oldID);
    bool removeMessage(uint32_t ID);
    bool removeMessage(QString name);
    void removeAllMessages();
    int getCount();
    MatchingCriteria_t getMatchingCriteria();
    void setMatchingCriteria(MatchingCriteria_t mc);
    void setFilterLabeling( bool labelFiltering );
    bool filterLabeling();

private:
    static void deleteMessage(DBC_MESSAGE *msg); //and its signal handler and signals
    QMap<quint32, DBC_MESSAGE*> messages;
    MatchingCriteria_t matchingCriteria;
    bool filterLabelingEnabled;
};

//technically there should be a node handler too but I'm sort of treating nodes as second class
//citizens since they aren't really all that important (to me anyway)
class DBCFile: public QObject
{
    Q_OBJECT
public:
    DBCFile();
    DBCFile(const DBCFile& cpy);
    ~DBCFile();
    DBCFile& operator=(const DBCFile& cpy);
    DBC_NODE *findNodeByName(QString name);
    DBC_NODE *findNodeByNameAndComment(QString fullname);
    DBC_NODE *findNodeByIdx(int idx);
    DBC_VAL_TABLE *findValueTableByName(QString name);
    DBC_ATTRIBUTE *findAttributeByName(QString name, DBC_ATTRIBUTE_TYPE type = ATTR_TYPE_ANY);
    DBC_ATTRIBUTE *findAttributeByIdx(int idx);
    void findAttributesByType(DBC_ATTRIBUTE_TYPE typ, QList<DBC_ATTRIBUTE> *list);
    bool saveFile(QString);
    bool loadFile(QString);
    QString getFullFilename();
    void setFullFilename(const QString &fullName); //only the name it goes by: nothing is saved
    QString getFilename();
    QString getFilenameNoExt();
    QString getPath();
    int getAssocBus();
    void setAssocBus(int bus);
    void setDirtyFlag();
    bool getDirtyFlag();
    void clearDirtyFlag();
    void sort();
    void ensureColorAttributes();
    static QColor colorFromAttrString(const QString &str);

    DBCMessageHandler *messageHandler;
    QList<DBC_NODE *> dbc_nodes;
    QList<DBC_VAL_TABLE> dbc_value_tables;
    QList<DBC_ATTRIBUTE> dbc_attributes;
private:
    void syncCanFDAttributes();

    QString fileName;
    QString filePath;
    int assocBuses; //-1 = all buses, 0 = first bus, 1 = second bus, etc.
    bool isDirty; //has the file been modified?

    bool parseAttribute(QString inpString, DBC_ATTRIBUTE &attr);
    QVariant processAttributeVal(QString input, DBC_ATTRIBUTE_VAL_TYPE typ);
    DBC_SIGNAL* parseSignalLine(QString line, DBC_MESSAGE *msg);
    bool parseSignalMultiplexValueLine(QString line);
    DBC_MESSAGE* parseMessageLine(QString line);
    bool parseValueTableLine(QString line);
    bool parseValueLine(QString line);
    bool parseSignalValueTypeLine(QString line);
    bool parseAttributeLine(QString line);
    bool parseDefaultAttrLine(QString line);
    void clearAndDelete(QList<DBC_NODE *>& list);
};

class DBCHandler: public QObject
{
    Q_OBJECT
public:
    DBCFile* loadDBCFile(QString filename);
    DBCFile* loadDBCFile(int);
    void saveDBCFile(int);
    //The file types the load and save dialogs offer, and loading or saving them without any GUI.
    //Both add the type's extension to a file name without one.
    static QStringList loadFilters();
    static QStringList saveFilters();
    DBCFile* loadFileAs(QString filename, int filterIndex);
    bool saveDBCFileAs(int idx, QString &filename);
    void removeDBCFile(int);
    void removeAllFiles();
    void swapFiles(int pos1, int pos2);
    DBC_MESSAGE* findMessage(const CommFrame &frame);
    DBC_MESSAGE* findMessage(const QString msgName);
    DBC_MESSAGE* findMessage(const QString msgName, const QString fullyQualifiedNodeName);
    DBC_MESSAGE* findMessage(const QString msgName, const QString nodeName, const QString fileNameNoExt);
    DBC_MESSAGE* findMessage(uint32_t id);
    DBC_MESSAGE* findMessageForFilter(uint32_t id, MatchingCriteria_t * matchingCriteria);
    int getFileCount();
    DBCFile* getFileByIdx(int idx);
    DBCFile* getFileByName(QString name);
    int createBlankFile();
    DBCFile* loadJSONFile(QString);
    DBCFile* loadSecretCSVFile(QString);
    static DBCHandler *getReference();

private:
    QList<DBCFile *> loadedFiles;

    DBCHandler();
    static DBCHandler *instance;
};

#endif // DBCHANDLER_H
