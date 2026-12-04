#ifndef DASHLAYOUT_H
#define DASHLAYOUT_H

#include <QJsonObject>
#include <QList>
#include <QPoint>
#include <QRect>
#include <QStringList>
#include "signalref.h"

//What a dashboard file (.sdash, JSON) holds: pages of widgets placed on a grid of cells. Kept apart from the
//widgets themselves so files can be read, checked and written without any GUI.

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

    QJsonObject toJson() const;
    static DashWidgetConfig fromJson(const QJsonObject &obj);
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
    QJsonObject extra;

    static DashLayout blank(); //one empty page

    QStringList usedDbcFiles() const; //from the signals, sorted, without duplicates
    QList<SignalRef> allSignals() const;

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
