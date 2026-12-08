#include "dashcontrols.h"
#include <QInputDialog>
#include <QLineEdit>
#include <QLocale>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <algorithm>
#include <cmath>

namespace
{
    //a bold font as large as fits text in a box: up to maxPixels, and no wider than the box
    QFont fittedFont(QFont font, const QString &text, const QRect &box, int maxPixels)
    {
        font.setBold(true);
        int px = std::clamp(maxPixels, 8, 48);
        for (; px > 8; px--)
        {
            font.setPixelSize(px);
            if (QFontMetrics(font).horizontalAdvance(text) <= box.width() - 12) break;
        }
        font.setPixelSize(px);
        return font;
    }
}

// ---------- ControlWidget ----------

ControlWidget::ControlWidget(const DashWidgetConfig &config, SignalHub *hub, QWidget *parent)
    : DashWidget(config, hub, parent)
{
    setCursor(Qt::PointingHandCursor);
}

ControlWidget::~ControlWidget()
{
    unwatchMessage();
}

void ControlWidget::setSender(DashSender *sender)
{
    if (snd) disconnect(snd, nullptr, this, nullptr);
    snd = sender;
    if (snd) connect(snd, &DashSender::armedChanged, this, [this](bool armed) { armedChanged(armed); });
    watchMessage();
    update();
}

QString ControlWidget::controlKey() const
{
    return QString::number(quintptr(this), 16);
}

void ControlWidget::watchMessage()
{
    const MessageRef wanted = (snd && hub) ? snd->messageFor(primarySignal()) : MessageRef();
    if (wanted == watched) return;
    //the new one before the old, so a message kept by both keeps its last frame
    if (hub && wanted.isValid()) hub->addMessage(wanted);
    unwatchMessage();
    watched = wanted;
}

void ControlWidget::unwatchMessage()
{
    if (hub && watched.isValid()) hub->removeMessage(watched);
    watched = MessageRef();
}

void ControlWidget::refreshValues()
{
    watchMessage(); //the DBC may have changed the message's ID
    update();
}

void ControlWidget::configChanged()
{
    watchMessage();
    lastErr.clear();
}

void ControlWidget::aboutToDetach()
{
    unwatchMessage();
}

void ControlWidget::mouseDoubleClickEvent(QMouseEvent *event)
{
    //outside edit mode a double-click is two presses of the control, not Properties
    if (editMode()) DashWidget::mouseDoubleClickEvent(event);
    else event->accept();
}

QString ControlWidget::blockedText() const
{
    if (!snd) return tr("Can't send from here.");
    const QString problem = snd->problem(primarySignal());
    if (!problem.isEmpty()) return problem;
    if (!snd->isArmed()) return tr("Not armed: Arm Controls in the toolbar to send.");
    return QString();
}

QString ControlWidget::statusText() const
{
    const QString blocked = blockedText();
    if (!blocked.isEmpty()) return blocked;
    if (!lastErr.isEmpty()) return lastErr;
    if (!lastShown.isEmpty()) return tr("Sent %1 at %2").arg(lastShown, lastTime.toString("HH:mm:ss"));
    return tr("Armed: ready to send");
}

QString ControlWidget::confirmQuestion(const QString &valueText, const QString &releaseText) const
{
    const SignalRef ref = primarySignal();
    ControlSend request;
    request.ref = ref;
    request.valueText = valueText;
    const ControlFrame preview = snd ? snd->build(request) : ControlFrame();
    const QString shown = preview.ok ? preview.valueShown : valueText;
    const QString id = preview.ok ? MessageRef::of(preview.frame.frameId()).idText() : QString("?");
    QString question = releaseText.isEmpty()
                           ? tr("Send %1 = %2 in %3 on bus %4?").arg(ref.signal, shown, id).arg(ref.bus)
                           : tr("Send %1 = %2 in %3 on bus %4 while the button is held, and %5 when it's let go?")
                                 .arg(ref.signal, shown, id).arg(ref.bus).arg(releaseText);
    if (preview.ok) question += "\n\n" + tr("The message's other signals come from %1.").arg(preview.base);
    if (!preview.warning.isEmpty()) question += "\n\n" + preview.warning;
    if (!releaseText.isEmpty()) question += "\n\n" + tr("Asked once each time the controls are armed.");
    return question;
}

bool ControlWidget::sendValue(const QString &valueText, bool release, bool askFirst)
{
    if (!snd) return false;
    const QString blocked = blockedText();
    if (!blocked.isEmpty())
    {
        update();
        return false;
    }
    if (askFirst && !snd->confirm(confirmQuestion(valueText))) return false;
    ControlSend request;
    request.control = controlKey();
    request.name = titleText();
    request.ref = primarySignal();
    request.valueText = valueText;
    request.release = release;
    const ControlFrame result = snd->send(request);
    if (result.ok)
    {
        lastShown = result.valueShown;
        lastTime = QTime::currentTime();
        lastErr.clear();
    }
    else lastErr = result.error;
    update();
    return result.ok;
}

