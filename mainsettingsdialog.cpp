#include "mainsettingsdialog.h"
#include "ui_mainsettingsdialog.h"
#include "helpwindow.h"
#include <qevent.h>
#include <QDebug>
#include <QDir>
#include <QRegularExpression>
#include <QCoreApplication>
#include <QScrollArea>
#include <QScreen>
#include <QVBoxLayout>
#include <QDebug>
#include <QScreen>
#include "simplecrypt.h"
#include "mcp/mcpserver.h"
#include "mcp/mcpfiles.h"
#include "mcp/mcptransmit.h"
#include <QDir>
#include <QFileDialog>
#include <QClipboard>
#include <QGuiApplication>

//using this simple encryption library to obfuscate stored password a bit. It's not super secure but better than
//storing a password in straight plaintext. You have the source to this application anyway, whatever algorithm used,
//whatever key, you'd see it. Just behave yourselves
SimpleCrypt crypto(Q_UINT64_C(0xdeadbeefface6285));

static QStringList availableLanguageCodes()
{
    QStringList codes;
    QDir transDir(QCoreApplication::applicationDirPath() + "/translations");
    QStringList list = transDir.entryList(QStringList() << "SavvyCAN_*.qm");
    //* just for test purposes
    if (list.isEmpty()) {
        // maybe only ts files exist during development
        list = transDir.entryList(QStringList() << "SavvyCAN_*.ts");
    }
    for (QString file : list) {
        QRegularExpression re("SavvyCAN_(.*)\\.(qm|ts)");
        QRegularExpressionMatch match = re.match(file);
        if (match.hasMatch()) {
            codes << match.captured(1);
        }
    }
    return codes;
}

void MainSettingsDialog::populateLanguageCombo()
{
    ui->comboLanguage->clear();
    QStringList codes = availableLanguageCodes();
    if (codes.isEmpty()) {
        codes << "en"; // fallback
    }
    for (const QString &code : codes) {
        QLocale locale(code);
        QString name = locale.nativeLanguageName();
        qInfo() << code;
        if (name.isEmpty())
            name = code;
        ui->comboLanguage->addItem(name, code);
    }
}

