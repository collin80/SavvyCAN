#include "dashimport.h"
#include "dashwidget.h"
#include "deriveddialog.h"
#include "dbc/dbchandler.h"
#include "dashpollset.h"
#include "bus_protocols/obd2_pollset.h"
#include <QColor>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QObject>
#include <QRegularExpression>
#include <QSet>
#include <algorithm>
#include <cmath>
#include <limits>

namespace {

//how each type setting is written, so a value in the wrong form ("12" for 12, "Vertical" for "vertical") can be put
//right instead of being read as its default
enum class Kind { Integer, Number, Bool, Choice, Colour, Text, TextList, Zones, Message };

struct KeyInfo
{
    Kind kind = Kind::Text;
    QStringList choices; //Choice
};

const QHash<QString, KeyInfo> &keyInfo()
{
    static const QHash<QString, KeyInfo> info = {
        {"decimals", {Kind::Integer, {}}},
        {"showUnit", {Kind::Bool, {}}},
        {"unit", {Kind::Text, {}}},
        {"zones", {Kind::Zones, {}}},
        {"min", {Kind::Number, {}}},
        {"max", {Kind::Number, {}}},
        {"smooth", {Kind::Bool, {}}},
        {"sweep", {Kind::Integer, {}}},
        {"orientation", {Kind::Choice, {"horizontal", "vertical"}}},
        {"litColour", {Kind::Colour, {}}},
        {"showValue", {Kind::Bool, {}}},
        {"seconds", {Kind::Integer, {}}},
        {"sparkline", {Kind::Bool, {}}},
        {"presentOnly", {Kind::Bool, {}}},
        {"dtcSource", {Kind::Choice, {"all", "obd", "uds", "kwp", "j1939"}}},
        {"triggerEvents", {Kind::Bool, {}}},
        {"dtcEvents", {Kind::Bool, {}}},
        {"controlEvents", {Kind::Bool, {}}},
        {"message", {Kind::Message, {}}},
        {"view", {Kind::Choice, {"bits", "hex"}}},
        {"fadeMs", {Kind::Integer, {}}},
        {"bitOrder", {Kind::Choice, {"msb", "lsb"}}},
        {"missingPeriods", {Kind::Integer, {}}},
        {"expectedMs", {Kind::Integer, {}}},
        {"labels", {Kind::TextList, {}}},
        {"activeLow", {Kind::Bool, {}}},
        {"columns", {Kind::Integer, {}}},
        {"pattern", {Kind::Text, {}}},
        {"xMin", {Kind::Number, {}}},
        {"xMax", {Kind::Number, {}}},
        {"binWidth", {Kind::Number, {}}},
        {"text", {Kind::Text, {}}},
        {"textSize", {Kind::Integer, {}}},
        {"align", {Kind::Choice, {"left", "center", "right"}}},
        {"textColour", {Kind::Colour, {}}},
        {"compassPoints", {Kind::Bool, {}}},
        {"pressValue", {Kind::Text, {}}},
        {"releaseValue", {Kind::Text, {}}},
        {"onValue", {Kind::Text, {}}},
        {"offValue", {Kind::Text, {}}},
        {"confirm", {Kind::Bool, {}}},
        {"step", {Kind::Number, {}}},
        {"sendWhileHeld", {Kind::Bool, {}}},
        {"holdRate", {Kind::Integer, {}}},
        {"intervalMs", {Kind::Integer, {}}},
        {"values", {Kind::TextList, {}}},
    };
    return info;
}

//which settings each type reads: what its Properties dialog shows (DashWidgetDialog::updateRows)
const QHash<QString, QStringList> &typeSettings()
{
    static const QStringList number = {"decimals", "showUnit", "unit"};
    static const QStringList valueControl = number + QStringList{"min", "max", "step", "sendWhileHeld", "holdRate", "confirm"};
    static const QHash<QString, QStringList> table = {
        {"value", number + QStringList{"zones", "sparkline", "seconds"}},
        {"gauge", number + QStringList{"zones", "min", "max", "smooth", "sweep"}},
        {"bar", number + QStringList{"zones", "min", "max", "smooth", "orientation"}},
        {"indicator", number + QStringList{"zones", "litColour", "showValue"}},
        {"graph", {"decimals", "min", "max", "seconds"}},
        {"stats", number + QStringList{"zones", "seconds"}},
        {"table", number + QStringList{"zones"}},
        {"dtclist", {"presentOnly", "dtcSource"}},
        {"eventlog", {"triggerEvents", "dtcEvents", "controlEvents"}},
        {"rawmessage", {"message", "view", "fadeMs", "bitOrder"}},
        {"msgrate", {"message", "decimals", "seconds", "missingPeriods", "expectedMs"}},
        {"flags", {"labels", "activeLow", "columns", "litColour"}},
        {"cells", number + QStringList{"zones", "min", "max", "pattern", "columns"}},
        {"xy", {"decimals", "min", "max", "xMin", "xMax", "seconds"}},
        {"timeline", {"decimals", "zones", "seconds"}},
        {"histogram", number + QStringList{"zones", "seconds", "binWidth"}},
        {"label", {"text", "textSize", "align", "textColour"}},
        {"compass", number + QStringList{"zones", "smooth", "compassPoints"}},
        {"button", {"pressValue", "releaseValue", "confirm"}},
        {"toggle", number + QStringList{"onValue", "offValue", "confirm"}},
        {"slider", valueControl},
        {"numberbox", valueControl},
        {"periodic", {"values", "intervalMs", "confirm"}},
    };
    return table;
}

const QStringList widgetKeys = {"type", "x", "y", "w", "h", "title", "signals", "staleMs"};
const QStringList layoutKeys = {"format", "version", "dbcFiles", "pages", "derived", "dtc", "triggers", "obd2"};
const QStringList pageKeys = {"name", "columns", "widgets"};

QString normalized(const QString &name)
{
    QString out;
    for (const QChar c : name)
        if (c.isLetterOrNumber()) out += c.toLower();
    return out;
}

bool toNumber(const QJsonValue &v, double *out)
{
    if (v.isDouble())
    {
        *out = v.toDouble();
        return true;
    }
    if (v.isString())
    {
        bool ok = false;
        const double d = v.toString().trimmed().toDouble(&ok);
        if (ok && std::isfinite(d))
        {
            *out = d;
            return true;
        }
    }
    return false;
}

int intOr(const QJsonValue &v, int fallback)
{
    double d;
    return toNumber(v, &d) && std::fabs(d) < 2e9 ? int(std::lround(d)) : fallback;
}

QString numberText(double v)
{
    return QString::number(v, 'g', 10);
}

//an ID written as a number, or as text in hex the way SavvyCAN shows IDs ("0x123", "123", "18FEF100")
bool readId(const QJsonValue &v, qint64 *id)
{
    if (v.isDouble())
    {
        const double d = v.toDouble();
        if (d < 0 || d > 0x1FFFFFFF || d != std::floor(d)) return false;
        *id = qint64(d);
        return true;
    }
    if (!v.isString()) return false;
    QString s = v.toString().trimmed();
    if (s.startsWith("0x", Qt::CaseInsensitive)) s = s.mid(2);
    bool ok = false;
    const qint64 n = s.toLongLong(&ok, 16);
    if (!ok || n < 0 || n > 0x1FFFFFFF) return false;
    *id = n;
    return true;
}

QString plural(int n, const QString &one, const QString &many)
{
    return QString::number(n) + " " + (n == 1 ? one : many);
}

int editDistance(const QString &a, const QString &b)
{
    QVector<int> prev(b.size() + 1), cur(b.size() + 1);
    for (int j = 0; j <= b.size(); j++) prev[j] = j;
    for (int i = 1; i <= a.size(); i++)
    {
        cur[0] = i;
        for (int j = 1; j <= b.size(); j++)
        {
            const int cost = a[i - 1] == b[j - 1] ? 0 : 1;
            cur[j] = std::min({prev[j] + 1, cur[j - 1] + 1, prev[j - 1] + cost});
        }
        std::swap(prev, cur);
    }
    return prev[b.size()];
}

} // namespace