QString ControlWidget::tooltipText() const
{
    QString text = DashWidget::tooltipText();
    if (snd)
    {
        const QString base = snd->baseText(primarySignal());
        if (!base.isEmpty()) text += "\n" + tr("The message's other signals come from %1.").arg(base);
    }
    const QString status = statusText();
    if (!status.isEmpty()) text += "\n" + status;
    return text;
}

QColor ControlWidget::accentColour() const
{
    return palette().color(QPalette::Highlight);
}

void ControlWidget::paintStatus(QPainter &p, const QRect &rect) const
{
    if (rect.height() < 6) return;
    QFont small = font();
    small.setPointSizeF(std::max(6.0, small.pointSizeF() * 0.85));
    p.setFont(small);
    QFontMetrics fm(small);
    const bool problem = !blockedText().isEmpty() || !lastErr.isEmpty();
    QColor colour = problem && snd && snd->isArmed() ? QColor(0xc0, 0x3c, 0x3c) : dimColour();
    p.setPen(colour);
    p.drawText(rect, Qt::AlignHCenter | Qt::AlignVCenter,
               fm.elidedText(statusText(), Qt::ElideRight, rect.width()));
    p.setFont(font());
}

// ---------- ButtonWidget ----------

ButtonWidget::ButtonWidget(const DashWidgetConfig &config, SignalHub *hub, QWidget *parent)
    : ControlWidget(config, hub, parent)
{
}

QString ButtonWidget::faceText() const
{
    return isMomentary() ? tr("Hold: %1").arg(cfg.pressValue()) : tr("Send %1").arg(cfg.pressValue());
}

void ButtonWidget::press()
{
    if (!isMomentary() || held || !sender()) return;
    if (!canSendNow())
    {
        update();
        return;
    }
    //held buttons ask once each time the controls are armed: the press that asks doesn't send
    if (cfg.confirmSend() && !sender()->confirmedSinceArmed(controlKey()))
    {
        if (sender()->confirm(confirmQuestion(cfg.pressValue(), cfg.releaseValue())))
            sender()->markConfirmed(controlKey());
        return;
    }
    held = sendValue(cfg.pressValue(), false, false);
    update();
}

void ButtonWidget::release()
{
    if (!held) return;
    held = false;
    sendValue(cfg.releaseValue(), true, false);
    update();
}

void ButtonWidget::click()
{
    if (isMomentary()) return;
    sendValue(cfg.pressValue(), false, cfg.confirmSend());
}

void ButtonWidget::armedChanged(bool armed)
{
    //the window lets go of held buttons before it disarms; this only catches anything left
    if (!armed) held = false;
    update();
}

void ButtonWidget::mousePressEvent(QMouseEvent *event)
{
    if (editMode() || event->button() != Qt::LeftButton)
    {
        DashWidget::mousePressEvent(event);
        return;
    }
    event->accept();
    pressedInside = true;
    if (isMomentary()) press();
    update();
}

void ButtonWidget::mouseReleaseEvent(QMouseEvent *event)
{
    if (editMode() || event->button() != Qt::LeftButton)
    {
        DashWidget::mouseReleaseEvent(event);
        return;
    }
    event->accept();
    const bool wasPressed = pressedInside;
    pressedInside = false;
    if (isMomentary()) release(); //wherever the mouse is now: a held value must always be undone
    else if (wasPressed && faceRect().contains(event->position().toPoint())) click();
    update();
}

QRect ButtonWidget::faceRect() const
{
    QRect area = contentsRect().adjusted(8, 4, -8, -6);
    QFontMetrics fm(font());
    area.setTop(area.top() + fm.height() + 2);         //title
    area.setBottom(area.bottom() - fm.height() - 2);   //status line
    return area;
}

void ButtonWidget::paintEvent(QPaintEvent *event)
{
    QFrame::paintEvent(event);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRect inner = contentsRect().adjusted(8, 4, -8, -6);
    paintTitle(p, inner);
    const QRect face = faceRect();
    if (face.height() > 8 && face.width() > 8)
    {
        const bool ready = canSendNow();
        QColor fill = ready ? accentColour() : dimColour();
        fill.setAlphaF(ready ? (held || pressedInside ? 1.0 : 0.75) : 0.18);
        const qreal radius = std::min(face.height(), face.width()) * 0.18;
        p.setPen(Qt::NoPen);
        p.setBrush(fill);
        p.drawRoundedRect(face, radius, radius);
        const QFont big = fittedFont(font(), faceText(), face, int(face.height() * 0.32));
        p.setFont(big);
        p.setPen(ready ? palette().color(QPalette::HighlightedText) : dimColour());
        QFontMetrics fm(big);
        p.drawText(face, Qt::AlignCenter, fm.elidedText(faceText(), Qt::ElideRight, face.width() - 8));
        p.setFont(font());
    }
    QFontMetrics fm(font());
    paintStatus(p, QRect(inner.left(), inner.bottom() - fm.height(), inner.width(), fm.height()));
}

// ---------- ToggleWidget ----------

