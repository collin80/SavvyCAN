#include "dashdtc.h"
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QVBoxLayout>
#include <algorithm>

namespace {
QString ecuText(const DtcEntry &e)
{
    return e.ecuText();
}

QString statusText(const DtcEntry &e)
{
    if (!e.present) return QObject::tr("cleared");
    if (e.stale) return QObject::tr("no DM1 for 3 s");
    if (e.dtc.kind == DtcDecode::Kind::Broadcast) return QObject::tr("active");
    const QString words = DtcDecode::statusText(e.dtc);
    if (e.dtc.kind == DtcDecode::Kind::Uds) return words.isEmpty() ? DtcDecode::kindName(e.dtc.kind) : words;
    return words.isEmpty() ? DtcDecode::kindName(e.dtc.kind) : DtcDecode::kindName(e.dtc.kind) + ", " + words;
}

QString secondsText(qint64 us)
{
    return QString::number(double(us) / 1e6, 'f', 1) + " s";
}

QString hexId(quint32 id)
{
    return "0x" + QString::number(id, 16).toUpper().rightJustified(id > 0x7FF ? 8 : 3, '0');
}

QString sourceName(const QString &source)
{
    if (source == "obd") return QObject::tr("OBD-II");
    if (source == "uds") return QObject::tr("UDS");
    if (source == "kwp") return QObject::tr("KWP2000");
    if (source == "j1939") return QObject::tr("J1939");
    if (source == "broadcast") return QObject::tr("broadcast");
    return source;
}
}

// ---------- widget ----------

DtcListWidget::DtcListWidget(const DashWidgetConfig &config, SignalHub *hub, QWidget *parent)
    : DashWidget(config, hub, parent)
{
    if (hub) hub->dtcTracker().addUser();
}

DtcListWidget::~DtcListWidget()
{
    if (hub) hub->dtcTracker().removeUser();
}

void DtcListWidget::aboutToDetach()
{
    if (hub) hub->dtcTracker().removeUser();
}

QList<DtcEntry> DtcListWidget::rows() const
{
    QList<DtcEntry> list;
    if (!hub) return list;
    const QString source = cfg.dtcSource();
    for (const DtcEntry &e : hub->dtcTracker().entries())
    {
        if (cfg.presentOnly() && !e.present) continue;
        if (source != "all" && DtcDecode::sourceOf(e.dtc.kind) != source) continue;
        list.append(e);
    }
    //present ones first, then the most recently seen. Broadcast codes come after those and stay put, in the
    //order of their numbers: an ECU sends them in turn, so "most recently seen" would shuffle them all the time.
    //A broadcast code only moves, down to the cleared ones, when it goes.
    std::stable_sort(list.begin(), list.end(), [](const DtcEntry &a, const DtcEntry &b) {
        if (a.present != b.present) return a.present;
        const bool aBroadcast = a.dtc.kind == DtcDecode::Kind::Broadcast;
        const bool bBroadcast = b.dtc.kind == DtcDecode::Kind::Broadcast;
        if (aBroadcast != bBroadcast) return !aBroadcast;
        if (!aBroadcast) return a.lastUs > b.lastUs;
        if (a.dtc.code != b.dtc.code) return a.dtc.code < b.dtc.code;
        if (a.ecuName != b.ecuName) return a.ecuName < b.ecuName;
        return a.bus < b.bus;
    });
    return list;
}

int DtcListWidget::rowAt(const QPoint &pos) const
{
    if (pos.y() < firstRowTop || rowHeight <= 0) return -1;
    int row = (pos.y() - firstRowTop) / rowHeight;
    return row < shown ? row : -1;
}

bool DtcListWidget::canClear(int row) const
{
    const QList<DtcEntry> list = rows();
    if (row < 0 || row >= list.size()) return false;
    const QString source = DtcDecode::sourceOf(list[row].dtc.kind);
    return source == "obd" || source == "uds";
}

void DtcListWidget::requestClear(int row)
{
    if (!canClear(row)) return;
    const DtcEntry e = rows().at(row);
    emit clearRequested(e.bus, e.ecu, e.dtc.kind == DtcDecode::Kind::Uds);
}