// ---------- DashAi ----------

QString DashAi::specUrl()
{
    return QStringLiteral("https://github.com/Tom-evnut/SavvyCAN/blob/fork-ci/docs/sdash-format.md");
}

QStringList DashAi::settingKeys(const QString &type)
{
    return typeSettings().value(type);
}

QString DashAi::matchType(const QString &name)
{
    const QString n = normalized(name);
    if (n.isEmpty()) return QString();
    for (const QString &type : DashWidget::types())
    {
        if (normalized(type) == n || normalized(DashWidget::typeName(type)) == n) return type;
    }
    return QString();
}

QString DashAi::closestName(const QString &name, const QStringList &candidates)
{
    const QString n = name.toLower();
    QString best;
    int bestDistance = std::numeric_limits<int>::max();
    for (const QString &c : candidates)
    {
        const int d = editDistance(n, c.toLower());
        if (d < bestDistance)
        {
            bestDistance = d;
            best = c;
        }
    }
    const int allowed = std::max(2, int(n.size()) / 2);
    return bestDistance <= allowed ? best : QString();
}

QString DashAi::signalListText(DBCHandler *handler, const QList<DerivedSignal> &derived)
{
    QString out;
    out += QStringLiteral(
        "SavvyCAN signal list, for writing a dashboard layout. A layout is a .sdash JSON file; its format, with every "
        "widget type and its settings, is described at %1 (the JSON Schema is docs/sdash.schema.json beside it). In "
        "short: {\"format\": \"savvycan-dashboard\", \"version\": 1, \"pages\": [{\"name\": \"Main\", \"columns\": 12, "
        "\"widgets\": [...]}]}, where each widget is {\"type\": \"gauge\", \"x\": 0, \"y\": 0, \"w\": 3, \"h\": 3, "
        "\"title\": \"...\", \"signals\": [{\"file\": \"...\", \"message\": \"...\", \"signal\": \"...\"}]} plus its "
        "type's settings, placed on the page's grid in whole cells (x + w no more than columns) with no two widgets "
        "overlapping. Widget types: %2. Write file, message and signal names exactly as listed below. Controls "
        "(button, toggle, slider, numberbox, periodic) send frames on the bus: add them only when asked to. Below, each "
        "FILE gives the bus it is attached to; each MSG its name, ID in hex, std (11-bit) or ext (29-bit) ID, length "
        "in bytes and CAN or CAN FD; each signal its [unit], DBC min..max, {value names}, and whether it is the "
        "multiplexor or multiplexed (mux=N: present when the multiplexor is N), then its comment.\n\n")
               .arg(specUrl(), DashWidget::types().join(", "));

    const int fileCount = handler ? handler->getFileCount() : 0;
    //an OBD DBC (made by the OBD-II Poller's Make DBC): how to have the dashboard offer polling, with a real example
    for (int i = 0; i < fileCount; i++)
    {
        DBCFile *file = handler->getFileByIdx(i);
        if (!file || !file->messageHandler) continue;
        DashPollSet::Pid pid;
        bool found = false;
        for (const DBC_MESSAGE *msg : file->messageHandler->getMsgsAsList())
        {
            if (!msg || !msg->sigHandler || !DashPollSet::isObdMessage(msg->name)) continue;
            for (const DBC_SIGNAL *sig : msg->sigHandler->getSignalsAsList())
            {
                SignalRef ref;
                ref.file = file->getFilename();
                ref.message = msg->name;
                ref.signal = sig ? sig->name : QString();
                if (sig && DashPollSet::pidOf(ref, handler, &pid))
                {
                    found = true;
                    break;
                }
            }
            if (found) break;
        }
        if (!found) continue;
        out += QStringLiteral(
            "OBD-II: messages named OBD2_ECU_<reply ID> are the OBD-II Poller's answers, and their PID_xx_ signals are "
            "Mode 01 PIDs, which a car sends only when asked. To have SavvyCAN offer to poll the PIDs the dashboard "
            "shows when it opens, add a top-level \"obd2\": {\"bus\": %1, \"items\": [{\"ecu\": \"%2\", \"pid\": "
            "\"%3\"}], \"dtcIntervalMs\": 5000} (one item per PID; dtcIntervalMs only for a DTC list); SavvyCAN asks "
            "the user before it polls. Leave it out and SavvyCAN works it out from the PID_xx_ signals.\n\n")
                   .arg(pid.bus)
                   .arg(OBD2PollSet::hexId(pid.ecu), "0x" + QString::number(pid.pid, 16).toUpper().rightJustified(2, '0'));
        break;
    }
    int listed = 0;
    for (int i = 0; i < fileCount; i++)
    {
        DBCFile *file = handler->getFileByIdx(i);
        if (!file || !file->messageHandler) continue;
        listed++;
        const int bus = file->getAssocBus();
        out += QString("FILE %1 (bus %2)\n").arg(file->getFilename(), bus < 0 ? QString("any") : QString::number(bus));
        QList<DBC_MESSAGE *> messages = file->messageHandler->getMsgsAsList();
        std::stable_sort(messages.begin(), messages.end(), [](const DBC_MESSAGE *a, const DBC_MESSAGE *b) { return a->ID < b->ID; });
        for (const DBC_MESSAGE *msg : messages)
        {
            if (!msg) continue;
            const bool extended = msg->extendedID || msg->ID > 0x7FF;
            out += QString("  MSG %1 0x%2 %3 %4B %5\n")
                       .arg(msg->name, QString::number(msg->ID, 16).toUpper(), extended ? "ext" : "std")
                       .arg(msg->len)
                       .arg(msg->canFD ? "CAN FD" : "CAN");
            if (!msg->sigHandler) continue;
            for (const DBC_SIGNAL *sig : msg->sigHandler->getSignalsAsList())
            {
                if (!sig) continue;
                QString line = QString("    %1 [%2] %3..%4").arg(sig->name, sig->unitName, numberText(sig->min), numberText(sig->max));
                if (!sig->valList.isEmpty())
                {
                    QStringList names;
                    const int shown = std::min(int(sig->valList.size()), 32);
                    for (int v = 0; v < shown; v++)
                        names << QString("%1=%2").arg(sig->valList[v].value).arg(sig->valList[v].descript);
                    if (sig->valList.size() > shown) names << QString("+%1 more").arg(sig->valList.size() - shown);
                    line += " {" + names.join(", ") + "}";
                }
                if (sig->isMultiplexor) line += " multiplexor";
                if (sig->isMultiplexed)
                {
                    QStringList ranges;
                    for (const auto &r : sig->multiplexRanges())
                        ranges << (r.first == r.second ? QString::number(r.first) : QString("%1-%2").arg(r.first).arg(r.second));
                    line += " mux=" + (ranges.isEmpty() ? QString("?") : ranges.join(","));
                    if (sig->multiplexParent) line += " of " + sig->multiplexParent->name;
                }
                QString comment = sig->comment.simplified();
                if (!comment.isEmpty())
                {
                    if (comment.size() > 80) comment = comment.left(77) + "...";
                    line += " -- " + comment;
                }
                out += line + "\n";
            }
        }
    }
    if (listed == 0) out += "(No DBC files are loaded.)\n";
    if (!derived.isEmpty())
    {
        out += "DERIVED (worked out by the dashboard; refer to one as {\"derived\": \"Name\"})\n";
        for (const DerivedSignal &d : derived)
        {
            QString line = QString("  %1 [%2] = %3").arg(d.name, d.unit, d.expression);
            if (d.hasRange) line += QString(" range %1..%2").arg(numberText(d.min), numberText(d.max));
            out += line + "\n";
        }
    }
    return out;
}