ToggleWidget::ToggleWidget(const DashWidgetConfig &config, SignalHub *hub, QWidget *parent)
    : ControlWidget(config, hub, parent)
{
}

QString ToggleWidget::stateText() const
{
    if (!known) return QStringLiteral("—");
    return on ? cfg.onValue() : cfg.offValue();
}

void ToggleWidget::toggle()
{
    const bool next = known ? !on : true;
    if (sendValue(next ? cfg.onValue() : cfg.offValue(), false, cfg.confirmSend()))
    {
        on = next;
        known = true;
    }
    update();
}

void ToggleWidget::mousePressEvent(QMouseEvent *event)
{
    if (editMode() || event->button() != Qt::LeftButton)
    {
        DashWidget::mousePressEvent(event);
        return;
    }
    event->accept();
    toggle();
}

QRect ToggleWidget::switchRect() const
{
    QRect area = contentsRect().adjusted(8, 4, -8, -6);
    QFontMetrics fm(font());
    area.setTop(area.top() + fm.height() + 2);
    area.setBottom(area.bottom() - 2 * (fm.height() + 2)); //the bus value and the status line
    const int h = std::clamp(area.height(), 8, 60);
    const int w = std::min(area.width() / 2, h * 2);
    return QRect(area.left(), area.center().y() - h / 2, w, h);
}

void ToggleWidget::paintEvent(QPaintEvent *event)
{
    QFrame::paintEvent(event);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRect inner = contentsRect().adjusted(8, 4, -8, -6);
    paintTitle(p, inner);
    QFontMetrics fm(font());
    const QRect sw = switchRect();
    if (sw.height() >= 8 && sw.width() >= 16)
    {
        const bool ready = canSendNow();
        QColor track = known && on ? (ready ? accentColour() : dimColour()) : dimColour();
        track.setAlphaF(known && on ? (ready ? 0.9 : 0.45) : 0.25);
        p.setPen(Qt::NoPen);
        p.setBrush(track);
        p.drawRoundedRect(sw, sw.height() / 2.0, sw.height() / 2.0);
        const int knob = sw.height() - 6;
        const int knobX = known && on ? sw.right() - knob - 3 : sw.left() + 3;
        p.setBrush(palette().color(QPalette::Base));
        p.drawEllipse(QRect(knobX, sw.top() + 3, knob, knob));

        const QRect stateRect(sw.right() + 10, sw.top(), inner.right() - sw.right() - 10, sw.height());
        const QFont big = fittedFont(font(), stateText(), stateRect.adjusted(0, 0, 12, 0), int(sw.height() * 0.6));
        p.setFont(big);
        p.setPen(textColour());
        p.drawText(stateRect, Qt::AlignLeft | Qt::AlignVCenter,
                   QFontMetrics(big).elidedText(stateText(), Qt::ElideRight, stateRect.width()));
        p.setFont(font());
    }
    //what the bus says now, which may differ from what it last sent
    const SignalValue v = primaryValue();
    const QRect busRect(inner.left(), inner.bottom() - 2 * fm.height() - 2, inner.width(), fm.height());
    p.setPen(dimColour());
    p.drawText(busRect, Qt::AlignHCenter | Qt::AlignVCenter,
               fm.elidedText(tr("On the bus: %1").arg(DashFormat::valueText(v, cfg.decimals(), cfg.showUnit(),
                                                                             cfg.unitOverride())),
                             Qt::ElideRight, busRect.width()));
    paintStatus(p, QRect(inner.left(), inner.bottom() - fm.height(), inner.width(), fm.height()));
}


// ---------- ValueControlWidget ----------

ValueControlWidget::ValueControlWidget(const DashWidgetConfig &config, SignalHub *hub, QWidget *parent)
    : ControlWidget(config, hub, parent)
{
    holdTimer.setTimerType(Qt::PreciseTimer);
    connect(&holdTimer, &QTimer::timeout, this, [this]() { holdTick(); });
}

void ValueControlWidget::rangeOf(double *lo, double *hi) const
{
    DashFormat::range(cfg, primaryValue().info, lo, hi);
}

double ValueControlWidget::stepSize() const
{
    if (cfg.step() > 0.0) return cfg.step();
    const double factor = std::abs(primaryValue().info.factor);
    return factor > 0.0 ? factor : 1.0;
}

double ValueControlWidget::snapped(double v) const
{
    double lo, hi;
    rangeOf(&lo, &hi);
    if (std::isnan(v)) v = lo;
    v = std::clamp(v, lo, hi);
    const double step = stepSize();
    double k = std::round((v - lo) / step);
    double out = lo + k * step;
    if (out > hi + step * 1e-9) out = lo + std::floor((hi - lo) / step + 1e-9) * step; //the last step inside
    //tidy the float noise of lo + k * step (0.30000000000000004)
    out = QString::number(out, 'g', 12).toDouble();
    return std::clamp(out, lo, hi);
}

