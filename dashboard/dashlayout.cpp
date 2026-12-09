#include "dashlayout.h"
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QObject>
#include <QSaveFile>
#include <QHash>
#include <QVector>
#include <algorithm>
#include <functional>

namespace {
//fields read into named members; everything else stays in extra
const QStringList widgetKeys = {"type", "x", "y", "w", "h", "title", "signals", "staleMs"};
const QStringList pageKeys = {"name", "columns", "widgets"};
const QStringList layoutKeys = {"format", "version", "dbcFiles", "pages", "derived", "dtc", "triggers", "obd2"};
const QStringList derivedKeys = {"name", "expression", "unit", "inputs", "min", "max"};
const QStringList triggerKeys = {"name", "enabled", "condition", "expression", "inputs", "dtcPattern", "dtcNewOnly",
                                  "missingMessage", "missingPeriods", "missingExpectedMs",
                                  "when", "holdMs", "cooldownMs", "alert", "severity", "message", "alertSeconds",
                                  "sound", "flash", "marker", "showPage", "snapshotFile", "logging", "logFile"};

QJsonObject without(const QJsonObject &obj, const QStringList &keys)
{
    QJsonObject rest = obj;
    for (const QString &key : keys) rest.remove(key);
    return rest;
}

void mergeInto(QJsonObject &obj, const QJsonObject &extra)
{
    for (auto it = extra.constBegin(); it != extra.constEnd(); ++it)
    {
        if (!obj.contains(it.key())) obj.insert(it.key(), it.value());
    }
}
}

void DashWidgetConfig::setUnitOverride(const QString &unit)
{
    if (unit.isEmpty()) extra.remove("unit");
    else extra["unit"] = unit;
}

QList<DashZone> DashWidgetConfig::zones() const
{
    QList<DashZone> list;
    for (const QJsonValue &v : extra.value("zones").toArray())
    {
        QJsonObject obj = v.toObject();
        DashZone zone;
        zone.from = obj.value("from").toDouble();
        zone.to = obj.value("to").toDouble();
        zone.colour = QColor(obj.value("colour").toString());
        if (!zone.colour.isValid()) continue;
        if (zone.to < zone.from) std::swap(zone.from, zone.to);
        list.append(zone);
    }
    return list;
}

void DashWidgetConfig::setZones(const QList<DashZone> &zones)
{
    if (zones.isEmpty())
    {
        extra.remove("zones");
        return;
    }
    QJsonArray list;
    for (const DashZone &zone : zones)
    {
        QJsonObject obj;
        obj["from"] = std::min(zone.from, zone.to);
        obj["to"] = std::max(zone.from, zone.to);
        obj["colour"] = zone.colour.name();
        list.append(obj);
    }
    extra["zones"] = list;
}

QColor DashWidgetConfig::litColour() const
{
    QColor colour(extra.value("litColour").toString());
    return colour.isValid() ? colour : QColor(0x2e, 0xb8, 0x4b);
}

void DashWidgetConfig::setLitColour(const QColor &colour)
{
    extra["litColour"] = colour.name();
}

void DashWidgetConfig::setMessageRef(const MessageRef &ref)
{
    if (ref.isValid()) extra["message"] = ref.toJson();
    else extra.remove("message");
}

QString DashWidgetConfig::textAlign() const
{
    const QString align = extra.value("align").toString();
    return align == "left" || align == "right" ? align : QStringLiteral("center");
}

void DashWidgetConfig::setTextAlign(const QString &align)
{
    if (align == "left" || align == "right") extra["align"] = align;
    else extra.remove("align");
}

QColor DashWidgetConfig::labelColour() const
{
    return QColor(extra.value("textColour").toString());
}

void DashWidgetConfig::setLabelColour(const QColor &colour)
{
    if (colour.isValid()) extra["textColour"] = colour.name();
    else extra.remove("textColour");
}

void DashWidgetConfig::setSignalPattern(const QString &pattern)
{
    if (pattern.trimmed().isEmpty()) extra.remove("pattern");
    else extra["pattern"] = pattern.trimmed();
}

QStringList DashWidgetConfig::bitLabels() const
{
    QStringList labels;
    for (const QJsonValue &v : extra.value("labels").toArray()) labels.append(v.toString());
    return labels;
}