// ---------- DashLayoutImport ----------

DashLayoutImport::DashLayoutImport(DBCHandler *dbcHandler, const QList<DerivedSignal> &knownDerived)
    : handler(dbcHandler), known(knownDerived)
{
}

void DashLayoutImport::reset()
{
    result = DashLayout();
    whole = false;
    error.clear();
    shape.clear();
    noteList.clear();
    widgets = moved = unknownTypes = unknownKeys = unresolved = controls = 0;
    filled = caseFixed = 0;
    noDbcNoted = false;
    derivedNames.clear();
}

void DashLayoutImport::note(DashImportNote::Kind kind, const QString &text)
{
    noteList.append({kind, text});
}

void DashLayoutImport::indexSignals()
{
    entries.clear();
    if (!handler) return;
    for (int i = 0; i < handler->getFileCount(); i++)
    {
        DBCFile *file = handler->getFileByIdx(i);
        if (!file || !file->messageHandler) continue;
        for (DBC_MESSAGE *msg : file->messageHandler->getMsgsAsList())
        {
            if (!msg || !msg->sigHandler) continue;
            for (DBC_SIGNAL *sig : msg->sigHandler->getSignalsAsList())
            {
                if (!sig) continue;
                entries.append({file->getFilename(), msg->name, sig->name, file->getAssocBus(), msg->ID & 0x1FFFFFFFu});
            }
        }
    }
}

QJsonValue DashLayoutImport::parseText(const QByteArray &text)
{
    QString s = QString::fromUtf8(text).trimmed();
    if (s.isEmpty())
    {
        error = QObject::tr("There's nothing to read: paste the JSON first.");
        return QJsonValue();
    }
    bool around = false;
    //a Markdown code block, as chats write it
    static const QRegularExpression fence("```[A-Za-z]*[ \\t]*\\r?\\n(.*?)```", QRegularExpression::DotMatchesEverythingOption);
    const QRegularExpressionMatch m = fence.match(s);
    if (m.hasMatch())
    {
        around = m.capturedStart() > 0 || m.capturedEnd() < s.size();
        s = m.captured(1).trimmed();
    }
    int start = -1;
    for (int i = 0; i < s.size() && start < 0; i++)
        if (s[i] == '{' || s[i] == '[') start = i;
    const int end = std::max(s.lastIndexOf('}'), s.lastIndexOf(']'));
    if (start < 0 || end < start)
    {
        error = QObject::tr("No JSON found: a layout starts with { or [.");
        return QJsonValue();
    }
    around = around || start > 0 || end < s.size() - 1;
    const QString body = s.mid(start, end - start + 1);

    QJsonParseError parseError;
    QJsonDocument doc = QJsonDocument::fromJson(body.toUtf8(), &parseError);
    if (doc.isNull())
    {
        //trailing commas, the most common slip, outside of strings
        QString fixed = body;
        static const QRegularExpression trailing(",(\\s*[}\\]])");
        fixed.replace(trailing, "\\1");
        QJsonParseError secondError;
        doc = QJsonDocument::fromJson(fixed.toUtf8(), &secondError);
        if (doc.isNull())
        {
            error = QObject::tr("Not valid JSON: %1, at character %2.").arg(parseError.errorString()).arg(parseError.offset + start);
            return QJsonValue();
        }
        note(DashImportNote::Info, QObject::tr("Commas before a closing bracket were left out."));
    }
    if (around) note(DashImportNote::Info, QObject::tr("The text around the JSON was left out."));
    if (doc.isObject()) return doc.object();
    return doc.array();
}

bool DashLayoutImport::read(const QByteArray &text)
{
    reset();
    indexSignals();
    const QJsonValue root = parseText(text);
    if (!error.isEmpty()) return false;

    QJsonObject layoutObj;
    if (root.isObject())
    {
        const QJsonObject obj = root.toObject();
        if (obj.contains("pages"))
        {
            whole = true;
            shape = "whole";
            layoutObj = obj;
        }
        else if (obj.contains("widgets"))
        {
            shape = "page";
            layoutObj["pages"] = QJsonArray{obj};
        }
        else if (obj.contains("type") || obj.contains("signals") || obj.contains("signal"))
        {
            shape = "widgets";
            layoutObj["pages"] = QJsonArray{QJsonObject{{"widgets", QJsonArray{obj}}}};
        }
        else
        {
            error = QObject::tr("The JSON has no \"pages\", no \"widgets\" and no widget \"type\", so it isn't a layout.");
            return false;
        }
    }
    else
    {
        const QJsonArray list = root.toArray();
        if (list.isEmpty())
        {
            error = QObject::tr("The list is empty.");
            return false;
        }
        if (list.first().isObject() && list.first().toObject().contains("widgets"))
        {
            shape = "pages";
            layoutObj["pages"] = list;
        }
        else
        {
            shape = "widgets";
            layoutObj["pages"] = QJsonArray{QJsonObject{{"widgets", list}}};
        }
    }
    readLayoutObject(layoutObj);
    if (widgets == 0 && result.derived.isEmpty() && result.triggers.isEmpty() && result.obd2.isEmpty())
    {
        error = QObject::tr("There are no widgets in it.");
        return false;
    }
    if (filled > 0)
        note(DashImportNote::Info, QObject::tr("File and message filled in for %1, found by name.")
                                       .arg(plural(filled, QObject::tr("signal"), QObject::tr("signals"))));
    if (caseFixed > 0)
        note(DashImportNote::Info, QObject::tr("%1 written in another case, matched anyway.")
                                       .arg(plural(caseFixed, QObject::tr("name"), QObject::tr("names"))));
    return true;
}