double ValueControlWidget::value() const
{
    if (touched) return setVal;
    const SignalValue v = primaryValue();
    if (v.hasValue) return snapped(v.value);
    return snapped(0.0);
}

void ValueControlWidget::setValue(double v)
{
    setVal = snapped(v);
    touched = true;
    update();
}

QString ValueControlWidget::numberText(double v)
{
    return QString::number(v, 'g', 12);
}

QString ValueControlWidget::valueShown() const
{
    SignalValue v = primaryValue();
    v.found = true;
    v.hasValue = true;
    v.value = value();
    v.text.clear();
    return DashFormat::valueText(v, cfg.decimals(), cfg.showUnit(), cfg.unitOverride());
}

bool ValueControlWidget::sendNumber(double v, bool release, bool askFirst)
{
    if (!sendValue(numberText(v), release, askFirst)) return false;
    lastSentVal = v;
    sentAny = true;
    return true;
}

bool ValueControlWidget::sendNow(bool askFirst)
{
    const double v = value();
    if (sendNumber(v, false, askFirst)) return true;
    //refused or not sent: show what was sent before (or the bus) again
    if (sentAny) setVal = lastSentVal;
    else touched = false;
    update();
    return false;
}

QString ValueControlWidget::holdQuestion() const
{
    const SignalRef ref = primarySignal();
    double lo, hi;
    rangeOf(&lo, &hi);
    ControlSend request;
    request.ref = ref;
    request.valueText = numberText(value());
    const ControlFrame preview = sender() ? sender()->build(request) : ControlFrame();
    const QString id = preview.ok ? MessageRef::of(preview.frame.frameId()).idText() : QString("?");
    QString question = tr("Send %1 in %2 on bus %3, %4 times a second while held, with values from %5 to %6?")
                           .arg(ref.signal, id)
                           .arg(ref.bus)
                           .arg(cfg.holdRate())
                           .arg(numberText(lo), numberText(hi));
    if (preview.ok) question += "\n\n" + tr("The message's other signals come from %1.").arg(preview.base);
    question += "\n\n" + tr("Asked once each time the controls are armed.");
    return question;
}

bool ValueControlWidget::beginHold()
{
    return beginHoldAt(value());
}

bool ValueControlWidget::beginHoldAt(double v)
{
    if (holding || !sender()) return holding;
    if (!canSendNow())
    {
        update();
        return false;
    }
    if (cfg.confirmSend() && !sender()->confirmedSinceArmed(controlKey()))
    {
        if (sender()->confirm(holdQuestion())) sender()->markConfirmed(controlKey());
        return false; //the press that asks doesn't send (or move the value)
    }
    setValue(v);
    holding = true;
    holdTick();
    if (holding) holdTimer.start(holdIntervalMs());
    update();
    return holding;
}

void ValueControlWidget::holdTick()
{
    if (!holding) return;
    if (!canSendNow())
    {
        stopHold();
        return;
    }
    sendNumber(value(), false, false); //a frame held back by a rate limit shows in the status line
}

void ValueControlWidget::stopHold()
{
    holdTimer.stop();
    holding = false;
    update();
}

void ValueControlWidget::endHold()
{
    if (cfg.sendWhileHeld())
    {
        if (!holding) return;
        stopHold();
        //the last value set goes out, held back by nothing, if the last tick didn't send it
        if (!sentAny || lastSentVal != value()) sendNumber(value(), true, false);
        return;
    }
    sendNow(cfg.confirmSend());
}

void ValueControlWidget::armedChanged(bool armed)
{
    if (!armed) stopHold();
    ControlWidget::armedChanged(armed);
}

void ValueControlWidget::configChanged()
{
    stopHold();
    ControlWidget::configChanged();
    if (touched) setVal = snapped(setVal); //the range or step may have changed
}

void ValueControlWidget::paintBusValue(QPainter &p, const QRect &rect) const
{
    QFontMetrics fm(font());
    p.setPen(dimColour());
    p.drawText(rect, Qt::AlignHCenter | Qt::AlignVCenter,
               fm.elidedText(tr("On the bus: %1").arg(DashFormat::valueText(primaryValue(), cfg.decimals(),
                                                                             cfg.showUnit(), cfg.unitOverride())),
                             Qt::ElideRight, rect.width()));
}

// ---------- SliderWidget ----------

SliderWidget::SliderWidget(const DashWidgetConfig &config, SignalHub *hub, QWidget *parent)
    : ValueControlWidget(config, hub, parent)
{
}

QRect SliderWidget::trackRect() const
{
    QRect area = contentsRect().adjusted(8, 4, -8, -6);
    QFontMetrics fm(font());
    area.setTop(area.top() + fm.height() + 2);              //title
    area.setBottom(area.bottom() - 2 * (fm.height() + 2));  //the bus value and the status line
    //the value on top, the track under it
    const int valueH = std::max(fm.height(), area.height() / 2);
    const int knob = std::clamp(area.height() - valueH, 10, 26);
    return QRect(area.left() + knob / 2, area.top() + valueH, std::max(1, area.width() - knob), knob);
}

