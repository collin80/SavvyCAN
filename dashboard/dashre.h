#ifndef DASHRE_H
#define DASHRE_H

#include "dashwidget.h"

//Reverse-engineering widgets: they look at a message's frames rather than (or as well as) DBC signals.

//A message's payload as a grid of bits (a row per byte, up to 64 for CAN FD) or as hex bytes. Bits that change
//light up and fade, and a loaded DBC's signals for the message are drawn as coloured bit ranges with their names.
class RawMessageWidget : public DashWidget
{
    Q_OBJECT
public:
    using DashWidget::DashWidget;
    bool advanceAnimation(qint64 ms) override; //repaints while a bit is fading
    //how lit a payload bit is: 1 just changed, fading to 0 over the widget's fade time
    double bitGlow(int bit) const;
    //where a payload bit sits in the grid: column (0 on the left) and row (the byte)
    static QPoint bitCell(int bit, bool lsbFirst) { return QPoint(lsbFirst ? bit % 8 : 7 - bit % 8, bit / 8); }
    int bitAt(const QPoint &pos) const; //the payload bit under a point, as last painted; -1 if none
    static QColor signalColour(int index);

protected:
    void paintEvent(QPaintEvent *event) override;
    bool event(QEvent *event) override;
    QString tooltipText() const override;

private:
    void paintBits(QPainter &p, const QRect &area, const MessageState &m);
    void paintHex(QPainter &p, const QRect &area, const MessageState &m);
    QRect gridRect;   //the bit cells, as last painted (bits view)
    int gridRows = 0;
    QPoint tipPos;
    bool wasFading = false;
};

//How often a message comes: frames per second, the average period, jitter and the longest gap over a time window.
//Turns MISSING (red) when no frame has come for N periods while the bus carries on.
class MessageRateWidget : public DashWidget
{
    Q_OBJECT
public:
    using DashWidget::DashWidget;
    MessageRate rate() const;
    bool isMessageMissing() const;
    QString periodText(double ms) const; //"100.0 ms", "1.25 s"

protected:
    void paintEvent(QPaintEvent *event) override;
    QString tooltipText() const override;
};

//One signal's bits, or several signals (one lamp each), as small lamps with labels. Labels are typed per bit, or
//come from the DBC (value-table names for single-bit values, signal names).
class BitFlagsWidget : public DashWidget
{
    Q_OBJECT
public:
    using DashWidget::DashWidget;
    struct Flag
    {
        QString label;
        bool lit = false;
        bool known = false; //its signal has a value
    };
    QList<Flag> flags() const;
    bool showsBits() const; //one signal of more than one bit: a lamp per bit
    int columnsFor(int count, const QSize &area) const; //lamps per row

protected:
    void paintEvent(QPaintEvent *event) override;
};

#endif // DASHRE_H
