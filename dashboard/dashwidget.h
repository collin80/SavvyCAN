#ifndef DASHWIDGET_H
#define DASHWIDGET_H

#include <QFrame>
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
}

//Base for every widget on a dashboard page. It adds its signals to the hub, offers Properties and Delete,
//and tells the user what a signal is in its tooltip.
class DashWidget : public QFrame
{
    Q_OBJECT
public:
    DashWidget(const DashWidgetConfig &config, SignalHub *hub, QWidget *parent = nullptr);
    ~DashWidget() override;

    const DashWidgetConfig &config() const { return cfg; }
    void setConfig(const DashWidgetConfig &config); //swaps its signals in the hub
    void detachFromHub(); //takes its signals out of the hub now, ahead of a deleteLater()

    //the signal it shows first (a value widget has only one)
    SignalRef primarySignal() const { return cfg.signalRefs.isEmpty() ? SignalRef() : cfg.signalRefs.first(); }
    QString titleText() const;
    bool isStale() const;
    bool isMissing() const;

    static DashWidget *create(const DashWidgetConfig &config, SignalHub *hub, QWidget *parent = nullptr);
    static QStringList types();
    static QString typeName(const QString &type);

signals:
    void propertiesRequested(DashWidget *widget);
    void deleteRequested(DashWidget *widget);

protected:
    void contextMenuEvent(QContextMenuEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    bool event(QEvent *event) override;
    QString tooltipText() const;

    SignalHub *hub;
    DashWidgetConfig cfg;

private:
    void subscribe();
    void unsubscribe();
};

//One signal as a number (or its value-table name) and unit, as large as the widget allows
class ValueWidget : public DashWidget
{
    Q_OBJECT
public:
    using DashWidget::DashWidget;
    QString displayText() const; //what it shows now, unit included

protected:
    void paintEvent(QPaintEvent *event) override;
};

#endif // DASHWIDGET_H