double SliderWidget::valueAt(int x) const
{
    const QRect track = trackRect();
    double lo, hi;
    rangeOf(&lo, &hi);
    const double f = std::clamp(double(x - track.left()) / std::max(1, track.width()), 0.0, 1.0);
    return snapped(lo + f * (hi - lo));
}

void SliderWidget::mousePressEvent(QMouseEvent *event)
{
    if (editMode() || event->button() != Qt::LeftButton)
    {
        DashWidget::mousePressEvent(event);
        return;
    }
    event->accept();
    if (!canSendNow())
    {
        update();
        return;
    }
    const double v = valueAt(int(event->position().x()));
    if (cfg.sendWhileHeld())
    {
        if (!beginHoldAt(v)) return; //it asked first, or can't send
    }
    else setValue(v);
    dragging = true;
}

void SliderWidget::mouseMoveEvent(QMouseEvent *event)
{
    if (!dragging)
    {
        DashWidget::mouseMoveEvent(event);
        return;
    }
    event->accept();
    setValue(valueAt(int(event->position().x())));
}

void SliderWidget::mouseReleaseEvent(QMouseEvent *event)
{
    if (!dragging)
    {
        DashWidget::mouseReleaseEvent(event);
        return;
    }
    event->accept();
    dragging = false;
    endHold();
}

void SliderWidget::paintEvent(QPaintEvent *event)
{
    QFrame::paintEvent(event);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRect inner = contentsRect().adjusted(8, 4, -8, -6);
    paintTitle(p, inner);
    QFontMetrics fm(font());
    const QRect track = trackRect();
    const bool ready = canSendNow();
    //the value it sends next
    const QRect valueRect(inner.left(), inner.top() + fm.height() + 2, inner.width(),
                          std::max(1, track.top() - inner.top() - fm.height() - 2));
    const QFont big = fittedFont(font(), valueShown(), valueRect, int(valueRect.height() * 0.8));
    p.setFont(big);
    p.setPen(ready ? textColour() : dimColour());
    p.drawText(valueRect, Qt::AlignCenter, QFontMetrics(big).elidedText(valueShown(), Qt::ElideRight, valueRect.width()));
    p.setFont(font());
    if (track.height() >= 6)
    {
        double lo, hi;
        rangeOf(&lo, &hi);
        const double f = DashFormat::fraction(value(), lo, hi);
        const int groove = std::max(4, track.height() / 4);
        const QRectF grooveRect(track.left(), track.center().y() - groove / 2.0, track.width(), groove);
        QColor empty = dimColour();
        empty.setAlphaF(0.25);
        p.setPen(Qt::NoPen);
        p.setBrush(empty);
        p.drawRoundedRect(grooveRect, groove / 2.0, groove / 2.0);
        QColor fill = ready ? accentColour() : dimColour();
        fill.setAlphaF(ready ? 0.9 : 0.4);
        p.setBrush(fill);
        p.drawRoundedRect(QRectF(grooveRect.left(), grooveRect.top(), grooveRect.width() * f, groove), groove / 2.0,
                          groove / 2.0);
        const int knob = track.height();
        const double cx = track.left() + f * track.width();
        p.setBrush(ready ? (isHolding() || dragging ? accentColour() : palette().color(QPalette::Base)) : dimColour());
        p.setPen(QPen(fill, 2));
        p.drawEllipse(QRectF(cx - knob / 2.0 + 1, track.top() + 1, knob - 2, knob - 2));
    }
    paintBusValue(p, QRect(inner.left(), inner.bottom() - 2 * fm.height() - 2, inner.width(), fm.height()));
    paintStatus(p, QRect(inner.left(), inner.bottom() - fm.height(), inner.width(), fm.height()));
}

// ---------- NumberBoxWidget ----------

NumberBoxWidget::NumberBoxWidget(const DashWidgetConfig &config, SignalHub *hub, QWidget *parent)
    : ValueControlWidget(config, hub, parent)
{
}

namespace
{
    QRect numberRow(const QRect &contents, const QFontMetrics &fm)
    {
        QRect area = contents.adjusted(8, 4, -8, -6);
        area.setTop(area.top() + fm.height() + 2);
        area.setBottom(area.bottom() - 2 * (fm.height() + 2));
        return area;
    }
}

QRect NumberBoxWidget::minusRect() const
{
    const QRect row = numberRow(contentsRect(), QFontMetrics(font()));
    const int side = std::min(row.height(), std::max(16, row.width() / 4));
    return QRect(row.left(), row.center().y() - side / 2, side, side);
}

QRect NumberBoxWidget::plusRect() const
{
    const QRect row = numberRow(contentsRect(), QFontMetrics(font()));
    const QRect minus = minusRect();
    return QRect(row.right() - minus.width() + 1, minus.top(), minus.width(), minus.height());
}

QRect NumberBoxWidget::numberRect() const
{
    const QRect row = numberRow(contentsRect(), QFontMetrics(font()));
    return QRect(minusRect().right() + 6, row.top(), std::max(1, plusRect().left() - minusRect().right() - 12),
                 row.height());
}