void DashLayoutImport::readLayoutObject(const QJsonObject &obj)
{
    if (whole)
    {
        if (obj.contains("format") && obj.value("format").toString() != DashLayout::FormatName)
            note(DashImportNote::Problem, QObject::tr("\"format\" is \"%1\", not \"%2\"; read as a dashboard anyway.")
                                              .arg(obj.value("format").toString(), DashLayout::FormatName));
        const int version = intOr(obj.value("version"), DashLayout::FormatVersion);
        if (version > DashLayout::FormatVersion)
            note(DashImportNote::Problem, QObject::tr("Written for format version %1; read as version %2.")
                                              .arg(version).arg(DashLayout::FormatVersion));
        QStringList extraKeys;
        for (const QString &key : obj.keys())
            if (!layoutKeys.contains(key)) extraKeys << key;
        if (!extraKeys.isEmpty())
            note(DashImportNote::Info, QObject::tr("Kept, though this version doesn't use them: %1.").arg(extraKeys.join(", ")));
    }
    for (const QJsonValue &v : obj.value("dbcFiles").toArray()) result.dbcFiles.append(v.toString());

    readDerived(obj.value("derived").toArray());

    const QJsonArray pages = obj.value("pages").toArray();
    for (int i = 0; i < pages.size(); i++)
    {
        if (!pages[i].isObject())
        {
            note(DashImportNote::Problem, QObject::tr("Page %1 isn't an object; left out.").arg(i + 1));
            continue;
        }
        const QString fallback = shape == "widgets" ? QObject::tr("Pasted") : QObject::tr("Page %1").arg(i + 1);
        result.pages.append(readPage(pages[i].toObject(), fallback));
    }
    if (result.pages.isEmpty()) result.pages = DashLayout::blank().pages;

    result.dtc = obj.value("dtc").toObject();
    readPollSet(obj.value("obd2"));
    readTriggers(obj.value("triggers").toArray());
    QJsonObject rest = obj;
    for (const QString &key : layoutKeys) rest.remove(key);
    result.extra = whole ? rest : QJsonObject();
}

DashPage DashLayoutImport::readPage(const QJsonObject &obj, const QString &fallbackName)
{
    DashPage page;
    page.name = obj.value("name").toString().trimmed();
    if (page.name.isEmpty()) page.name = obj.value("title").toString().trimmed();
    if (page.name.isEmpty()) page.name = fallbackName;
    const int columns = intOr(obj.value("columns"), 12);
    page.columns = std::clamp(columns, int(DashLayout::MinColumns), int(DashLayout::MaxColumns));
    if (page.columns != columns)
        note(DashImportNote::Problem, QObject::tr("Page \"%1\": %2 columns isn't possible; it has %3.")
                                          .arg(page.name).arg(columns).arg(page.columns));

    QList<bool> hasPlace;
    QList<bool> offGrid;
    const QJsonValue list = obj.value("widgets");
    if (!list.isArray() && !list.isUndefined())
        note(DashImportNote::Problem, QObject::tr("Page \"%1\": \"widgets\" isn't a list.").arg(page.name));
    for (const QJsonValue &v : list.toArray())
    {
        if (!v.isObject())
        {
            note(DashImportNote::Problem, QObject::tr("Page \"%1\": a widget that isn't an object was left out.").arg(page.name));
            continue;
        }
        QJsonObject w = v.toObject();
        //a place given as text, or not at all
        for (const QString &key : {QString("x"), QString("y"), QString("w"), QString("h"), QString("staleMs")})
        {
            double d;
            if (w.contains(key) && !w.value(key).isDouble() && toNumber(w.value(key), &d)) w[key] = std::round(d);
        }
        bool placed = false;
        const DashWidgetConfig cfg = readWidget(w, page.name, &placed);
        page.widgets.append(cfg);
        hasPlace.append(placed);
    }
    placeWidgets(page, hasPlace, page.name);
    page.extra = obj;
    for (const QString &key : pageKeys) page.extra.remove(key);
    page.extra.remove("title");
    return page;
}

QString DashLayoutImport::widgetName(const QJsonObject &obj, const QString &type) const
{
    const QString title = obj.value("title").toString().trimmed();
    return title.isEmpty() ? DashWidget::typeName(type) : QString("%1 \"%2\"").arg(DashWidget::typeName(type), title);
}

DashWidgetConfig DashLayoutImport::readWidget(QJsonObject obj, const QString &pageName, bool *hasPlace)
{
    Q_UNUSED(pageName);
    //settings written in an "extra" object, as SavvyCAN's code keeps them, go on the widget itself
    if (obj.value("extra").isObject())
    {
        const QJsonObject extra = obj.value("extra").toObject();
        for (auto it = extra.constBegin(); it != extra.constEnd(); ++it)
            if (!obj.contains(it.key())) obj.insert(it.key(), it.value());
        obj.remove("extra");
    }
    //a title under another name
    if (!obj.value("title").isString())
    {
        for (const QString &alt : {QString("name"), QString("label")})
        {
            if (obj.value(alt).isString())
            {
                obj["title"] = obj.value(alt).toString();
                obj.remove(alt);
                break;
            }
        }
    }

    const QString rawType = obj.value("type").toString().trimmed();
    QString type;
    if (rawType.isEmpty())
    {
        const bool hasSignal = obj.contains("signals") || obj.contains("signal");
        type = obj.contains("text") && !hasSignal ? QString("label") : QString("value");
    }
    else
    {
        type = DashAi::matchType(rawType);
        if (type.isEmpty())
        {
            unknownTypes++;
            const QString title = obj.value("title").toString().trimmed();
            note(DashImportNote::Problem, QObject::tr("Type \"%1\" unknown%2; shown as a value.")
                                              .arg(rawType, title.isEmpty() ? QString() : QObject::tr(" (\"%1\")").arg(title)));
            type = "value";
        }
        else if (type != rawType)
        {
            caseFixed++;
        }
    }
    obj["type"] = type;
    const QString who = widgetName(obj, type);

    const QSize size = DashWidget::defaultSize(type);
    if (!obj.value("w").isDouble() || obj.value("w").toDouble() < 1) obj["w"] = size.width();
    if (!obj.value("h").isDouble() || obj.value("h").toDouble() < 1) obj["h"] = size.height();
    *hasPlace = obj.value("x").isDouble() && obj.value("y").isDouble();

    const QList<SignalRef> refs = readSignals(obj, who);
    QJsonArray sigs;
    for (const SignalRef &ref : refs) sigs.append(ref.toJson());
    obj["signals"] = sigs;
    if (type == "rawmessage" || type == "msgrate") repairMessage(obj, refs, who);
    repairSettings(obj, type, who);

    DashWidgetConfig cfg = DashWidgetConfig::fromJson(obj);
    //fromJson keeps negative places at 0; remember they were off the grid
    if (*hasPlace && (obj.value("x").toDouble() < 0 || obj.value("y").toDouble() < 0)) cfg.x = -1;

    QStringList unused;
    const QStringList keys = DashAi::settingKeys(type);
    for (const QString &key : cfg.extra.keys())
        if (!keys.contains(key)) unused << key;
    if (!unused.isEmpty())
    {
        unknownKeys += unused.size();
        note(DashImportNote::Problem, unused.size() == 1
                                          ? QObject::tr("%1: \"%2\" isn't a setting of this type; kept, but not used.").arg(who, unused.first())
                                          : QObject::tr("%1: %2 aren't settings of this type; kept, but not used.")
                                                .arg(who, "\"" + unused.join("\", \"") + "\""));
    }

    if (cfg.isControl())
    {
        //a control sends on a bus of its own: the one its DBC file is attached to, when it is
        for (SignalRef &ref : cfg.signalRefs)
        {
            if (ref.derived || ref.bus >= 0) continue;
            for (const SignalEntry &e : entries)
            {
                if (e.file.compare(ref.file, Qt::CaseInsensitive) == 0 && e.fileBus >= 0)
                {
                    ref.bus = e.fileBus;
                    break;
                }
            }
        }
        listControl(cfg, who);
    }
    widgets++;
    return cfg;
}

