#ifndef DASHLAYOUT_H
#define DASHLAYOUT_H

#include <QColor>
#include <QJsonObject>
#include <QList>
#include <algorithm>
#include <QPoint>
#include <QRect>
#include <QStringList>
#include "signalref.h"

//What a dashboard file (.sdash, JSON) holds: pages of widgets placed on a grid of cells. Kept apart from the
//widgets themselves so files can be read, checked and written without any GUI.

struct DashZone
{
    double from = 0.0; //inclusive at both ends
    double to = 0.0;
    QColor colour;
    bool operator==(const DashZone &o) const { return from == o.from && to == o.to && colour == o.colour; }
};

struct DashWidgetConfig
{
    QString type = "value";
    int x = 0, y = 0;      //top left cell
    int w = 3, h = 2;      //size in cells
    QString title;         //empty: the signal name
    QList<SignalRef> signalRefs;
    int staleMs = 2000;    //greyed out when its value is older than this; 0 = never
    QJsonObject extra;     //type-specific settings, and fields this version doesn't know, written back as they were

    QRect rect() const { return QRect(x, y, w, h); }
    void setRect(const QRect &r) { x = r.x(); y = r.y(); w = r.width(); h = r.height(); }

    //type-specific settings (stored in extra)
    int decimals() const { return extra.value("decimals").toInt(-1); }   //-1 = from the DBC factor
    void setDecimals(int d) { extra["decimals"] = d; }
    bool showUnit() const { return extra.value("showUnit").toBool(true); }
    void setShowUnit(bool show) { extra["showUnit"] = show; }
    QString unitOverride() const { return extra.value("unit").toString(); } //empty = the DBC's unit
    void setUnitOverride(const QString &unit);

    //colour zones: value, gauge and bar colour the value; an indicator lights in the zone's colour
    QList<DashZone> zones() const;
    void setZones(const QList<DashZone> &zones);

    //gauge and bar range; without one, the DBC's (see DashFormat::range)
    bool hasRange() const { return extra.contains("min") && extra.contains("max"); }
    double rangeMin() const { return extra.value("min").toDouble(0.0); }
    double rangeMax() const { return extra.value("max").toDouble(100.0); }
    void setRange(double min, double max) { extra["min"] = min; extra["max"] = max; }
    void clearRange() { extra.remove("min"); extra.remove("max"); }

    bool smooth() const { return extra.value("smooth").toBool(true); } //gauge needle and bar ease to new values
    void setSmooth(bool on) { extra["smooth"] = on; }
    int sweep() const { return std::clamp(extra.value("sweep").toInt(240), 90, 330); } //gauge dial, degrees
    void setSweep(int degrees) { extra["sweep"] = std::clamp(degrees, 90, 330); }
    bool vertical() const { return extra.value("orientation").toString() == "vertical"; } //bar
    void setVertical(bool v) { extra["orientation"] = v ? "vertical" : "horizontal"; }
    QColor litColour() const; //indicator lit without zones; default green
    void setLitColour(const QColor &colour);
    bool showValue() const { return extra.value("showValue").toBool(true); } //indicator text under the lamp
    void setShowValue(bool show) { extra["showValue"] = show; }
    //graph time span; a statistic's too (60 s unless set)
    //DTC list: only codes still present, and which kinds ("all", "obd", "uds")
    bool presentOnly() const { return extra.value("presentOnly").toBool(false); }
    void setPresentOnly(bool on) { extra["presentOnly"] = on; }
    QString dtcSource() const { return extra.value("dtcSource").toString("all"); }
    void setDtcSource(const QString &source) { extra["dtcSource"] = source; }
    //event log: what it lists
    bool showTriggerEvents() const { return extra.value("triggerEvents").toBool(true); }
    void setShowTriggerEvents(bool on) { extra["triggerEvents"] = on; }
    bool showDtcEvents() const { return extra.value("dtcEvents").toBool(true); }
    void setShowDtcEvents(bool on) { extra["dtcEvents"] = on; }
    int windowSeconds() const
    {
        return std::clamp(extra.value("seconds").toInt(type == "stats" ? 60 : 30), 1, 3600);
    }
    void setWindowSeconds(int s) { extra["seconds"] = std::clamp(s, 1, 3600); }

    QJsonObject toJson() const;
    static DashWidgetConfig fromJson(const QJsonObject &obj);
};