QStringList DtcListWidget::pollerHints() const
{
    if (!hub) return {};
    return pollerHints(cfg.dtcSource(), hub->dtcTracker().poller(), hub->dtcTracker().settings());
}

QStringList DtcListWidget::pollerHints(const QString &source, const PollerStatus &poller, const DtcSettings &settings)
{
    QStringList hints;
    const bool obd = poller.readsObdDtcs(), uds = poller.readsUdsDtcs();
    if (source != "all")
    {
        QStringList hidden; //what the poller reads that this list leaves out
        if (obd && source != "obd") hidden << sourceName("obd");
        if (uds && source != "uds")
        {
            const int n = int(poller.udsEcus.size());
            hidden << (n == 1 ? tr("UDS (1 ECU)") : tr("UDS (%1 ECUs)").arg(n));
        }
        if (!hidden.isEmpty())
            hints << tr("The OBD-II Poller also reads %1 codes; this list shows %2 codes only (Properties).")
                         .arg(hidden.join(tr(" and ")), sourceName(source));
    }
    if (obd && (source == "all" || source == "obd"))
    {
        if (!poller.addressing29 && !settings.isReplyId(0x7E8, false))
            hints << tr("The OBD-II Poller asks 0x7DF, but DTC Settings doesn't read 0x7E8-0x7EF.");
        else if (poller.addressing29 && !settings.isReplyId(0x18DAF110, true))
            hints << tr("The OBD-II Poller asks 0x18DB33F1, but DTC Settings doesn't read 0x18DAF1xx.");
    }
    return hints;
}

void DtcListWidget::setPollerActions(bool available)
{
    if (pollerActions == available) return;
    pollerActions = available;
    update();
}

bool DtcListWidget::canAskPoller() const
{
    return pollerActions && hub && !hub->isReviewing();
}

void DtcListWidget::requestReadDtcs()
{
    if (canAskPoller()) emit readDtcsRequested();
}

void DtcListWidget::requestDtcPolling(bool on)
{
    if (canAskPoller()) emit dtcPollingRequested(on);
}

void DtcListWidget::addMenuActions(QMenu *menu, const QPoint &pos)
{
    const int row = rowAt(pos);
    if (row >= 0)
    {
        const DtcEntry e = rows().value(row);
        QAction *clear = menu->addAction(tr("Clear Codes in %1...").arg(e.ecuText()));
        if (!canClear(row))
        {
            clear->setEnabled(false);
            clear->setText(tr("Clear Codes: not for %1 codes").arg(DtcDecode::kindName(e.dtc.kind)));
        }
        clear->setToolTip(tr("Opens the OBD-II Poller's clear dialog for this ECU; the dashboard sends nothing"));
        connect(clear, &QAction::triggered, this, [this, row]() { requestClear(row); });
        menu->addSeparator();
    }

    //the poller asks; the dashboard only passes the request on
    const PollerStatus poller = hub ? hub->dtcTracker().poller() : PollerStatus();
    QAction *read = menu->addAction(tr("Read DTCs Now (OBD-II Poller)"));
    read->setEnabled(canAskPoller());
    read->setToolTip(tr("The OBD-II Poller asks the ECUs for their codes once (finding them first if it has to)"));
    connect(read, &QAction::triggered, this, &DtcListWidget::requestReadDtcs);
    const int seconds = poller.dtcIntervalMs > 0 ? poller.dtcIntervalMs / 1000 : DtcPollSeconds;
    QAction *every = menu->addAction(tr("Read DTCs Every %1 s").arg(seconds));
    every->setCheckable(true);
    every->setChecked(poller.running && poller.dtcIntervalMs > 0);
    every->setEnabled(canAskPoller());
    every->setToolTip(tr("The OBD-II Poller reads the codes while it polls, starting the poll if it isn't running"));
    connect(every, &QAction::triggered, this, [this](bool checked) { requestDtcPolling(checked); });
}