void DashLayoutImport::placeWidgets(DashPage &page, const QList<bool> &hasPlace, const QString &pageName)
{
    const int columns = page.columns;
    QList<DashWidgetConfig> placed;
    QList<int> pending;
    QStringList narrowed;
    for (int i = 0; i < page.widgets.size(); i++)
    {
        DashWidgetConfig &cfg = page.widgets[i];
        if (cfg.w > columns)
        {
            narrowed << widgetName(cfg.toJson(), cfg.type);
            cfg.w = columns;
        }
        const bool onGrid = cfg.x >= 0 && cfg.x + cfg.w <= columns;
        if (hasPlace[i] && onGrid && !DashGrid::overlapsAny(placed, cfg.rect())) placed.append(cfg);
        else pending.append(i);
    }
    QStringList movedNames;
    for (int i : pending)
    {
        DashWidgetConfig &cfg = page.widgets[i];
        const QPoint spot = DashGrid::findFreeSpot(placed, cfg.w, cfg.h, columns);
        cfg.x = spot.x();
        cfg.y = spot.y();
        placed.append(cfg);
        if (hasPlace[i]) movedNames << widgetName(cfg.toJson(), cfg.type);
    }
    if (!narrowed.isEmpty())
        note(DashImportNote::Problem, QObject::tr("Page \"%1\": %2 wider than its %3 columns, made narrower: %4.")
                                          .arg(pageName, plural(narrowed.size(), QObject::tr("widget"), QObject::tr("widgets")))
                                          .arg(columns).arg(narrowed.join(", ")));
    if (!movedNames.isEmpty())
    {
        moved += movedNames.size();
        note(DashImportNote::Problem, QObject::tr("Page \"%1\": %2 moved to free cells (overlapping or off the grid): %3.")
                                          .arg(pageName, plural(movedNames.size(), QObject::tr("widget"), QObject::tr("widgets")),
                                               movedNames.join(", ")));
    }
}

QList<SignalRef> DashLayoutImport::readSignals(QJsonObject &obj, const QString &who)
{
    QList<QJsonValue> items;
    const QJsonValue list = obj.value("signals");
    if (list.isArray())
        for (const QJsonValue &v : list.toArray()) items.append(v);
    else if (!list.isUndefined() && !list.isNull())
        items.append(list);
    if (obj.contains("signal"))
    {
        items.prepend(obj.value("signal"));
        obj.remove("signal");
    }
    //a bus for the whole widget
    int widgetBus = -1;
    if (obj.contains("bus"))
    {
        widgetBus = std::max(-1, intOr(obj.value("bus"), -1));
        obj.remove("bus");
    }

    QList<SignalRef> refs;
    for (const QJsonValue &item : items)
    {
        QString file, message, signal;
        int bus = widgetBus;
        if (item.isString())
        {
            const QString s = item.toString().trimmed();
            const QStringList parts = s.split('/');
            if (parts.size() == 3)
            {
                file = parts[0].trimmed();
                message = parts[1].trimmed();
                signal = parts[2].trimmed();
            }
            else
            {
                const int dot = s.lastIndexOf('.');
                bool derivedName = false;
                for (const QString &d : derivedNames) derivedName = derivedName || d.compare(s, Qt::CaseInsensitive) == 0;
                if (dot > 0 && !derivedName)
                {
                    message = s.left(dot);
                    signal = s.mid(dot + 1);
                }
                else signal = s;
            }
        }
        else if (item.isObject())
        {
            const QJsonObject o = item.toObject();
            if (o.contains("derived"))
            {
                const QString name = o.value("derived").toString().trimmed();
                bool found = false;
                for (const QString &d : derivedNames)
                {
                    if (d.compare(name, Qt::CaseInsensitive) != 0) continue;
                    if (d != name) caseFixed++;
                    refs.append(SignalRef::derivedSignal(d));
                    found = true;
                    break;
                }
                if (!found)
                {
                    unresolved++;
                    const QString closest = DashAi::closestName(name, derivedNames);
                    note(DashImportNote::Problem,
                         closest.isEmpty() ? QObject::tr("%1: no derived signal \"%2\"; left out.").arg(who, name)
                                           : QObject::tr("%1: no derived signal \"%2\"; closest: %3. Left out.").arg(who, name, closest));
                }
                continue;
            }
            file = o.value("file").toString().trimmed();
            message = o.value("message").toString().trimmed();
            signal = o.value("signal").toString().trimmed();
            if (signal.isEmpty()) signal = o.value("name").toString().trimmed();
            if (o.contains("bus")) bus = std::max(-1, intOr(o.value("bus"), -1));
        }
        else
        {
            note(DashImportNote::Problem, QObject::tr("%1: a signal that's neither a name nor an object was left out.").arg(who));
            continue;
        }
        if (signal.isEmpty())
        {
            note(DashImportNote::Problem, QObject::tr("%1: a signal with no name was left out.").arg(who));
            continue;
        }
        SignalRef ref;
        if (resolveSignal(file, message, signal, bus, who, &ref)) refs.append(ref);
    }
    return refs;
}