//A signal worked out from others with a formula ("Pack_V * Pack_I / 1000"). Each name in the formula is tied
//to a DBC signal when the formula is written, so it keeps meaning the same signal however the files change.
struct DerivedInput
{
    QString name; //as written in the formula
    SignalRef ref;
    bool operator==(const DerivedInput &o) const { return name == o.name && ref == o.ref; }
};

struct DerivedSignal
{
    QString name;
    QString expression;
    QString unit;
    QList<DerivedInput> inputs;
    bool hasRange = false; //gauges and bars use it like a DBC range
    double min = 0.0, max = 100.0;
    QJsonObject extra;

    SignalRef ref() const { return SignalRef::derivedSignal(name); }
    QJsonObject toJson() const;
    static DerivedSignal fromJson(const QJsonObject &obj);
    bool operator==(const DerivedSignal &o) const
    {
        return name == o.name && expression == o.expression && unit == o.unit && inputs == o.inputs
            && hasRange == o.hasRange && min == o.min && max == o.max;
    }
};

//A trigger: when its condition becomes true, it acts. The condition is a formula over DBC signals (true when not 0),
//or a DTC appearing in the dashboard's DTC list. Saved in the .sdash file ("triggers").
struct DashTrigger
{
    QString name;
    bool enabled = true;
    bool onDtc = false;            //the condition is a DTC appearing, not a formula
    QString expression;            //formula: true while it isn't 0
    QList<DerivedInput> inputs;    //the formula's names tied to signals, as for derived signals
    QString dtcPattern;            //codes to watch: empty for any, or "P03*, U0100" (* and ? wildcards)
    bool dtcNewOnly = false;       //only codes not seen before (otherwise also ones that come back)
    bool whileTrue = false;        //act on every check while true (at most once a second), not once as it becomes true
    int holdMs = 0;                //true for this long before it acts
    int cooldownMs = 0;            //not again for this long after acting

    bool alert = true;             //a banner, an entry in the event log
    QString severity = "warning";  //info, warning, alarm
    QString message;               //empty: the name
    int alertSeconds = 0;          //the banner goes after this long; 0: until acknowledged
    bool sound = false;
    bool flash = true;             //flash the widgets showing the condition's signals (or the DTC lists)
    bool marker = false;           //a marker in the log notes
    QString showPage;              //switch to this page; empty: stay
    QString snapshotFile;          //append every dashboard signal's value to this CSV; empty: none
    QString logging;               //"start" or "stop" continuous logging; empty: neither
    QString logFile;               //where "start" logs to
    QJsonObject extra;

    QString alertText() const { return message.isEmpty() ? name : message; }
    QJsonObject toJson() const;
    static DashTrigger fromJson(const QJsonObject &obj);
    bool operator==(const DashTrigger &o) const { return toJson() == o.toJson(); }
};

struct DashPage
{
    QString name;
    int columns = 12;
    QList<DashWidgetConfig> widgets;
    QJsonObject extra;

    QJsonObject toJson() const;
    static DashPage fromJson(const QJsonObject &obj);
};

struct DashLayout
{
    static constexpr int FormatVersion = 1;
    static constexpr int MinColumns = 1;
    static constexpr int MaxColumns = 48;
    static constexpr const char *FormatName = "savvycan-dashboard";

    QStringList dbcFiles; //DBC files the signals come from, written on save so a missing one can be named
    QList<DashPage> pages;
    QList<DerivedSignal> derived;
    QJsonObject dtc; //DTC settings (DtcSettings::toJson); empty for the defaults
    QList<DashTrigger> triggers;
    QJsonObject extra;

    static DashLayout blank(); //one empty page

    QStringList usedDbcFiles() const; //from the signals and derived signals' inputs, sorted, without duplicates
    QList<SignalRef> allSignals() const; //what the widgets show

    QByteArray toJson() const;
    bool fromJson(const QByteArray &data, QString *error);
    bool save(const QString &path, QString *error) const;
    bool load(const QString &path, QString *error);
};

//Placing widgets on a page's grid
namespace DashGrid
{
    QRect clampToColumns(const QRect &r, int columns); //keeps it on the page, at least 1x1
    bool overlapsAny(const QList<DashWidgetConfig> &widgets, const QRect &r, int ignoreIndex = -1);
    QPoint findFreeSpot(const QList<DashWidgetConfig> &widgets, int w, int h, int columns); //first free, row by row
    int rowsUsed(const QList<DashWidgetConfig> &widgets);
}

#endif // DASHLAYOUT_H
