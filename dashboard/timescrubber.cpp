#include "timescrubber.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QSignalBlocker>
#include <QSlider>
#include <QToolButton>
#include <climits>

TimeScrubber::TimeScrubber(QWidget *parent) : QWidget(parent)
{
    auto *row = new QHBoxLayout(this);
    row->setContentsMargins(4, 2, 4, 2);
    row->setSpacing(4);
    back = new QToolButton(this);
    back->setArrowType(Qt::LeftArrow);
    back->setAutoRaise(true);
    back->setAutoRepeat(true);
    back->setToolTip(tr("A second back"));
    bar = new QSlider(Qt::Horizontal, this);
    bar->setRange(0, 0);
    bar->setSingleStep(100);
    bar->setPageStep(10000);
    bar->setToolTip(tr("Drag through the frame list by time. The dashboard shows the values at that moment and "
                       "stays there while frames come in, until Live is pressed."));
    forward = new QToolButton(this);
    forward->setArrowType(Qt::RightArrow);
    forward->setAutoRaise(true);
    forward->setAutoRepeat(true);
    forward->setToolTip(tr("A second forward"));
    timeLabel = new QLabel(this);
    timeLabel->setMinimumWidth(timeLabel->fontMetrics().horizontalAdvance(QStringLiteral("at 00000.000 s")));
    timeLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    liveToggle = new QToolButton(this);
    liveToggle->setText(tr("Live"));
    liveToggle->setCheckable(true);
    liveToggle->setChecked(true);
    liveToggle->setToolTip(tr("Show the newest values, and follow the newest frame"));
    row->addWidget(back);
    row->addWidget(bar, 1);
    row->addWidget(forward);
    row->addWidget(timeLabel);
    row->addWidget(liveToggle);

    connect(bar, &QSlider::valueChanged, this, [this](int value) {
        emit scrubbed(qint64(value) * 1000, !bar->isSliderDown());
    });
    connect(bar, &QSlider::sliderReleased, this, [this]() { emit scrubbed(qint64(bar->value()) * 1000, true); });
    connect(back, &QToolButton::clicked, this, [this]() { step(-StepUs); });
    connect(forward, &QToolButton::clicked, this, [this]() { step(StepUs); });
    connect(liveToggle, &QToolButton::clicked, this, [this]() {
        liveToggle->setChecked(live); //DashboardWindow says when it's live
        if (!live) emit liveRequested();
    });
}

void TimeScrubber::setLength(qint64 us)
{
    lengthUs = std::max<qint64>(0, us);
    const QSignalBlocker block(bar);
    bar->setMaximum(toSlider(lengthUs));
    if (live) bar->setValue(bar->maximum());
}

void TimeScrubber::setLive(bool on)
{
    live = on;
    liveToggle->setChecked(on);
    if (on)
    {
        const QSignalBlocker block(bar);
        bar->setValue(bar->maximum());
    }
}

void TimeScrubber::setPosition(qint64 us)
{
    if (bar->isSliderDown()) return; //the user has the handle
    const QSignalBlocker block(bar);
    bar->setValue(toSlider(us));
}

qint64 TimeScrubber::position() const { return qint64(bar->value()) * 1000; }

void TimeScrubber::setTimeText(const QString &text) { timeLabel->setText(text); }

QString TimeScrubber::timeText() const { return timeLabel->text(); }

bool TimeScrubber::isDragging() const { return bar->isSliderDown(); }

void TimeScrubber::step(qint64 byUs)
{
    const qint64 to = std::clamp<qint64>(position() + byUs, 0, qint64(bar->maximum()) * 1000);
    const QSignalBlocker block(bar);
    bar->setValue(toSlider(to));
    emit scrubbed(to, true);
}
