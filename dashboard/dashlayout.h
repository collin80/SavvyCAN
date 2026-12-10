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
    bool showControlEvents() const { return extra.value("controlEvents").toBool(true); } //frames sent, arming
    void setShowControlEvents(bool on) { extra["controlEvents"] = on; }
    //controls (button, toggle): the values they send, as a number ("12.5") or a value-table name ("On"). A button
    //sends pressValue on a click; with a releaseValue it sends pressValue while held and releaseValue on release.
    //A toggle sends onValue and offValue in turn. confirmSend: ask before each send (a held button: once per arming).
    QString pressValue() const { return extra.value("pressValue").toString("1"); }
    void setPressValue(const QString &v) { extra["pressValue"] = v.trimmed(); }
    QString releaseValue() const { return extra.value("releaseValue").toString(); }
    void setReleaseValue(const QString &v);
    QString onValue() const { return extra.value("onValue").toString("1"); }
    void setOnValue(const QString &v) { extra["onValue"] = v.trimmed(); }
    QString offValue() const { return extra.value("offValue").toString("0"); }
    void setOffValue(const QString &v) { extra["offValue"] = v.trimmed(); }
    bool confirmSend() const { return extra.value("confirm").toBool(true); }
    void setConfirmSend(bool on) { extra["confirm"] = on; }
    //slider and number box: the range is the one above (else the DBC's); the step (0: the DBC's factor); whether
    //they send once when let go or keep sending holdRate times a second while held (at most 10, a control's limit)
    double step() const { return std::max(0.0, extra.value("step").toDouble(0.0)); }
    void setStep(double s) { if (s > 0.0) extra["step"] = s; else extra.remove("step"); }
    bool sendWhileHeld() const { return extra.value("sendWhileHeld").toBool(false); }
    void setSendWhileHeld(bool on) { extra["sendWhileHeld"] = on; }
    int holdRate() const { return std::clamp(extra.value("holdRate").toInt(5), 1, 10); }
    void setHoldRate(int perSecond) { extra["holdRate"] = std::clamp(perSecond, 1, 10); }
    //keep-alive: how often it sends (100 ms at the least, a control's limit) and a value for each of its signals,
    //in the order of signalRefs; a blank value leaves that signal as the base has it
    int intervalMs() const { return std::clamp(extra.value("intervalMs").toInt(500), 100, 60000); }
    void setIntervalMs(int ms) { extra["intervalMs"] = std::clamp(ms, 100, 60000); }
    QStringList sendValues() const;
    void setSendValues(const QStringList &values);
    bool isControl() const { return isControlType(type); }
    static bool isControlType(const QString &t)
    {
        return t == "button" || t == "toggle" || t == "slider" || t == "numberbox" || t == "periodic";
    }
    int windowSeconds() const
    {
        const int fallback = type == "stats" || type == "histogram" ? 60 : type == "msgrate" || type == "xy" ? 10 : 30;
        return std::clamp(extra.value("seconds").toInt(fallback), 1, 3600);
    }
    void setWindowSeconds(int s) { extra["seconds"] = std::clamp(s, 1, 3600); }

    //raw message and message rate: the message they look at
    MessageRef messageRef() const { return MessageRef::fromJson(extra.value("message").toObject()); }
    void setMessageRef(const MessageRef &ref);
    //raw message: "bits" (a grid) or "hex"; how long a changed bit stays lit; bit 7 or bit 0 on the left
    bool hexView() const { return extra.value("view").toString() == "hex"; }
    void setHexView(bool hex) { extra["view"] = hex ? "hex" : "bits"; }
    int fadeMs() const { return std::clamp(extra.value("fadeMs").toInt(1500), 0, 10000); }
    void setFadeMs(int ms) { extra["fadeMs"] = std::clamp(ms, 0, 10000); }
    bool lsbFirst() const { return extra.value("bitOrder").toString() == "lsb"; }
    void setLsbFirst(bool lsb) { extra["bitOrder"] = lsb ? "lsb" : "msb"; }
    //message rate: missing after this many periods without a frame; the period expected (0: the average seen)
    int missingPeriods() const { return std::clamp(extra.value("missingPeriods").toInt(3), 1, 100); }
    void setMissingPeriods(int n) { extra["missingPeriods"] = std::clamp(n, 1, 100); }
    int expectedMs() const { return std::clamp(extra.value("expectedMs").toInt(0), 0, 3600000); }
    void setExpectedMs(int ms) { extra["expectedMs"] = std::clamp(ms, 0, 3600000); }
    //cell grid: the pattern its signals were picked by ("Cell_V_*", "BMS_Cells.*"); empty: picked one by one
    QString signalPattern() const { return extra.value("pattern").toString(); }
    void setSignalPattern(const QString &pattern);
    //XY plot: the X axis range (the Y axis uses the range above); fitted to the points without one
    bool hasXRange() const { return extra.contains("xMin") && extra.contains("xMax"); }
    double xRangeMin() const { return extra.value("xMin").toDouble(0.0); }
    double xRangeMax() const { return extra.value("xMax").toDouble(100.0); }
    void setXRange(double min, double max) { extra["xMin"] = min; extra["xMax"] = max; }
    void clearXRange() { extra.remove("xMin"); extra.remove("xMax"); }
    //histogram: width of each bin; 0 fits them to the values
    double binWidth() const { return std::max(0.0, extra.value("binWidth").toDouble(0.0)); }
    void setBinWidth(double w) { if (w > 0.0) extra["binWidth"] = w; else extra.remove("binWidth"); }
    //bit flags: a label per bit or signal (empty: from the DBC), lit when 0, lamps per row (0: fitted; cell grid too)
    QStringList bitLabels() const;
    void setBitLabels(const QStringList &labels);
    bool activeLow() const { return extra.value("activeLow").toBool(false); }
    void setActiveLow(bool on) { extra["activeLow"] = on; }
    int flagColumns() const { return std::clamp(extra.value("columns").toInt(0), 0, 32); }
    void setFlagColumns(int n) { extra["columns"] = std::clamp(n, 0, 32); }
    //label: its text, size in pixels (0: as large as fits), alignment ("left", "center", "right") and colour
    //(invalid: the theme's text colour)
    QString labelText() const { return extra.value("text").toString(); }
    void setLabelText(const QString &text) { extra["text"] = text; }
    int textSize() const { return std::clamp(extra.value("textSize").toInt(0), 0, 400); }
    void setTextSize(int px) { if (px > 0) extra["textSize"] = std::clamp(px, 1, 400); else extra.remove("textSize"); }
    QString textAlign() const;
    void setTextAlign(const QString &align);
    QColor labelColour() const;
    void setLabelColour(const QColor &colour);
    //value widget: a small line of the last windowSeconds() under the number
    bool sparkline() const { return extra.value("sparkline").toBool(false); }
    void setSparkline(bool on) { if (on) extra["sparkline"] = true; else extra.remove("sparkline"); }
    //compass: N, E, S, W round the ring (else degrees)
    bool compassPoints() const { return extra.value("compassPoints").toBool(true); }
    void setCompassPoints(bool on) { extra["compassPoints"] = on; }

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

    //A derived signal can use others. The order to work them out in: each after the derived signals it uses. Those
    //in a loop (a formula that uses its own signal, directly or through others) are left out, and each loop is
    //listed in loops, its names in the order of the list. Inputs naming a derived signal not in the list are ignored.
    static QStringList evaluationOrder(const QList<DerivedSignal> &list, QList<QStringList> *loops = nullptr);
};

//A trigger: when its condition becomes true, it acts. The condition is a formula over DBC signals (true when not 0),
//a DTC appearing in the dashboard's DTC list, or a message missing. Saved in the .sdash file ("triggers").
struct DashTrigger
{
    QString name;
    bool enabled = true;
    bool onDtc = false;            //the condition is a DTC appearing, not a formula
    QString expression;            //formula: true while it isn't 0
    QList<DerivedInput> inputs;    //the formula's names tied to signals, as for derived signals
    QString dtcPattern;            //codes to watch: empty for any, or "P03*, U0100" (* and ? wildcards)
    bool dtcNewOnly = false;       //only codes not seen before (otherwise also ones that come back)
    bool onMissing = false;        //the condition is a message not coming (onDtc false)
    MessageRef missingMessage;
    int missingPeriods = 3;        //no frame for this many periods
    int missingExpectedMs = 0;     //the period; 0: the average it came at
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
    bool onFormula() const { return !onDtc && !onMissing; }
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
    //what the OBD-II Poller should poll for this dashboard (bus_protocols/obd2_pollset.h, plus "onOpen": "ask" or
    //"off"); empty for none. Offered when the file is opened, never started without the user's say-so.
    QJsonObject obd2;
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
