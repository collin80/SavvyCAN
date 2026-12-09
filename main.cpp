#include "mainwindow.h"
#include "windowfit.h"
#include "themewatcher.h"
#include <QApplication>
#include <QKeyEvent>
#include <QTranslator>
#include <QLibraryInfo>
#include <QLocale>
#include <QDebug>
#include <QThreadPool>
#include <QCommandLineParser>
#include <QMessageBox>
#include <QFileInfo>

class SavvyCANApplication : public QApplication
{
public:
    MainWindow *mainWindow;
    
    SavvyCANApplication(int &argc, char **argv) : QApplication(argc, argv)
    {
    }

    bool event(QEvent *event) override
    {
        if (event->type() == QEvent::FileOpen)
        {
            QFileOpenEvent *openEvent = static_cast<QFileOpenEvent *>(event);
            mainWindow->handleDroppedFile(openEvent->file());
        }

        return QApplication::event(event);
    }

    bool notify(QObject *receiver, QEvent *event) override
    {
        if (event->type() == QEvent::KeyPress)
        {
            QKeyEvent *keyEvent = static_cast<QKeyEvent *>(event);
            if (keyEvent->matches(QKeySequence::Close))
            {
                QWidget *active = QApplication::activeWindow();
                if (active)
                {
                    active->close();
                    return true;
                }
            }
        }
        const bool result = QApplication::notify(receiver, event);
        //no window opens bigger than the screen it is on, or partly off it
        WindowFit::eventDelivered(receiver, event);
        return result;
    }
};

int main(int argc, char *argv[])
{
#ifdef QT_DEBUG
    //uncomment for verbose debug data in application output
    //qputenv("QT_FATAL_WARNINGS", "1");
    //qSetMessagePattern("Type: %{type}\nProduct Name: %{appname}\nFile: %{file}\nLine: %{line}\nMethod: %{function}\nThreadID: %{threadid}\nThreadPtr: %{qthreadptr}\nMessage: %{message}");
#endif

    QLoggingCategory::setFilterRules("qt.canbus=true");

    SavvyCANApplication a(argc, argv);

    //start tracking light/dark and other palette changes before any window exists
    ThemeWatcher::instance();

    //Add a local path for Qt extensions, to allow for per-application extensions.
    a.addLibraryPath("plugins");

    //These things are used by QSettings to set up setting storage
    a.setOrganizationName("EVTV");
    a.setApplicationName("SavvyCAN");
    a.setOrganizationDomain("evtv.me");

    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings settings;

    QString localeString = settings.value("Main/Language").toString();
    if (localeString.isEmpty()) {
        QLocale sysLocale = QLocale::system();
        localeString = sysLocale.name();
        settings.setValue("Main/Language", localeString);
    }

    QTranslator translator;
    QLocale locale(localeString);
    QString lang = locale.name();
    QString shortLang = locale.name().left(2);

    QTranslator qtTranslator;
    const QString translationDir = QCoreApplication::applicationDirPath() + "/translations";
    const QStringList qtTranslationDirs = {
        translationDir,
        QStringLiteral(":/translations"),
        QLibraryInfo::path(QLibraryInfo::TranslationsPath)
    };
    for (const QString &directory : qtTranslationDirs) {
        if (qtTranslator.load(locale, QStringLiteral("qtbase"), QStringLiteral("_"), directory)) {
            a.installTranslator(&qtTranslator);
            break;
        }
    }

    if (!translator.load("SavvyCAN_" + lang, translationDir)) {
        translator.load("SavvyCAN_" + shortLang, translationDir);
    }
    a.installTranslator(&translator);

    qInfo() << "Locale Value is:" << locale.name();

    //Start-up options, for a shortcut that opens straight into a dashboard:
    //  --dashboard <file.sdash>   open this dashboard
    //  --technician               with --dashboard: only the dashboard, locked; closing it ends SavvyCAN
    //  --fullscreen               with --dashboard: full screen
    //Connections and DBC files are the saved ones, set up once in the normal program.
    QCommandLineParser parser;
    const QCommandLineOption dashboardOption("dashboard", "Open this dashboard file.", "file");
    const QCommandLineOption technicianOption("technician", "With --dashboard: show only the dashboard, locked.");
    const QCommandLineOption fullScreenOption("fullscreen", "With --dashboard: show it full screen.");
    parser.addOption(dashboardOption);
    parser.addOption(technicianOption);
    parser.addOption(fullScreenOption);
    parser.parse(a.arguments()); //anything else on the command line is left alone, as before
    const QString dashboardFile = parser.value(dashboardOption);
    const bool technician = !dashboardFile.isEmpty() && parser.isSet(technicianOption);

    a.mainWindow = new MainWindow();

    int fontSize = settings.value("Main/FontSize", 9).toUInt();
    QFont sysFont = QFont(); //get default font
    sysFont.setPointSize(fontSize);
    a.setFont(sysFont);

    qDebug() << "Config file path:" << settings.fileName();

    if (!technician) a.mainWindow->show();
    if (!dashboardFile.isEmpty())
    {
        QString problem;
        if (!a.mainWindow->launchDashboard(QFileInfo(dashboardFile).absoluteFilePath(), technician,
                                           parser.isSet(fullScreenOption), &problem))
            QMessageBox::warning(nullptr, "SavvyCAN", QString("The dashboard %1 couldn't be opened.\n%2")
                                                          .arg(dashboardFile, problem));
    }

    int retCode = a.exec();
    //let device scans still running on worker threads finish first: a QtSerialBus plugin may
    //not return once the application is being torn down
    QThreadPool::globalInstance()->waitForDone();

    delete a.mainWindow; a.mainWindow = NULL;

    return retCode;
}