bool DashLayoutImport::resolveSignal(QString file, QString message, QString signal, int bus, const QString &who, SignalRef *out)
{
    //a derived signal named on its own
    if (file.isEmpty() && message.isEmpty())
    {
        for (const QString &d : derivedNames)
        {
            if (d.compare(signal, Qt::CaseInsensitive) != 0) continue;
            if (d != signal) caseFixed++;
            *out = SignalRef::derivedSignal(d);
            return true;
        }
    }
    SignalRef asWritten;
    asWritten.file = file;
    asWritten.message = message;
    asWritten.signal = signal;
    asWritten.bus = bus;

    if (entries.isEmpty())
    {
        if (asWritten.isValid())
        {
            if (!noDbcNoted)
                note(DashImportNote::Problem, QObject::tr("No DBC files are loaded, so the signals couldn't be checked."));
            noDbcNoted = true;
            *out = asWritten;
            return true;
        }
        unresolved++;
        note(DashImportNote::Problem, QObject::tr("%1: no DBC files are loaded to find the file and message of %2; left out.")
                                          .arg(who, signal));
        return false;
    }

    auto sameFile = [&](const SignalEntry &e) {
        return file.isEmpty() || e.file.compare(file, Qt::CaseInsensitive) == 0
            || QFileInfo(e.file).completeBaseName().compare(file, Qt::CaseInsensitive) == 0;
    };
    auto sameMessage = [&](const SignalEntry &e) { return message.isEmpty() || e.message.compare(message, Qt::CaseInsensitive) == 0; };
    QList<const SignalEntry *> byName, chosen;
    for (const SignalEntry &e : entries)
    {
        if (e.signal.compare(signal, Qt::CaseInsensitive) != 0) continue;
        byName.append(&e);
        if (sameFile(e) && sameMessage(e)) chosen.append(&e);
    }
    //the signal's there, but not where it was said to be
    if (chosen.isEmpty() && !byName.isEmpty())
    {
        for (const SignalEntry *e : byName)
            if (sameFile(*e)) chosen.append(e);
        if (chosen.isEmpty()) chosen = byName;
        const QString given = message.isEmpty() ? file : (file.isEmpty() ? message : file + " / " + message);
        note(DashImportNote::Problem, QObject::tr("%1: %2 isn't in %3; used the one in %4.")
                                          .arg(who, signal, given, chosen.first()->message + " (" + chosen.first()->file + ")"));
    }
    if (chosen.isEmpty())
    {
        unresolved++;
        QStringList names;
        QSet<QString> seen;
        for (const SignalEntry &e : entries)
        {
            if (seen.contains(e.signal)) continue;
            seen.insert(e.signal);
            names << e.signal;
        }
        names << derivedNames;
        const QString closest = DashAi::closestName(signal, names);
        QString text = closest.isEmpty() ? QObject::tr("%1: no such signal").arg(signal)
                                         : QObject::tr("%1: no such signal; closest: %2").arg(signal, closest);
        if (asWritten.isValid()) text += QObject::tr(" (%1; kept as written, it shows \"not found\")").arg(who);
        else text += QObject::tr(" (%1; left out)").arg(who);
        note(DashImportNote::Problem, text + ".");
        if (!asWritten.isValid()) return false;
        *out = asWritten;
        return true;
    }
    if (chosen.size() > 1)
    {
        QStringList places;
        for (const SignalEntry *e : chosen) places << e->message + " (" + e->file + ")";
        note(DashImportNote::Problem, QObject::tr("%1: %2 is in more than one message: %3. Used the first; give \"message\" to pick another.")
                                          .arg(who, signal, places.join(", ")));
    }
    const SignalEntry *e = chosen.first();
    if (file.isEmpty() || message.isEmpty()) filled++;
    else if (e->file.compare(file) != 0 || e->message.compare(message) != 0) caseFixed++;
    if (e->signal != signal) caseFixed++;
    out->file = e->file;
    out->message = e->message;
    out->signal = e->signal;
    out->bus = bus;
    out->derived = false;
    return true;
}

void DashLayoutImport::repairMessage(QJsonObject &obj, const QList<SignalRef> &refs, const QString &who)
{
    const QJsonValue v = obj.value("message");
    qint64 id = -1;
    int bus = -1;
    auto byName = [&](const QString &name) {
        for (const SignalEntry &e : entries)
            if (e.message.compare(name, Qt::CaseInsensitive) == 0) return qint64(e.messageId);
        return qint64(-1);
    };
    if (v.isObject())
    {
        const QJsonObject o = v.toObject();
        bus = std::max(-1, intOr(o.value("bus"), -1));
        if (!readId(o.value("id"), &id))
        {
            id = -1;
            const QString name = o.value("name").toString(o.value("message").toString());
            if (!name.isEmpty()) id = byName(name);
        }
    }
    else if (v.isString())
    {
        id = byName(v.toString().trimmed()); //a message name first: "BEEF" could be either
        if (id < 0 && !readId(v, &id)) id = -1;
    }
    else if (v.isDouble())
    {
        if (!readId(v, &id)) id = -1;
    }
    else if (!refs.isEmpty() && !refs.first().derived)
    {
        //the message of the signal it was given
        for (const SignalEntry &e : entries)
        {
            if (e.file.compare(refs.first().file, Qt::CaseInsensitive) == 0
                && e.message.compare(refs.first().message, Qt::CaseInsensitive) == 0)
            {
                id = e.messageId;
                bus = refs.first().bus;
                break;
            }
        }
        if (id >= 0)
            note(DashImportNote::Info, QObject::tr("%1: shows %2, the message %3 is in.")
                                           .arg(who, MessageRef::of(quint32(id)).idText(), refs.first().signal));
    }
    if (id >= 0)
    {
        obj["message"] = MessageRef::of(quint32(id), bus).toJson();
        return;
    }
    obj.remove("message");
    note(DashImportNote::Problem, QObject::tr("%1: no message to show; pick one in its Properties.").arg(who));
}

