#ifndef FRAMEFILEIO_H
#define FRAMEFILEIO_H

//Class full of static methods that load and save canbus frames to/from various file formats

#include "config.h"
#include <Qt>
#include <QApplication>
#include <QObject>
#include <QVector>
#include <QFile>
#include <QString>
#include <QStringList>
#include <QFileDialog>
#include "can_structs.h"
#include "utility.h"

class DBCHandler;
class LogNotes;

class FrameFileIO: public QObject
{
    Q_OBJECT

public:
    FrameFileIO();

    //these present a GUI to the user and allow them to pick the file to load/save
    //The QString returns the filename that was selected and so is really a sort of return value
    //The QVector is used as either the target for loading or the source for saving.
    //These routines call the below loading/saving functions so no need to use them directly if you don't want.
    //fullPath, if given, gets the whole path of the file picked, even when loading it fails
    static bool loadFrameFile(QString &, QVector<CommFrame>*, QString *fullPath = nullptr);
    static bool saveFrameFile(QString &, const QVector<CommFrame>*);
    //saveFrameFile in two steps, so something can come between picking the file and saving it (the log notes):
    //the save dialog (false if cancelled), then saving with a progress dialog. The second may add an extension.
    static bool pickSaveFile(QString &filename, int &filterIndex);
    static bool saveFrameFileWithProgress(QString &filename, int filterIndex, const QVector<CommFrame>*);

    //While set, loading shows no message box when autodetect finds no format (the caller reports it,
    //e.g. to an AI agent, where a box would wait for a click nobody is there to make).
    static void setQuiet(bool quiet);

    //The file types those dialogs offer. Index 0 of the load list is autodetect.
    static QStringList loadFilters();
    static QStringList saveFilters();
    //Load or save as the file type at that index of loadFilters()/saveFilters(), without any GUI.
    //saveFrameFileAs adds that type's extension to a file name without one, so the name may change.
    static bool loadFrameFileAs(const QString &filename, int filterIndex, QVector<CommFrame>*);
    static bool saveFrameFileAs(QString &filename, int filterIndex, const QVector<CommFrame>*);

    static bool saveDecodedCSVFile(const QString &filename, const QVector<CommFrame> &frames, DBCHandler &dbc, bool absoluteTime);
    static bool saveDecodedTextFile(const QString &filename, const QVector<CommFrame> &frames, DBCHandler &dbc);

    //Notes saved with a log (see lognotes.h): at the end of the log itself for GVRET (save type 0), in a
    //<log file>.notes.md file next to it for the other types. Called after the log itself is saved or loaded.
    static bool saveLogNotes(const QString &filename, int filterIndex, const LogNotes &notes);
    //false if the log has no notes
    static bool loadLogNotes(const QString &filename, LogNotes &notes);

    //These do the actual loading and saving and can be used directly if you'd prefer
    static bool autoDetectLoadFile(QString, QVector<CommFrame>*);
    static bool loadCRTDFile(QString, QVector<CommFrame>*);
    static bool loadNativeCSVFile(QString, QVector<CommFrame>*);
    static bool loadGenericCSVFile(QString, QVector<CommFrame>*);
    static bool loadLogFile(QString, QVector<CommFrame>*);
    static bool loadMicrochipFile(QString, QVector<CommFrame>*);
    static bool loadTraceFile(QString, QVector<CommFrame>*);
    static bool loadIXXATFile(QString, QVector<CommFrame>*);
    static bool loadCANDOFile(QString, QVector<CommFrame>*);
    static bool loadVehicleSpyFile(QString, QVector<CommFrame>*);
    static bool loadCanDumpFile(QString, QVector<CommFrame>*);
    static bool loadLawicelFile(QString, QVector<CommFrame>*);
    static bool loadPCANFile(QString, QVector<CommFrame>*);
    static bool loadKvaserFile(QString, QVector<CommFrame>*, bool);
    static bool loadCanalyzerASC(QString, QVector<CommFrame>*);
    static bool loadCanalyzerBLF(QString, QVector<CommFrame>*);
    static bool loadCARBUSAnalyzerFile(QString filename, QVector<CommFrame>* frames);
    static bool loadCANHackerFile(QString filename, QVector<CommFrame>* frames);
    static bool loadCabanaFile(QString filename, QVector<CommFrame>* frames);
    static bool loadCANOpenFile(QString filename, QVector<CommFrame>* frames);
    static bool loadTeslaAPFile(QString filename, QVector<CommFrame>* frames);
    static bool loadCLX000File(QString filename, QVector<CommFrame>* frames);
    static bool loadCANServerFile(QString filename, QVector<CommFrame>* frames);
    static bool loadWiresharkFile(QString filename, QVector<CommFrame>* frames);
    static bool loadWiresharkSocketCANFile(QString filename, QVector<CommFrame>* frames);
    static bool loadIXXATCsvFile(QString filename, QVector<CommFrame>* frames);
    static bool loadCanWise(QString filename, QVector<CommFrame>* frames);
    static bool loadCANsubCSVFile(QString filename, QVector<CommFrame>* frames);

