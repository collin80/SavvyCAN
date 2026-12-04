#ifndef DASHEVENTS_H
#define DASHEVENTS_H

#include "dashwidget.h"

//the colour of an alert or event: info, warning, alarm; "dtc" (appeared) or "cleared"
QColor dashSeverityColour(const QString &severity);

//What happened, newest first: triggers acting, and DTCs appearing and going. Click an entry to show the log at
//that moment. It needs no signal.
class EventLogWidget : public DashWidget
{
    Q_OBJECT
public:
    EventLogWidget(const DashWidgetConfig &config, SignalHub *hub, QWidget *parent = nullptr);
    ~EventLogWidget() override;

    struct Item
    {
        qint64 timeUs = 0;
        QString text;
        QString severity; //info, warning, alarm; "dtc" or "cleared" for DTC events
        quint32 id = 0;   //the ECU for DTC events, the first signal's message for triggers
    };
    QList<Item> items() const; //newest first, as shown (filtered)
    int rowAt(const QPoint &pos) const;

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    QString tooltipText() const override;
    void aboutToDetach() override;
    void configChanged() override;

private:
    void useTracker(bool on);
    bool usingTracker = false;
    int firstRowTop = 0;
    int rowHeight = 1;
    int shown = 0;
};

#endif // DASHEVENTS_H
