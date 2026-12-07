#ifndef DASHIMPORT_H
#define DASHIMPORT_H

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QStringList>
#include "dashlayout.h"

class DBCHandler;

//Dashboard layouts written outside SavvyCAN, usually by an AI chat: the signal list to give it (Copy Signal List
//for AI) and a forgiving reader for what comes back (Paste Layout). The file format is docs/sdash-format.md.
namespace DashAi
{
    //where the format is described, for the signal list's preamble
    QString specUrl();
    //the loaded DBC files' signals as compact text, a preamble first: each file and the bus it is attached to,
    //each message (name, ID, length, CAN or CAN FD), each signal (unit, DBC range, value names, multiplexing).
    //derived: the open dashboard's derived signals, listed after the files.
    QString signalListText(DBCHandler *handler, const QList<DerivedSignal> &derived = {});
    //the type settings each widget type reads: the keys of a widget object besides type, x, y, w, h, title,
    //signals and staleMs (docs/sdash.schema.json lists the same)
    QStringList settingKeys(const QString &type);
    //the widget type a name stands for: a type ("gauge"), its name in the Add menu ("Bit Flags", "Keep-Alive"),
    //case and punctuation ignored; empty when none
    QString matchType(const QString &name);
    //the candidate most like name (case ignored), or empty when none is close
    QString closestName(const QString &name, const QStringList &candidates);
}

struct DashImportNote
{
    enum Kind
    {
        Problem, //something was changed, dropped or can't be found
        Control, //a widget that sends frames
        Info     //what was read, names filled in
    };
    Kind kind = Info;
    QString text;
};

//Reads JSON from an AI or a person and repairs it into a layout SavvyCAN can show. It takes a whole .sdash, a page
//({"name", "columns", "widgets"}), a list of pages or a bare list of widgets, with or without Markdown fences or
//text around it, and:
//  - fills in what's missing: format and version, sizes (each type's default), places (the first free cells);
//  - matches widget types and signal names without regard to case, and fills in a signal's file and message
//    when only its name (or "Message.Signal") is given and it's unique;
//  - moves widgets that overlap or leave the grid into free cells;
//  - keeps unknown keys in the widget (as the format always does) and says which;
//  - binds derived signals' and triggers' formulas to signals.
//Every change goes into notes(), shown before anything is applied. Controls are listed there; arming them is
//always left to the user.
class DashLayoutImport
{
public:
    //knownDerived: derived signals widgets may name besides the pasted ones (the dashboard's, when adding pages)
    explicit DashLayoutImport(DBCHandler *handler, const QList<DerivedSignal> &knownDerived = {});
    //the keys of the "obd2" poll set (docs/sdash.schema.json lists the same); "pids" and "dtcSeconds" are read as
    //shorthands for items and dtcIntervalMs
    static QStringList pollSetKeys();

    bool read(const QByteArray &text); //false: nothing usable (errorString() says why)
    QString errorString() const { return error; }

    const DashLayout &layout() const { return result; }
    bool isWholeLayout() const { return whole; } //a whole dashboard, not pages or widgets
    const QList<DashImportNote> &notes() const { return noteList; }
    QString summary() const;    //"Read a whole dashboard: 2 pages, 14 widgets."
    QString reportText() const; //the summary, then problems, controls and the rest, a line each

    int widgetCount() const { return widgets; }
    int movedCount() const { return moved; }
    int unknownTypeCount() const { return unknownTypes; }
    int unknownKeyCount() const { return unknownKeys; }
    int unresolvedCount() const { return unresolved; }
    int controlCount() const { return controls; }

private:
    struct SignalEntry
    {
        QString file, message, signal;
        int fileBus = -1;
        quint32 messageId = 0;
    };

    void reset();
    void note(DashImportNote::Kind kind, const QString &text);
    void indexSignals();
    QJsonValue parseText(const QByteArray &text);
    void readLayoutObject(const QJsonObject &obj);
    DashPage readPage(const QJsonObject &obj, const QString &fallbackName);
    DashWidgetConfig readWidget(QJsonObject obj, const QString &where, bool *hasPlace);
    void placeWidgets(DashPage &page, const QList<bool> &hasPlace, const QString &pageName);
    QList<SignalRef> readSignals(QJsonObject &obj, const QString &where);
    bool resolveSignal(QString file, QString message, QString signal, int bus, const QString &where, SignalRef *out);
    void repairSettings(QJsonObject &obj, const QString &type, const QString &where);
    void repairMessage(QJsonObject &obj, const QList<SignalRef> &refs, const QString &where);
    void readDerived(const QJsonArray &list);
    void readTriggers(const QJsonArray &list);
    void readPollSet(const QJsonValue &value); //the "obd2" object: kept as written when it can be read
    void listControl(const DashWidgetConfig &cfg, const QString &where);
    QString widgetName(const QJsonObject &obj, const QString &type) const;

    DBCHandler *handler;
    QList<DerivedSignal> known;
    QList<SignalEntry> entries;
    QStringList derivedNames; //pasted and known, for widgets that name one

    DashLayout result;
    bool whole = false;
    QString error;
    QString shape; //what was read, for the summary
    QList<DashImportNote> noteList;
    int widgets = 0, moved = 0, unknownTypes = 0, unknownKeys = 0, unresolved = 0, controls = 0;
    int filled = 0;    //signals whose file or message was filled in
    int caseFixed = 0; //names written in another case
    bool noDbcNoted = false;
};

#endif // DASHIMPORT_H
