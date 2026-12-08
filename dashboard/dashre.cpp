#include "dashre.h"
#include <QHelpEvent>
#include <QPainter>
#include <QPainterPath>
#include <cmath>

namespace {
const QColor GlowColour(255, 176, 0);
const QColor MissingColour(200, 60, 60);

QString hexBytes(const QByteArray &bytes)
{
    QStringList parts;
    for (char c : bytes) parts << QString("%1").arg(quint8(c), 2, 16, QChar('0')).toUpper();
    return parts.join(' ');
}
}

// ---------- raw message ----------

QColor RawMessageWidget::signalColour(int index)
{
    static const QColor colours[] = {QColor(0x4e, 0x79, 0xa7), QColor(0x59, 0xa1, 0x4f), QColor(0xe1, 0x57, 0x59),
                                     QColor(0x76, 0xb7, 0xb2), QColor(0xb0, 0x7a, 0xa1), QColor(0x9c, 0x75, 0x5f),
                                     QColor(0x3b, 0x8e, 0xd0), QColor(0xd3, 0x72, 0xc4), QColor(0x6b, 0x8e, 0x23),
                                     QColor(0x8c, 0x8c, 0x8c)};
    const int n = int(sizeof(colours) / sizeof(colours[0]));
    return colours[((index % n) + n) % n];
}

double RawMessageWidget::bitGlow(int bit) const
{
    if (!hub || cfg.fadeMs() <= 0) return 0.0;
    const qint64 age = hub->bitAgeMs(cfg.messageRef(), bit);
    if (age < 0 || age >= cfg.fadeMs()) return 0.0;
    return 1.0 - double(age) / cfg.fadeMs();
}

bool RawMessageWidget::advanceAnimation(qint64 ms)
{
    Q_UNUSED(ms);
    if (!hub || cfg.fadeMs() <= 0) return false;
    const int bits = int(hub->message(cfg.messageRef()).payload.size()) * 8;
    bool fading = false;
    for (int b = 0; b < bits && !fading; b++) fading = bitGlow(b) > 0.0;
    //one more repaint once the last one has faded, so it ends dark
    const bool repaint = fading || wasFading;
    wasFading = fading;
    return repaint;
}

int RawMessageWidget::bitAt(const QPoint &pos) const
{
    if (cfg.hexView() || gridRows <= 0 || !gridRect.contains(pos)) return -1;
    const double cw = gridRect.width() / 8.0, ch = double(gridRect.height()) / gridRows;
    const int col = std::clamp(int((pos.x() - gridRect.left()) / cw), 0, 7);
    const int row = std::clamp(int((pos.y() - gridRect.top()) / ch), 0, gridRows - 1);
    const int bitInByte = cfg.lsbFirst() ? col : 7 - col;
    return row * 8 + bitInByte;
}

bool RawMessageWidget::event(QEvent *event)
{
    if (event->type() == QEvent::ToolTip) tipPos = static_cast<QHelpEvent *>(event)->pos();
    return DashWidget::event(event);
}

QString RawMessageWidget::tooltipText() const
{
    const MessageRef ref = cfg.messageRef();
    if (!ref.isValid()) return tr("No message chosen");
    QStringList lines;
    lines << "<b>" + (hub ? hub->messageTitle(ref) : ref.fullName()).toHtmlEscaped() + "</b>";
    lines << (ref.bus >= 0 ? tr("Bus %1 only").arg(ref.bus) : tr("Any bus"));
    const MessageState m = hub ? hub->message(ref) : MessageState();
    if (!m.hasValue)
    {
        lines << tr("No frames yet");
        return lines.join("<br>");
    }
    lines << tr("Payload: %1").arg(hexBytes(m.payload));
    lines << tr("Frames: %1, last at %2 s on bus %3").arg(m.frames).arg(double(m.frameTimeUs) / 1e6, 0, 'f', 3).arg(m.bus);
    const int bit = bitAt(tipPos);
    if (bit >= 0 && bit < m.payload.size() * 8)
    {
        const int value = (quint8(m.payload[bit / 8]) >> (bit % 8)) & 1;
        lines << tr("Byte %1, bit %2 (bit %3): %4").arg(bit / 8).arg(bit % 8).arg(bit).arg(value);
        const qint64 age = hub->bitAgeMs(ref, bit);
        if (age >= 0) lines << tr("Last changed %1 s ago").arg(double(age) / 1000.0, 0, 'f', 2);
        for (const MessageLayoutSignal &s : hub->messageLayout(ref))
        {
            const int pos = int(s.bits.indexOf(bit));
            if (pos < 0) continue;
            lines << tr("%1, bit %2 of %3").arg(s.name.toHtmlEscaped()).arg(s.bits.size() - 1 - pos).arg(s.bits.size());
        }
    }
    if (isStale()) lines << tr("Stale: no frame for over %1 ms").arg(cfg.staleMs);
    return lines.join("<br>");
}