void DashWidgetConfig::setBitLabels(const QStringList &labels)
{
    QStringList trimmed = labels;
    while (!trimmed.isEmpty() && trimmed.last().trimmed().isEmpty()) trimmed.removeLast();
    if (trimmed.isEmpty())
    {
        extra.remove("labels");
        return;
    }
    QJsonArray list;
    for (const QString &label : trimmed) list.append(label.trimmed());
    extra["labels"] = list;
}

QJsonObject DashWidgetConfig::toJson() const
{
    QJsonObject obj;
    obj["type"] = type;
    obj["x"] = x;
    obj["y"] = y;
    obj["w"] = w;
    obj["h"] = h;
    if (!title.isEmpty()) obj["title"] = title;
    QJsonArray sigs;
    for (const SignalRef &ref : signalRefs) sigs.append(ref.toJson());
    obj["signals"] = sigs;
    obj["staleMs"] = staleMs;
    mergeInto(obj, extra);
    return obj;
}

DashWidgetConfig DashWidgetConfig::fromJson(const QJsonObject &obj)
{
    DashWidgetConfig cfg;
    cfg.type = obj.value("type").toString("value");
    cfg.x = std::max(0, obj.value("x").toInt(0));
    cfg.y = std::max(0, obj.value("y").toInt(0));
    cfg.w = std::max(1, obj.value("w").toInt(3));
    cfg.h = std::max(1, obj.value("h").toInt(2));
    cfg.title = obj.value("title").toString();
    for (const QJsonValue &v : obj.value("signals").toArray())
    {
        SignalRef ref = SignalRef::fromJson(v.toObject());
        if (ref.isValid()) cfg.signalRefs.append(ref);
    }
    cfg.staleMs = std::max(0, obj.value("staleMs").toInt(2000));
    cfg.extra = without(obj, widgetKeys);
    return cfg;
}

QJsonObject DerivedSignal::toJson() const
{
    QJsonObject obj;
    obj["name"] = name;
    obj["expression"] = expression;
    if (!unit.isEmpty()) obj["unit"] = unit;
    QJsonArray list;
    for (const DerivedInput &input : inputs)
    {
        QJsonObject in = input.ref.toJson();
        in["name"] = input.name;
        list.append(in);
    }
    obj["inputs"] = list;
    if (hasRange)
    {
        obj["min"] = min;
        obj["max"] = max;
    }
    mergeInto(obj, extra);
    return obj;
}

QStringList DerivedSignal::evaluationOrder(const QList<DerivedSignal> &list, QList<QStringList> *loops)
{
    //Tarjan's strongly connected components: each comes out after every component it uses
    QHash<QString, int> index;
    for (int i = 0; i < list.size(); i++)
        if (!list[i].name.isEmpty() && !index.contains(list[i].name)) index.insert(list[i].name, i);
    const int n = int(list.size());
    QVector<QVector<int>> uses(n);
    QVector<bool> selfUse(n, false);
    for (int i = 0; i < n; i++)
    {
        if (index.value(list[i].name, -1) != i) continue; //nameless, or a second one of that name
        for (const DerivedInput &in : list[i].inputs)
        {
            if (!in.ref.derived) continue;
            const int j = index.value(in.ref.signal, -1);
            if (j < 0) continue;
            if (j == i) selfUse[i] = true;
            else if (!uses[i].contains(j)) uses[i].append(j);
        }
    }
    QVector<int> order(n, -1), low(n, 0);
    QVector<bool> onStack(n, false);
    QVector<int> stack;
    int counter = 0;
    QStringList result;
    if (loops) loops->clear();
    std::function<void(int)> visit = [&](int v) {
        order[v] = low[v] = counter++;
        stack.append(v);
        onStack[v] = true;
        for (int w : uses[v])
        {
            if (order[w] < 0)
            {
                visit(w);
                low[v] = std::min(low[v], low[w]);
            }
            else if (onStack[w]) low[v] = std::min(low[v], order[w]);
        }
        if (low[v] != order[v]) return;
        QVector<int> component;
        int w;
        do
        {
            w = stack.takeLast();
            onStack[w] = false;
            component.append(w);
        } while (w != v);
        if (component.size() == 1 && !selfUse[v]) result.append(list[v].name);
        else if (loops)
        {
            std::sort(component.begin(), component.end());
            QStringList names;
            for (int c : component) names << list[c].name;
            loops->append(names);
        }
    };
    for (int i = 0; i < n; i++)
        if (index.value(list[i].name, -1) == i && order[i] < 0) visit(i);
    return result;
}