QString DtcListWidget::emptyText() const
{
    if (hub && hub->dtcTracker().replyCount() > 0) return tr("No DTCs: the ECUs that replied have none");
    //live, with a poller to ask, and it isn't reading codes: say so, above the links
    if (hub && canAskPoller() && cfg.dtcSource() != "broadcast")
    {
        const PollerStatus &poller = hub->dtcTracker().poller();
        if (!(poller.running && poller.dtcIntervalMs > 0))
            return tr("Nothing is asking for trouble codes: the OBD-II Poller isn't reading DTCs.");
    }
    if (hub && cfg.dtcSource() == "broadcast")
        return hub->dtcTracker().settings().broadcasts.isEmpty()
            ? tr("No broadcast code messages are set up. Name them in Options > DTC Settings.")
            : tr("No trouble codes seen yet in the broadcast code messages.");
    return tr("No DTCs seen yet. Replies to OBD-II Mode 03, 07 and 0A, UDS 19 02 and KWP2000 18 requests (from the "
              "OBD-II Poller, the UDS Scanner or a tester) show here, and J1939 DM1 and DM2 broadcasts.");
}

void DtcListWidget::paintEvent(QPaintEvent *event)
{
    QFrame::paintEvent(event);
    QPainter p(this);
    p.setRenderHint(QPainter::TextAntialiasing);
    QRect area = paintTitle(p, contentsRect().adjusted(8, 4, -8, -6));
    shown = 0;
    readNowRect = everyRect = QRect();
    if (area.width() < 20 || area.height() < 10) return;

    const QList<DtcEntry> list = rows();
    QFontMetrics fm(font());
    p.setFont(font());
    rowHeight = fm.height() + 6;
    const QStringList hints = pollerHints();

    if (list.isEmpty())
    {
        QString text = emptyText();
        if (!hints.isEmpty()) text += QString(2, QChar('\n')) + hints.join(QChar('\n'));

        //nothing has replied yet: links to have the poller ask
        if (hub && hub->dtcTracker().replyCount() == 0 && canAskPoller() && !editMode()
            && area.height() > rowHeight * 3)
        {
            const PollerStatus &poller = hub->dtcTracker().poller();
            const bool polling = poller.running && poller.dtcIntervalMs > 0;
            QFont linkFont = font();
            linkFont.setUnderline(true);
            const QFontMetrics lfm(linkFont);
            const QString now = tr("Read DTCs now");
            const QString every = tr("Read every %1 s").arg(DtcPollSeconds);
            const int gap = lfm.horizontalAdvance("    ");
            const int width = lfm.horizontalAdvance(now) + (polling ? 0 : gap + lfm.horizontalAdvance(every));
            const int top = area.bottom() - rowHeight + 1;
            int x = area.left() + std::max(0, (area.width() - width) / 2);
            p.setFont(linkFont);
            p.setPen(palette().color(QPalette::Active, QPalette::Link));
            readNowRect = QRect(x, top, lfm.horizontalAdvance(now), rowHeight);
            p.drawText(readNowRect, Qt::AlignCenter, now);
            if (!polling)
            {
                everyRect = QRect(readNowRect.right() + 1 + gap, top, lfm.horizontalAdvance(every), rowHeight);
                p.drawText(everyRect, Qt::AlignCenter, every);
            }
            p.setFont(font());
            area.setBottom(top - 1);
        }
        p.setPen(dimColour());
        p.drawText(area, Qt::AlignCenter | Qt::TextWordWrap, text);
        return;
    }

    //hints at the bottom, one line each (the tooltip has them whole)
    if (!hints.isEmpty() && area.height() > rowHeight * (int(hints.size()) + 2))
    {
        p.setPen(dimColour());
        for (int i = 0; i < hints.size(); i++)
        {
            QRect r(area.left() + 3, area.bottom() - rowHeight * (int(hints.size()) - i) + 1, area.width() - 6, rowHeight);
            p.drawText(r, Qt::AlignLeft | Qt::AlignVCenter, fm.elidedText(hints[i], Qt::ElideRight, r.width()));
        }
        area.setBottom(area.bottom() - rowHeight * int(hints.size()));
    }

    //columns, dropped from the right as the widget gets narrower
    struct Column { QString header; int width; };
    int codeW = fm.horizontalAdvance("P0000-00") + 12;
    int ecuW = fm.horizontalAdvance("0x7E8") + 12, statusW = fm.horizontalAdvance(tr("Status")) + 12;
    for (const DtcEntry &e : list)
    {
        codeW = std::max(codeW, fm.horizontalAdvance(e.dtc.text()) + 12);
        ecuW = std::max(ecuW, fm.horizontalAdvance(ecuText(e)) + 12);
        statusW = std::max(statusW, fm.horizontalAdvance(statusText(e)) + 12);
    }
    statusW = std::min(statusW, area.width() / 3);
    const int timesW = fm.horizontalAdvance("×9999") + 12;
    const int lastW = fm.horizontalAdvance("99999.9 s") + 12;
    bool showDesc = true, showEcu = true, showTimes = true, showLast = true;
    auto fixed = [&]() {
        return codeW + statusW + (showEcu ? ecuW : 0) + (showTimes ? timesW : 0) + (showLast ? lastW : 0);
    };
    if (fixed() + 80 > area.width()) showLast = false;
    if (fixed() + 80 > area.width()) showTimes = false;
    if (fixed() + 60 > area.width()) showDesc = false;
    if (fixed() > area.width()) showEcu = false;
    const int markW = 5; //room for the "new" mark left of the code
    const int descW = showDesc ? area.width() - fixed() - markW : 0;

    //header
    QColor headerColour = textColour();
    headerColour.setAlphaF(0.5);
    const int headerTop = area.top();
    auto drawRow = [&](int top, const QStringList &texts, const QList<int> &widths, const QList<QColor> &colours) {
        int cx = area.left() + markW;
        for (int i = 0; i < texts.size(); i++)
        {
            p.setPen(colours[i]);
            QRect r(cx + 3, top, widths[i] - 6, rowHeight);
            p.drawText(r, Qt::AlignLeft | Qt::AlignVCenter, fm.elidedText(texts[i], Qt::ElideRight, r.width()));
            cx += widths[i];
        }
    };
    QStringList headers{tr("Code")};
    QList<int> widths{codeW};
    if (showDesc) { headers << tr("Description"); widths << descW; }
    if (showEcu) { headers << tr("ECU"); widths << ecuW; }
    headers << tr("Status");
    widths << statusW;
    if (showTimes) { headers << tr("Times"); widths << timesW; }
    if (showLast) { headers << tr("Last seen"); widths << lastW; }
    drawRow(headerTop, headers, widths, QList<QColor>(headers.size(), headerColour));
    QColor rule = textColour();
    rule.setAlphaF(0.15);
    p.setPen(rule);
    p.drawLine(area.left(), headerTop + rowHeight, area.right(), headerTop + rowHeight);

    firstRowTop = headerTop + rowHeight + 1;
    const int fit = std::max(0, (area.bottom() - firstRowTop) / rowHeight);
    shown = std::min(int(list.size()), fit);
    const bool more = shown < list.size() && shown > 0;
    if (more) shown--;

    const qint64 now = hub ? hub->newestFrameTimeUs() : 0;
    const QColor accent = palette().color(QPalette::Active, QPalette::Highlight);
    QColor stripe = textColour();
    stripe.setAlphaF(0.04);
    for (int i = 0; i < shown; i++)
    {
        const DtcEntry &e = list[i];
        const int top = firstRowTop + i * rowHeight;
        if (i % 2 == 1) p.fillRect(QRect(area.left(), top, area.width(), rowHeight), stripe);
        const bool isNew = e.present && now - e.firstUs >= 0 && now - e.firstUs < NewUs;
        if (isNew) p.fillRect(QRect(area.left(), top + 2, 3, rowHeight - 4), accent);

        QColor main = e.present && !e.stale ? textColour() : dimColour();
        QColor codeColour = main;
        if (e.present && !e.stale && DtcDecode::warningLamp(e.dtc)) codeColour = QColor(0xd0, 0x40, 0x40);
        QColor desc = main;
        desc.setAlphaF(main.alphaF() * 0.8);

        QStringList texts{e.dtc.text()};
        QList<QColor> colours{codeColour};
        if (showDesc) { texts << e.description; colours << desc; }
        if (showEcu) { texts << ecuText(e); colours << main; }
        texts << statusText(e);
        colours << main;
        if (showTimes) { texts << QString("×%1").arg(e.count); colours << main; }
        if (showLast) { texts << secondsText(e.lastUs); colours << main; }
        drawRow(top, texts, widths, colours);
    }
    if (more)
    {
        p.setPen(dimColour());
        p.drawText(QRect(area.left() + 3, firstRowTop + shown * rowHeight, area.width() - 6, rowHeight),
                   Qt::AlignLeft | Qt::AlignVCenter,
                   tr("+%n more (make the list taller)", nullptr, int(list.size() - shown)));
    }
}