void DashLayoutImport::repairSettings(QJsonObject &obj, const QString &type, const QString &who)
{
    //American spellings
    const QList<QPair<QString, QString>> spellings = {{"litColor", "litColour"}, {"textColor", "textColour"},
                                                      {"color", "litColour"}};
    for (const auto &pair : spellings)
    {
        if (obj.contains(pair.first) && !obj.contains(pair.second) && (pair.first != "color" || type == "indicator" || type == "flags"))
        {
            obj[pair.second] = obj.value(pair.first);
            obj.remove(pair.first);
        }
    }
    //a range as a pair: "range": [0, 100] or {"min": 0, "max": 100}
    const QList<QStringList> ranges = {{"range", "min", "max"}, {"xRange", "xMin", "xMax"}};
    for (const QStringList &r : ranges)
    {
        if (!obj.contains(r[0]) || obj.contains(r[1]) || obj.contains(r[2])) continue;
        const QJsonValue v = obj.value(r[0]);
        double lo, hi;
        bool ok = false;
        if (v.isArray() && v.toArray().size() == 2)
            ok = toNumber(v.toArray()[0], &lo) && toNumber(v.toArray()[1], &hi);
        else if (v.isObject())
            ok = toNumber(v.toObject().value("min"), &lo) && toNumber(v.toObject().value("max"), &hi);
        if (!ok) continue;
        obj[r[1]] = std::min(lo, hi);
        obj[r[2]] = std::max(lo, hi);
        obj.remove(r[0]);
    }

    const QStringList keys = obj.keys();
    for (const QString &key : keys)
    {
        if (widgetKeys.contains(key) || !keyInfo().contains(key)) continue;
        const KeyInfo info = keyInfo().value(key);
        const QJsonValue v = obj.value(key);
        auto drop = [&](const QString &why) {
            obj.remove(key);
            note(DashImportNote::Problem, QObject::tr("%1: \"%2\" %3; left out.").arg(who, key, why));
        };
        switch (info.kind)
        {
        case Kind::Integer:
        case Kind::Number:
        {
            double d;
            if (!toNumber(v, &d)) drop(QObject::tr("should be a number"));
            else obj[key] = info.kind == Kind::Integer ? std::round(d) : d;
            break;
        }
        case Kind::Bool:
        {
            if (v.isBool()) break;
            const QString s = v.isString() ? v.toString().trimmed().toLower() : QString();
            if (v.isDouble()) obj[key] = v.toDouble() != 0.0;
            else if (s == "true" || s == "yes" || s == "on" || s == "1") obj[key] = true;
            else if (s == "false" || s == "no" || s == "off" || s == "0") obj[key] = false;
            else drop(QObject::tr("should be true or false"));
            break;
        }
        case Kind::Choice:
        {
            QString s = v.toString().trimmed().toLower();
            if (s == "centre") s = "center";
            if (key == "dtcSource" && s == "kwp2000") s = "kwp";
            if (info.choices.contains(s)) obj[key] = s;
            else drop(QObject::tr("should be one of %1").arg(info.choices.join(", ")));
            break;
        }
        case Kind::Colour:
        {
            if (!QColor(v.toString()).isValid()) drop(QObject::tr("isn't a colour (use \"#rrggbb\" or a name such as \"red\")"));
            else obj[key] = QColor(v.toString()).name();
            break;
        }
        case Kind::Text:
        {
            if (v.isDouble()) obj[key] = numberText(v.toDouble());
            else if (v.isBool()) obj[key] = v.toBool() ? QStringLiteral("1") : QStringLiteral("0");
            else if (!v.isString()) drop(QObject::tr("should be text"));
            break;
        }
        case Kind::TextList:
        {
            QJsonArray list;
            const QJsonArray in = v.isArray() ? v.toArray()
                                  : v.isString() ? QJsonArray::fromStringList(v.toString().split('\n'))
                                                 : QJsonArray{v};
            for (const QJsonValue &item : in) list.append(item.isDouble() ? numberText(item.toDouble()) : item.toString());
            obj[key] = list;
            break;
        }
        case Kind::Zones:
        {
            if (!v.isArray())
            {
                drop(QObject::tr("should be a list of {\"from\", \"to\", \"colour\"}"));
                break;
            }
            QJsonArray zones;
            int bad = 0;
            for (const QJsonValue &z : v.toArray())
            {
                QJsonObject zone = z.toObject();
                if (!zone.contains("colour") && zone.contains("color")) zone["colour"] = zone.take("color");
                double from, to;
                const QColor colour(zone.value("colour").toString());
                if (!toNumber(zone.value("from"), &from) || !toNumber(zone.value("to"), &to) || !colour.isValid())
                {
                    bad++;
                    continue;
                }
                zones.append(QJsonObject{{"from", std::min(from, to)}, {"to", std::max(from, to)}, {"colour", colour.name()}});
            }
            if (bad > 0)
                note(DashImportNote::Problem, QObject::tr("%1: %2 without a number from, to or a colour left out.")
                                                  .arg(who, plural(bad, QObject::tr("zone"), QObject::tr("zones"))));
            obj[key] = zones;
            break;
        }
        case Kind::Message:
            break; //repairMessage
        }
    }
}

void DashLayoutImport::readDerived(const QJsonArray &list)
{
    //a formula can use the other derived signals: those pasted, and those already on the dashboard
    QStringList available;
    for (const QJsonValue &v : list)
        if (v.isObject()) available << v.toObject().value("name").toString();
    for (const DerivedSignal &k : known) available << k.name;
    available.removeAll(QString());
    available.removeDuplicates();
    for (const QJsonValue &v : list)
    {
        if (!v.isObject()) continue;
        DerivedSignal d = DerivedSignal::fromJson(v.toObject());
        if (d.name.isEmpty())
        {
            note(DashImportNote::Problem, QObject::tr("A derived signal without a name was left out."));
            continue;
        }
        bool taken = false;
        for (const DerivedSignal &other : result.derived) taken = taken || other.name == d.name;
        if (taken)
        {
            note(DashImportNote::Problem, QObject::tr("Derived signal %1 is there twice; the second was left out.").arg(d.name));
            continue;
        }
        if (handler && !d.expression.trimmed().isEmpty())
        {
            QString bindError;
            QStringList others = available;
            others.removeAll(d.name);
            if (!DerivedSignalsDialog::bindInputs(d, handler, &bindError, others))
                note(DashImportNote::Problem, QObject::tr("Derived signal %1: %2.").arg(d.name, bindError));
        }
        for (const DerivedSignal &k : known)
            if (k.name == d.name)
                note(DashImportNote::Info, QObject::tr("Derived signal %1 is already on the dashboard; that one is kept.").arg(d.name));
        result.derived.append(d);
    }
    derivedNames.clear();
    for (const DerivedSignal &d : result.derived) derivedNames << d.name;
    for (const DerivedSignal &k : known)
        if (!derivedNames.contains(k.name)) derivedNames << k.name;
}

QStringList DashLayoutImport::pollSetKeys()
{
    return {"bus", "addressing", "maxRequestRate", "items", "dtcIntervalMs", "udsEcus", "udsStatusMask", "onOpen"};
}