void RawMessageWidget::paintEvent(QPaintEvent *event)
{
    QFrame::paintEvent(event);
    QPainter p(this);
    p.setRenderHint(QPainter::TextAntialiasing);
    const QRect area = contentsRect().adjusted(8, 4, -8, -6);
    gridRows = 0;
    if (area.width() < 16 || area.height() < 16) return;
    const QRect rest = paintTitle(p, area);

    const MessageState m = hub ? hub->message(cfg.messageRef()) : MessageState();
    if (!cfg.messageRef().isValid() || !m.hasValue || m.payload.isEmpty())
    {
        p.setPen(dimColour());
        const QString text = !cfg.messageRef().isValid() ? tr("No message chosen")
                             : m.hasValue ? tr("No data bytes") : tr("No frames yet");
        p.drawText(rest, Qt::AlignCenter, text);
        return;
    }
    if (cfg.hexView()) paintHex(p, rest, m);
    else paintBits(p, rest, m);
}

void RawMessageWidget::paintBits(QPainter &p, const QRect &area, const MessageState &m)
{
    const int rows = int(m.payload.size());
    const bool dim = isStale();
    QFont small = font();
    //room for the byte number on the left and the byte in hex on the right
    int labelPx = std::clamp(area.height() / (rows + 1) * 6 / 10, 6, 12);
    small.setPixelSize(labelPx);
    QFontMetrics sfm(small);
    const bool labels = area.height() / (rows + 1) >= 8 && area.width() >= 120;
    const int left = labels ? sfm.horizontalAdvance("63") + 6 : 0;
    const int right = labels ? sfm.horizontalAdvance("FF") + 8 : 0;
    const int top = labels ? sfm.height() + 2 : 0;
    QRect grid(area.left() + left, area.top() + top, area.width() - left - right, area.height() - top);
    if (grid.width() < 16 || grid.height() < rows) return;
    //square-ish cells: no taller than wide
    const double cw = grid.width() / 8.0;
    double ch = std::min(double(grid.height()) / rows, cw);
    grid.setHeight(int(ch * rows));
    gridRect = grid;
    gridRows = rows;

    auto cellRect = [&](int bit) {
        const QPoint c = bitCell(bit, cfg.lsbFirst());
        return QRectF(grid.left() + c.x() * cw, grid.top() + c.y() * ch, cw, ch);
    };

    //which DBC signal each bit belongs to
    const QList<MessageLayoutSignal> layout = hub ? hub->messageLayout(cfg.messageRef()) : QList<MessageLayoutSignal>();
    QVector<int> owner(rows * 8, -1);
    for (int s = 0; s < layout.size(); s++)
        for (int bit : layout[s].bits)
            if (bit >= 0 && bit < owner.size()) owner[bit] = s;

    QColor text = dim ? dimColour() : textColour();
    if (labels)
    {
        p.setFont(small);
        p.setPen(dimColour());
        for (int col = 0; col < 8; col++)
        {
            const int bitInByte = cfg.lsbFirst() ? col : 7 - col;
            p.drawText(QRectF(grid.left() + col * cw, area.top(), cw, top), Qt::AlignCenter, QString::number(bitInByte));
        }
        for (int row = 0; row < rows; row++)
        {
            const QRectF r(area.left(), grid.top() + row * ch, left - 4, ch);
            p.setPen(dimColour());
            p.drawText(r, Qt::AlignRight | Qt::AlignVCenter, QString::number(row));
            p.setPen(text);
            p.drawText(QRectF(grid.right() + 6, grid.top() + row * ch, right - 6, ch), Qt::AlignLeft | Qt::AlignVCenter,
                       QString("%1").arg(quint8(m.payload[row]), 2, 16, QChar('0')).toUpper());
        }
    }

    p.setRenderHint(QPainter::Antialiasing);
    const QColor grid0 = palette().color(QPalette::Mid);
    for (int bit = 0; bit < rows * 8; bit++)
    {
        const QRectF r = cellRect(bit).adjusted(0.5, 0.5, -0.5, -0.5);
        if (owner[bit] >= 0)
        {
            QColor bg = signalColour(owner[bit]);
            bg.setAlphaF(0.22);
            p.fillRect(r, bg);
        }
        const double glow = dim ? 0.0 : bitGlow(bit);
        if (glow > 0.0)
        {
            QColor g = GlowColour;
            g.setAlphaF(0.85 * glow);
            p.fillRect(r, g);
        }
        p.setPen(QPen(grid0, 0.5));
        p.setBrush(Qt::NoBrush);
        p.drawRect(r);
        //the bit's value: a filled mark for 1, nothing for 0
        if ((quint8(m.payload[bit / 8]) >> (bit % 8)) & 1)
        {
            const double size = std::min(r.width(), r.height()) * 0.42;
            QColor mark = owner[bit] >= 0 && !dim ? signalColour(owner[bit]).darker(115) : text;
            p.setPen(Qt::NoPen);
            p.setBrush(mark);
            const QPointF c = r.center();
            p.drawRoundedRect(QRectF(c.x() - size / 2, c.y() - size / 2, size, size), size * 0.2, size * 0.2);
        }
    }

    //each signal: an outline around its bits on every row, and its name where it fits
    QFont nameFont = font();
    nameFont.setPixelSize(std::clamp(int(ch * 0.32), 6, 11));
    QFontMetrics nfm(nameFont);
    const bool names = ch >= 18;
    for (int row = 0; row < rows; row++)
    {
        int col = 0;
        while (col < 8)
        {
            const int bitInByte = cfg.lsbFirst() ? col : 7 - col;
            const int s = owner[row * 8 + bitInByte];
            int end = col + 1;
            while (end < 8 && owner[row * 8 + (cfg.lsbFirst() ? end : 7 - end)] == s) end++;
            if (s >= 0)
            {
                const QRectF run(grid.left() + col * cw + 1, grid.top() + row * ch + 1, (end - col) * cw - 2, ch - 2);
                p.setPen(QPen(signalColour(s), 1.5));
                p.setBrush(Qt::NoBrush);
                p.drawRoundedRect(run, 3, 3);
                if (names && run.width() >= nfm.horizontalAdvance("Ab..."))
                {
                    p.setFont(nameFont);
                    p.setPen(dim ? dimColour() : signalColour(s).darker(130));
                    p.drawText(run.adjusted(3, 1, -3, 0), Qt::AlignLeft | Qt::AlignTop,
                               nfm.elidedText(layout[s].name, Qt::ElideRight, int(run.width()) - 6));
                }
            }
            col = end;
        }
    }
}

