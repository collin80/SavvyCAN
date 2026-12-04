#ifndef DASHPANELS_H
#define DASHPANELS_H

#include "dashwidget.h"

//One signal's current value with its lowest, average and highest over the last N seconds (when reviewing a
//log: over the N seconds around the moment reviewed)
class StatsWidget : public DashWidget
{
    Q_OBJECT
public:
    StatsWidget(const DashWidgetConfig &config, SignalHub *hub, QWidget *parent = nullptr);

    struct Stats
    {
        int count = 0; //values in the time
        double min = 0.0;
        double max = 0.0;
        double mean = 0.0;
    };
    Stats stats() const;
    QString statText(double value) const; //formatted like the value: the widget's decimals, no unit

protected:
    void paintEvent(QPaintEvent *event) override;
    void configChanged() override;
};

//Many signals as rows of name and value, for a compact overview
class TableWidget : public DashWidget
{
    Q_OBJECT
public:
    using DashWidget::DashWidget;
    int rowsShown() const { return shownRows; } //how many fit at the current size (as last painted)
    QString rowValueText(int row) const;

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    int shownRows = 0;
};

#endif // DASHPANELS_H