void NumberBoxWidget::holdTick()
{
    if (!isHolding()) return;
    setValue(value() + stepDirection * stepSize());
    ValueControlWidget::holdTick();
}

void NumberBoxWidget::pressStep(int direction)
{
    if (!sender() || direction == 0) return;
    if (!canSendNow())
    {
        update();
        return;
    }
    stepDirection = direction > 0 ? 1 : -1;
    if (cfg.sendWhileHeld() && !beginHold()) stepDirection = 0; //it asked first, or can't send
    update();
}

void NumberBoxWidget::releaseStep()
{
    if (stepDirection == 0) return;
    const int direction = stepDirection;
    if (cfg.sendWhileHeld()) endHold(); //each step was sent while held
    else
    {
        setValue(value() + direction * stepSize());
        sendNow(cfg.confirmSend());
    }
    stepDirection = 0;
    update();
}

bool NumberBoxWidget::enterValue(const QString &text)
{
    bool ok = false;
    double v = QLocale::c().toDouble(text.trimmed(), &ok);
    if (!ok) v = QLocale().toDouble(text.trimmed(), &ok);
    if (!ok)
    {
        setLastError(tr("\"%1\" isn't a number.").arg(text.trimmed()));
        update();
        return false;
    }
    if (!canSendNow())
    {
        update();
        return false;
    }
    setValue(v);
    return sendNow(cfg.confirmSend());
}

void NumberBoxWidget::mousePressEvent(QMouseEvent *event)
{
    if (editMode() || event->button() != Qt::LeftButton)
    {
        DashWidget::mousePressEvent(event);
        return;
    }
    event->accept();
    const QPoint pos = event->position().toPoint();
    if (minusRect().contains(pos)) pressStep(-1);
    else if (plusRect().contains(pos)) pressStep(1);
    else if (numberRect().contains(pos) && canSendNow())
    {
        bool ok = false;
        const QString text = QInputDialog::getText(this, tr("Send a Value"),
                                                   tr("%1 (%2):").arg(primarySignal().signal, valueShown()),
                                                   QLineEdit::Normal, numberText(value()), &ok);
        if (ok) enterValue(text);
    }
    else update();
}

void NumberBoxWidget::mouseReleaseEvent(QMouseEvent *event)
{
    if (editMode() || event->button() != Qt::LeftButton)
    {
        DashWidget::mouseReleaseEvent(event);
        return;
    }
    event->accept();
    releaseStep();
}

void NumberBoxWidget::paintEvent(QPaintEvent *event)
{
    QFrame::paintEvent(event);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRect inner = contentsRect().adjusted(8, 4, -8, -6);
    paintTitle(p, inner);
    QFontMetrics fm(font());
    const bool ready = canSendNow();
    const QRect minus = minusRect(), plus = plusRect(), number = numberRect();
    if (minus.height() >= 8)
    {
        for (int i = 0; i < 2; i++)
        {
            const QRect face = i == 0 ? minus : plus;
            const bool pressed = stepDirection == (i == 0 ? -1 : 1);
            QColor fill = ready ? accentColour() : dimColour();
            fill.setAlphaF(ready ? (pressed ? 1.0 : 0.75) : 0.18);
            p.setPen(Qt::NoPen);
            p.setBrush(fill);
            p.drawRoundedRect(face, face.height() * 0.2, face.height() * 0.2);
            QPen pen(ready ? palette().color(QPalette::HighlightedText) : dimColour(), std::max(2, face.height() / 10));
            pen.setCapStyle(Qt::RoundCap);
            p.setPen(pen);
            const int arm = face.width() / 4;
            const QPoint c = face.center();
            p.drawLine(c.x() - arm, c.y(), c.x() + arm, c.y());
            if (i == 1) p.drawLine(c.x(), c.y() - arm, c.x(), c.y() + arm);
        }
        const QFont big = fittedFont(font(), valueShown(), number.adjusted(0, 0, 12, 0), int(number.height() * 0.6));
        p.setFont(big);
        p.setPen(ready ? textColour() : dimColour());
        p.drawText(number, Qt::AlignCenter, QFontMetrics(big).elidedText(valueShown(), Qt::ElideRight, number.width()));
        p.setFont(font());
    }
    paintBusValue(p, QRect(inner.left(), inner.bottom() - 2 * fm.height() - 2, inner.width(), fm.height()));
    paintStatus(p, QRect(inner.left(), inner.bottom() - fm.height(), inner.width(), fm.height()));
}

// ---------- KeepAliveWidget ----------

KeepAliveWidget::KeepAliveWidget(const DashWidgetConfig &config, SignalHub *hub, QWidget *parent)
    : ControlWidget(config, hub, parent)
{
    timer.setTimerType(Qt::PreciseTimer);
    connect(&timer, &QTimer::timeout, this, &KeepAliveWidget::tick);
}

KeepAliveWidget::~KeepAliveWidget()
{
    timer.stop(); //the window disarms (and so stops it, with a line in the log) before widgets go
}

