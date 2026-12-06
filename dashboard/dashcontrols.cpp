#include "dashcontrols.h"
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <algorithm>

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