void DashLayoutImport::readPollSet(const QJsonValue &value)
{
    if (value.isUndefined() || value.isNull()) return;
    if (!value.isObject())
    {
        note(DashImportNote::Problem, QObject::tr("The OBD-II poll set (\"obd2\") isn't an object; left out."));
        return;
    }
    QJsonObject obj = value.toObject();
    QStringList read;
    //"pids": ["0C", "0D"]: those PIDs from every ECU
    if (obj.contains("pids"))
    {
        const QJsonValue pids = obj.take("pids");
        const QJsonArray list = pids.isArray() ? pids.toArray() : QJsonArray{pids};
        QJsonArray items = obj.value("items").toArray();
        for (const QJsonValue &pid : list)
        {
            if (pid.isObject()) items.append(pid); //an item written in the wrong list
            else items.append(QJsonObject{{"ecu", "all"}, {"pid", pid}});
        }
        obj["items"] = items;
        read << (list.size() == 1 ? QObject::tr("\"pids\" as 1 PID from all ECUs")
                                  : QObject::tr("\"pids\" as %1 PIDs from all ECUs").arg(list.size()));
    }
    //"dtcSeconds": 5 for "dtcIntervalMs": 5000
    if (obj.contains("dtcSeconds"))
    {
        const QJsonValue seconds = obj.take("dtcSeconds");
        const double s = seconds.isString() ? seconds.toString().toDouble() : seconds.toDouble();
        if (!obj.contains("dtcIntervalMs") && s > 0)
        {
            obj["dtcIntervalMs"] = qRound(s * 1000);
            read << QObject::tr("\"dtcSeconds\" as dtcIntervalMs %1").arg(qRound(s * 1000));
        }
    }
    //"ask" or "off" only: nothing a file says can start polling without asking
    if (obj.contains("onOpen"))
    {
        const QString onOpen = obj.value("onOpen").toString().trimmed().toLower();
        if (onOpen == "ask" || onOpen == "off") obj["onOpen"] = onOpen;
        else
        {
            const QJsonValue bad = obj.take("onOpen");
            note(DashImportNote::Problem,
                 QObject::tr("The OBD-II poll set's \"onOpen\": %1 left out: only \"ask\" and \"off\" are allowed, "
                             "and SavvyCAN always asks before it polls.")
                     .arg(QString::fromUtf8(QJsonDocument(QJsonArray{bad}).toJson(QJsonDocument::Compact)).mid(1).chopped(1)));
        }
    }
    OBD2PollSet::PollSet set;
    QString error;
    if (!OBD2PollSet::PollSet::fromJson(obj, &set, &error))
    {
        note(DashImportNote::Problem, QObject::tr("OBD-II poll set left out: %1").arg(error));
        return;
    }
    if (!read.isEmpty()) note(DashImportNote::Info, QObject::tr("OBD-II poll set: read %1.").arg(read.join(", ")));
    QStringList unknown;
    for (const QString &key : obj.keys())
        if (!pollSetKeys().contains(key)) unknown << key;
    if (!unknown.isEmpty())
        note(DashImportNote::Info, QObject::tr("The OBD-II poll set's %1 isn't used by this version; kept.")
                                       .arg(unknown.join(", ")));
    result.obd2 = obj;
    if (set.isEmpty()) return;
    //pasting never starts anything: the set is offered when the saved file is opened, or from Options
    note(DashImportNote::Info, QObject::tr("Polls %1 with the OBD-II Poller; you'll be asked before it starts "
                                           "(Options > OBD-II Polling...).").arg(set.describe()));
}

void DashLayoutImport::readTriggers(const QJsonArray &list)
{
    for (const QJsonValue &v : list)
    {
        if (!v.isObject()) continue;
        DashTrigger t = DashTrigger::fromJson(v.toObject());
        if (t.name.isEmpty()) t.name = QObject::tr("Trigger %1").arg(result.triggers.size() + 1);
        if (t.onFormula() && handler && !t.expression.trimmed().isEmpty())
        {
            DerivedSignal formula;
            formula.name = t.name;
            formula.expression = t.expression;
            formula.inputs = t.inputs;
            QString bindError;
            if (DerivedSignalsDialog::bindInputs(formula, handler, &bindError)) t.inputs = formula.inputs;
            else note(DashImportNote::Problem, QObject::tr("Trigger %1: %2.").arg(t.name, bindError));
        }
        if (!t.snapshotFile.isEmpty())
            note(DashImportNote::Control, QObject::tr("Trigger %1 writes snapshots to %2.").arg(t.name, t.snapshotFile));
        if (t.logging == "start")
            note(DashImportNote::Control, QObject::tr("Trigger %1 starts continuous logging to %2.").arg(t.name, t.logFile));
        result.triggers.append(t);
    }
}

void DashLayoutImport::listControl(const DashWidgetConfig &cfg, const QString &who)
{
    controls++;
    QStringList sigs, buses;
    bool noBus = false;
    for (const SignalRef &ref : cfg.signalRefs)
    {
        sigs << ref.signal;
        noBus = noBus || ref.bus < 0;
        if (ref.bus >= 0 && !buses.contains(QString::number(ref.bus))) buses << QString::number(ref.bus);
    }
    if (noBus)
        note(DashImportNote::Problem, QObject::tr("%1: no bus to send on; choose one in its Properties (Sends on bus).").arg(who));
    QString text = sigs.isEmpty() ? QObject::tr("%1 has no signal to send yet").arg(who)
                   : noBus        ? QObject::tr("%1 sends %2, once it has a bus").arg(who, sigs.join(", "))
                                  : QObject::tr("%1 sends %2 on bus %3").arg(who, sigs.join(", "), buses.join(", "));
    if (cfg.type == "periodic") text += QObject::tr(", every %1 ms once started").arg(cfg.intervalMs());
    text += cfg.confirmSend() ? QObject::tr(", asking first") : QObject::tr(", without asking first");
    text += QObject::tr(". Not armed: it sends nothing until you click Arm Controls.");
    note(DashImportNote::Control, text);
}

QString DashLayoutImport::summary() const
{
    int pages = result.pages.size();
    QString text;
    if (shape == "whole")
        text = QObject::tr("Read a whole dashboard: %1, %2")
                   .arg(plural(pages, QObject::tr("page"), QObject::tr("pages")), plural(widgets, QObject::tr("widget"), QObject::tr("widgets")));
    else if (shape == "pages")
        text = QObject::tr("Read %1 with %2")
                   .arg(plural(pages, QObject::tr("page"), QObject::tr("pages")), plural(widgets, QObject::tr("widget"), QObject::tr("widgets")));
    else if (shape == "page")
        text = QObject::tr("Read one page with %1").arg(plural(widgets, QObject::tr("widget"), QObject::tr("widgets")));
    else
        text = QObject::tr("Read %1").arg(plural(widgets, QObject::tr("widget"), QObject::tr("widgets")));
    if (!result.derived.isEmpty())
        text += QObject::tr(", %1").arg(plural(result.derived.size(), QObject::tr("derived signal"), QObject::tr("derived signals")));
    if (!result.triggers.isEmpty())
        text += QObject::tr(", %1").arg(plural(result.triggers.size(), QObject::tr("trigger"), QObject::tr("triggers")));
    text += ".";
    bool problems = false;
    for (const DashImportNote &n : noteList) problems = problems || n.kind == DashImportNote::Problem;
    if (!problems) text += QObject::tr(" Nothing needed fixing.");
    return text;
}

QString DashLayoutImport::reportText() const
{
    if (!error.isEmpty()) return error;
    QStringList lines{summary()};
    for (DashImportNote::Kind kind : {DashImportNote::Problem, DashImportNote::Control, DashImportNote::Info})
        for (const DashImportNote &n : noteList)
            if (n.kind == kind) lines << QString::fromUtf8("• ") + n.text;
    return lines.join("\n");
}