ControlSend KeepAliveWidget::request() const
{
    ControlSend out;
    out.control = controlKey();
    out.name = titleText();
    out.ref = primarySignal();
    out.blankKeepsBase = true;
    out.logEach = false;
    QStringList values = cfg.sendValues();
    for (int i = 0; i < cfg.signalRefs.size(); i++)
        if (isCounter(values.value(i))) values[i] = ValueControlWidget::numberText(counterValue(i));
    out.valueText = values.value(0);
    for (int i = 1; i < cfg.signalRefs.size(); i++) out.more.append({cfg.signalRefs[i].signal, values.value(i)});
    return out;
}

bool KeepAliveWidget::isCounter(const QString &valueText)
{
    return valueText.trimmed().compare("counter", Qt::CaseInsensitive) == 0;
}

bool KeepAliveWidget::counterRange(int index, double *lo, double *hi, double *step) const
{
    if (!hub || index < 0 || index >= cfg.signalRefs.size()) return false;
    const SignalValue v = hub->value(cfg.signalRefs[index]);
    if (!v.found || v.info.isFloat || v.info.isString || v.info.bits <= 0) return false;
    *step = v.info.factor != 0.0 ? std::abs(v.info.factor) : 1.0;
    if (v.info.max > v.info.min)
    {
        *lo = std::max(v.info.min, std::min(v.info.bitsMin, v.info.bitsMax));
        *hi = std::min(v.info.max, std::max(v.info.bitsMin, v.info.bitsMax));
    }
    else
    {
        *lo = std::min(v.info.bitsMin, v.info.bitsMax);
        *hi = std::max(v.info.bitsMin, v.info.bitsMax);
    }
    return *hi >= *lo;
}

double KeepAliveWidget::counterValue(int index) const
{
    double lo = 0.0, hi = 0.0, step = 1.0;
    if (!counterRange(index, &lo, &hi, &step)) return 0.0;
    const qint64 count = qint64(std::floor((hi - lo) / step + 1e-9)) + 1; //values it goes through
    const qint64 steps = index < counterSteps.size() ? counterSteps[index] : 0;
    return lo + double(steps % std::max<qint64>(1, count)) * step;
}

void KeepAliveWidget::advanceCounters()
{
    while (counterSteps.size() < cfg.signalRefs.size()) counterSteps.append(0);
    for (int i = 0; i < cfg.signalRefs.size(); i++)
        if (isCounter(cfg.sendValues().value(i))) counterSteps[i]++;
}

QString KeepAliveWidget::messageText() const
{
    const MessageRef ref = sender() ? sender()->messageFor(primarySignal()) : MessageRef();
    if (!ref.isValid()) return primarySignal().message;
    return primarySignal().message.isEmpty() ? ref.idText() : tr("%1 (%2)").arg(primarySignal().message, ref.idText());
}

QString KeepAliveWidget::valuesText() const
{
    const ControlFrame preview = sender() ? sender()->build(request()) : ControlFrame();
    if (!preview.ok) return preview.error;
    QString text = preview.assignments.isEmpty() ? tr("every signal as in %1").arg(preview.base)
                                                 : tr("%1; the others as in %2").arg(preview.assignments, preview.base);
    //the counters, which the assignments show at their next value
    QStringList counters;
    for (int i = 0; i < cfg.signalRefs.size(); i++)
    {
        double lo, hi, step;
        if (isCounter(cfg.sendValues().value(i)) && counterRange(i, &lo, &hi, &step))
            counters << tr("%1 counts %2 to %3").arg(cfg.signalRefs[i].signal, ValueControlWidget::numberText(lo),
                                                     ValueControlWidget::numberText(hi));
    }
    if (!counters.isEmpty()) text += "; " + counters.join(", ");
    return text;
}

QString KeepAliveWidget::startQuestion() const
{
    return tr("Send %1 on bus %2 every %3 ms until it's stopped or the controls are disarmed?")
               .arg(messageText())
               .arg(primarySignal().bus)
               .arg(cfg.intervalMs())
        + "\n\n" + tr("Values: %1.").arg(valuesText());
}

bool KeepAliveWidget::start()
{
    if (running || !sender()) return running;
    if (!canSendNow())
    {
        update();
        return false;
    }
    const ControlFrame preview = sender()->build(request());
    if (!preview.ok)
    {
        setLastError(preview.error);
        update();
        return false;
    }
    if (cfg.confirmSend() && !sender()->confirm(startQuestion())) return false;
    running = true;
    count = 0;
    heldBack = 0;
    counterSteps = QList<qint64>(cfg.signalRefs.size(), 0); //each start counts from the lowest value again
    setLastError(QString());
    if (hub)
        hub->addControlEvent(tr("%1: started sending %2 every %3 ms on bus %4 (%5)")
                                 .arg(titleText(), messageText())
                                 .arg(cfg.intervalMs())
                                 .arg(primarySignal().bus)
                                 .arg(valuesText()),
                             "sent", preview.frame.frameId());
    tick();
    if (running) timer.start(cfg.intervalMs());
    update();
    return running;
}