MainSettingsDialog::MainSettingsDialog(QWidget *parent) :
    QDialog(parent),
    ui(new Ui::MainSettingsDialog)
{
    QSettings settings;
    ui->setupUi(this);

    // The .ui wraps every setting in a scroll area so translations or larger fonts stay reachable;
    // just keep the dialog from opening larger than the screen.
    if (QScreen *currentScreen = screen()) {
        resize(size().boundedTo(currentScreen->availableGeometry().size() * 0.9));
    }

    populateLanguageCombo();

    //TODO: This is still hard coded to support only two buses. Sometimes there is none, sometimes 1, sometimes much more than 2. Fix this.
    ui->comboSendingBus->addItem(tr("None"));
    ui->comboSendingBus->addItem(tr("0"));
    ui->comboSendingBus->addItem(tr("1"));
    ui->comboSendingBus->addItem(tr("All"));
    ui->comboSendingBus->addItem(tr("From File"));

    //update the GUI with all the settings we have stored giving things
    //defaults if nothing was stored (if this is the first time)
    ui->cbDisplayHex->setChecked(settings.value("Main/UseHex", true).toBool());
    ui->cbDisplayHexAndDec->setChecked(settings.value("Main/UseHexAndDec", false).toBool());
    ui->cbFlowAutoRef->setChecked(settings.value("FlowView/AutoRef", false).toBool());
    ui->cbHexGraphFlow->setChecked(settings.value("FlowView/GraphHex", false).toBool());
    ui->cbFlowUseTimestamp->setChecked(settings.value("FlowView/UseTimestamp", true).toBool());
    ui->cbHexGraphInfo->setChecked(settings.value("InfoCompare/GraphHex", false).toBool());
    ui->cbInfoAutoExpand->setChecked(settings.value("InfoCompare/AutoExpand", false).toBool());
    ui->cbMainAutoScroll->setChecked(settings.value("Main/AutoScroll", false).toBool());
    ui->cbPlaybackLoop->setChecked(settings.value("Playback/AutoLoop", false).toBool());
    ui->cbRestorePositions->setChecked(settings.value("Main/SaveRestorePositions", true).toBool());
    ui->cbValidate->setChecked(settings.value("Main/ValidateComm", true).toBool());
    ui->spinPlaybackSpeed->setValue(settings.value("Playback/DefSpeed", 5).toInt());
    ui->lineClockFormat->setText(settings.value("Main/TimeFormat", "MMM-dd HH:mm:ss.zzz").toString());
    ui->lineRemoteHost->setText(settings.value("Remote/Host", "api.savvycan.com").toString());
    ui->lineRemotePort->setText(settings.value("Remote/Port", "8883").toString()); //default port for SSL enabled MQTT
    ui->lineRemoteUser->setText(settings.value("Remote/User", "Anonymous").toString());
    QByteArray encPass = settings.value("Remote/Pass", "").toByteArray();
    QString decPass = crypto.decryptToString(encPass);
    ui->lineRemotePassword->setText(decPass);

    ui->cbLoadConnections->setChecked(settings.value("Main/SaveRestoreConnections", false).toBool());

    ui->spinFontSize->setValue(settings.value("Main/FontSize", ui->cbDisplayHex->font().pointSize()).toUInt());
    ui->cbFontFixedWidth->setChecked(settings.value("Main/FontFixedWidth", false).toBool());

    bool secondsMode = settings.value("Main/TimeSeconds", false).toBool();
    bool clockMode = settings.value("Main/TimeClock", false).toBool();
    bool milliMode = settings.value("Main/TimeMillis", false).toBool();
    if (clockMode)
    {
        ui->rbSeconds->setChecked(false);
        ui->rbMicros->setChecked(false);
        ui->rbSysClock->setChecked(true);
        ui->rbMillis->setChecked(false);
    }
    else
    {
        if (secondsMode)
        {
            ui->rbSeconds->setChecked(true);
            ui->rbMicros->setChecked(false);
            ui->rbSysClock->setChecked(false);
            ui->rbMillis->setChecked(false);
        }
        else if (milliMode)
        {
            ui->rbSeconds->setChecked(false);
            ui->rbMicros->setChecked(false);
            ui->rbSysClock->setChecked(false);
            ui->rbMillis->setChecked(true);
        }
        else
        {
            ui->rbSeconds->setChecked(false);
            ui->rbMicros->setChecked(true);
            ui->rbSysClock->setChecked(false);
            ui->rbMillis->setChecked(false);
        }
    }

    ui->cbCSVAbsTime->setChecked(settings.value("Main/CSVAbsTime", false).toBool());
    ui->comboSendingBus->setCurrentIndex(settings.value("Playback/SendingBus", 4).toInt());
    ui->cbUseFiltered->setChecked(settings.value("Main/UseFiltered", false).toBool());
    ui->cbAskLogNotes->setChecked(settings.value("LogNotes/AskOnSave", true).toBool());
    ui->cbAskCaptureNotes->setChecked(settings.value("LogNotes/AskOnCapture", true).toBool());
    ui->cbUseOpenGL->setChecked(settings.value("Main/UseOpenGL", false).toBool());
    ui->cbFilterLabeling->setChecked(settings.value("Main/FilterLabeling", true).toBool());
    ui->cbFilterLabeling->setChecked(settings.value("Main/FilterLabeling", true).toBool());
    ui->cbIgnoreDBCColors->setChecked(settings.value("Main/IgnoreDBCColors", false).toBool());
    ui->cbColorsByCanId->setChecked(settings.value("Main/ColorsByCanId", false).toBool());
    ui->cbShowSendPanel->setChecked(settings.value("Main/ShowSendPanel", true).toBool());
    ui->cbEnableFrameHighlight->setChecked(settings.value("Main/EnableFrameHighlight", true).toBool());

    ui->cbEqualSniffer->setChecked(settings.value("Main/EqualDataSniff", false).toBool());

    if (QString savedLang = settings.value("Main/Language").toString(); !savedLang.isEmpty()) {
        int idx = ui->comboLanguage->findData(savedLang);
        if (idx >= 0)
            ui->comboLanguage->setCurrentIndex(idx);
    }

    int maxFramesDefault;
    if (QSysInfo::WordSize > 32)
    {
        qDebug() << "64 bit OS detected. Requesting a large preallocation";
        maxFramesDefault = 10000000;
    }
    else //if compiling for 32 bit you can't ask for gigabytes of preallocation so tone it down.
    {
        qDebug() << "32 bit OS detected. Requesting a much restricted prealloc";
        maxFramesDefault = 2000000;
    }

    ui->spinMaximumFrames->setValue(settings.value("Main/MaximumFrames", maxFramesDefault).toInt());
    ui->spinBytesPerLine->setValue(settings.value("Main/BytesPerLine", 8).toInt());

    //AI agent access (MCP). The token is made the first time so there is never a server without one.
    QString mcpToken = settings.value("Mcp/Token").toString();
    if (mcpToken.isEmpty())
    {
        mcpToken = McpServer::generateToken();
        settings.setValue("Mcp/Token", mcpToken);
    }
    ui->cbMcpEnable->setChecked(settings.value("Mcp/Enabled", false).toBool());
    ui->spinMcpPort->setKeyboardTracking(false); //only report the port once it has been typed in full
    ui->spinMcpPort->setValue(settings.value("Mcp/Port", McpServer::DefaultPort).toInt());
    ui->lineMcpToken->setText(mcpToken);
    ui->cbMcpAllowControl->setChecked(settings.value("Mcp/AllowControl", false).toBool());
    ui->lineMcpFolder->setText(QDir::toNativeSeparators(settings.value("Mcp/FileFolder", McpFileSandbox::defaultRoot()).toString()));
    ui->cbMcpAllowTransmit->setChecked(settings.value("Mcp/AllowTransmit", false).toBool());
    ui->lineMcpTransmitBuses->setText(settings.value("Mcp/TransmitBuses", "all").toString());
    ui->spinMcpTransmitRate->setKeyboardTracking(false);
    ui->spinMcpTransmitRate->setValue(settings.value("Mcp/TransmitRate", McpTransmitter::DefaultMaxPerSecond).toInt());
    ui->cbMcpConfirmTransmit->setChecked(settings.value("Mcp/ConfirmTransmit", true).toBool());
    auto enableTransmitRows = [this]() {
        const bool on = ui->cbMcpAllowTransmit->isChecked();
        for (QWidget *w : {(QWidget *)ui->labelMcpTransmitBuses, (QWidget *)ui->lineMcpTransmitBuses,
                           (QWidget *)ui->labelMcpTransmitRate, (QWidget *)ui->spinMcpTransmitRate,
                           (QWidget *)ui->cbMcpConfirmTransmit})
            w->setEnabled(on);
    };
    enableTransmitRows();
    connect(ui->cbMcpAllowTransmit, &QCheckBox::toggled, this, enableTransmitRows);

    //just for simplicity they all call the same function and that function updates all settings at once
    connect(ui->comboLanguage, SIGNAL(currentIndexChanged(int)), this, SLOT(updateSettings()));
    connect(ui->cbDisplayHex, SIGNAL(toggled(bool)), this, SLOT(updateSettings()));
    connect(ui->cbFlowAutoRef, SIGNAL(toggled(bool)), this, SLOT(updateSettings()));
    connect(ui->cbFlowUseTimestamp, SIGNAL(toggled(bool)), this, SLOT(updateSettings()));
    connect(ui->cbInfoAutoExpand, SIGNAL(toggled(bool)), this, SLOT(updateSettings()));
    connect(ui->cbMainAutoScroll, SIGNAL(toggled(bool)), this, SLOT(updateSettings()));
    connect(ui->cbPlaybackLoop, SIGNAL(toggled(bool)), this, SLOT(updateSettings()));
    connect(ui->cbRestorePositions, SIGNAL(toggled(bool)), this, SLOT(updateSettings()));
    connect(ui->cbValidate, SIGNAL(toggled(bool)), this, SLOT(updateSettings()));
    connect(ui->spinPlaybackSpeed, SIGNAL(valueChanged(int)), this, SLOT(updateSettings()));
    connect(ui->rbSeconds, SIGNAL(toggled(bool)), this, SLOT(updateSettings()));
    connect(ui->rbMicros, SIGNAL(toggled(bool)), this, SLOT(updateSettings()));
    connect(ui->rbSysClock, SIGNAL(toggled(bool)), this, SLOT(updateSettings()));
    connect(ui->rbMillis, SIGNAL(toggled(bool)), this, SLOT(updateSettings()));
    connect(ui->cbCSVAbsTime, SIGNAL(toggled(bool)), this, SLOT(updateSettings()));
    connect(ui->comboSendingBus, SIGNAL(currentIndexChanged(int)), this, SLOT(updateSettings()));
    connect(ui->cbUseFiltered, SIGNAL(toggled(bool)), this, SLOT(updateSettings()));
    connect(ui->cbAskLogNotes, SIGNAL(toggled(bool)), this, SLOT(updateSettings()));
    connect(ui->cbAskCaptureNotes, SIGNAL(toggled(bool)), this, SLOT(updateSettings()));
    connect(ui->lineClockFormat, SIGNAL(editingFinished()), this, SLOT(updateSettings()));
    connect(ui->cbUseOpenGL, SIGNAL(toggled(bool)), this, SLOT(updateSettings()));
    connect(ui->lineRemoteHost, SIGNAL(editingFinished()), this, SLOT(updateSettings()));
    connect(ui->lineRemotePort, SIGNAL(editingFinished()), this, SLOT(updateSettings()));
    connect(ui->lineRemoteUser, SIGNAL(editingFinished()), this, SLOT(updateSettings()));
    connect(ui->lineRemotePassword, SIGNAL(editingFinished()), this, SLOT(updateSettings()));
    connect(ui->cbLoadConnections, SIGNAL(toggled(bool)), this, SLOT(updateSettings()));
    connect(ui->cbFilterLabeling, SIGNAL(toggled(bool)), this, SLOT(updateSettings()));
    connect(ui->cbEqualSniffer, SIGNAL(toggled(bool)), this, SLOT(updateSettings()));
    connect(ui->cbHexGraphFlow, SIGNAL(toggled(bool)), this, SLOT(updateSettings()));
    connect(ui->cbHexGraphInfo, SIGNAL(toggled(bool)), this, SLOT(updateSettings()));
    connect(ui->cbIgnoreDBCColors, SIGNAL(toggled(bool)), this, SLOT(updateSettings()));
    connect(ui->spinMaximumFrames, SIGNAL(valueChanged(int)), this, SLOT(updateSettings()));
    connect(ui->cbFontFixedWidth, SIGNAL(toggled(bool)), this, SLOT(updateSettings()));
    connect(ui->spinBytesPerLine, SIGNAL(valueChanged(int)), this, SLOT(updateSettings()));
    connect(ui->cbShowSendPanel, SIGNAL(toggled(bool)), this, SLOT(updateSettings()));
    connect(ui->cbEnableFrameHighlight, SIGNAL(toggled(bool)), this, SLOT(updateSettings()));
    connect(ui->cbMcpEnable, &QCheckBox::toggled, this, &MainSettingsDialog::updateSettings);
    connect(ui->spinMcpPort, &QSpinBox::valueChanged, this, &MainSettingsDialog::updateSettings);
    connect(ui->cbMcpAllowControl, &QCheckBox::toggled, this, &MainSettingsDialog::updateSettings);
    connect(ui->lineMcpFolder, &QLineEdit::editingFinished, this, &MainSettingsDialog::updateSettings);
    connect(ui->cbMcpAllowTransmit, &QCheckBox::toggled, this, &MainSettingsDialog::updateSettings);
    connect(ui->lineMcpTransmitBuses, &QLineEdit::editingFinished, this, &MainSettingsDialog::updateSettings);
    connect(ui->spinMcpTransmitRate, &QSpinBox::valueChanged, this, &MainSettingsDialog::updateSettings);
    connect(ui->cbMcpConfirmTransmit, &QCheckBox::toggled, this, &MainSettingsDialog::updateSettings);
    connect(ui->btnMcpFolder, &QPushButton::clicked, this, [this]() {
        const QString dir = QFileDialog::getExistingDirectory(this, tr("Folder AI Agents May Use"),
                                                              QDir::fromNativeSeparators(ui->lineMcpFolder->text()));
        if (dir.isEmpty()) return;
        ui->lineMcpFolder->setText(QDir::toNativeSeparators(dir));
        updateSettings();
    });
    connect(ui->btnMcpNewToken, &QPushButton::clicked, this, [this]() {
        ui->lineMcpToken->setText(McpServer::generateToken());
        updateSettings();
    });
    connect(ui->btnMcpCopyCommand, &QPushButton::clicked, this, [this]() {
        QGuiApplication::clipboard()->setText(
            QString("claude mcp add --transport http savvycan http://127.0.0.1:%1/mcp --header \"Authorization: Bearer %2\"")
                .arg(ui->spinMcpPort->value()).arg(ui->lineMcpToken->text()));
        ui->btnMcpCopyCommand->setText(tr("Copied"));
    });

    //settings are saved as they change; Close goes through closeEvent so the last edit is saved too
    connect(ui->buttonBox, &QDialogButtonBox::rejected, this, &QWidget::close);
}