DerivedSignal DerivedSignal::fromJson(const QJsonObject &obj)
{
    DerivedSignal d;
    d.name = obj.value("name").toString().trimmed();
    d.expression = obj.value("expression").toString();
    d.unit = obj.value("unit").toString();
    for (const QJsonValue &v : obj.value("inputs").toArray())
    {
        QJsonObject in = v.toObject();
        DerivedInput input;
        input.name = in.value("name").toString();
        input.ref = SignalRef::fromJson(in);
        if (!input.name.isEmpty() && input.ref.isValid() && !input.ref.derived) d.inputs.append(input);
    }
    d.hasRange = obj.contains("min") && obj.contains("max");
    if (d.hasRange)
    {
        d.min = obj.value("min").toDouble();
        d.max = obj.value("max").toDouble();
    }
    d.extra = without(obj, derivedKeys);
    return d;
}

QJsonObject DashTrigger::toJson() const
{
    QJsonObject obj;
    obj["name"] = name;
    obj["enabled"] = enabled;
    obj["condition"] = onDtc ? "dtc" : onMissing ? "missing" : "formula";
    if (onDtc)
    {
        obj["dtcPattern"] = dtcPattern;
        obj["dtcNewOnly"] = dtcNewOnly;
    }
    else if (onMissing)
    {
        obj["missingMessage"] = missingMessage.toJson();
        obj["missingPeriods"] = missingPeriods;
        obj["missingExpectedMs"] = missingExpectedMs;
    }
    else
    {
        obj["expression"] = expression;
        QJsonArray list;
        for (const DerivedInput &input : inputs)
        {
            QJsonObject in = input.ref.toJson();
            in["name"] = input.name;
            list.append(in);
        }
        obj["inputs"] = list;
    }
    obj["when"] = whileTrue ? "while" : "becomes";
    obj["holdMs"] = holdMs;
    obj["cooldownMs"] = cooldownMs;
    obj["alert"] = alert;
    obj["severity"] = severity;
    if (!message.isEmpty()) obj["message"] = message;
    obj["alertSeconds"] = alertSeconds;
    obj["sound"] = sound;
    obj["flash"] = flash;
    obj["marker"] = marker;
    if (!showPage.isEmpty()) obj["showPage"] = showPage;
    if (!snapshotFile.isEmpty()) obj["snapshotFile"] = snapshotFile;
    if (!logging.isEmpty()) obj["logging"] = logging;
    if (!logFile.isEmpty()) obj["logFile"] = logFile;
    mergeInto(obj, extra);
    return obj;
}

DashTrigger DashTrigger::fromJson(const QJsonObject &obj)
{
    DashTrigger t;
    t.name = obj.value("name").toString().trimmed();
    t.enabled = obj.value("enabled").toBool(true);
    t.onDtc = obj.value("condition").toString() == "dtc";
    t.onMissing = obj.value("condition").toString() == "missing";
    t.missingMessage = MessageRef::fromJson(obj.value("missingMessage").toObject());
    t.missingPeriods = std::clamp(obj.value("missingPeriods").toInt(3), 1, 100);
    t.missingExpectedMs = std::clamp(obj.value("missingExpectedMs").toInt(0), 0, 3600000);
    t.expression = obj.value("expression").toString();
    for (const QJsonValue &v : obj.value("inputs").toArray())
    {
        QJsonObject in = v.toObject();
        DerivedInput input;
        input.name = in.value("name").toString();
        input.ref = SignalRef::fromJson(in);
        if (!input.name.isEmpty() && input.ref.isValid() && !input.ref.derived) t.inputs.append(input);
    }
    t.dtcPattern = obj.value("dtcPattern").toString();
    t.dtcNewOnly = obj.value("dtcNewOnly").toBool(false);
    t.whileTrue = obj.value("when").toString() == "while";
    t.holdMs = std::clamp(obj.value("holdMs").toInt(0), 0, 3600000);
    t.cooldownMs = std::clamp(obj.value("cooldownMs").toInt(0), 0, 86400000);
    t.alert = obj.value("alert").toBool(true);
    t.severity = obj.value("severity").toString("warning");
    if (t.severity != "info" && t.severity != "alarm") t.severity = "warning";
    t.message = obj.value("message").toString();
    t.alertSeconds = std::clamp(obj.value("alertSeconds").toInt(0), 0, 86400);
    t.sound = obj.value("sound").toBool(false);
    t.flash = obj.value("flash").toBool(true);
    t.marker = obj.value("marker").toBool(false);
    t.showPage = obj.value("showPage").toString();
    t.snapshotFile = obj.value("snapshotFile").toString();
    t.logging = obj.value("logging").toString();
    if (t.logging != "start" && t.logging != "stop") t.logging.clear();
    t.logFile = obj.value("logFile").toString();
    t.extra = without(obj, triggerKeys);
    return t;
}