void KeepAliveWidget::stop(const QString &reason)
{
    if (!running) return;
    timer.stop();
    running = false;
    if (hub)
    {
        QString text = count == 1 ? tr("%1: stopped sending %2 after 1 frame").arg(titleText(), messageText())
                                  : tr("%1: stopped sending %2 after %3 frames").arg(titleText(), messageText()).arg(count);
        if (heldBack > 0) text += tr(" (%1 held back by the rate limits)").arg(heldBack);
        if (!reason.isEmpty()) text += ": " + reason;
        const MessageRef ref = sender() ? sender()->messageFor(primarySignal()) : MessageRef();
        hub->addControlEvent(text, "info", ref.isValid() ? ref.id : 0);
    }
    update();
}

void KeepAliveWidget::toggleRunning()
{
    if (running) stop(tr("stopped by hand"));
    else start();
}

void KeepAliveWidget::tick()
{
    if (!running || !sender()) return;
    const ControlFrame result = sender()->send(request());
    if (result.ok)
    {
        count++;
        advanceCounters(); //a frame held back or refused sends the same count again next time
        setLastError(QString());
    }
    else if (result.heldBack)
    {
        heldBack++;
        setLastError(result.error);
    }
    else
    {
        setLastError(result.error);
        stop(result.error);
    }
    update();
}

QString KeepAliveWidget::statusText() const
{
    if (running)
    {
        QString text = count == 1 ? tr("Sending every %1 ms: 1 frame sent").arg(cfg.intervalMs())
                                  : tr("Sending every %1 ms: %2 frames sent").arg(cfg.intervalMs()).arg(count);
        if (heldBack > 0) text += tr(", %1 held back").arg(heldBack);
        return text;
    }
    const QString blocked = blockedText();
    if (!blocked.isEmpty()) return blocked;
    if (!lastError().isEmpty()) return lastError();
    if (count > 0) return count == 1 ? tr("Stopped after 1 frame") : tr("Stopped after %1 frames").arg(count);
    return tr("Armed: click to start");
}

QRect KeepAliveWidget::faceRect() const
{
    QRect area = contentsRect().adjusted(8, 4, -8, -6);
    QFontMetrics fm(font());
    area.setTop(area.top() + fm.height() + 2);
    area.setBottom(area.bottom() - fm.height() - 2);
    return area;
}

void KeepAliveWidget::mousePressEvent(QMouseEvent *event)
{
    if (editMode() || event->button() != Qt::LeftButton)
    {
        DashWidget::mousePressEvent(event);
        return;
    }
    event->accept();
    toggleRunning();
}

void KeepAliveWidget::armedChanged(bool armed)
{
    if (!armed) stop(tr("the controls were disarmed"));
    ControlWidget::armedChanged(armed);
}

void KeepAliveWidget::configChanged()
{
    stop(tr("its settings changed"));
    ControlWidget::configChanged();
}

void KeepAliveWidget::aboutToDetach()
{
    stop(tr("it was removed"));
    ControlWidget::aboutToDetach();
}

void KeepAliveWidget::paintEvent(QPaintEvent *event)
{
    QFrame::paintEvent(event);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRect inner = contentsRect().adjusted(8, 4, -8, -6);
    paintTitle(p, inner);
    const QRect face = faceRect();
    if (face.height() > 8 && face.width() > 8)
    {
        const bool ready = canSendNow();
        QColor fill = ready || running ? accentColour() : dimColour();
        fill.setAlphaF(running ? 1.0 : ready ? 0.35 : 0.18);
        const qreal radius = std::min(face.height(), face.width()) * 0.18;
        p.setPen(running || !ready ? Qt::NoPen : QPen(accentColour(), 2));
        p.setBrush(fill);
        p.drawRoundedRect(face, radius, radius);
        const QString big = running ? QString::number(count) : tr("Start");
        const QString small = running ? tr("every %1 ms, click to stop").arg(cfg.intervalMs())
                                      : tr("%1 every %2 ms").arg(messageText()).arg(cfg.intervalMs());
        QFontMetrics fm(font());
        const QRect bigRect = face.adjusted(4, 2, -4, -fm.height() - 4);
        const QFont bigFont = fittedFont(font(), big, bigRect, int(bigRect.height() * 0.7));
        p.setFont(bigFont);
        p.setPen(running ? palette().color(QPalette::HighlightedText) : ready ? textColour() : dimColour());
        p.drawText(bigRect, Qt::AlignCenter, big);
        p.setFont(font());
        p.drawText(QRect(face.left() + 4, face.bottom() - fm.height() - 2, face.width() - 8, fm.height()),
                   Qt::AlignCenter, fm.elidedText(small, Qt::ElideRight, face.width() - 8));
    }
    QFontMetrics fm(font());
    paintStatus(p, QRect(inner.left(), inner.bottom() - fm.height(), inner.width(), fm.height()));
}