void RawMessageWidget::paintHex(QPainter &p, const QRect &area, const MessageState &m)
{
    const int n = int(m.payload.size());
    const int perRow = n > 8 && area.width() > area.height() * 3 ? 16 : 8;
    const int rows = (n + perRow - 1) / perRow;
    const double cw = double(area.width()) / perRow;
    const double ch = std::min(double(area.height()) / rows, cw * 0.9);
    const bool dim = isStale();
    QFont hexFont = font();
    hexFont.setStyleHint(QFont::Monospace);
    hexFont.setFamily("monospace");
    hexFont.setPixelSize(std::clamp(int(std::min(ch * 0.6, cw * 0.5)), 6, 64));
    p.setFont(hexFont);
    p.setRenderHint(QPainter::Antialiasing);
    const double top = area.top() + (area.height() - ch * rows) / 2;
    for (int i = 0; i < n; i++)
    {
        const QRectF r(area.left() + (i % perRow) * cw + 1, top + (i / perRow) * ch + 1, cw - 2, ch - 2);
        double glow = 0.0;
        if (!dim)
            for (int b = 0; b < 8; b++) glow = std::max(glow, bitGlow(i * 8 + b));
        if (glow > 0.0)
        {
            QColor g = GlowColour;
            g.setAlphaF(0.85 * glow);
            p.setPen(Qt::NoPen);
            p.setBrush(g);
            p.drawRoundedRect(r, 3, 3);
        }
        p.setPen(dim ? dimColour() : textColour());
        p.drawText(r, Qt::AlignCenter, QString("%1").arg(quint8(m.payload[i]), 2, 16, QChar('0')).toUpper());
    }
}

// ---------- message rate ----------

MessageRate MessageRateWidget::rate() const
{
    if (!hub) return MessageRate();
    return hub->messageRate(cfg.messageRef(), cfg.windowSeconds() * 1000);
}

bool MessageRateWidget::isMessageMissing() const
{
    return hub && hub->isMessageMissing(cfg.messageRef(), cfg.missingPeriods(), cfg.expectedMs());
}

QString MessageRateWidget::periodText(double ms) const
{
    if (ms <= 0.0) return QStringLiteral("—");
    if (ms >= 1000.0) return tr("%1 s").arg(ms / 1000.0, 0, 'f', ms >= 10000.0 ? 1 : 2);
    return tr("%1 ms").arg(ms, 0, 'f', ms >= 100.0 ? 0 : 1);
}