void DtcListWidget::mousePressEvent(QMouseEvent *event)
{
    const QPoint pos = event->position().toPoint();
    if (!editMode() && event->button() == Qt::LeftButton && (readNowRect.contains(pos) || everyRect.contains(pos)))
    {
        if (readNowRect.contains(pos)) requestReadDtcs();
        else requestDtcPolling(true);
        event->accept();
        return;
    }
    const int row = rowAt(pos);
    if (!editMode() && event->button() == Qt::LeftButton && row >= 0)
    {
        const QList<DtcEntry> list = rows();
        if (row < list.size())
        {
            emit timeClicked(double(list[row].firstUs) / 1e6, list[row].frameId);
            event->accept();
            return;
        }
    }
    DashWidget::mousePressEvent(event);
}

QString DtcListWidget::tooltipText() const
{
    if (!hub) return QString();
    const DtcTracker &t = hub->dtcTracker();
    QStringList lines;
    lines << "<b>" + tr("Diagnostic trouble codes").toHtmlEscaped() + "</b>";
    lines << tr("%n code(s) seen, %1 present", nullptr, int(t.entries().size())).arg(t.presentCount());
    lines << tr("%n DTC reply(ies) read", nullptr, t.replyCount());
    QStringList where;
    if (t.settings().obd11Bit) where << "0x7E8-0x7EF";
    if (t.settings().obd29Bit) where << "0x18DAF1xx";
    if (!t.settings().extraIds.isEmpty()) where << t.settings().extraIdsText();
    lines << tr("Reply IDs: %1").arg(where.isEmpty() ? tr("none") : where.join(", ")).toHtmlEscaped();
    const QString fromPoller = DtcSettingsDialog::pollerIdsText(t.poller());
    if (!fromPoller.isEmpty()) lines << fromPoller.toHtmlEscaped();
    lines << (t.settings().j1939 ? tr("J1939 DM1 and DM2 from any ECU") : tr("J1939 not read"));
    if (!t.settings().broadcasts.isEmpty())
        lines << tr("Broadcast codes: %1").arg(t.settings().broadcastsText()).toHtmlEscaped();
    if (t.descriptionTable().count() > 0) lines << tr("%n description(s) loaded", nullptr, t.descriptionTable().count());
    for (const QString &hint : pollerHints()) lines << hint.toHtmlEscaped();
    lines << tr("Click a code to see the log where it was first seen.");
    return lines.join("<br>");
}

