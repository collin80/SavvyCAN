#ifndef DASHWIDGET_H
#define DASHWIDGET_H

#include <QFrame>
class QMenu;
#include "dashlayout.h"
#include "signalhub.h"

namespace DashFormat
{
    //decimal places that show every step of the signal: from the DBC factor and offset, 3 for floats
    int autoDecimals(const SignalInfo &info);
    //"12.5 km/h", the value-table name, a string signal's text, or "—" without a value
    QString valueText(const SignalValue &v, int decimals = -1, bool showUnit = true, const QString &unitOverride = QString());
    QString numberText(const SignalValue &v, int decimals = -1);
    QString unitText(const SignalValue &v, bool showUnit, const QString &unitOverride);

    //the zone a value falls in (ends included; where zones overlap, the later one wins)
    bool zoneColour(const QList<DashZone> &zones, double value, QColor *colour);
    //gauge and bar range: the widget's own, else the DBC's, else what the signal's bits hold, else 0 to 100.
    //Always max > min.
    void range(const DashWidgetConfig &cfg, const SignalInfo &info, double *min, double *max);
    //where a value sits in a range, 0 to 1, clamped
    double fraction(double value, double min, double max);
    //gauge needle angle in degrees (0 = right, counter-clockwise), for a dial open at the bottom
    double gaugeAngle(double fraction, int sweep);
    //round tick values from min to max, at most about maxTicks of them
    QList<double> niceTicks(double min, double max, int maxTicks);
    QString tickLabel(double value, double step);
}

//A value shown on a dial or bar that slides to each new value instead of jumping
class AnimatedValue
{
public:
    static constexpr double TimeConstantMs = 90.0;
    void reset() { valid = false; }
    void setTarget(double value, bool smooth); //the first value, and any when not smooth, is taken at once
    bool step(qint64 ms, double span);         //true while still moving; span: the range, to judge "arrived"
    double value() const { return shown; }
    bool isValid() const { return valid; }
    double targetValue() const { return target; }

private:
    bool valid = false;
    double shown = 0.0;
    double target = 0.0;
};

//Base for every widget on a dashboard page. It adds its signals to the hub, offers Properties, Duplicate and
//Delete, and tells the user what a signal is in its tooltip.
class DashWidget : public QFrame
{
    Q_OBJECT
public:
    DashWidget(const DashWidgetConfig &config, SignalHub *hub, QWidget *parent = nullptr);
    ~DashWidget() override;

    const DashWidgetConfig &config() const { return cfg; }
    void setConfig(const DashWidgetConfig &config); //swaps its signals in the hub
    void detachFromHub(); //takes its signals out of the hub now, ahead of a deleteLater()
    void setCellRect(const QRect &cells) { cfg.setRect(cells); } //moved or resized on the grid; nothing else changes

    //the signal it shows first (a value widget has only one)
    SignalRef primarySignal() const { return cfg.signalRefs.isEmpty() ? SignalRef() : cfg.signalRefs.first(); }
    SignalValue primaryValue() const;
    //raw message and message rate widgets: the message they look at (added to the hub like signals)
    MessageRef messageRef() const { return cfg.messageRef(); }
    bool usesMessage() const { return cfg.type == "rawmessage" || cfg.type == "msgrate"; }
    QString titleText() const;
    bool isStale() const;
    bool isMissing() const;

    //called about 30 times a second while the window is shown; true when it needs repainting
    virtual bool advanceAnimation(qint64 ms) { Q_UNUSED(ms); return false; }
    //new values in the hub, or time has passed (stale state); a repaint unless the widget needs more
    virtual void refreshValues() { update(); }
    //edit mode: a dashed outline and a resize grip in the corner, drawn over whatever the widget shows
    void setEditMode(bool on);
    bool editMode() const { return editing; }
    //a trigger acted on its signals: a coloured border blinks for FlashMs
    void flash(const QColor &colour);
    bool isFlashing() const { return flashTicks > 0; }
    static constexpr int FlashMs = 3000;
    static constexpr int GripSize = 14;

    static DashWidget *create(const DashWidgetConfig &config, SignalHub *hub, QWidget *parent = nullptr);
    static QStringList types();
    static QString typeName(const QString &type);
    static QSize defaultSize(const QString &type); //in cells
    static bool keepsHistory(const QString &type); //shows values over time: the hub keeps them for it
    static bool keepsHistory(const DashWidgetConfig &config); //the type's, or a value widget with a sparkline
    static bool takesSignalList(const QString &type); //several signals (graph, table, ...), not one

signals:
    void propertiesRequested(DashWidget *widget);
    void duplicateRequested(DashWidget *widget);
    void deleteRequested(DashWidget *widget);
    //clicked at a moment in time (a graph): show the log there. messageId: the first signal's message
    void timeClicked(double seconds, quint32 messageId);

protected:
    void contextMenuEvent(QContextMenuEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    bool event(QEvent *event) override;
    virtual QString tooltipText() const;
    virtual void configChanged() {}
    virtual void aboutToDetach() {} //before its signals leave the hub
    virtual void addMenuActions(QMenu *menu, const QPoint &pos) { Q_UNUSED(menu); Q_UNUSED(pos); } //above Properties
    void resizeEvent(QResizeEvent *event) override;

    //painting helpers shared by the widget types
    QColor textColour() const;
    QColor dimColour() const;
    QColor valueColour(const SignalValue &v) const; //zone colour, dim when stale or without a value
    QRect paintTitle(QPainter &p, const QRect &area) const; //draws title and stale/not found tag, returns the rest
    void paintValueText(QPainter &p, const QRect &rect, const SignalValue &v, const QColor &colour,
                        double maxPixelSize = 400) const;

    //widgets that show values over time (graph, statistic) ask the hub to keep windowSeconds() of them
    void holdHistory();
    void releaseHistory();

    SignalHub *hub;
    DashWidgetConfig cfg;

private:
    QList<SignalRef> historyRefs;
    int historyMs = 0;

    void subscribe();
    void unsubscribe();
    void subscribeMessage();
    void unsubscribeMessage(const MessageRef &ref, int windowMs);
    MessageRef subscribedMessage;
    int subscribedWindowMs = 0;

    bool editing = false;
    QWidget *editOverlay = nullptr;
    QWidget *flashOverlay = nullptr;
    int flashTicks = 0;
};

//One signal as a number (or its value-table name) and unit, as large as the widget allows
//With a sparkline, a small line of the last N seconds under the number.
class ValueWidget : public DashWidget
{
    Q_OBJECT
public:
    ValueWidget(const DashWidgetConfig &config, SignalHub *hub, QWidget *parent = nullptr);
    QString displayText() const; //what it shows now, unit included
    //the sparkline's span in frame time seconds (around the moment when reviewing) and its points in it
    void sparkSpan(double *from, double *to) const;
    QVector<QPointF> sparkPoints() const;
    //No more points than a sparkline that many pixels wide can show: of the points that fall in one pixel column
    //the first, the lowest, the highest and the last are kept, so the line looks the same. Drawing every point of
    //a fast signal (or of a log played back fast) took the GUI thread seconds per paint.
    static QVector<QPointF> thinned(const QVector<QPointF> &points, double from, double to, int columns);

protected:
    void paintEvent(QPaintEvent *event) override;
    void configChanged() override;

private:
    void paintSparkline(QPainter &p, const QRect &rect, const QColor &colour) const;
};

#endif // DASHWIDGET_H