QString MessageRateWidget::tooltipText() const
{
    const MessageRef ref = cfg.messageRef();
    if (!ref.isValid()) return tr("No message chosen");
    QStringList lines;
    lines << "<b>" + (hub ? hub->messageTitle(ref) : ref.fullName()).toHtmlEscaped() + "</b>";
    lines << (ref.bus >= 0 ? tr("Bus %1 only").arg(ref.bus) : tr("Any bus"));
    lines << tr("Over the last %1 s").arg(cfg.windowSeconds());
    if (cfg.expectedMs() > 0)
        lines << tr("Missing after %1 periods of %2 ms").arg(cfg.missingPeriods()).arg(cfg.expectedMs());
    else lines << tr("Missing after %1 periods without a frame").arg(cfg.missingPeriods());
    const MessageState m = hub ? hub->message(ref) : MessageState();
    if (m.hasValue) lines << tr("Frames: %1, last at %2 s").arg(m.frames).arg(double(m.frameTimeUs) / 1e6, 0, 'f', 3);
    else lines << tr("No frames yet");
    return lines.join("<br>");
}

void MessageRateWidget::paintEvent(QPaintEvent *event)
{
    QFrame::paintEvent(event);
    QPainter p(this);
    p.setRenderHint(QPainter::TextAntialiasing);
    const QRect area = contentsRect().adjusted(8, 4, -8, -6);
    if (area.width() < 16 || area.height() < 16) return;
    const QRect rest = paintTitle(p, area);
    const MessageRef ref = cfg.messageRef();
    const MessageState m = hub ? hub->message(ref) : MessageState();
    if (!ref.isValid() || !m.hasValue)
    {
        p.setPen(dimColour());
        p.drawText(rest, Qt::AlignCenter, ref.isValid() ? tr("No frames yet") : tr("No message chosen"));
        return;
    }

    const MessageRate r = rate();
    const bool missing = isMessageMissing();
    const bool dim = isStale();
    //the figures underneath take up to four rows, if there's room
    QFont small = font();
    small.setPixelSize(std::clamp(rest.height() / 9, 8, 13));
    QFontMetrics sfm(small);
    const int rowH = sfm.height();
    const int figureRows = std::clamp((rest.height() / 2) / std::max(rowH, 1), 0, 4);
    const QRect top(rest.left(), rest.top(), rest.width(), rest.height() - figureRows * rowH - 2);

    if (missing)
    {
        QFont big = font();
        big.setBold(true);
        big.setPixelSize(std::clamp(int(std::min(top.height() * 0.5, top.width() / 6.0)), 8, 200));
        p.setFont(big);
        p.setPen(MissingColour);
        p.drawText(top, Qt::AlignCenter, tr("MISSING"));
    }
    else
    {
        SignalValue v;
        v.found = true;
        v.hasValue = true;
        v.value = r.perSecond;
        v.info.factor = r.perSecond >= 100 ? 1.0 : 0.1;
        v.info.unit = tr("/s");
        paintValueText(p, top, v, dim ? dimColour() : textColour());
    }

    p.setFont(small);
    const QList<QPair<QString, QString>> figures = {
        {tr("Period"), periodText(r.periodMs)},
        {tr("Jitter"), r.frames < 3 ? QStringLiteral("—") : r.jitterMs < 0.05 ? tr("0 ms") : periodText(r.jitterMs)},
        {missing ? tr("No frame for") : tr("Longest gap"),
         periodText(missing ? double(hub->messageGapUs(ref)) / 1000.0 : r.longestGapMs)},
        {tr("Frames"), tr("%1 in %2 s").arg(r.frames).arg(cfg.windowSeconds())}};
    for (int i = 0; i < figureRows; i++)
    {
        const QRect row(rest.left(), top.bottom() + 2 + i * rowH, rest.width(), rowH);
        p.setPen(dimColour());
        p.drawText(row, Qt::AlignLeft | Qt::AlignVCenter, figures[i].first);
        p.setPen(missing && i == 2 ? MissingColour : dim ? dimColour() : textColour());
        p.drawText(row, Qt::AlignRight | Qt::AlignVCenter, figures[i].second);
    }
}

// ---------- bit flags ----------

bool BitFlagsWidget::showsBits() const
{
    if (!hub || cfg.signalRefs.size() != 1) return false;
    return hub->value(cfg.signalRefs.first()).info.bits > 1;
}