// ---------- settings dialog ----------

DtcSettingsDialog::DtcSettingsDialog(const DtcSettings &s, QWidget *parent) : QDialog(parent)
{
    setWindowTitle(tr("DTC Settings"));
    auto *layout = new QVBoxLayout(this);
    auto *intro = new QLabel(tr("Where the dashboard looks for diagnostic replies. It only listens: the requests "
                                "come from the OBD-II Poller, the UDS Scanner or a tester."), this);
    intro->setWordWrap(true);
    layout->addWidget(intro);

    auto *form = new QFormLayout();
    layout->addLayout(form);
    obd11 = new QCheckBox(tr("0x7E8 to 0x7EF (OBD-II and UDS, 11-bit)"), this);
    obd11->setChecked(s.obd11Bit);
    obd29 = new QCheckBox(tr("0x18DAF1xx (OBD-II and UDS, 29-bit)"), this);
    obd29->setChecked(s.obd29Bit);
    form->addRow(tr("Reply IDs:"), obd11);
    form->addRow(QString(), obd29);
    extraEdit = new QLineEdit(s.extraIdsText(), this);
    extraEdit->setPlaceholderText(tr("0x7A8-0x7AF, 0x6F1"));
    extraEdit->setToolTip(tr("Reply IDs of other ECUs, in hex, as single IDs or ranges"));
    form->addRow(tr("More reply IDs:"), extraEdit);
    pollerLabel = new QLabel(this);
    pollerLabel->setObjectName("pollerLabel");
    pollerLabel->setWordWrap(true);
    pollerLabel->setToolTip(tr("The UDS ECUs listed in the OBD-II Poller's DTCs tab are read too, on its bus, while "
                               "they're listed there. They aren't saved with the dashboard."));
    pollerLabel->hide();
    form->addRow(QString(), pollerLabel);
    extendedCheck = new QCheckBox(tr("Extended addressing on these (the first data byte is an address)"), this);
    extendedCheck->setChecked(s.extendedAddressing);
    form->addRow(QString(), extendedCheck);
    j1939Check = new QCheckBox(tr("J1939 DM1 and DM2 broadcasts, from any ECU (29-bit)"), this);
    j1939Check->setChecked(s.j1939);
    form->addRow(tr("J1939:"), j1939Check);
    broadcastEdit = new QLineEdit(s.broadcastsText(), this);
    broadcastEdit->setPlaceholderText(tr("EMS = 0x18AAFAF1 @0; BMS = 0x18AA2701 @0"));
    broadcastEdit->setToolTip(tr("Messages in which an ECU broadcasts its trouble code as it is, one code at a time"));
    form->addRow(tr("Broadcast codes:"), broadcastEdit);
    auto *broadcastHelp = new QLabel(tr("<small>For ECUs that send their trouble code in a message of their own, "
                                        "with no request. Write <b>name = ID</b> for each, apart by semicolons; then, "
                                        "if needed, <b>@1</b> for one bus only, <b>bytes 0-2</b> for where the code "
                                        "is (the first three bytes when left out) and <b>none FFFFFF</b> for the "
                                        "value that means no code (0 when left out). An ECU with several codes "
                                        "sends them in turn; the list keeps them all.</small>"), this);
    broadcastHelp->setWordWrap(true);
    form->addRow(QString(), broadcastHelp);

    auto *fileRow = new QWidget(this);
    auto *fileLayout = new QHBoxLayout(fileRow);
    fileLayout->setContentsMargins(0, 0, 0, 0);
    fileEdit = new QLineEdit(s.descriptionsFile, fileRow);
    fileEdit->setPlaceholderText(tr("none"));
    auto *browse = new QPushButton(tr("Browse..."), fileRow);
    auto *none = new QPushButton(tr("None"), fileRow);
    fileLayout->addWidget(fileEdit, 1);
    fileLayout->addWidget(browse);
    fileLayout->addWidget(none);
    form->addRow(tr("Descriptions:"), fileRow);
    fileStatus = new QLabel(this);
    fileStatus->setWordWrap(true);
    form->addRow(QString(), fileStatus);
    auto *csvHelp = new QLabel(tr("<small>A CSV file with lines of <b>code,description</b>, or "
                                  "<b>code,description,ECU</b> for one ECU's own text (ECU as its reply ID, such as "
                                  "0x7E8, or a J1939 source address). Codes like P0301, P0301-1C for one UDS failure "
                                  "type, SPN 110 FMI 0 (SPN 110 for every FMI), or a broadcast code in hex with all "
                                  "its digits (C10987). A header line and lines starting "
                                  "with # are skipped. A file named without its folder is looked for beside the "
                                  "dashboard file.</small>"), this);
    csvHelp->setWordWrap(true);
    form->addRow(QString(), csvHelp);

    errorLabel = new QLabel(this);
    errorLabel->setStyleSheet("color: #c03c3c;");
    errorLabel->setWordWrap(true);
    errorLabel->hide();
    layout->addWidget(errorLabel);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, this, &DtcSettingsDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(browse, &QPushButton::clicked, this, [this]() {
        QString start = fileEdit->text().isEmpty() ? QString() : QFileInfo(fileEdit->text()).absolutePath();
        QString path = QFileDialog::getOpenFileName(this, tr("DTC Descriptions"), start,
                                                    tr("CSV files (*.csv *.txt);;All files (*)"));
        if (!path.isEmpty()) setDescriptionsFile(path);
    });
    connect(none, &QPushButton::clicked, this, [this]() { setDescriptionsFile(QString()); });
    connect(fileEdit, &QLineEdit::editingFinished, this, &DtcSettingsDialog::updateDescriptionsStatus);
    updateDescriptionsStatus();
    resize(560, sizeHint().height());
}

