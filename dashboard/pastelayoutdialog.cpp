#include "pastelayoutdialog.h"
#include "dashpollset.h"
#include <QApplication>
#include <QClipboard>
#include <QDialogButtonBox>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QVBoxLayout>

PasteLayoutDialog::PasteLayoutDialog(DBCHandler *handler, const QList<DerivedSignal> &current, QWidget *parent)
    : QDialog(parent), dbcHandler(handler), currentDerived(current), importer(handler, current)
{
    setWindowTitle(tr("Paste Layout"));
    resize(760, 640);
    auto *vbox = new QVBoxLayout(this);

    auto *intro = new QLabel(tr("Paste a dashboard layout written as JSON, for example by an AI given the text from "
                                "<b>Copy Signal List for AI</b>: a whole .sdash file, one page, or a list of widgets. "
                                "Missing sizes and places are filled in, signal names are matched without regard to "
                                "case, and overlapping widgets are moved. Nothing changes until you click Apply."),
                             this);
    intro->setWordWrap(true);
    vbox->addWidget(intro);

    auto *inputRow = new QHBoxLayout();
    inputRow->addWidget(new QLabel(tr("Layout JSON:"), this));
    inputRow->addStretch();
    auto *pasteButton = new QPushButton(tr("Paste from Clipboard"), this);
    connect(pasteButton, &QPushButton::clicked, this, &PasteLayoutDialog::pasteFromClipboard);
    inputRow->addWidget(pasteButton);
    vbox->addLayout(inputRow);

    input = new QPlainTextEdit(this);
    input->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    input->setPlaceholderText(tr("{\"format\": \"savvycan-dashboard\", \"version\": 1, \"pages\": [...]}"));
    input->setLineWrapMode(QPlainTextEdit::NoWrap);
    vbox->addWidget(input, 3);

    vbox->addWidget(new QLabel(tr("What will happen:"), this));
    report = new QPlainTextEdit(this);
    report->setReadOnly(true);
    vbox->addWidget(report, 2);

    addRadio = new QRadioButton(tr("Add as new pages"), this);
    replaceRadio = new QRadioButton(tr("Replace the whole dashboard"), this);
    addRadio->setChecked(true);
    auto *modeRow = new QHBoxLayout();
    modeRow->addWidget(addRadio);
    modeRow->addWidget(replaceRadio);
    modeRow->addStretch();
    vbox->addLayout(modeRow);
    //the dashboard's derived signals only count when the pasted pages join it
    connect(addRadio, &QRadioButton::toggled, this, &PasteLayoutDialog::check);

    buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    buttons->button(QDialogButtonBox::Ok)->setText(tr("Apply"));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    vbox->addWidget(buttons);

    checkTimer.setSingleShot(true);
    checkTimer.setInterval(300);
    connect(&checkTimer, &QTimer::timeout, this, &PasteLayoutDialog::check);
    connect(input, &QPlainTextEdit::textChanged, this, [this]() { checkTimer.start(); });

    //start with the clipboard when it looks like JSON
    const QString clip = QApplication::clipboard()->text();
    if (clip.contains('{') || clip.contains('[')) setText(clip);
    else check();
}

void PasteLayoutDialog::setText(const QString &text)
{
    input->setPlainText(text);
    check();
}

QString PasteLayoutDialog::text() const
{
    return input->toPlainText();
}

void PasteLayoutDialog::pasteFromClipboard()
{
    setText(QApplication::clipboard()->text());
}

bool PasteLayoutDialog::replaceChosen() const
{
    return replaceRadio->isChecked();
}

void PasteLayoutDialog::setReplace(bool replace)
{
    (replace ? replaceRadio : addRadio)->setChecked(true);
}

void PasteLayoutDialog::setCurrentPollSet(const QJsonObject &obd2)
{
    currentPollSet = obd2;
    check();
}

QString PasteLayoutDialog::reportText() const
{
    return report->toPlainText();
}

void PasteLayoutDialog::check()
{
    checkTimer.stop();
    importer = DashLayoutImport(dbcHandler, replaceChosen() ? QList<DerivedSignal>() : currentDerived);
    if (input->toPlainText().trimmed().isEmpty())
    {
        ok = false;
        report->setPlainText(tr("Paste the layout above."));
    }
    else
    {
        ok = importer.read(input->toPlainText().toUtf8());
        QString text = ok ? importer.reportText() : tr("Can't use this: %1").arg(importer.errorString());
        QString pollNote;
        if (ok && !replaceChosen()) DashPollSet::joined(currentPollSet, importer.layout().obd2, &pollNote);
        if (!pollNote.isEmpty()) text += "\n" + pollNote;
        report->setPlainText(text);
    }
    buttons->button(QDialogButtonBox::Ok)->setEnabled(ok);
}