QList<BitFlagsWidget::Flag> BitFlagsWidget::flags() const
{
    QList<Flag> list;
    if (!hub) return list;
    const QStringList labels = cfg.bitLabels();
    const bool low = cfg.activeLow();
    if (showsBits())
    {
        const SignalRef ref = cfg.signalRefs.first();
        const SignalValue v = hub->value(ref);
        const int bits = std::min(v.info.bits, 64);
        quint64 raw = 0;
        if (v.hasValue && v.info.factor != 0.0)
            raw = quint64(qint64(std::llround((v.value - v.info.bias) / v.info.factor)));
        for (int i = 0; i < bits; i++)
        {
            Flag f;
            f.label = labels.value(i).trimmed();
            if (f.label.isEmpty() && v.info.hasValueTable) f.label = hub->valueName(ref, qint64(1) << i);
            if (f.label.isEmpty()) f.label = tr("Bit %1").arg(i);
            f.known = v.hasValue;
            const bool set = (raw >> i) & 1;
            f.lit = f.known && (set != low);
            list.append(f);
        }
        return list;
    }
    for (int i = 0; i < cfg.signalRefs.size(); i++)
    {
        const SignalValue v = hub->value(cfg.signalRefs[i]);
        Flag f;
        f.label = labels.value(i).trimmed();
        if (f.label.isEmpty()) f.label = cfg.signalRefs[i].displayName();
        f.known = v.found && v.hasValue && !v.info.isString;
        const bool set = v.value != 0.0;
        f.lit = f.known && (set != low);
        list.append(f);
    }
    return list;
}

int BitFlagsWidget::columnsFor(int count, const QSize &area) const
{
    if (count <= 0) return 1;
    if (cfg.flagColumns() > 0) return std::min(cfg.flagColumns(), count);
    //the layout that gives each lamp and its label the most room (a label wants about three times its height)
    int best = 1;
    double bestScore = -1.0;
    for (int c = 1; c <= count; c++)
    {
        const int rows = (count + c - 1) / c;
        const double w = double(area.width()) / c, h = double(area.height()) / rows;
        const double score = std::min(w / 3.0, h);
        if (score > bestScore + 0.01)
        {
            bestScore = score;
            best = c;
        }
    }
    return best;
}

void BitFlagsWidget::paintEvent(QPaintEvent *event)
{
    QFrame::paintEvent(event);
    QPainter p(this);
    p.setRenderHint(QPainter::TextAntialiasing);
    const QRect area = contentsRect().adjusted(8, 4, -8, -6);
    if (area.width() < 16 || area.height() < 16) return;
    const QRect rest = paintTitle(p, area);
    const QList<Flag> list = flags();
    if (list.isEmpty())
    {
        p.setPen(dimColour());
        p.drawText(rest, Qt::AlignCenter, cfg.signalRefs.isEmpty() ? tr("No signal chosen") : tr("No bits"));
        return;
    }
    const int cols = columnsFor(int(list.size()), rest.size());
    const int rows = (int(list.size()) + cols - 1) / cols;
    const double cw = double(rest.width()) / cols, ch = double(rest.height()) / rows;
    const double lamp = std::clamp(std::min(ch * 0.6, cw * 0.3), 4.0, 40.0);
    QFont labelFont = font();
    labelFont.setPixelSize(std::clamp(int(std::min(ch * 0.45, 14.0)), 6, 14));
    QFontMetrics lfm(labelFont);
    p.setFont(labelFont);
    p.setRenderHint(QPainter::Antialiasing);
    const bool dim = isStale();
    const QColor lit = cfg.litColour();
    for (int i = 0; i < list.size(); i++)
    {
        const Flag &f = list[i];
        const QRectF cell(rest.left() + (i % cols) * cw, rest.top() + (i / cols) * ch, cw, ch);
        const QRectF lampRect(cell.left() + 3, cell.center().y() - lamp / 2, lamp, lamp);
        if (f.lit && !dim)
        {
            p.setPen(QPen(lit.darker(130), 1));
            p.setBrush(lit);
        }
        else
        {
            p.setPen(QPen(dimColour(), 1));
            p.setBrush(f.lit ? QBrush(dimColour()) : QBrush(Qt::NoBrush));
        }
        p.drawEllipse(lampRect);
        const QRectF labelRect(lampRect.right() + 5, cell.top(), cell.right() - lampRect.right() - 7, cell.height());
        p.setPen(f.known && !dim ? textColour() : dimColour());
        p.drawText(labelRect, Qt::AlignLeft | Qt::AlignVCenter,
                   lfm.elidedText(f.label, Qt::ElideRight, int(labelRect.width())));
    }
}