MainSettingsDialog::~MainSettingsDialog()
{
    delete ui;
}

void MainSettingsDialog::setVisible(bool visible)
{
    //size before QDialog::setVisible so it centers the dialog at the size it will have
    if (visible) fitToScreen();
    QDialog::setVisible(visible);
}

//The settings sit in a scroll area, so the dialog can be smaller than its contents. Never let it start
//bigger than the screen it opens on, or the bottom of it (and the Close button) ends up off screen.
void MainSettingsDialog::fitToScreen()
{
    QScreen *scr = screen();
    if (!scr) return;

    //availableGeometry leaves out the taskbar, but the title bar and frame have to fit as well. Their size is
    //only known once the dialog has been shown, so guess until then.
    QSize frame = frameGeometry().size() - geometry().size();
    if (frame.width() <= 0 || frame.height() <= 0) frame = QSize(16, 40);
    const QSize maxSize = scr->availableGeometry().size() - frame;

    QSize wanted = size();
    if (!sizedToContents)
    {
        //the first time, make it big enough to show every setting without scrolling if the screen allows it.
        //Size hints are only right once the style has been applied, and while the dialog is hidden the
        //layouts (nested ones included) keep the hints they cached before that, as QScrollArea::setWidget
        //asks early. Drop them all so the contents are measured as they will be shown.
        ensurePolished();
        for (QWidget *w : findChildren<QWidget *>()) w->updateGeometry();
        for (QLayout *l : findChildren<QLayout *>()) l->invalidate();
        const QSize aroundScrollArea = sizeHint() - ui->scrollArea->sizeHint();
        wanted = wanted.expandedTo(ui->scrollAreaWidgetContents->sizeHint() + aroundScrollArea);
        sizedToContents = true;
    }
    resize(wanted.boundedTo(maxSize));
}