    //functions that pre-scan a file to try to figure out if they could read it. Used to automatically determine
    //file type and load it.
    static bool isCRTDFile(QString);
    static bool isNativeCSVFile(QString);
    static bool isGenericCSVFile(QString);
    static bool isLogFile(QString);
    static bool isMicrochipFile(QString);
    static bool isTraceFile(QString);
    static bool isIXXATFile(QString);
    static bool isCANDOFile(QString);
    static bool isVehicleSpyFile(QString);
    static bool isCanDumpFile(QString);
    static bool isLawicelFile(QString);
    static bool isPCANFile(QString);
    static bool isKvaserFile(QString);
    static bool isCanalyzerASC(QString);
    static bool isCanalyzerBLF(QString);
    static bool isCARBUSAnalyzerFile(QString filename);
    static bool isCANHackerFile(QString filename);
    static bool isCabanaFile(QString filename);
    static bool isCANOpenFile(QString filename);
    static bool isTeslaAPFile(QString filename);
    static bool isCLX000File(QString filename);
    static bool isCANServerFile(QString filename);
    static bool isWiresharkFile(QString filename);
    static bool isWiresharkSocketCANFile(QString filename);
    static bool isIXXATCsvFile(QString filename);
    static bool isCanWise(QString filename);
    static bool isCANsubCSVFile(QString filename);

    static bool saveCRTDFile(QString, const QVector<CommFrame>*);
    static bool saveNativeCSVFile(QString, const QVector<CommFrame>*);
    static bool saveGenericCSVFile(QString, const QVector<CommFrame>*);
    static bool saveLogFile(QString, const QVector<CommFrame>*);
    static bool saveMicrochipFile(QString, const QVector<CommFrame>*);
    static bool saveTraceFile(QString, const QVector<CommFrame>*);
    static bool saveIXXATFile(QString, const QVector<CommFrame>*);
    static bool saveCANDOFile(QString, const QVector<CommFrame>*);
    static bool saveVehicleSpyFile(QString, const QVector<CommFrame>*);
    static bool saveCanDumpFile(QString filename, const QVector<CommFrame> * frames);
    static bool saveCabanaFile(QString filename, const QVector<CommFrame>* frames);
    static bool saveCanalyzerASC(QString filename, const QVector<CommFrame>* frames);
    static bool saveCARBUSAnalzyer(QString filename, const QVector<CommFrame>* frames);
    static bool savePCANFile(QString filename, const QVector<CommFrame>* frames);
    static bool saveCANsubCSVFile(QString filename, const QVector<CommFrame>* frames);

    static bool openContinuousNative();
    static bool openContinuousNative(const QString &path); //no dialog: for dashboard triggers
    static bool closeContinuousNative();
    static bool writeContinuousNative(const QVector<CommFrame>*, int);
    static bool flushContinuousNative();
    //the file continuous logging writes to (or last wrote to)
    static QString continuousFileName() { return continuousFile.fileName(); }

private:
    static QFile continuousFile;
};

#endif // FRAMEFILEIO_H