void DtcSettingsDialog::setExtraIdsText(const QString &text)
{
    extraEdit->setText(text);
}

void DtcSettingsDialog::setBroadcastsText(const QString &text)
{
    broadcastEdit->setText(text);
}

QString DtcSettingsDialog::pollerIdsText(const PollerStatus &poller)
{
    if (!poller.exists) return QString();
    if (poller.udsEcus.isEmpty()) return tr("From the OBD-II Poller: no UDS ECUs listed there.");
    QStringList ids;
    for (const PollerStatus::UdsEcu &ecu : poller.udsEcus)
        ids << (ecu.name.isEmpty() ? hexId(ecu.replyId) : ecu.name + " " + hexId(ecu.replyId));
    return tr("From the OBD-II Poller (bus %1, not saved): %2").arg(poller.bus).arg(ids.join(", "));
}

void DtcSettingsDialog::setPollerStatus(const PollerStatus &poller)
{
    const QString text = pollerIdsText(poller);
    pollerLabel->setText(text);
    pollerLabel->setVisible(!text.isEmpty());
}

QString DtcSettingsDialog::pollerText() const
{
    return pollerLabel->isHidden() ? QString() : pollerLabel->text();
}

void DtcSettingsDialog::setDashboardFile(const QString &path)
{
    dashboardFile = path;
    updateDescriptionsStatus();
}