void MainSettingsDialog::showEvent(QShowEvent *event)
{
    QDialog::showEvent(event);
    //the dialog is reused, and closeEvent takes the filter off, so put it back every time it is shown
    installEventFilter(this);
}

void MainSettingsDialog::closeEvent(QCloseEvent *event)
{
    Q_UNUSED(event);
    removeEventFilter(this);
    updateSettings();
}

bool MainSettingsDialog::eventFilter(QObject *obj, QEvent *event)
{
    if (event->type() == QEvent::KeyRelease) {
        QKeyEvent *keyEvent = static_cast<QKeyEvent *>(event);
        if (keyEvent->key() == Qt::Key_F1)
        {
            HelpWindow::getRef()->showHelp("preferences.md");
            return true;
        }
    }
    //every other key, and every other event, gets standard processing
    return QDialog::eventFilter(obj, event);
}


void MainSettingsDialog::updateSettings()
{
    QSettings settings;

    settings.setValue("Main/Language", ui->comboLanguage->currentData().toString());
    //settings.setValue("Main/UseHex", ui->cbDisplayHex->isChecked());
    settings.setValue("FlowView/AutoRef", ui->cbFlowAutoRef->isChecked());
    settings.setValue("FlowView/UseTimestamp", ui->cbFlowUseTimestamp->isChecked());
    settings.setValue("FlowView/GraphHex", ui->cbHexGraphFlow->isChecked());
    settings.setValue("InfoCompare/GraphHex", ui->cbHexGraphInfo->isChecked());
    settings.setValue("InfoCompare/AutoExpand", ui->cbInfoAutoExpand->isChecked());

    settings.setValue("Main/MainAutoScroll", ui->cbMainAutoScroll->isChecked());

/*
    settings.setValue("Main/AutoScroll", false);
    settings.setValue("Main/Interpret", false);
    settings.setValue("Main/Overwrite", false);
    settings.setValue("Main/PersistentFilters", false);
*/
    settings.setValue("Main/UseHex", ui->cbDisplayHex->isChecked());
    settings.setValue("Main/UseHexAndDec", ui->cbDisplayHexAndDec->isChecked());
    settings.setValue("Main/UseFiltered", ui->cbUseFiltered->isChecked());
    settings.setValue("LogNotes/AskOnSave", ui->cbAskLogNotes->isChecked());
    settings.setValue("LogNotes/AskOnCapture", ui->cbAskCaptureNotes->isChecked());
    settings.setValue("Main/UseOpenGL", ui->cbUseOpenGL->isChecked());
    settings.setValue("Main/EqualDataSniff", ui->cbEqualSniffer->isChecked());
    settings.setValue("Main/TimeFormat", ui->lineClockFormat->text());
    settings.setValue("Main/FontSize", ui->spinFontSize->value());
    settings.setValue("Main/TimeSeconds", ui->rbSeconds->isChecked());
    settings.setValue("Main/TimeMillis", ui->rbMillis->isChecked());
    settings.setValue("Main/TimeClock", ui->rbSysClock->isChecked());
    settings.setValue("Main/CSVAbsTime", ui->cbCSVAbsTime->isChecked());
    settings.setValue("Main/SaveRestorePositions", ui->cbRestorePositions->isChecked());
    settings.setValue("Main/SaveRestoreConnections", ui->cbLoadConnections->isChecked());
    settings.setValue("Main/ValidateComm", ui->cbValidate->isChecked());
    settings.setValue("Main/FilterLabeling", ui->cbFilterLabeling->isChecked());
    settings.setValue("Main/IgnoreDBCColors", ui->cbIgnoreDBCColors->isChecked());
    settings.setValue("Main/MaximumFrames", ui->spinMaximumFrames->value());
    settings.setValue("Main/BytesPerLine", ui->spinBytesPerLine->value());
    settings.setValue("Main/FontFixedWidth", ui->cbFontFixedWidth->isChecked());
    settings.setValue("Main/ColorsByCanId", ui->cbColorsByCanId->isChecked());
    settings.setValue("Main/ShowSendPanel", ui->cbShowSendPanel->isChecked());
    settings.setValue("Main/EnableFrameHighlight", ui->cbEnableFrameHighlight->isChecked());

    settings.setValue("Playback/AutoLoop", ui->cbPlaybackLoop->isChecked());
    settings.setValue("Playback/DefSpeed", ui->spinPlaybackSpeed->value());
    settings.setValue("Playback/SendingBus", ui->comboSendingBus->currentIndex());

    settings.setValue("Remote/Host", ui->lineRemoteHost->text());
    settings.setValue("Remote/Port", ui->lineRemotePort->text());
    settings.setValue("Remote/User", ui->lineRemoteUser->text());
    QByteArray encPass = crypto.encryptToByteArray(ui->lineRemotePassword->text());
    settings.setValue("Remote/Pass", encPass);

    settings.setValue("Mcp/Enabled", ui->cbMcpEnable->isChecked());
    settings.setValue("Mcp/Port", ui->spinMcpPort->value());
    settings.setValue("Mcp/Token", ui->lineMcpToken->text());
    settings.setValue("Mcp/AllowControl", ui->cbMcpAllowControl->isChecked());
    const QString mcpFolder = QDir::fromNativeSeparators(ui->lineMcpFolder->text().trimmed());
    settings.setValue("Mcp/FileFolder", mcpFolder.isEmpty() ? McpFileSandbox::defaultRoot() : mcpFolder);
    settings.setValue("Mcp/AllowTransmit", ui->cbMcpAllowTransmit->isChecked());
    {
        //keep the last good list if the text is not one; never guess at which buses were meant
        bool allBuses;
        QSet<int> buses;
        if (McpTransmitter::parseBuses(ui->lineMcpTransmitBuses->text(), &allBuses, &buses))
            settings.setValue("Mcp/TransmitBuses", McpTransmitter::busesText(allBuses, buses));
        ui->lineMcpTransmitBuses->setText(settings.value("Mcp/TransmitBuses", "all").toString());
    }
    settings.setValue("Mcp/TransmitRate", ui->spinMcpTransmitRate->value());
    settings.setValue("Mcp/ConfirmTransmit", ui->cbMcpConfirmTransmit->isChecked());

    settings.sync();
    emit updatedSettings();
}