QJsonObject DashPage::toJson() const
{
    QJsonObject obj;
    obj["name"] = name;
    obj["columns"] = columns;
    QJsonArray list;
    for (const DashWidgetConfig &w : widgets) list.append(w.toJson());
    obj["widgets"] = list;
    mergeInto(obj, extra);
    return obj;
}

DashPage DashPage::fromJson(const QJsonObject &obj)
{
    DashPage page;
    page.name = obj.value("name").toString();
    page.columns = std::clamp(obj.value("columns").toInt(12), int(DashLayout::MinColumns), int(DashLayout::MaxColumns));
    for (const QJsonValue &v : obj.value("widgets").toArray())
    {
        if (!v.isObject()) continue;
        DashWidgetConfig cfg = DashWidgetConfig::fromJson(v.toObject());
        cfg.setRect(DashGrid::clampToColumns(cfg.rect(), page.columns));
        page.widgets.append(cfg);
    }
    page.extra = without(obj, pageKeys);
    return page;
}

DashLayout DashLayout::blank()
{
    DashLayout layout;
    DashPage page;
    page.name = QObject::tr("Page 1");
    layout.pages.append(page);
    return layout;
}

QList<SignalRef> DashLayout::allSignals() const
{
    QList<SignalRef> list;
    for (const DashPage &page : pages)
        for (const DashWidgetConfig &w : page.widgets)
            for (const SignalRef &ref : w.signalRefs)
                if (!list.contains(ref)) list.append(ref);
    return list;
}

QStringList DashLayout::usedDbcFiles() const
{
    QStringList files;
    QList<SignalRef> refs = allSignals();
    for (const DerivedSignal &d : derived)
        for (const DerivedInput &input : d.inputs) refs.append(input.ref);
    for (const DashTrigger &t : triggers)
        for (const DerivedInput &input : t.inputs) refs.append(input.ref);
    for (const SignalRef &ref : refs)
    {
        if (ref.derived) continue;
        bool have = false;
        for (const QString &f : files) have = have || f.compare(ref.file, Qt::CaseInsensitive) == 0;
        if (!have) files.append(ref.file);
    }
    files.sort(Qt::CaseInsensitive);
    return files;
}

QByteArray DashLayout::toJson() const
{
    QJsonObject obj;
    obj["format"] = FormatName;
    obj["version"] = FormatVersion;
    obj["dbcFiles"] = QJsonArray::fromStringList(dbcFiles);
    QJsonArray list;
    for (const DashPage &page : pages) list.append(page.toJson());
    obj["pages"] = list;
    if (!dtc.isEmpty()) obj["dtc"] = dtc;
    if (!obd2.isEmpty()) obj["obd2"] = obd2;
    if (!triggers.isEmpty())
    {
        QJsonArray list;
        for (const DashTrigger &t : triggers) list.append(t.toJson());
        obj["triggers"] = list;
    }
    if (!derived.isEmpty())
    {
        QJsonArray formulas;
        for (const DerivedSignal &d : derived) formulas.append(d.toJson());
        obj["derived"] = formulas;
    }
    mergeInto(obj, extra);
    return QJsonDocument(obj).toJson(QJsonDocument::Indented);
}