void DtcSettingsDialog::setDescriptionsFile(const QString &path)
{
    fileEdit->setText(path);
    updateDescriptionsStatus();
}

QString DtcSettingsDialog::descriptionsStatus() const
{
    return fileStatus->text();
}

void DtcSettingsDialog::updateDescriptionsStatus()
{
    const QString path = fileEdit->text().trimmed();
    if (path.isEmpty())
    {
        fileStatus->setText(tr("Codes are shown without descriptions."));
        return;
    }
    DtcDescriptions d;
    QString error;
    if (d.load(DtcSettings::descriptionsPath(path, dashboardFile), &error))
        fileStatus->setText(tr("%n description(s) in the file.", nullptr, d.count()));
    else fileStatus->setText(tr("Can't read it: %1").arg(error));
}

DtcSettings DtcSettingsDialog::settings() const
{
    DtcSettings s;
    s.obd11Bit = obd11->isChecked();
    s.obd29Bit = obd29->isChecked();
    DtcSettings::parseExtraIds(extraEdit->text(), &s.extraIds, nullptr);
    s.extendedAddressing = extendedCheck->isChecked();
    s.j1939 = j1939Check->isChecked();
    DtcSettings::parseBroadcasts(broadcastEdit->text(), &s.broadcasts, nullptr);
    s.descriptionsFile = fileEdit->text().trimmed();
    return s;
}

QString DtcSettingsDialog::errorText() const
{
    QList<QPair<quint32, quint32>> ranges;
    QString error;
    if (!DtcSettings::parseExtraIds(extraEdit->text(), &ranges, &error)) return error;
    QList<DtcBroadcast> broadcasts;
    if (!DtcSettings::parseBroadcasts(broadcastEdit->text(), &broadcasts, &error)) return error;
    const QString path = fileEdit->text().trimmed();
    if (!path.isEmpty())
    {
        DtcDescriptions d;
        if (!d.load(DtcSettings::descriptionsPath(path, dashboardFile), &error)) return tr("Descriptions: %1").arg(error);
    }
    return QString();
}

void DtcSettingsDialog::accept()
{
    const QString error = errorText();
    if (!error.isEmpty())
    {
        errorLabel->setText(error);
        errorLabel->show();
        return;
    }
    QDialog::accept();
}