bool DashLayout::fromJson(const QByteArray &data, QString *error)
{
    QJsonParseError parseError;
    QJsonDocument doc = QJsonDocument::fromJson(data, &parseError);
    if (doc.isNull() || !doc.isObject())
    {
        if (error) *error = QObject::tr("Not a dashboard file: %1").arg(parseError.errorString());
        return false;
    }
    QJsonObject obj = doc.object();
    if (obj.value("format").toString() != FormatName)
    {
        if (error) *error = QObject::tr("Not a SavvyCAN dashboard file.");
        return false;
    }
    int version = obj.value("version").toInt(0);
    if (version < 1)
    {
        if (error) *error = QObject::tr("The dashboard file has no format version.");
        return false;
    }
    if (version > FormatVersion)
    {
        if (error) *error = QObject::tr("This dashboard was saved by a newer SavvyCAN (format version %1). "
                                        "This version reads version %2.").arg(version).arg(FormatVersion);
        return false;
    }

    DashLayout loaded;
    for (const QJsonValue &v : obj.value("dbcFiles").toArray()) loaded.dbcFiles.append(v.toString());
    for (const QJsonValue &v : obj.value("pages").toArray())
    {
        if (v.isObject()) loaded.pages.append(DashPage::fromJson(v.toObject()));
    }
    if (loaded.pages.isEmpty()) loaded.pages = blank().pages;
    for (const QJsonValue &v : obj.value("derived").toArray())
    {
        if (!v.isObject()) continue;
        DerivedSignal d = DerivedSignal::fromJson(v.toObject());
        bool taken = false;
        for (const DerivedSignal &other : loaded.derived) taken = taken || other.name == d.name;
        if (!d.name.isEmpty() && !taken) loaded.derived.append(d); //names are what widgets refer to them by
    }
    loaded.dtc = obj.value("dtc").toObject();
    loaded.obd2 = obj.value("obd2").toObject();
    for (const QJsonValue &v : obj.value("triggers").toArray())
        if (v.isObject()) loaded.triggers.append(DashTrigger::fromJson(v.toObject()));
    loaded.extra = without(obj, layoutKeys);
    *this = loaded;
    return true;
}

bool DashLayout::save(const QString &path, QString *error) const
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
    {
        if (error) *error = file.errorString();
        return false;
    }
    file.write(toJson());
    if (!file.commit())
    {
        if (error) *error = file.errorString();
        return false;
    }
    return true;
}

bool DashLayout::load(const QString &path, QString *error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
    {
        if (error) *error = file.errorString();
        return false;
    }
    return fromJson(file.readAll(), error);
}

namespace DashGrid
{
QRect clampToColumns(const QRect &r, int columns)
{
    columns = std::max(1, columns);
    int w = std::clamp(r.width(), 1, columns);
    int h = std::max(1, r.height());
    int x = std::clamp(r.x(), 0, columns - w);
    int y = std::max(0, r.y());
    return QRect(x, y, w, h);
}

bool overlapsAny(const QList<DashWidgetConfig> &widgets, const QRect &r, int ignoreIndex)
{
    for (int i = 0; i < widgets.count(); i++)
    {
        if (i == ignoreIndex) continue;
        if (widgets[i].rect().intersects(r)) return true;
    }
    return false;
}

QPoint findFreeSpot(const QList<DashWidgetConfig> &widgets, int w, int h, int columns)
{
    columns = std::max(1, columns);
    w = std::clamp(w, 1, columns);
    h = std::max(1, h);
    int lastRow = rowsUsed(widgets);
    for (int y = 0; y <= lastRow; y++)
    {
        for (int x = 0; x + w <= columns; x++)
        {
            if (!overlapsAny(widgets, QRect(x, y, w, h))) return QPoint(x, y);
        }
    }
    return QPoint(0, lastRow);
}

int rowsUsed(const QList<DashWidgetConfig> &widgets)
{
    int rows = 0;
    for (const DashWidgetConfig &w : widgets) rows = std::max(rows, w.y + w.h);
    return rows;
}
}

void DashWidgetConfig::setReleaseValue(const QString &v)
{
    if (v.trimmed().isEmpty()) extra.remove("releaseValue");
    else extra["releaseValue"] = v.trimmed();
}

QStringList DashWidgetConfig::sendValues() const
{
    QStringList values;
    for (const QJsonValue &v : extra.value("values").toArray()) values.append(v.toString());
    return values;
}

void DashWidgetConfig::setSendValues(const QStringList &values)
{
    QJsonArray array;
    for (const QString &v : values) array.append(v.trimmed());
    extra["values"] = array;
}
