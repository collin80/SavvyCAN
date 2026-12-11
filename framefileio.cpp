#include "framefileio.h"

#include <QHash>
#include <QMessageBox>
#include <QProgressDialog>
#include <QDateTime>
#include <QRegularExpression>
#include <QtEndian>
#include <QSettings>
#include <iostream>
#include <memory>
#include "pcaplite.h"

static bool quietLoading = false;

void FrameFileIO::setQuiet(bool quiet)
{
    quietLoading = quiet;
}

#include "utility.h"
#include "blfhandler.h"
#include "dbc/dbchandler.h"
#include "lognotes.h"

QFile FrameFileIO::continuousFile;

bool FrameFileIO::saveDecodedCSVFile(const QString &filename, const QVector<CommFrame> &frames, DBCHandler &dbc, bool absoluteTime)
{
    QFile file(filename);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) return false;

    auto writeRow = [&file](QStringList &fields) {
        for (QString &field : fields)
        {
            if (field.contains(',') || field.contains('"') || field.contains('\r') || field.contains('\n'))
            {
                field.replace('"', "\"\"");
                field = '"' + field + '"';
            }
        }
        return file.write((fields.join(',') + ",\n").toUtf8()) >= 0;
    };

    QStringList header;
    if (absoluteTime)
        header << QCoreApplication::translate("MainWindow", "Year") << QCoreApplication::translate("MainWindow", "Month")
               << QCoreApplication::translate("MainWindow", "Day") << QCoreApplication::translate("MainWindow", "Hour")
               << QCoreApplication::translate("MainWindow", "Minute") << QCoreApplication::translate("MainWindow", "Second")
               << QCoreApplication::translate("MainWindow", "Ms");
    else
        header << QCoreApplication::translate("MainWindow", "Time");
    header << QCoreApplication::translate("MainWindow", "ID") << QCoreApplication::translate("MainWindow", "Bus")
           << QCoreApplication::translate("MainWindow", "DataLen");

    QHash<const DBC_MESSAGE *, qsizetype> firstColumn;
    for (const CommFrame &frame : frames)
    {
        DBC_MESSAGE *msg = dbc.findMessage(frame);
        if (!msg || firstColumn.contains(msg)) continue;
        firstColumn.insert(msg, header.size());
        for (DBC_SIGNAL *signal : msg->sigHandler->getSignalsAsList())
            header << signal->name;
    }
    if (!writeRow(header)) return false;

    for (const CommFrame &frame : frames)
    {
        QStringList row;
        if (absoluteTime)
        {
            const QDateTime dt = QDateTime::fromMSecsSinceEpoch(frame.timeStamp().microSeconds() / 1000);
            row << QString::number(dt.date().year()) << QString::number(dt.date().month()) << QString::number(dt.date().day())
                << QString::number(dt.time().hour()) << QString::number(dt.time().minute()) << QString::number(dt.time().second())
                << QString::number(dt.time().msec());
        }
        else
            row << QString::number(frame.timeStamp().microSeconds() / 1000000.0, 'f', 6);
        row << Utility::formatCANID(frame.frameId(), frame.hasExtendedFrameFormat())
            << QString::number(frame.getBus()) << QString::number(frame.payload().size());
        row.resize(header.size());

        if (DBC_MESSAGE *msg = dbc.findMessage(frame))
        {
            qsizetype column = firstColumn.value(msg);
            for (DBC_SIGNAL *signal : msg->sigHandler->getSignalsAsList())
            {
                if (signal->isSignalInMessage(frame))
                    signal->processAsText(frame, row[column]);
                ++column;
            }
        }
        if (!writeRow(row)) return false;
    }
    return file.flush();
}

bool FrameFileIO::saveDecodedTextFile(const QString &filename, const QVector<CommFrame> &frames, DBCHandler &dbc)
{
    QFile file(filename);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) return false;

    for (const CommFrame &frame : frames)
    {
        QString text = QCoreApplication::translate("MainWindow", "Time: ") + QString::number(frame.timeStamp().microSeconds() / 1000000.0, 'f', 6);
        text += QCoreApplication::translate("MainWindow", "    ID: ") + Utility::formatCANID(frame.frameId(), frame.hasExtendedFrameFormat());
        text += frame.hasExtendedFrameFormat() ? QCoreApplication::translate("MainWindow", " Ext ") : QCoreApplication::translate("MainWindow", " Std ");
        text += QCoreApplication::translate("MainWindow", "Bus: ") + QString::number(frame.getBus()) + " Len: " + QString::number(frame.payload().size()) + "\n";
        text += QCoreApplication::translate("MainWindow", "Data Bytes: ");
        for (unsigned char byte : frame.payload())
            text += Utility::formatNumber(byte) + " ";
        text += '\n';

        if (DBC_MESSAGE *msg = dbc.findMessage(frame))
        {
            for (DBC_SIGNAL *signal : msg->sigHandler->getSignalsAsList())
            {
                QString value;
                if (signal->isSignalInMessage(frame) && signal->processAsText(frame, value))
                    text += "\t" + value + "\n";
            }
        }
        if (file.write((text + '\n').toUtf8()) < 0) return false;
    }
    return file.flush();
}


struct TeslaAPCANRecord
{
    #pragma pack(push, 1)
    int64_t sec;
    int32_t nano;
    int32_t padding1;
    uint16_t id;
    uint8_t ctr;
    uint8_t data[8];
    uint8_t padding2;
    #pragma pack(pop)
};

FrameFileIO::FrameFileIO()
{
}

QStringList FrameFileIO::saveFilters()
{
    QStringList filters;
    filters.append(QString(tr("GVRET Logs (*.csv *.CSV)")));                // 0
    filters.append(QString(tr("CRTD Logs (*.crt *.crtd *.CRT *.CRTD)")));   // 1
    filters.append(QString(tr("Generic ID/Data CSV (*.csv *.CSV)")));       // 2
    filters.append(QString(tr("BusMaster Log (*.log *.LOG)")));             // 3
    filters.append(QString(tr("Microchip Log (*.can *.CAN *.log *.LOG)"))); // 4
    filters.append(QString(tr("Vector Trace Files (*.trace *.TRACE)")));    // 5
    filters.append(QString(tr("IXXAT MiniLog (*.csv *.CSV)")));             // 6
    filters.append(QString(tr("CAN-DO Log (*.can *.avc *.evc *.qcc *.CAN *.AVC *.EVC *.QCC)"))); // 7
    filters.append(QString(tr("Candump/Kayak (*.log)")));                   // 8
    filters.append(QString(tr("Cabana Log (*.csv *.CSV)")));                // 9
    filters.append(QString(tr("CANalyzer Ascii Log (*.asc *.ASC)")));       // 10
    filters.append(QString(tr("CARBUS Analyzer (*.trc *.TRC)")));           // 11
    filters.append(QString(tr("PCAN Viewer (*.trc *.TRC)")));               // 12
    filters.append(QString(tr("CANedge/CANsub CSV (*.csv *.CSV)")));        // 13
    return filters;
}

bool FrameFileIO::saveFrameFileAs(QString &filename, int filterIndex, const QVector<CommFrame>* frameCache)
{
    bool result = false;

    switch (filterIndex)
    {
    case 0:
        if (!filename.contains('.')) filename += ".csv";
        result = saveNativeCSVFile(filename, frameCache);
        break;
    case 1:
        if (!filename.contains('.')) filename += ".txt";
        result = saveCRTDFile(filename, frameCache);
        break;
    case 2:
        if (!filename.contains('.')) filename += ".csv";
        result = saveGenericCSVFile(filename, frameCache);
        break;
    case 3:
        if (!filename.contains('.')) filename += ".log";
        result = saveLogFile(filename, frameCache);
        break;
    case 4:
        if (!filename.contains('.')) filename += ".log";
        result = saveMicrochipFile(filename, frameCache);
        break;
    case 5:
        if (!filename.contains('.')) filename += ".trace";
        result = saveTraceFile(filename, frameCache);
        break;
    case 6:
        if (!filename.contains('.')) filename += ".csv";
        result = saveIXXATFile(filename, frameCache);
        break;
    case 7:
        if (!filename.contains('.')) filename += ".can";
        result = saveCANDOFile(filename, frameCache);
        break;
    case 8:
        if (!filename.contains('.')) filename += ".log";
        result = saveCanDumpFile(filename,frameCache);
        break;
    case 9:
        if (!filename.contains('.')) filename += ".csv";
        result = saveCabanaFile(filename, frameCache);
        break;
    case 10:
        if (!filename.contains('.')) filename += ".asc";
        result = saveCanalyzerASC(filename, frameCache);
        break;
    case 11:
        if (!filename.contains('.')) filename += ".trc";
        result = saveCARBUSAnalzyer(filename, frameCache);
        break;
    case 12:
        if (!filename.contains('.')) filename += ".trc";
        result = savePCANFile(filename, frameCache);
        break;
    case 13:
        if (!filename.contains('.')) filename += ".csv";
        result = saveCANsubCSVFile(filename, frameCache);
        break;
    }

    return result;
}

bool FrameFileIO::saveLogNotes(const QString &filename, int filterIndex, const LogNotes &notes)
{
    if (filterIndex == 0) return notes.writeToNativeCSV(filename); //replaces any notes already in the log
    if (notes.isEmpty()) return true;
    return notes.writeSidecar(filename);
}

bool FrameFileIO::loadLogNotes(const QString &filename, LogNotes &notes)
{
    if (isNativeCSVFile(filename) && LogNotes::readFromNativeCSV(filename, notes)) return true;
    return LogNotes::readSidecar(filename, notes);
}

bool FrameFileIO::saveFrameFile(QString &fileName, const QVector<CommFrame>* frameCache)
{
    QString filename;
    int filterIndex;
    if (!pickSaveFile(filename, filterIndex)) return false;
    if (!saveFrameFileWithProgress(filename, filterIndex, frameCache)) return false;
    QStringList fileList = filename.split('/');
    fileName = fileList[fileList.length() - 1];
    return true;
}

bool FrameFileIO::pickSaveFile(QString &filename, int &filterIndex)
{
    QFileDialog dialog(qApp->activeWindow());
    QSettings settings;

    const QStringList filters = saveFilters();

    dialog.setDirectory(settings.value("FileIO/LoadSaveDirectory", dialog.directory().path()).toString());
    dialog.setFileMode(QFileDialog::AnyFile);
    dialog.setNameFilters(filters);
    dialog.setViewMode(QFileDialog::Detail);
    dialog.setAcceptMode(QFileDialog::AcceptSave);

    if (dialog.exec() != QDialog::Accepted) return false;
    filename = dialog.selectedFiles()[0];
    filterIndex = int(filters.indexOf(dialog.selectedNameFilter()));
    settings.setValue("FileIO/LoadSaveDirectory", dialog.directory().path());
    return true;
}

bool FrameFileIO::saveFrameFileWithProgress(QString &filename, int filterIndex, const QVector<CommFrame>* frameCache)
{
    QProgressDialog progress(qApp->activeWindow());
    progress.setWindowModality(Qt::WindowModal);
    progress.setLabelText("Saving file...");
    progress.setCancelButton(nullptr);
    progress.setRange(0,0);
    progress.setMinimumDuration(0);
    progress.show();

    qApp->processEvents();

    const bool result = saveFrameFileAs(filename, filterIndex, frameCache);

    progress.cancel();
    return result;
}

QStringList FrameFileIO::loadFilters()
{
    QStringList filters;
    filters.append(QString(tr("Autodetect File Type (*.*)")));              // 0
    filters.append(QString(tr("GVRET Logs (*.csv *.CSV)")));                // 1
    filters.append(QString(tr("CRTD Logs (*.crt *.crtd *.CRT *.CRTD)")));   // 2
    filters.append(QString(tr("BusMaster Log (*.log *.LOG)")));             // 3
    filters.append(QString(tr("Microchip Log (*.can *.CAN *.log *.LOG)"))); // 4
    filters.append(QString(tr("Vector trace files (*.trace *.TRACE)")));    // 5
    filters.append(QString(tr("IXXAT MiniLog (*.csv *.CSV)")));             // 6
    filters.append(QString(tr("CAN-DO Log (*.avc *.can *.evc *.qcc *.AVC *.CAN *.EVC *.QCC)"))); // 7
    filters.append(QString(tr("Vehicle Spy (*.csv *.CSV)")));               // 8
    filters.append(QString(tr("Candump/Kayak (*.log *.LOG)")));             // 9
    filters.append(QString(tr("CANDump Lawicel (*.txt *.TXT *.LOG *.log)"))); // 10
    filters.append(QString(tr("PCAN Viewer (*.trc *.TRC)")));               // 11
    filters.append(QString(tr("Kvaser Log Decimal (*.txt *.TXT)")));        // 12
    filters.append(QString(tr("Kvaser Log Hex (*.txt *.TXT)")));            // 13
    filters.append(QString(tr("CANalyzer Ascii Log (*.asc *.ASC)")));       // 14
    filters.append(QString(tr("CANalyzer Binary Log Files (*.blf *.BLF)"))); // 15
    filters.append(QString(tr("CARBUS Analyzer Trace Files (*.trc *.TRC)"))); // 16
    filters.append(QString(tr("CANHacker Trace Files (*.trc *.TRC)")));     // 17
    filters.append(QString(tr("Generic ID/Data CSV (*.csv *.CSV)")));       // 18
    filters.append(QString(tr("Cabana Log (*.csv *.CSV)")));                // 19
    filters.append(QString(tr("CANOpen Magic (*.csv *.CSV)")));             // 20
    filters.append(QString(tr("Tesla Autopilot Snapshot (*.CAN *.can)")));  // 21
    filters.append(QString(tr("CLX000 (*.txt *.TXT)")));                    // 22
    filters.append(QString(tr("CANServer Binary Log (*.log *.LOG)")));      // 23
    filters.append(QString(tr("Wireshark (*.pcap *.PCAP *.pcapng *.PCAPNG)"))); // 24
    filters.append(QString(tr("Wireshark SocketCAN (*.pcap *.PCAP")));      // 25
    filters.append(QString(tr("IXXAT CSV export (*.csv)")));                // 26
    filters.append(QString(tr("CANWise Log (*.log)")));                     // 27
    filters.append(QString(tr("CANedge/CANsub CSV (*.csv *.CSV)")));        // 28
    return filters;
}

bool FrameFileIO::loadFrameFileAs(const QString &filename, int filterIndex, QVector<CommFrame>* frameCache)
{
    switch (filterIndex)
    {
    case 0: return autoDetectLoadFile(filename, frameCache);
    case 1: return loadNativeCSVFile(filename, frameCache);
    case 2: return loadCRTDFile(filename, frameCache);
    case 3: return loadLogFile(filename, frameCache);
    case 4: return loadMicrochipFile(filename, frameCache);
    case 5: return loadTraceFile(filename, frameCache);
    case 6: return loadIXXATFile(filename, frameCache);
    case 7: return loadCANDOFile(filename, frameCache);
    case 8: return loadVehicleSpyFile(filename, frameCache);
    case 9: return loadCanDumpFile(filename, frameCache);
    case 10: return loadLawicelFile(filename, frameCache);
    case 11: return loadPCANFile(filename, frameCache);
    case 12: return loadKvaserFile(filename, frameCache, false);
    case 13: return loadKvaserFile(filename, frameCache, true);
    case 14: return loadCanalyzerASC(filename, frameCache);
    case 15: return loadCanalyzerBLF(filename, frameCache);
    case 16: return loadCARBUSAnalyzerFile(filename, frameCache);
    case 17: return loadCANHackerFile(filename, frameCache);
    case 18: return loadGenericCSVFile(filename, frameCache);
    case 19: return loadCabanaFile(filename, frameCache);
    case 20: return loadCANOpenFile(filename, frameCache);
    case 21: return loadTeslaAPFile(filename, frameCache);
    case 22: return loadCLX000File(filename, frameCache);
    case 23: return loadCANServerFile(filename, frameCache);
    case 24: return loadWiresharkFile(filename, frameCache);
    case 25: return loadWiresharkSocketCANFile(filename, frameCache);
    case 26: return loadIXXATCsvFile(filename, frameCache);
    case 27: return loadCanWise(filename, frameCache);
    case 28: return loadCANsubCSVFile(filename, frameCache);
    }
    return false;
}

bool FrameFileIO::loadFrameFile(QString &fileName, QVector<CommFrame>* frameCache, QString *fullPath)
{
    QString filename;
    QFileDialog dialog;
    QSettings settings;
    bool result = false;

    const QStringList filters = loadFilters();

    dialog.setDirectory(settings.value("FileIO/LoadSaveDirectory", dialog.directory().path()).toString());
    dialog.setFileMode(QFileDialog::ExistingFile);
    dialog.setNameFilters(filters);
    dialog.setViewMode(QFileDialog::Detail);

    if (dialog.exec() == QDialog::Accepted)
    {
        filename = dialog.selectedFiles()[0];
        const int filterIndex = int(filters.indexOf(dialog.selectedNameFilter()));
        if (fullPath) *fullPath = filename;

        QProgressDialog progress(qApp->activeWindow());
        progress.setWindowModality(Qt::WindowModal);
        progress.setLabelText("Loading file...");
        progress.setCancelButton(nullptr);
        progress.setRange(0,0);
        progress.setMinimumDuration(0);
        progress.show();

        qApp->processEvents();

        result = loadFrameFileAs(filename, filterIndex, frameCache);

        progress.cancel();

        if (result)
        {
            QStringList fileList = filename.split('/');
            fileName = fileList[fileList.length() - 1];
            settings.setValue("FileIO/LoadSaveDirectory", dialog.directory().path());
            return true;
        }
        else
        {
            if (filterIndex != 0)
            {
                QMessageBox msgBox;
                msgBox.setText("File load completed with errors.\r\nPerhaps you selected the wrong file type?");
                msgBox.exec();
            }
            return false;
        }
    }
    return false;
}


//Try every format by first using the "is" functions which try to detect whether a given file is a good match to that
//file format or not. Those functions are much less tolerant than the load functions and so should help to discriminate
//whether a file could be loaded or not by a given loader. The loader return is still used in case the guess was wrong.
bool FrameFileIO::autoDetectLoadFile(QString filename, QVector<CommFrame>* frames)
{
    qDebug() << "Attempting Canalyzer BLF";
    if (isCanalyzerBLF(filename))
    {
        if (loadCanalyzerBLF(filename, frames))
        {
            qDebug() << "Loaded as Canalyzer BLF successfully!";
            return true;
        }
    }

    qDebug() << "Attempting native CSV";
    if (isNativeCSVFile(filename))
    {
        if (loadNativeCSVFile(filename, frames))
        {
            qDebug() << "Loaded as native CSV successfully!";
            return true;
        }
    }

    qDebug() << "Attempting CANedge/CANsub CSV";
    if (isCANsubCSVFile(filename))
    {
        if (loadCANsubCSVFile(filename, frames))
        {
            qDebug() << "Loaded as CANedge/CANsub CSV successfully!";
            return true;
        }
    }

    // Attempt to load socket CAN first to avoid generic wireshark logic catching it
    qDebug() << "Attempting Wireshark Socket CAN Log";
    if (isWiresharkSocketCANFile(filename))
    {
        if (loadWiresharkSocketCANFile(filename, frames))
        {
            qDebug() << "Loaded as Wireshark SocketCAN Log successfully!";
            return true;
        }
    }

    // This and the decoder above were both moved above TeslaAPFile as they match based on magic numbers and sometimes these files were falling into the TeslaAP decoder
    qDebug() << "Attempting Wireshark Log";
    if (isWiresharkFile(filename))
    {
        if (loadWiresharkFile(filename, frames))
        {
            qDebug() << "Loaded as Wireshark Log successfully!";
            return true;
        }
    }

    qDebug() << "Attempting Tesla AP Snapshot";
    if (isTeslaAPFile(filename))
    {
        if (loadTeslaAPFile(filename, frames))
        {
            qDebug() << "Loaded as Tesla AP Snapshot successfully!";
            return true;
        }
    }

    qDebug() << "Attempting CANServer Binary Log";
    if (isCANServerFile(filename))
    {
        if (loadCANServerFile(filename, frames))
        {
            qDebug() << "Loaded as CANServer Binary Log successfully!";
            return true;
        }
    }

    qDebug() << "Attempting canalyzer ASC";
    if (isCanalyzerASC(filename))
    {
        if (loadCanalyzerASC(filename, frames))
        {
            qDebug() << "Loaded as Canalyzer ASC successfully!";
            return true;
        }
    }

    qDebug() << "Attempting CRTD";
    if (isCRTDFile(filename))
    {
        if (loadCRTDFile(filename, frames))
        {
            qDebug() << "Loaded as CRTD successfully!";
            return true;
        }
    }


    qDebug() << "Attempting trace file";
    if (isTraceFile(filename))
    {
        if (loadTraceFile(filename, frames))
        {
            qDebug() << "Loaded as trace successfully!";
            return true;
        }
    }

    qDebug() << "Attempting vehicle spy";
    if (isVehicleSpyFile(filename))
    {
        if (loadVehicleSpyFile(filename, frames))
        {
            qDebug() << "Loaded as vehicle spy successfully!";
            return true;
        }
    }

    qDebug() << "Attempting candump";
    if (isCanDumpFile(filename))
    {
        if (loadCanDumpFile(filename, frames))
        {
            qDebug() << "Loaded as candump successfully!";
            return true;
        }
    }

    qDebug() << "Attempting 'CARBUS Analyzer'";
    if (isCARBUSAnalyzerFile(filename))
    {
        if (loadCARBUSAnalyzerFile(filename, frames))
        {
            qDebug() << "Loaded as 'CARBUS Analyzer' successfully!";
            return true;
        }
    }

    qDebug() << "Attempting canhacker";
    if (isCANHackerFile(filename))
    {
        if (loadCANHackerFile(filename, frames))
        {
            qDebug() << "Loaded as CANHacker successfully!";
            return true;
        }
    }

    qDebug() << "Attempting cabana";
    if (isCabanaFile(filename))
    {
        if (loadCabanaFile(filename, frames))
        {
            qDebug() << "Loaded as Cabana successfully!";
            return true;
        }
    }

    qDebug() << "Attempting canopen";
    if (isCANOpenFile(filename))
    {
        if (loadCANOpenFile(filename, frames))
        {
            qDebug() << "Loaded as CANOpen Magic successfully!";
            return true;
        }
    }

    qDebug() << "Attempting busmaster log";
    if (isLogFile(filename))
    {
        if (loadLogFile(filename, frames))
        {
            qDebug() << "Loaded as Busmaster Log successfully!";
            return true;
        }
    }

    qDebug() << "Attempting pcan";
    if (isPCANFile(filename))
    {
        if (loadPCANFile(filename, frames))
        {
            qDebug() << "Loaded as PCAN successfully!";
            return true;
        }
    }

    qDebug() << "Attempting ixxat";
    if (isIXXATFile(filename))
    {
        if (loadIXXATFile(filename, frames))
        {
            qDebug() << "Loaded as IXXAT successfully!";
            return true;
        }
    }

    qDebug() << "Attempting microchip";
    if (isMicrochipFile(filename))
    {
        if (loadMicrochipFile(filename, frames))
        {
            qDebug() << "Loaded as microchip successfully!";
            return true;
        }
    }

    qDebug() << "Attempting CANDo";
    if (isCANDOFile(filename))
    {
        if (loadCANDOFile(filename, frames))
        {
            qDebug() << "Loaded as CANDO successfully!";
            return true;
        }
    }

    qDebug() << "Attempting kvaser";
    if (isKvaserFile(filename))
    {
        if (loadKvaserFile(filename, frames,true))
        {
            qDebug() << "Loaded as Kvaser HEX successfully!";
            return true;
        }
        if (loadKvaserFile(filename, frames,false))
        {
            qDebug() << "Loaded as KVaser Decimal successfully!";
            return true;
        }
    }

    qDebug() << "Attempting CLX000";
    if (isCLX000File(filename))
    {
        if (loadCLX000File(filename, frames))
        {
            qDebug() << "Loaded as CLX000 successfully!";
            return true;
        }
    }

    qDebug() << "Attempting lawicel";
    if (isLawicelFile(filename))
    {
        if (loadLawicelFile(filename, frames))
        {
            qDebug() << "Loaded as lawicel successfully!";
            return true;
        }
    }

    qDebug() << "Attempting CANWise";
    if (isCanWise(filename))
    {
        if (loadCanWise(filename, frames))
        {
            qDebug() << "Loaded as CANWise successfully!";
            return true;
        }
    }

    qDebug() << "Attempting IXXAT CSV export";
    if (isIXXATCsvFile(filename))
    {
        if (loadIXXATCsvFile(filename, frames))
        {
            qDebug() << "Loaded as IXXAT CSV file";
            return true;
        }
    }

    qDebug() << "Attempting generic CSV";
    if (isGenericCSVFile(filename))
    {
        if (loadGenericCSVFile(filename, frames))
        {
            qDebug() << "Loaded as generic CSV successfully!";
            return true;
        }
    }

    if (!quietLoading)
    {
        QMessageBox msgBox;
        msgBox.setText("Could not autodetect the file type.\rPlease try to manually select the file format.");
        msgBox.exec();
    }
    qDebug() << "Nothing worked... sorry...";
    return false;
}


bool FrameFileIO::isVehicleSpyFile(QString filename)
{
    QFile inFile(filename);
    bool foundProbableHeader = false;
    bool isMatch = false;
    if (!inFile.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        return false;
    }
    try {
        for (int i = 0; i < 10; i++)
        {
            if (!inFile.atEnd())
            {
                QByteArray line = inFile.readLine().simplified().toUpper();
                if (line.startsWith("LINE") && line.contains("TIME") && line.contains("B1"))
                {
                    foundProbableHeader = true;
                }
            }
        }
        if (foundProbableHeader)
        {
            if (!inFile.atEnd())
            {
                QByteArray line = inFile.readLine().simplified().toUpper();
                QList<QByteArray> tokens = line.split(',');
                if (tokens.length() > 20)
                {
                    if (tokens[9].toInt(nullptr, 16) > 0) isMatch = true;
                }
            }
        }
    }
    catch (...)
    {
        isMatch = false;
    }
    return isMatch;
}


//2,2550.368293675,0.003818174999651092,67371008,F,F,HS CAN $119,HS CAN,,119,F,F,00,00,00,00,00,00,0D,8B,,,
//Line,Abs Time(Sec),Rel Time (Sec),Status,Er,Tx,Description,Network,Node,Arb ID,Remote,Xtd,B1,B2,B3,B4,B5,B6,B7,B8,Value,Trigger,Signals
// 0       1             2             3   4  5   6             7     8     9     10     11 12 13 14 15 16 17 18 19  20     21      22
bool FrameFileIO::loadVehicleSpyFile(QString filename, QVector<CommFrame> *frames)
{
    QFile inFile(filename);
    int lineCounter = 0;
    bool pastHeader = false;
    bool foundErrors = false;

    QDateTime now = QDateTime::currentDateTime();

    if (!inFile.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        return false;
    }

    while (!inFile.atEnd() && !pastHeader)
    {
        QByteArray line = inFile.readLine().simplified().toUpper();
        if (line.startsWith("LINE")) lineCounter++;
        if (lineCounter == 2) pastHeader = true;
    }

    if (inFile.atEnd()) foundErrors = true;

    while (!inFile.atEnd()) {
        lineCounter++;
        if (lineCounter > 100)
        {
            qApp->processEvents();
            lineCounter = 0;
        }
        QByteArray line = inFile.readLine().simplified().toUpper();

        QList<QByteArray> tokens = line.split(',');
        if (tokens.length() > 20)
        {
            CommFrame thisFrame;
            thisFrame.setBus(0);
            thisFrame.setFrameType(CommFrame::CANDataFrame);
            QDateTime tempTime = now;
            tempTime = tempTime.addMSecs(static_cast<int64_t>(tokens[1].toDouble() * 1000.0));
            thisFrame.setTimeStamp(CommFrame::TimeStamp(0, static_cast<uint64_t>(tempTime.toMSecsSinceEpoch() * 1000)));
            if (tokens[5].startsWith("T")) thisFrame.setReceived(false);
                else thisFrame.setReceived(true);
            thisFrame.setFrameId(static_cast<uint32_t>(tokens[9].toInt(nullptr, 16)));
            if (tokens[11].startsWith("T")) thisFrame.setExtendedFrameFormat(true);
                else thisFrame.setExtendedFrameFormat(false);
            QByteArray bytes;
            for (int i = 0; i < 8; i++)
            {
                if (tokens[12 + i].length() > 0)
                {
                    bytes.append(static_cast<char>(tokens[12 + i].toInt(nullptr, 16)));
                }
                else break;
            }
            thisFrame.setPayload(bytes);
            frames->append(thisFrame);
        }
        else foundErrors = true;
    }
    return !foundErrors;
}

//Not written: the layout of a real Vehicle Spy export isn't known well enough to write one, so it isn't in saveFilters()
bool FrameFileIO::saveVehicleSpyFile(QString filename, const QVector<CommFrame> *frames)
{
    Q_UNUSED(filename);
    Q_UNUSED(frames);
    return false;
}

//first character of a token, or 0 if it's empty (indexing an empty QByteArray reads out of bounds)
static char firstCharOf(const QByteArray &token)
{
    return token.isEmpty() ? 0 : token.at(0);
}

bool FrameFileIO::isCRTDFile(QString filename)
{
    QFile inFile(filename);
    int lineCounter = 0;
    bool isMatch = false;

    if (!inFile.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        return false;
    }

    try
    {
        inFile.readLine(); //read out the header first and discard it.

        while (!inFile.atEnd() && lineCounter < 100) {
            lineCounter++;
            QByteArray line = inFile.readLine().simplified();
            if (line.length() > 2)
            {
                QList<QByteArray> tokens = line.split(' ');
                if (tokens.length() > 2)
                {
                    //e.g. an ASC line "0.000 1 c0 Rx ..." leaves an empty token here once the bus digit is removed
                    char firstChar = firstCharOf(tokens[1]);
                    if (firstChar >= '1' && firstChar <= '9')
                    {
                        tokens[1].remove(0,1); // Remove leading digit (bus number)
                        firstChar = firstCharOf(tokens[1]);
                    }
                    if (firstChar == 'R' || firstChar == 'T')
                    {
                        if (tokens[1] == "R29" || tokens[1] == "T29") isMatch = true;
                        if (tokens[1] == "R11" || tokens[1] == "T11") isMatch = true;
                    }
                }
                else isMatch = false;
            }
            if (lineCounter > 10) break;
        }
    }
    catch (...)
    {
        isMatch = false;
    }
    return isMatch;
}

//CRTD format from Mark Webb-Johnson / OVMS project
// Specification at: https://docs.openvehicles.com/en/latest/crtd/
/*
Sample data in CRTD format
Timestamp appears to be seconds since the epoch
1320745424.000 CXX OVMS Tesla Roadster cando2crtd converted log
1320745424.000 CXX OVMS Tesla roadster log: charge.20111108.csv
1320745424.002 R11 402 FA 01 C3 A0 96 00 07 01
1320745424.015 R11 400 02 9E 01 80 AB 80 55 00
1320745424.066 R11 400 01 01 00 00 00 00 4C 1D
1320745424.105 R11 100 A4 53 46 5A 52 45 38 42
1320745424.106 R11 100 A5 31 35 42 33 30 30 30
1320745424.106 R11 100 A6 35 36 39
1320745424.106 CEV Open charge port door
1320745424.106 R11 100 9B 97 A6 31 03 15 05 06
1320745424.107 R11 100 07 64
123.431 2R11 27E 00 00 00 00 00 00 00 00
123.441 2R11 7C8 00 00 00 00 00 00 00 00
123.451 2R11 402 FD 04 04 0F 10 00 00 07
123.461 2R11 318 92 08 33 0D 07 00 00 00

tokens:
0 = timestamp
1 = line type
2 = ID
3-x = The data bytes
*/
bool FrameFileIO::loadCRTDFile(QString filename, QVector<CommFrame>* frames)
{
    QFile inFile(filename);
    CommFrame thisFrame;
    int lineCounter = 0;
    bool foundErrors = false;

    if (!inFile.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        return false;
    }

    inFile.readLine(); //read out the header first and discard it.

    while (!inFile.atEnd()) {
        lineCounter++;
        if (lineCounter > 100)
        {
            qApp->processEvents();
            lineCounter = 0;
        }
        QByteArray line = inFile.readLine().simplified();
        if (line.length() > 2)
        {
            QList<QByteArray> tokens = line.split(' ');
            int multiplier;
            if (tokens.length() > 2)
            {
                int idxOfDecimal = tokens[0].indexOf('.');
                if (idxOfDecimal > -1) {
                    //int decimalPlaces = tokens[0].length() - tokens[0].indexOf('.') - 1;
                    //the result of the above is the # of digits after the decimal.
                    //This program deals in microsecond so turn the value into microseconds
                    multiplier = 1000000; //turn the decimal into full microseconds
                }
                else
                {
                    multiplier = 1; //special case. Assume no decimal means microseconds
                }
                //qDebug() << "decimal places " << decimalPlaces;
                thisFrame.setTimeStamp(CommFrame::TimeStamp(0, static_cast<int64_t>((tokens[0].toDouble() * multiplier))));
                thisFrame.setBus(0);
                char firstChar = firstCharOf(tokens[1]);
                if (firstChar >= '1' && firstChar <= '9')
                {
                    thisFrame.setBus(firstChar - '1');
                    tokens[1].remove(0,1); // Remove leading digit (bus number)
                    firstChar = firstCharOf(tokens[1]);
                }
                if (firstChar == 'R' || firstChar == 'T')
                {
                    thisFrame.setFrameId(static_cast<uint32_t>(tokens[2].toInt(nullptr, 16)));
                    if (tokens[1] == "R29" || tokens[1] == "T29") thisFrame.setExtendedFrameFormat(true);
                        else thisFrame.setExtendedFrameFormat(false);
                    if (firstChar == 'T') thisFrame.setReceived(false);
                        else thisFrame.setReceived(true);
                    QByteArray bytes(tokens.length() - 3, 0);
                    thisFrame.setFrameType(CommFrame::CANDataFrame);
                    for (int d = 0; d < bytes.length(); d++)
                    {
                        if (tokens[d + 3] != "")
                        {
                            bytes[d] = static_cast<char>(tokens[d + 3].toInt(nullptr, 16));
                        }
                        else bytes[d] = 0;
                    }
                    thisFrame.setPayload(bytes);
                    frames->append(thisFrame);
                }
            }
            else foundErrors = true;
        }
    }
    return !foundErrors;
}

bool FrameFileIO::isCARBUSAnalyzerFile(QString filename)
{
    QFile inFile(filename);

    bool isMatch = false;

    // not Text mode because file contains `\r` new lines
    if (!inFile.open(QIODevice::ReadOnly))
    {
        return false;
    }
    try
    {
        //read header
        QByteArray line = inFile.readLine().toUpper();
        if (line.startsWith("@ TEXT @")) return true;
    } catch (...)
    {
        isMatch = false;
    }
    return isMatch;
}

// CARBUS Analayzer trace format https://canhacker.ru/can-trace-format/ :
// header
//@ TEXT @ 2 @ 64 @ 0 @ 591 @ 38782 @ 00:00:38.782 @
//  2 - format version
//14,687	1	0004	4E0	8	24 00 00 00 00 00 00 00	00000000	$
// timestamp: sec,ms - for version 2
//            sec,us - for version 3
bool FrameFileIO::loadCARBUSAnalyzerFile(QString filename, QVector<CommFrame>* frames)
{
    QFile inFile(filename);
    if (!inFile.open(QIODevice::ReadOnly))
    {
        return false;
    }

    CommFrame thisFrame;
    int lineCounter = 0;
    bool foundErrors = false;

    // readLine() works only with "\n" and "\r\n"
    QString localReadAll = inFile.readAll().replace("\r", "\r\n");

    QTextStream txt(&localReadAll);

    QString line = txt.readLine().toUpper(); //read out the header

    int version = 3; // current default
    QRegularExpression re("@ TEXT @ (?<version>\\d) @.*");
    QRegularExpressionMatch match = re.match(line);
    if (match.hasMatch()) {
        version = match.captured("version").toInt();
    }

    int64_t minuteCnt = 0, prevTimestmp = 0;
    while (!txt.atEnd()) {
        lineCounter++;
        if (lineCounter > 100)
        {
            qApp->processEvents();
            lineCounter = 0;
        }
        line = txt.readLine().simplified();
        if (line.length() > 2)
        {
            QList<QString> tokens = line.split(QRegularExpression("\\s+"));
            if (tokens.length() > 3)
            {
                QStringList time = tokens[0].split(',');
                if (time.size() != 2) {
                    qDebug("wrong timestamp?!");
                    continue;
                }
                int64_t timeStamp;
                if (version == 2) {
                    // fractional part in ms
                    timeStamp = time[0].toInt() * 1000'000ull + time[1].toInt() * 1000;
                }
                else { // version 3
                    // fractional part in us
                    timeStamp = time[0].toInt() * 1000'000ull + time[1].toInt();
                }
                // timestamp may wrap every minute
                const int64_t oneMinute = 60'000'000;   // micro seconds
                timeStamp += minuteCnt * oneMinute;
                // workaround: sometimes packets from different channels may come not in the right order
                const int possibleTimeDiff = 10000; // 10 ms
                if (timeStamp + possibleTimeDiff < prevTimestmp) {
                    qDebug("Timestamp wrap: %lld -> %lld", prevTimestmp, timeStamp);
                    minuteCnt += 1;
                    timeStamp += oneMinute;
                }
                prevTimestmp = timeStamp;

                thisFrame.setReceived(true);
                thisFrame.setFrameType(CommFrame::CANDataFrame);
                thisFrame.setTimeStamp(CommFrame::TimeStamp(0, timeStamp));
                thisFrame.setBus(tokens[1].toInt());
                thisFrame.setFrameId(static_cast<uint32_t>(tokens[3].toInt(nullptr, 16)));
                thisFrame.setExtendedFrameFormat(thisFrame.frameId() > 0x7FF);
                int numBytes = tokens[4].toInt(nullptr, 16);
                QByteArray bytes(numBytes , 0);
                for (int d = 0; d < numBytes; d++)
                {
                    if (tokens[d + 5] != "")
                    {
                        bytes[d] = static_cast<unsigned char>(tokens[d + 5].toInt(nullptr, 16));
                    }
                    else bytes[d] = 0;
                }
                thisFrame.setPayload(bytes);
                frames->append(thisFrame);
            }
            else
            {
                foundErrors = true;
            }
        }
    }
    return !foundErrors;
}

bool FrameFileIO::saveCARBUSAnalzyer(QString filename, const QVector<CommFrame>* frames)
{
    QFile outFile(filename);
    if (!outFile.open(QIODevice::WriteOnly | QIODevice::Text))
    {
        return false;
    }
    QTextStream outTextStream(&outFile);

    int lineCounter = 0;

    qint64 minTime = frames->at(0).timeStamp().microSeconds();
    qint64 maxTime = minTime;
    for (int c = 0; c < frames->count(); c++)
    {
        if (frames->at(c).timeStamp().microSeconds() < minTime) minTime = frames->at(c).timeStamp().microSeconds();
        if (frames->at(c).timeStamp().microSeconds() > maxTime) maxTime = frames->at(c).timeStamp().microSeconds();
    }
    qint64 totalTime = maxTime - minTime;
    // looks like a bug in CARBUS format for 3 version. time is in ms, while packets in us.
    totalTime /= 1000;
    QTime someTime(0,0,0);
    someTime = someTime.addMSecs(totalTime);

    // header:
    // @see #loadCARBUSAnalyzer()
    // 14012 = number of packets
    // 15688 = max time - start time  in ms
    //
    // "@ TEXT @ 3 @ 64 @ 0 @ 14012 @ 15688 @ 00:00:15.688 @"
    // saving in version format 3 with microseconds in packets time
    outTextStream << "@ TEXT @ 3 @ 64 @ 0 @ " << frames->count() <<  " @ " << totalTime
                  <<" @ " << someTime.toString("hh:mm:ss.zzz") <<" @\r";

    const unsigned char *data;
    for (int c = 0; c < frames->count(); c++)
    {
        lineCounter++;
        if (lineCounter > 100)
        {
            qApp->processEvents();
            lineCounter = 0;
        }
        auto frame = frames->at(c);

        uint64_t timeStamp = frame.timeStamp().microSeconds();
        timeStamp = timeStamp % 60'000'000;
        QString canId = QString::number(frame.frameId(), 16).toUpper().rightJustified(3, '0').toUtf8();
        QString canDlc = QString::number(frame.payload().length()).toUtf8();

        QString ascii = "";
        QString finalCanData;

        data = reinterpret_cast<const unsigned char *>(frame.payload().constData());
        for (int d = 0; d < frame.payload().length(); d++)
        {
            auto octet = data[d];
            finalCanData.append(QString::number(octet, 16).toUpper().rightJustified(2, '0').toUtf8());
            finalCanData.append(" ");

            QString strCode = QString::number(octet, 16);
            bool conv;
            uint symbolCode = strCode.toInt(&conv, 16);

            if ((symbolCode >= 32 && symbolCode < 126)) {
                QChar localQChar = QChar(symbolCode);
                if (localQChar.toLatin1() != 0) {
                   ascii += QString::fromLocal8Bit(QByteArray::fromHex(strCode.toLatin1()));
              }
            } else {
                ascii += " ";
            }
        }
        finalCanData = finalCanData.trimmed().leftJustified(23, ' ');
        ascii = ascii.leftJustified(8, ' ');
        auto seconds = QString::number(timeStamp / 1000000).rightJustified(2, '0');
        auto uSeconds = QString::number(timeStamp % 1000000).rightJustified(6, '0');
        QString localArg = "";
        localArg.append(seconds).append(",").append(uSeconds).append("\t")
                .append(QString::number(frame.getBus())).append("\t") // bus channel
                .append("0004").append("\t") // it's CAN frame
                .append(canId).append("\t")
                .append(canDlc).append("\t")
                .append(finalCanData).append("\t")
                .append("00000000").append("\t")
                .append(ascii).append("\t")
                .append("\r");

        qDebug() << localArg;
        outTextStream << localArg;
    }

    return true;
}

bool FrameFileIO::isCANHackerFile(QString filename)
{
    QFile inFile(filename);
    int lineCounter = 0;
    bool isMatch = false;

    if (!inFile.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        return false;
    }
    try
    {
        QByteArray line = inFile.readLine().toUpper(); //read out the header first and discard it.
        if (line.contains("CANHACKER")) return true;

        while (!inFile.atEnd()) {
            lineCounter++;
            line = inFile.readLine().simplified();
            if (line.length() > 2)
            {
                QList<QByteArray> tokens = line.split(' ');
                if (tokens.length() > 3)
                {
                    if (tokens[1].toInt(nullptr, 16) > 0)
                    {
                        int len = tokens[2].toInt();
                        if (len > -1 && len < 9)
                        {
                            isMatch = true;
                        }
                    }
                }
                else isMatch = false;
            }
            if (lineCounter > 10) break;
        }
    }
    catch (...)
    {
        isMatch = false;
    }
    return isMatch;
}

// CANHacker trace format
// Time   ID     DLC Data                    Comment
// 00[.|,]000 00004000 8 36 47 19 43 01 00 00 80 
bool FrameFileIO::loadCANHackerFile(QString filename, QVector<CommFrame>* frames)
{
    QFile inFile(filename);
    int lineCounter = 0;
    bool foundErrors = false;
    int addendumTime = 0;
    double previousTime = 0;

    if (!inFile.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        return false;
    }

    try
    {
        inFile.readLine(); //read out the header first and discard it.

        while (!inFile.atEnd()) {
            lineCounter++;
            if (lineCounter % 100 == 0)
            {
                qApp->processEvents();
            }
            QByteArray line = inFile.readLine().simplified();
            if (line.length() > 2)
            {
                QList<QByteArray> tokens = line.split(' ');
                if (tokens.length() > 3)
                {
                    int multiplier;
                    int idxOfDecimal = tokens[0].indexOf('.');
                    // If no dot is found, try comma
                    if(idxOfDecimal == -1)
                    {
                        idxOfDecimal = tokens[0].indexOf(',');
                    }
                    if (idxOfDecimal > -1) {
                        //int decimalPlaces = tokens[0].length() - tokens[0].indexOf('.') - 1;
                        //the result of the above is the # of digits after the decimal.
                        //This program deals in microsecond so turn the value into microseconds
                        multiplier = 1000000; //turn the decimal into full microseconds
                    }
                    else
                    {
                        multiplier = 1; //special case. Assume no decimal means microseconds
                    }
                    //qDebug() << "decimal places " << decimalPlaces;
                    if (previousTime > tokens[0].toDouble()) {
                        addendumTime += 60;
                    }
                    CommFrame thisFrame;
                    thisFrame.setTimeStamp(CommFrame::TimeStamp(0, static_cast<uint64_t>((tokens[0].toDouble() + addendumTime) * multiplier)));
                    previousTime = tokens[0].toDouble();
                    thisFrame.setFrameId( static_cast<uint32_t>(tokens[1].toInt(nullptr, 16)) );
                    thisFrame.setExtendedFrameFormat((thisFrame.frameId() > 0x7FF));
                    thisFrame.setReceived(true);
                    thisFrame.setFrameType(CommFrame::CANDataFrame);
                    thisFrame.setBus(0);
                    int numBytes = tokens[2].toInt(nullptr, 16);
                    QByteArray bytes(numBytes, 0);
                    for (int d = 0; d < numBytes; d++)
                    {
                        if (tokens[d + 3] != "")
                        {
                            bytes[d] = tokens[d + 3].toInt(nullptr, 16);
                        }
                        else bytes[d] = 0;
                    }
                    thisFrame.setPayload(bytes);
                    frames->append(thisFrame);
                }
                else foundErrors = true;
            }
        }
    }
    catch (...)
    {
        qDebug("CANHackerFile: cannot read line %d", lineCounter);
    }
    return !foundErrors;
}

bool FrameFileIO::isCANOpenFile(QString filename)
{
    QFile inFile(filename);
    int lineCounter = 0;
    bool isMatch = false;

    if (!inFile.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        return false;
    }

    try
    {
        QByteArray line = inFile.readLine().toUpper();
        if (!line.contains("CANOPEN MAGIC")) return false;
        inFile.readLine();
        inFile.readLine();
        inFile.readLine();
        inFile.readLine();

        while (!inFile.atEnd()) {
            lineCounter++;
            if (lineCounter > 10)
            {
                break;
            }

            line = inFile.readLine().replace('\"', ' ').simplified();
            if (line.length() > 2)
            {
                QList<QByteArray> tokens = line.split(',');
                if (tokens.length() > 11)
                {
                    if (Utility::ParseStringToNum(tokens[5].simplified()) > 0)
                    {
                        QList<QByteArray> dataTok = tokens[11].simplified().split(' ');
                        if ( dataTok.length() > -1 && dataTok.length() < 9) isMatch = true;
                    }
                }
                else isMatch = false;
            }
        }
    }
    catch (...)
    {
        isMatch = false;
    }
    return isMatch;
}

//"Message Number","Time (ms)","Time","Excel Time","Count","ID","Flags","Message Type","Node","Details","Process Data","Data (Hex)","Data (Text)","Data (Decimal)","Length","Raw Message"
//"0","0.000","8:09:42:48.7953090'",43447.7100146116,"","0x2E1","","Default: PDO","","Default: TPDO 2 of Node 0x61 (97)","","10 21 04 00 00 00 00 00 ",". ! . . . . . . ","U:0 S:0","8","10 21 04 00 00 00 00 00"
bool FrameFileIO::loadCANOpenFile(QString filename, QVector<CommFrame>* frames)
{
    QFile inFile(filename);
    int lineCounter = 0;
    bool foundErrors = false;

    if (!inFile.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        return false;
    }

    inFile.readLine(); //read out the header first and discard it.
    inFile.readLine();
    inFile.readLine();
    inFile.readLine();
    inFile.readLine();

    while (!inFile.atEnd()) {
        lineCounter++;
        if (lineCounter > 100)
        {
            qApp->processEvents();
            lineCounter = 0;
        }

        QByteArray line = inFile.readLine().replace('\"', ' ').simplified();
        if (line.length() > 2)
        {
            QList<QByteArray> tokens = line.split(',');
            if (tokens.length() > 11)
            {
                CommFrame thisFrame;
                thisFrame.setTimeStamp(CommFrame::TimeStamp(0, static_cast<uint64_t>(tokens[1].simplified().toDouble() * 1000.0)));
                thisFrame.setFrameId(static_cast<uint32_t>(Utility::ParseStringToNum(tokens[5].simplified())));
                thisFrame.setExtendedFrameFormat( (thisFrame.frameId() > 0x7FF) );
                thisFrame.setReceived(true);
                thisFrame.setFrameType(CommFrame::CANDataFrame);
                thisFrame.setBus(0);
                QList<QByteArray> dataTok = tokens[11].simplified().split(' ');
                QByteArray bytes(dataTok.length(), 0);
                for (int d = 0; d < dataTok.length(); d++)
                {
                    if (dataTok[d] != "")
                    {
                        bytes[d] = static_cast<char>(dataTok[d].simplified().toInt(nullptr, 16));
                    }
                    else bytes[d] = 0;
                }
                thisFrame.setPayload(bytes);
                frames->append(thisFrame);
            }
            else foundErrors = true;
        }
    }
    return !foundErrors;
}

bool FrameFileIO::saveCRTDFile(QString filename, const QVector<CommFrame>* frames)
{
    QFile outFile(filename);
    int lineCounter = 0;

    if (!outFile.open(QIODevice::WriteOnly | QIODevice::Text))
    {
        return false;
    }

    //write in float format with 6 digits after the decimal point
    outFile.write(QString::number(frames->at(0).timeStamp().microSeconds() / 1000000.0, 'f', 6).toUtf8() + tr(" CXX GVRET-PC Reverse Engineering Tool Output V").toUtf8() + QString::number(VERSION).toUtf8());
    outFile.write("\n");

    for (int c = 0; c < frames->count(); c++)
    {
        lineCounter++;
        if (lineCounter > 100)
        {
            qApp->processEvents();
            lineCounter = 0;
        }

        const CommFrame *frame = &frames->at(c);
        const unsigned char *data = reinterpret_cast<const unsigned char *>(frame->payload().constData());
        int dataLen = frame->payload().length();

        outFile.write(QString::number(frame->timeStamp().microSeconds() / 1000000.0, 'f', 6).toUtf8());
        outFile.putChar(' ');

        outFile.write(QString::number(frame->getBus() + 1).toUtf8());
        if (frame->isReceived()) outFile.putChar('R');
        else outFile.putChar('T');

        if (frame->hasExtendedFrameFormat())
        {
            outFile.write("29 ");
        }
        else outFile.write("11 ");
        outFile.write(QString::number(frame->frameId(), 16).toUpper().rightJustified(8, '0').toUtf8());
        outFile.putChar(' ');

        for (int temp = 0; temp < dataLen; temp++)
        {
            outFile.write(QString::number(data[temp], 16).toUpper().rightJustified(2, '0').toUtf8());
            outFile.putChar(' ');
        }

        outFile.write("\n");
    }
    return true;
}


bool FrameFileIO::isPCANFile(QString filename)
{
    QFile inFile(filename);
    int lineCounter = 0;
    bool hasFileVer = false;
    bool isMatch = false;

    if (!inFile.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        return false;
    }

    try
    {
        while (!inFile.atEnd()) {
            lineCounter++;
            if (lineCounter > 25)
            {
                break;
            }
            QByteArray line = inFile.readLine();
            if (line.startsWith(";$FILEVERSION=")) hasFileVer = true;
            if (line.toUpper().contains("PCAN") && hasFileVer) isMatch = true;
        }
    }
    catch (...)
    {
        isMatch = false;
    }
    return isMatch;
}

/*Fixed length lines
    Version 1.1
//;   Message Number
//;   |         Time Offset (ms)
//;   |         |        Type
//;   |         |        |        ID (hex)
//;   |         |        |        |     Data Length Code
//;   |         |        |        |     |   Data Bytes (hex) ...
//;   |         |        |        |     |   |
//;---+--   ----+----  --+--  ----+---  +  -+ -- -- -- -- -- -- --
// 0-6       10-18     21-25   28-35    38  41-? two chars each + space

// Version 1.3
//;   Message   Time    Bus  Type   ID    Reserved
//;   Number    Offset  |    |      [hex] |   Data Length Code
//;   |         [ms]    |    |      |     |   |    Data [hex] ...
//;   |         |       |    |      |     |   |    |
//;---+-- ------+------ +- --+-- ---+---- +- -+-- -+ -- -- -- -- -- -- --
//   0-6       8-20     22 25-26    38  41-? two chars each + space
//     1)      1004.898 1  Tx        079B -  8    02 21 04 00 00 00 00 00

    Version 2.0
;   Message   Time    Type ID     Rx/Tx
;   Number    Offset  |    [hex]  |  Data Length
;   |         [ms]    |    |      |  |  Data [hex] ...
;   |         |       |    |      |  |  |
;---+-- ------+------ +- --+----- +- +- +- +- -- -- -- -- -- -- --
  0-6    8-20     22-23  25-32 34-35 37-38 40-? two chars each + space

    Version 2.1
;   Message    Time    Type    ID     Rx/Tx
;   Number     Offset  |  Bus  [hex]  |  Reserved
;   |          [ms]    |  |    |      |  |  Data Length Code
;   |          |       |  |    |      |  |  |    Data [hex] ...
;   |          |       |  |    |      |  |  |    |
;---+--- ------+------ +- +- --+----- +- +- +--- +- -- -- -- -- -- -- --
  0            1       2  3   4       5  6  7    8 +

  It seems as if Version 2 files might be able to store other protocols like ISO-TP or J1939

*/
//PCAN TRC 2.x message types for CAN FD: FD = CAN FD, FB = with bit rate switch, FE = with error state
//indicator, BI = both. For these the length column holds the DLC code (0-15), not a byte count.
static bool trcIsFDType(const QByteArray &type)
{
    return type == "FD" || type == "FB" || type == "FE" || type == "BI";
}

static int trcFDLength(int dlc)
{
    static const int fdLengths[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 12, 16, 20, 24, 32, 48, 64};
    if (dlc < 0) return 0;
    if (dlc > 15) return 64;
    return fdLengths[dlc];
}

static void trcApplyFDType(CommFrame &frame, const QByteArray &type)
{
    frame.setFrameType(CommFrame::CANFDDataFrame);
    frame.setBitrateSwitch(type == "FB" || type == "BI");
    frame.setErrorStateIndicator(type == "FE" || type == "BI");
}

bool FrameFileIO::loadPCANFile(QString filename, QVector<CommFrame>* frames)
{
    QFile inFile(filename);
    CommFrame thisFrame;
    int lineCounter = 0;
    int fileVersion = 11;
    bool foundErrors = false;

    if (!inFile.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        return false;
    }

    while (!inFile.atEnd()) {
        lineCounter++;
        if (lineCounter > 100)
        {
            qApp->processEvents();
            lineCounter = 0;
        }
        QByteArray line = inFile.readLine();
        if (line.startsWith(';'))
        {
            if (line.contains("$FILEVERSION=2.1")) fileVersion = 21;
            if (line.contains("$FILEVERSION=2.0")) fileVersion = 20;
            if (line.contains("$FILEVERSION=1.3")) fileVersion = 13;
            if (line.contains("$FILEVERSION=1.1")) fileVersion = 11;
            continue;
        }
        //lines are checked by their token count below: a frame with no data is shorter than one with data
        line = line.simplified();
        if (!line.isEmpty())
        {
            QList<QByteArray> tokens = line.split(' ');
            if (fileVersion == 11)
            {
                if (tokens.length() > 4)
                {
                    thisFrame.setTimeStamp(CommFrame::TimeStamp(0, (uint64_t)(tokens[1].toDouble() * 1000.0)));
                    thisFrame.setFrameId(tokens[3].toUInt(nullptr, 16));
                    if (thisFrame.frameId() < 0x1FFFFFFF)
                    {
                        int numBytes = tokens[4].toInt();
                        if (tokens.value(5) != "R" && tokens.length() - 5 < numBytes) numBytes = qMax(0, (int)tokens.length() - 5);
                        QByteArray bytes(numBytes, 0);
                        thisFrame.setReceived(true);
                        thisFrame.setBus(0);
                        if ((thisFrame.frameId() > 0x10000000) || (tokens[3].length() >= 8))
                        {
                            thisFrame.setExtendedFrameFormat(true);
                        }
                        else
                        {
                            thisFrame.setExtendedFrameFormat(false);
                        }

                        if (tokens.value(5) == "R") // might be empty!
                        {
                            thisFrame.setFrameType(CommFrame::RemoteRequestFrame);
                        }
                        else
                        {
                            thisFrame.setFrameType(CommFrame::CANDataFrame);
                            for (int d = 0; d < numBytes; d++)
                            {
                                if (tokens[d + 5] != "")
                                {
                                    bytes[d] = static_cast<char>(tokens[d + 5].toInt(nullptr, 16));
                                }
                                else bytes[d] = 0;
                            }
                        }
                        thisFrame.setPayload(bytes);
                        frames->append(thisFrame);
                    }
                }
            }
            // Version 1.3
            //;   Message   Time    Bus  Type   ID    Reserved
            //;   Number    Offset  |    |      [hex] |   Data Length Code
            //;   |         [ms]    |    |      |     |   |    Data [hex] ...
            //;   |         |       |    |      |     |   |    |
            //;---+-- ------+------ +- --+-- ---+---- +- -+-- -+ -- -- -- -- -- -- --
            //   0-6       8-20     22 25-26    38  41-? two chars each + space
            //     1)      1004.898 1  Tx    1fff079B -  8    02 21 04 00 00 00 00 00
            //    0          1      2    3       4    5  6    7-?
            else if (fileVersion == 13)
            {
                if (tokens.length() > 6)
                {
                    thisFrame.setTimeStamp(CommFrame::TimeStamp(0, static_cast<uint64_t>(tokens[1].toDouble() * 1000.0)));
                    thisFrame.setFrameId(tokens[4].toUInt(nullptr, 16));
                    if (thisFrame.frameId() < 0x1FFFFFFF)
                    {
                        int numBytes = tokens[6].toInt();
                        if (tokens.value(7) != "R" && tokens.length() - 7 < numBytes) numBytes = qMax(0, (int)tokens.length() - 7);
                        QByteArray bytes(numBytes, 0);
                        //qDebug() << thisFrame.payload().length();
                        thisFrame.setReceived(true);
                        thisFrame.setBus(tokens[2].toInt());
                        if ((thisFrame.frameId() > 0x10000000) || (tokens[4].length() >= 8))
                        {
                            thisFrame.setExtendedFrameFormat(true);
                        }
                        else
                        {
                            thisFrame.setExtendedFrameFormat(false);
                        }
                        if (tokens.value(7) == "R")
                        {
                            thisFrame.setFrameType(CommFrame::RemoteRequestFrame);
                        }
                        else
                        {
                            thisFrame.setFrameType(CommFrame::CANDataFrame);
                            for (int d = 0; d < numBytes; d++)
                            {
                                if (tokens[d + 7] != "")
                                {
                                    bytes[d] = static_cast<char>(tokens[d + 7].toInt(nullptr, 16));
                                }
                                else bytes[d] = 0;
                            }
                        }
                        thisFrame.setPayload(bytes);
                        frames->append(thisFrame);
                    }
                }
            }
            else if (fileVersion == 20)
            {
                if (tokens.length() > 5)
                {
                    thisFrame.setTimeStamp(CommFrame::TimeStamp(0, static_cast<uint64_t>(tokens[1].toDouble() * 1000.0)));
                    thisFrame.setFrameId(tokens[3].toUInt(nullptr, 16));
                    if (thisFrame.frameId() < 0x1FFFFFFF)
                    {
                        const QByteArray msgType = tokens[2].toUpper();
                        const bool isFD = trcIsFDType(msgType);
                        int numBytes = isFD ? trcFDLength(tokens[5].toInt()) : tokens[5].toInt();
                        if (msgType != "RR" && tokens.length() - 6 < numBytes) numBytes = qMax(0, (int)tokens.length() - 6);
                        QByteArray bytes(numBytes, 0);
                        //qDebug() << thisFrame.payload().length();
                        thisFrame.setReceived(true);
                        thisFrame.setBus(0);
                        if ((thisFrame.frameId() > 0x10000000) || (tokens[3].length() >= 8))
                        {
                            thisFrame.setExtendedFrameFormat(true);
                        }
                        else
                        {
                            thisFrame.setExtendedFrameFormat(false);
                        }
                        if (msgType == "RR" || tokens.value(6) == "R")
                        {
                            thisFrame.setFrameType(CommFrame::RemoteRequestFrame);
                        }
                        else
                        {
                            if (isFD) trcApplyFDType(thisFrame, msgType);
                            else thisFrame.setFrameType(CommFrame::CANDataFrame);
                            for (int d = 0; d < numBytes; d++)
                            {
                                if (tokens[d + 6] != "")
                                {
                                    bytes[d] = static_cast<char>(tokens[d + 6].toInt(nullptr, 16));
                                }
                                else bytes[d] = 0;
                            }
                        }
                        thisFrame.setPayload(bytes);
                        frames->append(thisFrame);
                    }
                }
            }
            /*
    Version 2.1
;   Message    Time    Type    ID     Rx/Tx
;   Number     Offset  |  Bus  [hex]  |  Reserved
;   |          [ms]    |  |    |      |  |  Data Length Code
;   |          |       |  |    |      |  |  |    Data [hex] ...
;   |          |       |  |    |      |  |  |    |
;---+--- ------+------ +- +- --+----- +- +- +--- +- -- -- -- -- -- -- --
  0            1       2  3   4       5  6  7    8 +
            */
            else if (fileVersion == 21)
            {
                if (tokens.length() > 7)
                {
                    thisFrame.setTimeStamp(CommFrame::TimeStamp(0, static_cast<uint64_t>(tokens[1].toDouble() * 1000.0)));
                    thisFrame.setFrameId(tokens[4].toUInt(nullptr, 16));
                    if (thisFrame.frameId() < 0x1FFFFFFF)
                    {
                        const QByteArray msgType = tokens[2].toUpper();
                        const bool isFD = trcIsFDType(msgType);
                        int numBytes = isFD ? trcFDLength(tokens[7].toInt()) : tokens[7].toInt();
                        if (msgType != "RR" && tokens.length() - 8 < numBytes) numBytes = qMax(0, (int)tokens.length() - 8);
                        QByteArray bytes(numBytes, 0);
                        //qDebug() << thisFrame.payload().length();
                        thisFrame.setReceived(true);
                        thisFrame.setBus(tokens[3].toInt());
                        if ((thisFrame.frameId() > 0x10000000) || (tokens[4].length() >= 8))
                        {
                            thisFrame.setExtendedFrameFormat(true);
                        }
                        else
                        {
                            thisFrame.setExtendedFrameFormat(false);
                        }
                        if (msgType == "RR" || msgType == "R") //PCAN writes remote frames as "RR"
                        {
                            thisFrame.setFrameType(CommFrame::RemoteRequestFrame);
                        }
                        else
                        {
                            if (isFD) trcApplyFDType(thisFrame, msgType);
                            else thisFrame.setFrameType(CommFrame::CANDataFrame);
                            for (int d = 0; d < numBytes; d++)
                            {
                                if (tokens[d + 8] != "")
                                {
                                    bytes[d] = static_cast<char>(tokens[d + 8].toInt(nullptr, 16));
                                }
                                else bytes[d] = 0;
                            }
                        }
                        thisFrame.setPayload(bytes);
                        frames->append(thisFrame);
                    }
                }
            }
        }
        //else foundErrors = true;
    }
    return !foundErrors;
}

//supporting two styles now and they have very different line layouts. Just checking for the header for now. That should still match only ASC files.
bool FrameFileIO::isCanalyzerASC(QString filename)
{
    QFile inFile(filename);
    bool isMatch = true;

    if (!inFile.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        return false;
    }
    try
    {
        QByteArray line;
        if (!inFile.atEnd())
        {
            line = inFile.readLine();
            if (!line.startsWith("date")) isMatch = false;
        }
        if (!inFile.atEnd() && isMatch)
        {
            line = inFile.readLine();
            if (!line.startsWith("base")) isMatch = false;
        }
    }
    catch (...)
    {
        isMatch = false;
    }
    return isMatch;
}

//There tends to be four lines of header first. The last of which starts with // so first burn off lines
//until a line starting with // is seen, then the rest are formatted like this:
//Version 8.0:
//47.971842 2 248 Rx d 8 FF FF FF FF FF FF FF FF
//version 8.1
//47244640.194244 CANFD 1 Rx 122 0 0 6 6 00 00 18 12 D2 00 0 0 200000 0 0 0 0 0
//Version 9.0
//0.001371 CANFD 1 Rx 171 A0066_Unknown 0 0 8 8 00 00 07 76 23 00 00 00 230199 119 220000 62e7 46500250 460a0250 20011736 20010205
//Version 16.0.0
//0.008600 1 358 Rx d 8 04 03 50 01 F0 40 54 2C Length = 233910 BitCount = 121 ID = 856
//Version 17.3.0
//0.001684 CANFD 1 Rx 65b 1 0 d 32 f1 01 00 00 50 00 00 00 00 00 00 00 00 00 00 40 00 88 f5 77 17 78 00 00 c0 03 00 00 00 00 00 00 213797 356 303000 11729 46500250 4b140250 20011736 2001040d

//Time bus  id  dir ?  len        databytes                                                                           (Ver 8.0)
//Time bus  id  dir ?  len        databytes (addl info)                                                               (ver 16.0)
//Time type bus dir ID ?          ?         length      length        (bytes) (many values of unknown type)           (ver 8.1)
//Time type bus dir ID SignalName ?         ?           length        length  bytes (then many values of unknown type)(ver 9.0)
//Time Type Bus Dir ID ?          ?         (length)    (Real Length) (bytes) (many values of unknown type)           (Ver 17.3)
//0    1    2   3   4  5          6         7           8             9       10
//This seems like a rather eclectic mix. It's almost arbitrary!
bool FrameFileIO::loadCanalyzerASC(QString filename, QVector<CommFrame>* frames)
{
    QFile inFile(filename);
    CommFrame thisFrame;
    int lineCounter = 0;
    bool foundErrors = false;
    bool inHeader = true;

    thisFrame.setFrameType(CommFrame::CANDataFrame);
    QList<QByteArray> tokens;

    if (!inFile.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        return false;
    }

    while (!inFile.atEnd()) {
        lineCounter++;
        if (lineCounter > 100)
        {
            qApp->processEvents();
            lineCounter = 0;
        }
        QByteArray line = inFile.readLine();
        if (inHeader)
        {
            //The header ends at the "// version" line, or after 4 lines. The version line used to be cut down
            //before it was checked, so the header only ended at line 5, and that line (often the first frame)
            //was skipped.
            const bool versionLine = line.startsWith("//");
            if (versionLine)
            {
                QList<QByteArray> versionTokens = line.right(line.length() - 11).split('.');
                if (versionTokens.length() > 2)
                {
                    int verMajor = versionTokens[0].toInt();
                    int verMinor = versionTokens[1].toInt();
                    int verRevision = versionTokens[2].toInt();
                    qDebug() << "Major: " << verMajor << " Minor:" << verMinor << " Rev:" << verRevision;
                }
            }
            if (versionLine) //the next line is the first one after the header
            {
                inHeader = false;
                continue;
            }
            if (lineCounter > 4) inHeader = false; //no version line: this line is already past the header
        }
        if (inHeader) continue;
        if (line.length() > 2 && !line.startsWith("//"))
        {            
            tokens = line.simplified().split(' ');

            if (tokens[0].contains("Begin")) continue; //probably begin triggerblock but we're ignoring that.

            //try to do some investigating to see if this line is a CAN frame or not. The file format has many other potential line types it seems...
            if (tokens.length() > 5)
            {
                if (tokens[3].toUpper().startsWith("RX") || tokens[3].toUpper().startsWith("TX"))
                {
                    //thisFrame is reused: start every frame as a plain CAN data frame (a remote frame used to
                    //make every later frame in the file remote)
                    thisFrame.setFrameType(CommFrame::CANDataFrame);
                    thisFrame.setTimeStamp(CommFrame::TimeStamp(0, static_cast<uint64_t>(tokens[0].toDouble() * 1000000.0)));
                    if (tokens[1].contains("CAN")) //the different format I haven't seen a whole lot of, seems to support CANFD in this format
                    {
                        if (tokens[4].endsWith('x'))
                        {
                            QByteArray copied_id = tokens[4];
                            copied_id.chop(1);
                            thisFrame.setFrameId(copied_id.toUInt(nullptr, 16));
                            thisFrame.setExtendedFrameFormat(true);
                        }
                        else
                        {
                            thisFrame.setFrameId(tokens[4].toUInt(nullptr, 16));
                            thisFrame.setExtendedFrameFormat(thisFrame.frameId() > 0x7FF);  //some .asc files have extended IDs without 'x'
                        }

                        //Time CANFD Channel Dir ID [SymbolicName] BRS ESI DLC DataLength Data... Duration Length Flags ...
                        //The symbolic name is optional, which shifts the fields after the ID by one.
                        const int nameOffset = (tokens[5].at(0) >= '0' && tokens[5].at(0) <= '9') ? 0 : 1;
                        if (tokens.length() < 9 + nameOffset)
                        {
                            qDebug() << "CANFD line too short. Original line: " << line;
                            foundErrors = true;
                            continue;
                        }
                        int payloadLen = tokens[8 + nameOffset].toInt(); //was always tokens[8], wrong with a name
                        qDebug() << "PayloadLen: " << payloadLen << " Tokens: " << tokens;
                        QByteArray bytes(payloadLen, 0);
                        if (payloadLen > 64)
                        {
                            qDebug() << "Payload length too long. Original line: " << line;
                            return false;
                        }
                        if (payloadLen < 0)
                        {
                            qDebug() << "Payload length negative! Original line: " << line;
                            return false;
                        }
                        thisFrame.setReceived(tokens[3].toUpper().contains("RX"));
                        thisFrame.setBus(qMax(0, tokens[2].toInt() - 1)); //ASC channels start at 1

                        if (tokens[5].at(0) >= '0' && tokens[5].at(0) <= '9')
                        {
                            for (int d = 9; d < (9 + payloadLen); d++)
                            {
                                if (tokens.count() > d)
                                {
                                    bytes[d - 9] = static_cast<char>(tokens[d].toInt(nullptr, 16));
                                }
                                else //expected byte wasn't there to read. Set it zero and set error flag
                                {
                                    bytes[d - 9] = 0;
                                    foundErrors = true;
                                    qDebug() << "D:" << d << " Count:" << tokens.count();
                                    qDebug() << "Expected byte missing! Original line: " << line;
                                }
                            }
                            thisFrame.setPayload(bytes);
                        }
                        else
                        {
                            for (int d = 10; d < (10 + payloadLen); d++)
                            {
                                if (tokens.count() > d)
                                {
                                    bytes[d - 10] = static_cast<char>(tokens[d].toInt(nullptr, 16));
                                }
                                else //expected byte wasn't there to read. Set it zero and set error flag
                                {
                                    bytes[d - 10] = 0;
                                    foundErrors = true;
                                    qDebug() << "D:" << d << " Count:" << tokens.count();
                                    qDebug() << "Expected byte missing! Original line: " << line;
                                }
                            }
                            thisFrame.setPayload(bytes);
                        }
                        //CANFD lines are also used for classic frames on a CAN FD channel. The Flags field after the
                        //data (hex) has EDL (0x1000) set for real CAN FD frames; without it, fall back to the length
                        //and the BRS field.
                        const int dataStart = 9 + nameOffset;
                        const bool brs = (tokens[5 + nameOffset].toInt() == 1);
                        const bool esi = (tokens[6 + nameOffset].toInt() == 1);
                        const int flagsIdx = dataStart + payloadLen + 2;
                        bool isFD = (payloadLen > 8) || brs;
                        if (flagsIdx < tokens.count())
                        {
                            bool ok;
                            uint flags = tokens[flagsIdx].toUInt(&ok, 16);
                            if (ok) isFD = (flags & 0x1000) || (payloadLen > 8);
                        }
                        if (isFD)
                        {
                            thisFrame.setFlexibleDataRateFormat(true);
                            thisFrame.setBitrateSwitch(brs);
                            thisFrame.setErrorStateIndicator(esi);
                        }
                    }
                    else
                    {
                        int payloadLen = tokens[5].toInt();
                        thisFrame.setTimeStamp(CommFrame::TimeStamp(0, static_cast<uint64_t>(tokens[0].toDouble() * 1000000.0)));
                        if (tokens[2].endsWith('x'))
                        {
                            QByteArray copied_id = tokens[2];
                            copied_id.chop(1);
                            thisFrame.setFrameId(copied_id.toUInt(nullptr, 16));
                            thisFrame.setExtendedFrameFormat(true);
                        }
                        else
                        {
                            thisFrame.setFrameId(tokens[2].toUInt(nullptr, 16));
                            thisFrame.setExtendedFrameFormat(thisFrame.frameId() > 0x7FF);  //some .asc files have extended IDs without 'x'
                        }
                        QByteArray bytes(payloadLen, 0);

                        //Some tools (e.g. CANalyzer 8.x, older log2asc) write CAN FD frames as ordinary "d" lines with
                        //their full length ("d 32 ..."). Only CAN FD carries more than 8 bytes, so load those as CAN FD
                        //(the line doesn't say whether BRS was used). They used to fail the whole file.
                        if (payloadLen > 64 || (payloadLen > 8 && tokens[4] == "r"))
                        {
                            qDebug() << "Payload length too long. Original line: " << line;
                            return false;
                        }
                        if (payloadLen < 0)
                        {
                            qDebug() << "Payload length negative! Original line: " << line;
                            return false;
                        }
                        thisFrame.setReceived(tokens[3].toUpper().contains("RX"));
                        thisFrame.setBus(qMax(0, tokens[1].toInt() - 1)); //ASC channels start at 1
                        const bool isRemote = (tokens[4] == "r");
                        if (isRemote) thisFrame.setFrameType(CommFrame::RemoteRequestFrame);
                        //a remote frame line has the DLC but no data bytes
                        for (int d = 6; d < (6 + (isRemote ? 0 : payloadLen)); d++)
                        {
                            if (tokens.count() > d)
                            {
                                bytes[d - 6] = static_cast<char>(tokens[d].toInt(nullptr, 16));
                            }
                            else //expected byte wasn't there to read. Set it zero and set error flag
                            {
                                bytes[d - 6] = 0;
                                foundErrors = true;
                                qDebug() << "D:" << d << " Count:" << tokens.count();
                                qDebug() << "Expected byte missing! Original line: " << line;
                            }
                        }
                        thisFrame.setPayload(bytes);
                        if (payloadLen > 8) thisFrame.setFlexibleDataRateFormat(true);
                    }
                    frames->append(thisFrame);
                }
            }
        }
        //else foundErrors = true;
    }
    return !foundErrors;
}

bool FrameFileIO::saveCanalyzerASC(QString filename, const QVector<CommFrame>* frames)
{
    QFile outFile(filename);
    int lineCounter = 0;
    int64_t offsetTime = frames->at(0).timeStamp().microSeconds();

    for (int c = 0; c < frames->count(); c++)
    {
        if (frames->at(c).timeStamp().microSeconds() < offsetTime) offsetTime = frames->at(c).timeStamp().microSeconds();
    }

    if (!outFile.open(QIODevice::WriteOnly | QIODevice::Text))
    {
        return false;
    }

    QDateTime now = QDateTime::currentDateTime();
    if (offsetTime > 10000000000) //chances are the input file had times as system time so load it
    {
        now.setMSecsSinceEpoch(offsetTime / 1000); //offsetTime was in microseconds
    }
    outFile.write("date " + now.toString("ddd MMM dd h:mm:ss.zzz a yyyy").toUtf8());

    outFile.write("\nbase hex  timestamps absolute\n");
    outFile.write("no internal event logging\n");
    outFile.write("// version 11.0.0\n");

    for (int c = 0; c < frames->count(); c++)
    {
        lineCounter++;
        if (lineCounter > 100)
        {
            qApp->processEvents();
            lineCounter = 0;
        }

        const CommFrame *frame = &frames->at(c);
        const unsigned char *data = reinterpret_cast<const unsigned char *>(frame->payload().constData());
        int dataLen = frame->payload().length();

        uint64_t timeStamp = (frame->timeStamp().microSeconds() - offsetTime) / 1000000ull;
        int tsLen = QString::number(timeStamp).length();
        int precision = 6;
        //vector seems to keep 10 bytes at the start of the line for the timestamp. It should never exceed this
        //and there should never be a precision over 6 digits after the decimal
        if (tsLen > 3) precision = 9 - tsLen;
        outFile.write(QString::number((frame->timeStamp().microSeconds() - offsetTime) / 1000000.0, 'f', precision).rightJustified(10, ' ').toUtf8());
        outFile.putChar(' ');

        if (frame->hasFlexibleDataRateFormat())
        {
            //Time CANFD Channel Dir ID BRS ESI DLC DataLength Data... Duration Length Flags CRC BitTimings(4)
            //Flags: EDL (0x1000, CAN FD frame), BRS (0x2000), ESI (0x4000). Unknown values are written as 0.
            static const int fdLengths[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 12, 16, 20, 24, 32, 48, 64};
            int dlc = 15;
            for (int i = 0; i < 16; i++)
            {
                if (dataLen <= fdLengths[i]) { dlc = i; break; }
            }
            uint flags = 0x1000 | (frame->hasBitrateSwitch() ? 0x2000 : 0) | (frame->hasErrorStateIndicator() ? 0x4000 : 0);
            outFile.write("CANFD ");
            outFile.write(QString::number(frame->getBus() + 1).toUtf8());
            outFile.write(frame->isReceived() ? " Rx " : " Tx ");
            outFile.write(QString::number(frame->frameId(), 16).toUpper().toUtf8());
            if (frame->hasExtendedFrameFormat()) outFile.write("x");
            outFile.write(frame->hasBitrateSwitch() ? " 1" : " 0");
            outFile.write(frame->hasErrorStateIndicator() ? " 1 " : " 0 ");
            outFile.write(QString::number(dlc, 16).toUtf8());
            outFile.putChar(' ');
            outFile.write(QString::number(dataLen).toUtf8());
            for (int temp = 0; temp < dataLen; temp++)
            {
                outFile.putChar(' ');
                outFile.write(QString::number(data[temp], 16).toUpper().rightJustified(2, '0').toUtf8());
            }
            outFile.write(" 0 0 ");
            outFile.write(QString::number(flags, 16).toUtf8());
            outFile.write(" 0 0 0 0 0");
            outFile.putChar('\n');
            continue;
        }

        outFile.write(QString::number(frame->getBus() + 1).toUtf8());
        outFile.write("  ");
        if (frames->at(c).hasExtendedFrameFormat())
        {
            outFile.write(QString::number(frame->frameId(), 16).toUpper().rightJustified(8, '0').toUtf8());
            outFile.write("x");
        }
        else
        {
            outFile.write(QString::number(frame->frameId(), 16).toUpper().rightJustified(3, '0').toUtf8());
            outFile.write("      ");
        }
        outFile.write("   ");

        if (frames->at(c).isReceived()) outFile.write("Rx ");
        else outFile.write("Tx ");

        if (frames->at(c).frameType() == CommFrame::RemoteRequestFrame) outFile.write("r ");
        else outFile.write("d ");

        outFile.write(QString::number(dataLen).toUtf8());
        outFile.write("  ");

        //a remote frame has a DLC but no data
        const int bytesToWrite = (frames->at(c).frameType() == CommFrame::RemoteRequestFrame) ? 0 : dataLen;
        for (int temp = 0; temp < bytesToWrite; temp++)
        {
            outFile.write(QString::number(data[temp], 16).toUpper().rightJustified(2, '0').toUtf8());
            outFile.write("  ");
        }

        outFile.write("\n");
    }
    return true;
}

bool FrameFileIO::savePCANFile(QString filename, const QVector<CommFrame>* frames)
{
    QFile outFile(filename);
    int lineCounter = 0;
    int64_t offsetTime = frames->at(0).timeStamp().microSeconds();

    for (int c = 0; c < frames->count(); c++)
    {
        if (frames->at(c).timeStamp().microSeconds() < offsetTime)
            offsetTime = frames->at(c).timeStamp().microSeconds();
    }

    if (!outFile.open(QIODevice::WriteOnly | QIODevice::Text))
        return false;

    QTextStream out(&outFile);

    // Compute OLE Automation date (days since Dec 30, 1899) for the $STARTTIME header.
    // Unix epoch (Jan 1 1970) corresponds to OLE date 25569.
    QDateTime startDateTime = QDateTime::currentDateTimeUtc();
    if (offsetTime > 10000000000LL) // absolute system-time timestamps (microseconds)
        startDateTime.setMSecsSinceEpoch(offsetTime / 1000);
    double oleDate = startDateTime.toMSecsSinceEpoch() / 86400000.0 + 25569.0;

    out << ";$FILEVERSION=2.1\n";
    out << QString(";$STARTTIME=%1\n").arg(oleDate, 0, 'f', 10);
    out << ";\n";
    out << ";   Message    Time    Type    ID     Rx/Tx\n";
    out << ";   Number     Offset  |  Bus  [hex]  |  Reserved\n";
    out << ";   |          [ms]    |  |    |      |  |  Data Length Code\n";
    out << ";   |          |       |  |    |      |  |  |    Data [hex] ...\n";
    out << ";   |          |       |  |    |      |  |  |    |\n";
    out << ";---+--- ------+------ +- +- --+----- +- +- +--- +- -- -- -- -- -- -- --\n";

    for (int c = 0; c < frames->count(); c++)
    {
        lineCounter++;
        if (lineCounter > 100)
        {
            qApp->processEvents();
            lineCounter = 0;
        }

        const CommFrame& frame = frames->at(c);
        double timeMs = (frame.timeStamp().microSeconds() - offsetTime) / 1000.0;

        // Message number, right-justified in 6 chars followed by ")"
        out << QString("%1)").arg(c + 1, 6);

        // Time offset in ms with 3 decimal places, right-justified in 12 chars
        out << QString("  %1").arg(timeMs, 12, 'f', 3);

        // Frame type
        if (frame.frameType() == CommFrame::RemoteRequestFrame)
            out << " R";
        else
            out << " DT";

        // Bus number (PCAN is 1-based)
        out << QString(" %1").arg(frame.getBus() + 1);

        // CAN ID: 8 hex digits for extended frames, 4 for standard
        if (frame.hasExtendedFrameFormat())
            out << QString(" %1").arg(frame.frameId(), 8, 16, QChar('0')).toUpper();
        else
            out << QString(" %1").arg(frame.frameId(), 4, 16, QChar('0')).toUpper();

        // Direction and reserved field
        out << (frame.isReceived() ? " Rx" : " Tx");
        out << " -";

        // Data length
        int dataLen = frame.payload().length();
        out << QString("  %1").arg(dataLen);

        // Data bytes
        if (frame.frameType() != CommFrame::RemoteRequestFrame)
        {
            const unsigned char *data = reinterpret_cast<const unsigned char *>(frame.payload().constData());
            for (int d = 0; d < dataLen; d++)
                out << QString(" %1").arg(data[d], 2, 16, QChar('0')).toUpper();
        }

        out << "\n";
    }
    return true;
}

bool FrameFileIO::isCanalyzerBLF(QString filename)
{
    BLF_FILE_HEADER header;

    QFile inFile(filename);
    bool isMatch = false;

    if (!inFile.open(QIODevice::ReadOnly))
    {
        return false;
    }
    inFile.read(reinterpret_cast<char *>(&header), sizeof(header));
    if (qFromLittleEndian(header.sig) == 0x47474F4C)
    {
        qDebug() << "Proper BLF file header token";
        isMatch = true;
    }
    else isMatch = false;

    return isMatch;
}

//this one is pretty complicated and handled by it's own class
bool FrameFileIO::loadCanalyzerBLF(QString filename, QVector<CommFrame> *frames)
{
    BLFHandler blf;
    return blf.loadBLF(filename, frames);
}

bool FrameFileIO::isNativeCSVFile(QString filename)
{
    QFile inFile(filename);
    int fileVersion = 1;
    bool isMatch = true;

    if (!inFile.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        return false;
    }
    try
    {
        QByteArray line = inFile.readLine().toUpper(); //read out the header first and discard it.
        if (line.length() < 23) isMatch = false;
        else if (line.at(23) == 'D') fileVersion = 2; //Dir is found starting at position 23 if this is a V2 file

        if (!line.contains("TIME STAMP")) isMatch = false;
        if (!line.contains("EXTENDED")) isMatch = false;
        if (!line.contains("D1")) isMatch = false;

        if (!inFile.atEnd()) {
            line = inFile.readLine().simplified();
            if (line.length() > 2 && !LogNotes::isNotesLine(line)) //notes and no frames: still a native CSV log
            {
                QList<QByteArray> tokens = line.split(',');
                if (tokens.length() >= 5)
                {
                    if (fileVersion == 1)
                    {
                        if (tokens[4].toUInt() > 8) isMatch = false;
                    }
                    else if (fileVersion == 2)
                    {
                        //CAN FD frames carry up to 64 bytes, FlexRay frames the cycle count and up to 254 bytes
                        if ( tokens[5].toUInt() > 1 + CommFrame::FLEXRAY_MAX_PAYLOAD) isMatch = false;
                    }
                }
                else isMatch = false;
            }
        }
    }
    catch (...)
    {
        isMatch = false;
    }
    return isMatch;
}

//The "native" file format for this program
//Time Stamp,ID,Extended,Dir,Bus,LEN,D1,D2,D3,D4,D5,D6,D7,D8
//39747828,000005EB,false,Rx,0,8,E8,45,85,4B,4A,28,36,69,
//CAN FD frames (version 2 only) use the same columns: LEN is the payload length (up to 64), followed by
//max(8, LEN) data columns and then a flags column with "FD", plus "+BRS" (bit rate switch) and/or "+ESI"
//(error state indicator). Classic CAN rows are unchanged and have nothing in that column. Readers that
//don't know about it still get the first 8 data bytes.
//39747828,000001A0,false,Rx,1,12,00,01,02,03,04,05,06,07,08,09,0A,0B,FD+BRS,
//FlexRay frames are written the same way with "FR" in the flags column, plus "+NULL" for null frames and "+CRCERR"
//for frames the capture device found a CRC error in. The ID is the slot ID and the first data byte is the cycle
//count (see CommFrame::isFlexRay()), so LEN goes up to 255.
//39747828,00000048,false,Rx,0,17,01,D6,...,FR,

//one row of the native CSV format (see above), including the line end
static QByteArray nativeCSVRow(const CommFrame &frame)
{
    //FlexRay rows carry the cycle count as data byte 0 then the payload, so the on-disk format is unchanged
    //and older files keep loading; the cycle is stored as a first-class field in memory (see loadNativeCSVFile).
    const QByteArray payloadBytes = frame.isFlexRay() ? frame.flexRayDecodePayload() : frame.payload();
    const unsigned char *data = reinterpret_cast<const unsigned char *>(payloadBytes.constData());
    int dataLen = payloadBytes.length();
    QByteArray row;
    row.append(QString::number(frame.timeStamp().microSeconds()).toUtf8());
    row.append(',');
    row.append(QString::number(frame.frameId(), 16).toUpper().rightJustified(8, '0').toUtf8());
    row.append(',');
    row.append(frame.hasExtendedFrameFormat() ? "true," : "false,");
    row.append(frame.isReceived() ? "Rx," : "Tx,");
    row.append(QString::number(frame.getBus()).toUtf8());
    row.append(',');
    row.append(QString::number(dataLen).toUtf8());
    row.append(',');
    const bool fd = frame.hasFlexibleDataRateFormat();
    const bool flexRay = frame.isFlexRay();
    const int columns = (fd || flexRay) ? qMax(8, dataLen) : 8; //classic rows always have exactly 8 data columns
    for (int temp = 0; temp < columns; temp++)
    {
        if (temp < dataLen)
            row.append(QString::number(data[temp], 16).toUpper().rightJustified(2, '0').toUtf8());
        else
            row.append("00");
        row.append(',');
    }
    if (fd)
    {
        row.append("FD");
        if (frame.hasBitrateSwitch()) row.append("+BRS");
        if (frame.hasErrorStateIndicator()) row.append("+ESI");
        row.append(',');
    }
    else if (flexRay)
    {
        row.append("FR");
        if (frame.isFlexRayNullFrame()) row.append("+NULL");
        if (frame.hasFlexRayCrcError()) row.append("+CRCERR");
        row.append(',');
    }
    row.append('\n');
    return row;
}

bool FrameFileIO::loadNativeCSVFile(QString filename, QVector<CommFrame>* frames)
{
    QFile inFile(filename);
    CommFrame thisFrame;
    int fileVersion = 1;
    uint64_t timeStamp = Utility::GetTimeMS();
    int lineCounter = 0;
    bool foundErrors = false;
    thisFrame.setFrameType(CommFrame::CANDataFrame);

    if (!inFile.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        return false;
    }

    QByteArray line = inFile.readLine().toUpper(); //read out the header first and discard it.
    if (line.size() > 23 && line.at(23) == 'D') fileVersion = 2; //Dir is found starting at position 23 if this is a V2 file

    while (!inFile.atEnd()) {
        lineCounter++;
        if (lineCounter > 100)
        {
            qApp->processEvents();
            lineCounter = 0;
        }

        line = inFile.readLine().simplified();
        if (LogNotes::isNotesLine(line)) continue; //the notes at the end of the log (see loadLogNotes)
        if (line.length() > 2)
        {
            QList<QByteArray> tokens = line.split(',');
            if (tokens.length() >= 5)
            {
                if (tokens[0].length() > 3)
                {
                    quint64 tstamp = tokens[0].toULongLong();
                    if (tstamp == 0) tstamp = (quint64)(tokens[0].toLongLong());
                    thisFrame.setTimeStamp(CommFrame::TimeStamp(0, tstamp));
                }
                else
                {
                    timeStamp += 5;
                    thisFrame.setTimeStamp(CommFrame::TimeStamp(0, timeStamp));
                }

                thisFrame.setFrameId(tokens[1].toUInt(nullptr, 16));
                if (tokens[2].toUpper().contains("TRUE")) thisFrame.setExtendedFrameFormat(true);
                    else thisFrame.setExtendedFrameFormat(false);

                //fix for faulty files that fail to set the extended flag when they should
                if (thisFrame.frameId() > 0x7FF) thisFrame.setExtendedFrameFormat(true);

                thisFrame.setFrameType(CommFrame::CANDataFrame);

                if (fileVersion == 1)
                {
                    thisFrame.setReceived(true);
                    thisFrame.setBus(tokens[3].toInt());
                    int lng = tokens[4].toInt();
                    if (lng > 8) lng = 8;
                    if (lng < 0) lng = 0;
                    if (lng + 5 > tokens.length()) lng = tokens.length() - 5;
                    QByteArray bytes(lng, 0);
                    for (int c = 0; c < lng; c++) bytes[c] = 0;
                    for (int d = 0; d < lng; d++)
                        bytes[d] = static_cast<char>(tokens[5 + d].toInt(nullptr, 16));
                    thisFrame.setPayload(bytes);
                }
                else if (fileVersion == 2)
                {
                    if (tokens[3].at(0) == 'R') thisFrame.setReceived(true);
                    else thisFrame.setReceived(false);
                    thisFrame.setBus(tokens[4].toInt());
                    int lng = tokens[5].toInt();
                    if (lng > 1 + CommFrame::FLEXRAY_MAX_PAYLOAD) lng = 1 + CommFrame::FLEXRAY_MAX_PAYLOAD;
                    if (lng < 0) lng = 0;
                    if (lng + 6 > tokens.length()) lng = tokens.length() - 6;
                    //flags column after the max(8, LEN) data columns: "FD", "FD+BRS", ... or "FR" for FlexRay
                    //(empty for classic CAN). More than 8 bytes is CAN FD unless the row says FlexRay.
                    int flagsIdx = 6 + qMax(8, lng);
                    QByteArray flags = (flagsIdx < tokens.length()) ? tokens[flagsIdx].trimmed().toUpper() : QByteArray();
                    const bool flexRay = (flags == "FR" || flags.startsWith("FR+"));
                    thisFrame.clearFlexRayInfo();
                    if (flexRay)
                    {
                        thisFrame.setFrameType(CommFrame::FLEXRAYDataFrame);
                        if (flags.contains("+NULL")) thisFrame.setFlexRayNullFrame(true);
                        if (flags.contains("+CRCERR")) thisFrame.setFlexRayCrcStatus(true, false);
                    }
                    else if (lng > 64) lng = 64; //CAN FD frames carry up to 64 bytes
                    QByteArray bytes(lng, 0);
                    for (int c = 0; c < lng; c++) bytes[c] = 0;
                    for (int d = 0; d < lng; d++)
                        bytes[d] = static_cast<char>(tokens[6 + d].toInt(nullptr, 16));
                    if (flexRay)
                    {
                        //data byte 0 is the cycle count, kept as a first-class field; the rest is the payload
                        if (!bytes.isEmpty())
                        {
                            thisFrame.setFlexRayCycle(static_cast<quint8>(bytes.at(0)));
                            thisFrame.setPayload(bytes.mid(1));
                        }
                        else thisFrame.setPayload(bytes);
                    }
                    else thisFrame.setPayload(bytes);
                    if (!flexRay && (flags.startsWith("FD") || lng > 8))
                    {
                        thisFrame.setFlexibleDataRateFormat(true);
                        thisFrame.setBitrateSwitch(flags.contains("BRS"));
                        thisFrame.setErrorStateIndicator(flags.contains("ESI"));
                    }
                }

                frames->append(thisFrame);
            }
            else foundErrors = true;
        }
    }
    return !foundErrors;
}

bool FrameFileIO::saveNativeCSVFile(QString filename, const QVector<CommFrame>* frames)
{
    QFile outFile(filename);
    int lineCounter = 0;

    if (!outFile.open(QIODevice::WriteOnly | QIODevice::Text))
    {
        return false;
    }

    outFile.write("Time Stamp,ID,Extended,Dir,Bus,LEN,D1,D2,D3,D4,D5,D6,D7,D8");
    outFile.write("\n");

    for (int c = 0; c < frames->count(); c++)
    {
        lineCounter++;
        if (lineCounter > 100)
        {
            qApp->processEvents();
            lineCounter = 0;
        }

        outFile.write(nativeCSVRow(frames->at(c)));

    }
    return true;
}

bool FrameFileIO::openContinuousNative()
{
    QFileDialog dialog(qApp->activeWindow());
    QSettings settings;

    QStringList filters;
    filters.append(QString(tr("GVRET Logs (*.csv *.CSV)")));

    dialog.setDirectory(settings.value("FileIO/LoadSaveDirectory", dialog.directory().path()).toString());
    dialog.setFileMode(QFileDialog::AnyFile);
    dialog.setNameFilters(filters);
    dialog.setViewMode(QFileDialog::Detail);
    dialog.setAcceptMode(QFileDialog::AcceptSave);

    if (dialog.exec() == QDialog::Accepted)
    {
        if (!openContinuousNative(dialog.selectedFiles()[0])) return false;
        settings.setValue("FileIO/LoadSaveDirectory", dialog.directory().path());
        return true;
    }
    return false;
}

bool FrameFileIO::openContinuousNative(const QString &path)
{
    continuousFile.setFileName(path);
    if (!continuousFile.open(QIODevice::WriteOnly | QIODevice::Text))
    {
        return false;
    }
    continuousFile.write("Time Stamp,ID,Extended,Dir,Bus,LEN,D1,D2,D3,D4,D5,D6,D7,D8");
    continuousFile.write("\n");
    return true;
}

bool FrameFileIO::closeContinuousNative()
{
    if (continuousFile.isOpen())
    {
        continuousFile.close();
        return true;
    }
    return false;
}

bool FrameFileIO::writeContinuousNative(const QVector<CommFrame>* frames, int beginningFrame)
{
    if (!continuousFile.isOpen()) return false;
    qDebug() << "Bgn: " << beginningFrame << "  Count: " << frames->count();
    for (int c = beginningFrame; c < frames->count(); c++)
    {
        continuousFile.write(nativeCSVRow(frames->at(c)));
    }
    return true;
}

bool FrameFileIO::flushContinuousNative()
{
    if (continuousFile.isOpen())
    {
        return continuousFile.flush();
    }
    return false;
}


bool FrameFileIO::isGenericCSVFile(QString filename)
{
    QFile inFile(filename);
    bool isMatch = true;

    if (!inFile.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        return false;
    }
    try
    {
        QByteArray line = inFile.readLine(); //read out the header first and discard it.

        if (!inFile.atEnd()) {
            line = inFile.readLine();
            if (line.length() > 2)
            {
                QList<QByteArray> tokens = line.split(',');

                int ID = tokens[0].toInt(nullptr, 16);
                if (ID < 1 || ID > 0x1FFFFFFF) isMatch = false;

                if (tokens.count() < 2)
                {
                    isMatch = false;
                }

                if (isMatch)
                {
                    QList<QByteArray> dataTok = tokens[1].split(' ');
                    int len = dataTok.length();
                    if (len > 8) isMatch = false;
                    if (len < 2) isMatch = false;
                }
            }
            else isMatch = false;
        }
    }
    catch (...)
    {
        isMatch = false;
    }
    return isMatch;
}

bool FrameFileIO::loadGenericCSVFile(QString filename, QVector<CommFrame>* frames)
{
    QFile inFile(filename);
    CommFrame thisFrame;
    uint64_t timeStamp = Utility::GetTimeMS();
    int lineCounter = 0;
    bool foundErrors = false;
    thisFrame.setFrameType(CommFrame::CANDataFrame);

    if (!inFile.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        return false;
    }

    inFile.readLine(); //read out the header first and discard it.

    while (!inFile.atEnd()) {
        lineCounter++;
        if (lineCounter > 100)
        {
            qApp->processEvents();
            lineCounter = 0;
        }

        QByteArray line = inFile.readLine();
        if (line.length() > 2)
        {
            QList<QByteArray> tokens = line.split(',');

            timeStamp += 5000;
            thisFrame.setTimeStamp(CommFrame::TimeStamp(0, timeStamp));
            thisFrame.setFrameId(tokens[0].toUInt(nullptr, 16));
            if (thisFrame.frameId() > 0x7FF) thisFrame.setExtendedFrameFormat(true);
            else thisFrame.setExtendedFrameFormat(false);
            thisFrame.setBus(0);
            thisFrame.setFrameType(CommFrame::CANDataFrame);
            if (tokens.length() > 1)
            {
                //simplified() drops the space saveGenericCSVFile writes after the last byte, and the line end,
                //which would otherwise each count as a byte
                QList<QByteArray> dataTok = tokens[1].simplified().split(' ');
                QByteArray bytes;
                for (const QByteArray &tok : dataTok)
                {
                    if (tok.isEmpty() || bytes.length() == 8) break; //an empty token: a frame with no data
                    bytes.append(static_cast<char>(tok.toInt(nullptr, 16)));
                }
                thisFrame.setPayload(bytes);
                frames->append(thisFrame);
            }
        }
        else foundErrors = true;
    }
    return !foundErrors;
}

//4f5,ff 34 23 45 24 e4
bool FrameFileIO::saveGenericCSVFile(QString filename, const QVector<CommFrame>* frames)
{
    QFile outFile(filename);
    int lineCounter = 0;

    const unsigned char *data;
    int dataLen;
    const CommFrame *frame;

    if (!outFile.open(QIODevice::WriteOnly | QIODevice::Text))
    {
        return false;
    }

    outFile.write("ID,Data Bytes");
    outFile.write("\n");

    for (int c = 0; c < frames->count(); c++)
    {
        lineCounter++;
        if (lineCounter > 100)
        {
            qApp->processEvents();
            lineCounter = 0;
        }

        frame = &frames->at(c);
        data = reinterpret_cast<const unsigned char *>(frame->payload().constData());
        dataLen = frame->payload().length();

        outFile.write(QString::number(frame->frameId(), 16).toUpper().rightJustified(8, '0').toUtf8());
        outFile.putChar(44);

        for (int temp = 0; temp < dataLen; temp++)
        {
            outFile.write(QString::number(data[temp], 16).toUpper().rightJustified(2, '0').toUtf8());
            outFile.putChar(' ');
        }

        outFile.write("\n");

    }
    return true;
}

bool FrameFileIO::isLogFile(QString filename)
{
    QFile inFile(filename);
    bool isMatch = true;

    if (!inFile.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        return false;
    }

    try
    {
        QByteArray line = inFile.readLine().toUpper();
        if (!line.contains("BUSMASTER")) isMatch = false;

        while (!inFile.atEnd() && line.startsWith("***")) {
            line = inFile.readLine().toUpper();
        }

        if (!inFile.atEnd())
        {
            line = inFile.readLine().toUpper();
            if (line.length() > 1)
            {
                QList<QByteArray> tokens = line.split(' ');
                if (tokens.length() >= 6)
                {
                    QList<QByteArray> timeToks = tokens[0].split(':');
                    if (timeToks.count() != 4) isMatch = false;

                    int ID = tokens[3].right(tokens[3].length() - 2).toInt(nullptr, 16);
                    if (ID < 1 || ID > 0x1FFFFFFF) isMatch = false;
                    if (tokens[4] != "S" && tokens[4] != "X" && tokens[4] != "SR" && tokens[4] != "XR") isMatch = false;
                    int len = tokens[5].toInt();
                    if (len > 8) isMatch = false;
                }
                else isMatch = false;
            }
        }
    }
    catch (...)
    {
        isMatch = false;
    }
    return isMatch;
}

//busmaster log file
/*
tokens:
0 = timestamp
1 = Transmission direction
2 = Channel
3 = ID
4 = Type (s = standard, x = extended, sr = standard remote, xr = extended remote)
5 = Data byte length
6-x = The data bytes

Sample chunk of a busmaster log:
***BUSMASTER Ver 2.4.0***
***PROTOCOL CAN***
***NOTE: PLEASE DO NOT EDIT THIS DOCUMENT***
***[START LOGGING SESSION]***
***START DATE AND TIME 8:8:2014 11:49:7:965***
***HEX***
***SYSTEM MODE***
***START CHANNEL BAUD RATE***
***CHANNEL 1 - Kvaser - Kvaser Leaf Light HS #0 (Channel 0), Serial Number- 0, Firmware- 0x00000037 0x00020000 - 500000 bps***
***END CHANNEL BAUD RATE***
***START DATABASE FILES (DBF/DBC)***
***END OF DATABASE FILES (DBF/DBC)***
***<Time><Tx/Rx><Channel><CAN ID><Type><DLC><DataBytes>***
11:49:12:9420 Rx 1 0x023 s 1 40
11:49:12:9440 Rx 1 0x460 s 8 03 E0 00 00 C0 00 00 00
11:49:12:9530 Rx 1 0x023 s 1 40
11:49:12:9680 Rx 1 0x408 s 8 0F 02 00 30 00 00 7F 00
11:49:12:9680 Rx 1 0x40B s 8 00 00 00 00 00 10 60 00
11:49:12:9690 Rx 1 0x045 s 8 40 00 00 00 00 00 00 00
*/
bool FrameFileIO::loadLogFile(QString filename, QVector<CommFrame>* frames)
{
    QFile inFile(filename);
    int lineCounter = 0;
    bool foundErrors = false;

    if (!inFile.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        return false;
    }

    inFile.readLine(); //read out the header first and discard it.

    while (!inFile.atEnd()) {
        lineCounter++;
        if (lineCounter > 100)
        {
            qApp->processEvents();
            lineCounter = 0;
        }

        QByteArray line = inFile.readLine().toUpper();
        if (line.startsWith("***")) continue;
        if (line.length() > 1)
        {
            QList<QByteArray> tokens = line.split(' ');
            if (tokens.length() >= 6)
            {
                CommFrame thisFrame;

                QList<QByteArray> timeToks = tokens[0].split(':');
                uint64_t timeStamp = (timeToks[0].toUInt() * (1000ul * 1000ul * 60ul * 60ul)) + (timeToks[1].toUInt() * (1000ul * 1000ul * 60ul))
                      + (timeToks[2].toUInt() * (1000ul * 1000ul)) + (timeToks[3].toUInt() * 100ul);
                thisFrame.setTimeStamp(CommFrame::TimeStamp(0, timeStamp));
                if (tokens[1].at(0) == 'R') thisFrame.setReceived(true);
                    else thisFrame.setReceived(false);
                thisFrame.setFrameId(tokens[3].right(tokens[3].length() - 2).toUInt(nullptr, 16));
                if (tokens[4] == "S") {
                    thisFrame.setExtendedFrameFormat(false);
                    thisFrame.setFrameType(CommFrame::CANDataFrame);
                } else if (tokens[4] == "X") {
                    thisFrame.setExtendedFrameFormat(true);
                    thisFrame.setFrameType(CommFrame::CANDataFrame);
                } else if (tokens[4] == "SR") {
                    thisFrame.setExtendedFrameFormat(false);
                    thisFrame.setFrameType(CommFrame::RemoteRequestFrame);
                } else { // XR
                    thisFrame.setExtendedFrameFormat(true);
                    thisFrame.setFrameType(CommFrame::RemoteRequestFrame);
                }
                thisFrame.setBus(tokens[2].toInt());

                int lng = tokens[5].toInt();
                if (lng > 8) lng = 8;
                if (lng < 0) lng = 0;
                QByteArray bytes(lng, 0);
                if (thisFrame.frameType() != CommFrame::RemoteRequestFrame) {
                    for (int d = 0; d < lng; d++)
                        bytes[d] = static_cast<char>(tokens[d + 6].toInt(nullptr, 16));
                }
                thisFrame.setPayload(bytes);
                frames->append(thisFrame);
            }
            else foundErrors = true;
        }
    }
    return !foundErrors;
}

bool FrameFileIO::saveLogFile(QString filename, const QVector<CommFrame>* frames)
{
    QFile outFile(filename);
    int lineCounter = 0;

    QDateTime timestamp = QDateTime::currentDateTime();

    if (!outFile.open(QIODevice::WriteOnly | QIODevice::Text))
    {
        return false;
    }

    outFile.write("***BUSMASTER Ver 3.2.0***\n");
    outFile.write("***PROTOCOL CAN***\n");
    outFile.write("***NOTE: PLEASE DO NOT EDIT THIS DOCUMENT***\n");
    outFile.write("***[START LOGGING SESSION]***\n");
    outFile.write("***START DATE AND TIME ");
    outFile.write(timestamp.toString("d:M:yyyy h:m:s:z").toUtf8());
    outFile.write("***\n");
    outFile.write("***HEX***\n");
    outFile.write("***SYSTEM MODE***\n");
    outFile.write("***START CHANNEL BAUD RATE***\n");
    outFile.write("***CHANNEL 1 - Kvaser - Kvaser Leaf Light HS #0 (Channel 0), Serial Number- 0, Firmware- 0x00000037 0x00020000 - 500000 bps***\n");
    outFile.write("***END CHANNEL BAUD RATE***\n");
    outFile.write("***START DATABASE FILES***\n");
    outFile.write("***END OF DATABASE FILES***\n");
    outFile.write("***<Time><Tx/Rx><Channel><CAN ID><Type><DLC><DataBytes>***\n");

    for (int c = 0; c < frames->count(); c++)
    {
        lineCounter++;
        if (lineCounter > 100)
        {
            qApp->processEvents();
            lineCounter = 0;
        }
        const CommFrame *frame = &frames->at(c);
        const unsigned char *data = reinterpret_cast<const unsigned char *>(frame->payload().constData());
        int dataLen = frame->payload().length();

        QDateTime tempStamp = QDateTime::fromMSecsSinceEpoch(frame->timeStamp().microSeconds() / 1000);
        outFile.write(tempStamp.toString("hh:mm:ss:zzz").toUtf8());
        if (frame->isReceived()) outFile.write(" Rx ");
        else outFile.write(" Tx ");
        // busmaster channel start at 1
        outFile.write(QString::number(frame->getBus() + 1).toUtf8() + " ");
        outFile.write("0x");
        if (frame->hasExtendedFrameFormat() && frame->frameId() > 0x7FF) {
            outFile.write(QString::number(frame->frameId(), 16).toUpper().rightJustified(8, '0').toUtf8());
        } else {
            outFile.write(QString::number(frame->frameId(), 16).toUpper().rightJustified(3, '0').toUtf8());
        }
        if (frame->hasExtendedFrameFormat()) outFile.write(" x");
            else outFile.write(" s");
        if (frame->frameType() == CommFrame::RemoteRequestFrame) outFile.write("r ");
            else outFile.write(" ");
        outFile.write(QString::number(dataLen).toUtf8() + " ");

        if (frame->frameType() != CommFrame::RemoteRequestFrame) {
            for (int temp = 0; temp < dataLen; temp++)
            {
                outFile.write(QString::number(data[temp], 16).toUpper().rightJustified(2, '0').toUtf8());
                outFile.putChar(' ');
            }
        }

        outFile.write("\n");

    }
    return true;
}

bool FrameFileIO::isIXXATFile(QString filename)
{
    QFile inFile(filename);
    bool isMatch = true;

    if (!inFile.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        return false;
    }

    try
    {
        QByteArray line = inFile.readLine().toUpper();
        if (!line.contains("IXXAT")) isMatch = false;

        for (int i = 0; i < 6; i++)
        {
            if (!inFile.atEnd()) line = inFile.readLine().toUpper();
            else isMatch = false;
        }

        if (!line.contains("FORMAT")) isMatch = false;
    }
    catch (...)
    {
        isMatch = false;
    }
    return isMatch;
}

//"00:01:03.03","223","Std","","00 00 00 00 49 00 00 01 "
bool FrameFileIO::loadIXXATFile(QString filename, QVector<CommFrame>* frames)
{
    QFile inFile(filename);
    CommFrame thisFrame;
    uint64_t timeStamp = Utility::GetTimeMS();
    int lineCounter = 0;
    bool foundErrors = false;
    thisFrame.setFrameType(CommFrame::CANDataFrame);

    if (!inFile.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        return false;
    }

    for (int i = 0; i < 7; i++) inFile.readLine(); //read out the header first and discard it.

    while (!inFile.atEnd()) {
        lineCounter++;
        if (lineCounter > 100)
        {
            qApp->processEvents();
            lineCounter = 0;
        }

        QByteArray line = inFile.readLine().toUpper();
        if (line.length() > 1)
        {
            QList<QByteArray> tokens = line.split(',');
            if (line.length() >= 5)
            {
                QString timePortion = Utility::unQuote(tokens[0]);
                QStringList timeToks = timePortion.split(':');
                if (timeToks.length() >= 3)
                {
                    timeStamp = (timeToks[0].toUInt() * (1000ul * 1000ul * 60ul * 60ul)) + (timeToks[1].toUInt() * (1000ul * 1000ul * 60ul))
                      + static_cast<uint64_t>(timeToks[2].toDouble() * (1000.0 * 1000.0));
                }
                else
                {
                    timeStamp = 0;
                    foundErrors = true;
                    return false;
                }
                thisFrame.setTimeStamp(CommFrame::TimeStamp(0, timeStamp));
                thisFrame.setFrameId(Utility::unQuote(tokens[1]).toUInt(nullptr, 16));
                QString tempStr = Utility::unQuote(tokens[2]).toUpper();
                if (tempStr.length() > 0)
                {
                    if (tempStr.at(0) == 'S') thisFrame.setExtendedFrameFormat(false);
                        else thisFrame.setExtendedFrameFormat(true);
                }
                else
                {
                    thisFrame.setExtendedFrameFormat(false);
                    foundErrors = true;
                    return false;
                }

                thisFrame.setReceived(true);
                thisFrame.setBus(0);
                thisFrame.setFrameType(CommFrame::CANDataFrame);

                QStringList dataToks = Utility::unQuote(tokens[4]).simplified().split(' ', Qt::SkipEmptyParts);
                int numBytes = dataToks.length();
                QByteArray bytes(numBytes, 0);
                if (numBytes > 8) return false;
                for (int d = 0; d < numBytes; d++) bytes[d] = static_cast<char>(dataToks[d].toInt(nullptr, 16));
                thisFrame.setPayload(bytes);
                frames->append(thisFrame);
            }
            else return false;
        }
    }
    return !foundErrors;
}

bool FrameFileIO::saveIXXATFile(QString filename, const QVector<CommFrame>* frames)
{
    QFile outFile(filename);
    int lineCounter = 0;

    QDateTime timestamp = QDateTime::currentDateTime();

    if (!outFile.open(QIODevice::WriteOnly | QIODevice::Text))
    {
        return false;
    }

    outFile.write("ASCII Trace IXXAT SavvyCAN V" + QString::number(VERSION).toUtf8() + "\n");
    outFile.write("Date: " + timestamp.toString("d:M:yyyy").toUtf8() + "\n");
    outFile.write("Start time: " + timestamp.toString("h:m:s").toUtf8() + "\n");
    timestamp = timestamp.addMSecs((frames->last().timeStamp().microSeconds() - frames->first().timeStamp().microSeconds()) / 1000);
    outFile.write("Stop time: " + timestamp.toString("h:m:s").toUtf8() + "\n");
    outFile.write("Overruns: 0\n");
    outFile.write("Baudrate: 500 kbit/s\n"); //could be a lie... this code has no way to know the baud rate (at the moment)
    outFile.write("\"Time\",\"Identifier (hex)\",\"Format\",\"Flags\",\"Data (hex)\"\n");

    for (int c = 0; c < frames->count(); c++)
    {
        lineCounter++;
        if (lineCounter > 100)
        {
            qApp->processEvents();
            lineCounter = 0;
        }

        const CommFrame *frame = &frames->at(c);
        const unsigned char *data = reinterpret_cast<const unsigned char *>(frame->payload().constData());
        int dataLen = frame->payload().length();

        QDateTime tempStamp = QDateTime::fromMSecsSinceEpoch(frame->timeStamp().microSeconds() / 1000);
        outFile.write("\"" + tempStamp.toString("h:m:s.").toUtf8() + tempStamp.toString("z").rightJustified(3, '0').toUtf8() + "\"");

        outFile.write(",\"" + QString::number(frame->frameId(), 16).toUpper().rightJustified(8, '0').toUtf8() + "\"");
        if (frame->hasExtendedFrameFormat()) outFile.write(",\"Ext\"");
            else outFile.write(",\"Std\"");
        outFile.write(",\"\",\"");

        for (int temp = 0; temp < dataLen; temp++)
        {
            outFile.write(QString::number(data[temp], 16).toUpper().rightJustified(2, '0').toUtf8());
            outFile.putChar(' ');
        }

        outFile.write("\"\n");

    }
    return true;
}

bool FrameFileIO::isCANDOFile(QString filename)
{
    QFile inFile(filename);
    int lineCounter = 0;
    bool isMatch = true;

    if (!inFile.open(QIODevice::ReadOnly))
    {
        return false;
    }

    //this file format is in static 12 byte blocks.
    //Bytes 0 - 1 are a time stamp
    //Bytes 2 - 3 are the data length (top 4 bits) then ID (bottom 11 bits)
    //Bytes 4 - 11 are the data bytes (padded with FF for bytes not used)
    try
    {
        while (!inFile.atEnd() && lineCounter < 200)
        {
            lineCounter++;

            QByteArray data = inFile.read(12);
            if (data.length() < 12)
            {
                isMatch = false;
                break;
            }
            const unsigned char *uData = reinterpret_cast<const unsigned char *>(data.constData());

            if (uData[2] == 0xFF && uData[3] == 0xFF) continue; //the initial record, see loadCANDOFile

            int ID = ((uData[3] & 0x0F) * 256 + uData[2]);
            int len = uData[3] >> 4;

            if (len <= 8 && ID <= 0x7FF)
            {
                if (len < 8)
                {
                    if (uData[4 + len] != 0xFF) isMatch = false;
                }
            }
            else isMatch = false;
        }
    }
    catch (...)
    {
        isMatch = false;
    }
    return isMatch;
}

bool FrameFileIO::loadCANDOFile(QString filename, QVector<CommFrame>* frames)
{
    QFile inFile(filename);
    CommFrame thisFrame;
    int lineCounter = 0;
    int timeOffset = 0;
    int64_t lastTimeStamp = 0;
    bool foundErrors = false;
    thisFrame.setFrameType(CommFrame::CANDataFrame);

    if (!inFile.open(QIODevice::ReadOnly))
    {
        return false;
    }

    //this file format is in static 12 byte blocks.
    //Bytes 0 - 1 are a time stamp
    //Bytes 2 - 3 are the data length (top 4 bits) then ID (bottom 11 bits)
    //Bytes 4 - 11 are the data bytes (padded with FF for bytes not used)

    while (!inFile.atEnd())
    {
        lineCounter++;
        if (lineCounter > 100)
        {
            qApp->processEvents();
            lineCounter = 0;
        }

        QByteArray data = inFile.read(12);
        if (data.length() < 12)
        {
            foundErrors = true;
            break;
        }
        const unsigned char *uData = reinterpret_cast<const unsigned char *>(data.constData());

        //The initial record that sets the global time (see saveCANDOFile) has FF for the ID and length: not a frame
        if (uData[2] == 0xFF && uData[3] == 0xFF) continue;

        thisFrame.setBus(0);
        thisFrame.setReceived(true);
        thisFrame.setExtendedFrameFormat(false); //format is incapable of extended frames
        thisFrame.setFrameType(CommFrame::CANDataFrame);
        qint64 tempStamp;
        tempStamp = 1000000ul * (uData[0] >> 2);
        tempStamp += (((uData[0] & 3) << 8) + uData[1]) * 1000;
        tempStamp += timeOffset;
        if (tempStamp < lastTimeStamp) //the time stamp counts up to a minute then starts again
        {
            timeOffset += 60000000ul;
            tempStamp += 60000000ul;
        }
        lastTimeStamp = tempStamp;
        thisFrame.setTimeStamp(CommFrame::TimeStamp(0, tempStamp));
        thisFrame.setFrameId(((uData[3] & 0x0F) * 256 + uData[2]) & 0x7FF);
        int numBytes = uData[3] >> 4;
        QByteArray bytes(numBytes, 0);

        if (numBytes <= 8 && thisFrame.frameId() <= 0x7FF)
        {
            for (int d = 0; d < numBytes; d++) bytes[d] = data[4 + d];
            thisFrame.setPayload(bytes);
            frames->append(thisFrame);
        }
        else foundErrors = true;
    }
    return !foundErrors;
}

//Bytes 0 - 1 of a CAN-DO record: seconds within the minute (top 6 bits) then milliseconds (bottom 10 bits)
static void setCANDOTime(QByteArray &data, qint64 ms)
{
    data[0] = static_cast<char>((((ms / 1000) % 60) << 2) + ((ms % 1000) >> 8));
    data[1] = static_cast<char>((ms % 1000) & 0xFF);
}

bool FrameFileIO::saveCANDOFile(QString filename, const QVector<CommFrame>* frames)
{
    QFile outFile(filename);
    int lineCounter = 0;
    QByteArray data(12, 0); //every record is 12 bytes, see loadCANDOFile

    if (!outFile.open(QIODevice::WriteOnly))
    {
        return false;
    }

    //The initial record in official files sets the global time; here it's the first frame's time.
    //Its ID and length bytes are all FF, which is how loadCANDOFile tells it from a frame.
    setCANDOTime(data, frames->isEmpty() ? 0 : frames->at(0).timeStamp().microSeconds() / 1000);
    data[2] = static_cast<char>(0xFF);
    data[3] = static_cast<char>(0xFF);
    outFile.write(data);

    for (int c = 0; c < frames->count(); c++)
    {
        lineCounter++;
        if (lineCounter > 100)
        {
            qApp->processEvents();
            lineCounter = 0;
        }
        const CommFrame *frame = &frames->at(c);
        const QByteArray payload = frame->payload(); //payload() returns a copy: keep it while its bytes are read

        //the format only has 11 bit IDs and up to 8 data bytes
        if (frame->hasExtendedFrameFormat() || payload.length() > 8) continue;

        int id = frame->frameId() & 0x7FF;
        setCANDOTime(data, frame->timeStamp().microSeconds() / 1000);
        data[2] = static_cast<char>(id & 0xFF);
        data[3] = static_cast<char>((id >> 8) + (payload.length() << 4));
        for (int j = 0; j < 8; j++) data[4 + j] = static_cast<char>(j < payload.length() ? payload[j] : 0xFF);
        outFile.write(data);
    }
    return true;
}

bool FrameFileIO::isMicrochipFile(QString filename)
{
    QFile inFile(filename);
    bool inComment = false;
    int lineCounter = 0;
    bool isMatch = true;

    if (!inFile.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        return false;
    }
    try
    {
        while (!inFile.atEnd() && lineCounter < 100) {
            lineCounter++;

            QByteArray line = inFile.readLine();
            if (line.length() > 2)
            {
                if (line.startsWith("//"))
                {
                    inComment = !inComment;
                }
                else
                {
                    if (!inComment)
                    {
                        QList<QByteArray> tokens = line.split(';');
                        if (tokens.length() >= 4)
                        {
                            int ID = Utility::ParseStringToNum(tokens[2]);
                            if (ID < 1 || ID > 0x1FFFFFFF) isMatch = false;
                            int len = tokens[3].toInt();
                            if ( len > 8 || len < 0 ) isMatch = false;
                            if ( (len + 4)  < tokens.length() ) isMatch = false;
                        }
                        else isMatch = false;
                    }
                }
            }
        }
    }
    catch (...)
    {
        isMatch = false;
    }
    return isMatch;
}

//log file from microchip tool
/*
tokens:
0 = timestamp
1 = Transmission direction
2 = ID
3 = Data byte length
4-x = The data bytes
*/
bool FrameFileIO::loadMicrochipFile(QString filename, QVector<CommFrame>* frames)
{
    QFile inFile(filename);
    CommFrame thisFrame;
    bool inComment = false;
    int lineCounter = 0;
    bool foundErrors = false;
    thisFrame.setFrameType(CommFrame::CANDataFrame);

    if (!inFile.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        return false;
    }

    //line = inFile.readLine(); //read out the header first and discard it.

    while (!inFile.atEnd()) {
        lineCounter++;
        if (lineCounter > 100)
        {
            qApp->processEvents();
            lineCounter = 0;
        }

        QByteArray line = inFile.readLine();
        if (line.length() > 2)
        {
            if (line.startsWith("//"))
            {
                inComment = !inComment;
            }
            else
            {
                if (!inComment)
                {
                    QList<QByteArray> tokens = line.trimmed().split(';');
                    if (!tokens.isEmpty() && tokens.last().isEmpty()) tokens.removeLast(); //the ; after the last byte
                    if (tokens.length() >= 4)
                    {
                        long long timeStamp = tokens[0].toInt() * 1000;
                        thisFrame.setTimeStamp(CommFrame::TimeStamp(0, timeStamp));
                        if (tokens[1].at(0) == 'R') thisFrame.setReceived(true);
                            else thisFrame.setReceived(false);
                        thisFrame.setFrameType(CommFrame::CANDataFrame);
                        thisFrame.setFrameId(static_cast<quint32>( Utility::ParseStringToNum(tokens[2])) );
                        if (thisFrame.frameId() <= 0x7FF) thisFrame.setExtendedFrameFormat(false);
                            else thisFrame.setExtendedFrameFormat(true);
                        thisFrame.setBus(0);
                        //no more than 8 bytes, and no more than the line gives
                        int numBytes = qBound(0, tokens[3].toInt(), qMin(8, int(tokens.length()) - 4));
                        QByteArray bytes(numBytes, 0);
                        for (int d = 0; d < numBytes; d++) bytes[d] = static_cast<char>( Utility::ParseStringToNum(tokens[4 + d]) );
                        thisFrame.setPayload(bytes);
                        frames->append(thisFrame);
                    }
                    else foundErrors = true;
                }
            }
        }
    }
    return !foundErrors;
}

/*
1247;RX;0xC2;8;0x5C;0x87;0x00;0x00;0x01;0x00;0x00;0x1C
1218;RX;0x236;1;0x00;0x00;0x00;0x00;0x00;0x00;0x00;0xF0

tokens:
0 = timestamp in ms
1 = direction (RX, TX)
2 = ID (in hex with 0x prefix)
3 = data length
4-x = data bytes in hex with 0x prefix
*/
bool FrameFileIO::saveMicrochipFile(QString filename, const QVector<CommFrame>* frames)
{
    QFile outFile(filename);
    QDateTime timestamp, tempStamp;
    int lineCounter = 0;

    const unsigned char *data;
    int dataLen;
    const CommFrame *frame;

    timestamp = QDateTime::currentDateTime();

    if (!outFile.open(QIODevice::WriteOnly | QIODevice::Text))
    {
        return false;
    }

    outFile.write("//---------------------------------\n");
    outFile.write("Microchip Technology Inc.\n");
    outFile.write("CAN BUS Analyzer\n");
    outFile.write("SavvyCAN Exporter\n");
    outFile.write("Logging Started: ");
    outFile.write(timestamp.toString("d/M/yyyy h:m:s").toUtf8());
    outFile.write("\n");
    outFile.write("//---------------------------------\n");

    for (int c = 0; c < frames->count(); c++)
    {
        lineCounter++;
        if (lineCounter > 100)
        {
            qApp->processEvents();
            lineCounter = 0;
        }

        frame = &frames->at(c);
        data = reinterpret_cast<const unsigned char *>(frame->payload().constData());
        dataLen = frame->payload().length();

        outFile.write(QString::number((frame->timeStamp().microSeconds() / 1000)).toUtf8());
        if (frame->isReceived()) outFile.write(";RX;");
        else outFile.write(";TX;");
        outFile.write("0x" + QString::number(frame->frameId(), 16).toUpper().rightJustified(8, '0').toUtf8() + ";");
        outFile.write(QString::number(dataLen).toUtf8() + ";");

        for (int temp = 0; temp < dataLen; temp++)
        {
            outFile.write("0x" + QString::number(data[temp], 16).toUpper().rightJustified(2, '0').toUtf8());
            outFile.putChar(';');
        }

        outFile.write("\n");

    }
    return true;
}

bool FrameFileIO::isTraceFile(QString filename)
{
    QFile inFile(filename);
    int lineCounter = 0;
    bool isMatch = true;

    if (!inFile.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        return false;
    }

    try
    {
        while (!inFile.atEnd() && lineCounter < 100) {
            lineCounter++;

            QByteArray line = inFile.readLine();
            line = line.trimmed();
            if (line.length() > 2)
            {
                if (line.startsWith(";"))
                {
                    // a comment. Ignore it.
                }
                else
                {
                    QList<QByteArray> tokens = line.split('\t');
                    if (tokens.length() > 3)
                    {
                        QList<QByteArray> timestampToks = tokens[1].split(':');
                        if (timestampToks.count() != 4) isMatch = false;

                        long ID = tokens[2].toLong(nullptr, 16);
                        if (ID < 1 || ID > 0x1FFFFFFF) isMatch = false;
                        int len = tokens[3].toInt();
                        if (len > 8 || len < 0) isMatch = false;
                        //a frame with no data has no data column once the line is trimmed
                        QList<QByteArray> dataToks;
                        if (tokens.length() > 4) dataToks = tokens[4].split(' ');
                        if (len > dataToks.length()) isMatch = false;
                    }
                    else isMatch = false;
                }
            }
        }
    }
    catch (...)
    {
        isMatch = false;
    }
    return isMatch;
}

/*
;  CAN Logger trace file
;  Device Serial Number :
;  Start Time : Tue, Nov 17, 2015 :: 11:19:59
;
;  Column description :
;  ~~~~~~~~~~~~~~~~~~~~~
;
;   + Message Number
;   |
;   |     	     + Time Stamp (ms)
;   |     	     |
;   |     	     |      	    + Message ID (hex)
;   |     	     |      	    |
;   |     	     |      	    |   	+ Data Length Code
;   |     	     |      	    |   	|
;   |     	     |      	    |   	|	 + Data Bytes (hex)
;   |     	     |      	    |   	|	 |
;---+-----	-----+------	----+---	+	-+ -- -- -- -- -- -- --
         0	00:00:00:0008	00000268	8	55 00 84 03 A8 0D 38 00
         1	00:00:00:0021	0000000E	8	1F D3 3F FF 08 FF E0 CB

It appears that all lines that start in a semicolon are comments
The rest of the lines need the whitespace stripped from beginning and end
and then it appears to be tab delimited. The first field is a sequence number
and irrelevant. The second field is a funky timestamp, then message id, etc as
shown in the file comments. The bytes seem to be space delimited and in hex
*/

bool FrameFileIO::loadTraceFile(QString filename, QVector<CommFrame>* frames)
{
    QFile inFile(filename);
    CommFrame thisFrame;
    int lineCounter = 0;
    bool foundErrors = false;
    thisFrame.setFrameType(CommFrame::CANDataFrame);

    if (!inFile.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        return false;
    }

    while (!inFile.atEnd()) {
        lineCounter++;
        if (lineCounter > 100)
        {
            qApp->processEvents();
            lineCounter = 0;
        }

        QByteArray line = inFile.readLine();
        line = line.trimmed();
        if (line.length() > 2)
        {
            if (line.startsWith(";"))
            {
                // a comment. Ignore it.
            }
            else
            {
                QList<QByteArray> tokens = line.split('\t');
                if (tokens.length() > 3)
                {
                    QList<QByteArray> timestampToks = tokens[1].split(':');

                    long long timeStamp;
                    timeStamp = timestampToks[0].toInt() * 1000000l * 60 * 60;
                    timeStamp += timestampToks[1].toInt() * 1000000l * 60;
                    timeStamp += timestampToks[2].toInt() * 1000000l;
                    timeStamp += timestampToks[3].toInt() * 100;

                    thisFrame.setTimeStamp(CommFrame::TimeStamp(0, static_cast<uint32_t>(timeStamp)));

                    thisFrame.setFrameId(static_cast<uint32_t>(tokens[2].toLong(nullptr, 16)));
                    if (thisFrame.frameId() <= 0x7FF) thisFrame.setExtendedFrameFormat(false);
                        else thisFrame.setExtendedFrameFormat(true);
                    thisFrame.setBus(0);
                    thisFrame.setFrameType(CommFrame::CANDataFrame);
                    int numBytes = tokens[3].toInt();
                    if (numBytes > 8) numBytes = 8;
                    //a frame with no data has no data column once the line is trimmed
                    QList<QByteArray> dataToks;
                    if (tokens.length() > 4) dataToks = tokens[4].split(' ');
                    if (numBytes > dataToks.length()) numBytes = dataToks.length();
                    QByteArray bytes(numBytes, 0);
                    for (int d = 0; d < numBytes; d++) bytes[d] = static_cast<char>(dataToks[d].toInt(nullptr, 16));
                    thisFrame.setPayload(bytes);
                    frames->append(thisFrame);
                }
                else foundErrors = true;
            }
        }
    }
    return !foundErrors;
}

bool FrameFileIO::saveTraceFile(QString filename, const QVector<CommFrame> * frames)
{
    QFile outFile(filename);
    int lineCounter = 0;

    QDateTime timestamp = QDateTime::currentDateTime();

    if (!outFile.open(QIODevice::WriteOnly | QIODevice::Text))
    {
        return false;
    }

    outFile.write(";  SavvyCAN CAN Logger trace file\n");
    outFile.write(";  Device Serial Number : 0000 \n");
    outFile.write(";  Start Time : ");
    outFile.write(timestamp.toString("ddd, MMM dd, yyyy :: h:m:s\n").toUtf8());
    outFile.write(";\n");
    outFile.write(";  Column description :\n");
    outFile.write(";  ~~~~~~~~~~~~~~~~~~~~~\n");
    outFile.write(";\n");
    outFile.write(";   + Message Number\n");
    outFile.write(";   |\n");
    outFile.write(";   |     	     + Time Stamp (ms)\n");
    outFile.write(";   |     	     |\n");
    outFile.write(";   |     	     |      	    + Message ID (hex)\n");
    outFile.write(";   |     	     |      	    |\n");
    outFile.write(";   |     	     |      	    |   	+ Data Length Code\n");
    outFile.write(";   |     	     |      	    |   	|\n");
    outFile.write(";   |     	     |      	    |   	|	 + Data Bytes (hex)\n");
    outFile.write(";   |     	     |      	    |   	|	 |\n");
    outFile.write(";---+-----	-----+------	----+---	+	-+ -- -- -- -- -- -- --\n");


    for (int c = 0; c < frames->count(); c++)
    {
        lineCounter++;
        if ((lineCounter % 100) == 0)
        {
            qApp->processEvents();
            //lineCounter = 0;
        }

        const CommFrame *frame = &frames->at(c);
        const unsigned char *data = reinterpret_cast<const unsigned char *>(frame->payload().constData());
        int dataLen = frame->payload().length();

         //1F D3 3F FF 08 FF E0 CB
        outFile.write(QString::number(lineCounter).rightJustified(10, ' ').toUtf8());
        outFile.write("\t");

        int64_t tempTime = frame->timeStamp().microSeconds();
        int tempTimePiece = static_cast<int>(tempTime / 1000000l / 60 / 60);
        tempTime -= tempTimePiece * 1000000l * 60 * 60;
        outFile.write(QString::number(tempTimePiece).rightJustified(2, '0').toUtf8());
        outFile.write(":");

        tempTimePiece = static_cast<int>(tempTime / 1000000l / 60);
        tempTime -= tempTimePiece * 1000000l * 60;
        outFile.write(QString::number(tempTimePiece).rightJustified(2, '0').toUtf8());
        outFile.write(":");

        tempTimePiece = static_cast<int>(tempTime / 1000000l);
        tempTime -= tempTimePiece * 1000000l;
        outFile.write(QString::number(tempTimePiece).rightJustified(2, '0').toUtf8());
        outFile.write(":");

        tempTimePiece = static_cast<int>(tempTime / 100);
        outFile.write(QString::number(tempTimePiece).rightJustified(4, '0').toUtf8());
        outFile.write("\t");

        outFile.write(QString::number(frame->frameId(), 16).toUpper().rightJustified(8, '0').toUtf8() + "\t");

        outFile.write(QString::number(dataLen).toUtf8() + "\t");

        for (int temp = 0; temp < dataLen; temp++)
        {
            outFile.write(QString::number(data[temp], 16).toUpper().rightJustified(2, '0').toUtf8());
            outFile.putChar(' ');
        }

        outFile.write("\n");

    }
    return true;
}

bool FrameFileIO::saveCanDumpFile(QString filename, const QVector<CommFrame> * frames)
{
    QFile outFile(filename);
    int lineCounter = 0;

    QDateTime timestamp = QDateTime::currentDateTime();

    if (!outFile.open(QIODevice::WriteOnly | QIODevice::Text))
    {
        return false;
    }

    for (int c = 0; c < frames->count(); c++)
    {
        lineCounter++;
        if ((lineCounter % 100) == 0)
        {
            qApp->processEvents();
        }

        const CommFrame *frame = &frames->at(c);
        const unsigned char *data = reinterpret_cast<const unsigned char *>(frame->payload().constData());
        int dataLen = frame->payload().length();

        outFile.write("(");

        double tempTime = frame->timeStamp().microSeconds() / 1000000.0;
        outFile.write(QString::number(tempTime,'f', 6).rightJustified(17, '0').toUtf8());
        outFile.write(") vcan0 ");

        if (frame->hasExtendedFrameFormat()) {
            outFile.write(QString::number(frame->frameId(), 16).rightJustified(8,'0').toUpper().toUtf8());
        } else {
            outFile.write(QString::number(frame->frameId(), 16).rightJustified(3,'0').toUpper().toUtf8());
        }

        if (frame->hasFlexibleDataRateFormat()) {
            //CAN FD: "##" then one hex digit of flags (1 = bit rate switch, 2 = error state indicator)
            int fdFlags = (frame->hasBitrateSwitch() ? 1 : 0) | (frame->hasErrorStateIndicator() ? 2 : 0);
            outFile.write("##");
            outFile.write(QString::number(fdFlags, 16).toUpper().toUtf8());
        }
        else outFile.write("#");
        if (frame->frameType() == CommFrame::RemoteRequestFrame) {
            outFile.write("R");
            outFile.write(QString::number(dataLen).toUtf8());
        } else {
            for (int temp = 0; temp < dataLen; temp++)
            {
                outFile.write(QString::number(data[temp], 16).rightJustified(2,'0').toUpper().toUtf8());
            }
        }

        outFile.write("\n");

    }
    return true;
}

bool FrameFileIO::isCanDumpFile(QString filename)
{
    QFile inFile(filename);
    QRegularExpression timeExp(QRegularExpression::anchoredPattern("^\\((\\S+)\\)$")); //anchored pattern causes exact match
    //id#data (CAN) or id##<flags digit><data> (CAN FD)
    QRegularExpression IdValExp(QRegularExpression::anchoredPattern("^([0-9A-F]+)(##?)(\\S*)$"));
    QRegularExpression valExp("(\\S{2})");
    int lineCounter = 0;
    bool isMatch = true;

    if (!inFile.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        return false;
    }

    try
    {
        while (!inFile.atEnd() && lineCounter < 100) {
            lineCounter++;

            QByteArray line = inFile.readLine().toUpper();
            if (line.length() > 1)
            {
                /* tokenize */
                QList<QByteArray> tokens = line.simplified().split(' ');
                if(tokens.count() < 3) isMatch = false;

                /* timestamp */                
                QRegularExpressionMatch timeExpMatched = timeExp.match(tokens[0]);
                if(!timeExpMatched.hasMatch()) {
                    isMatch = false;
                }

                bool ret;
                /*uint64_t timestamp = (uint64_t)*/(timeExpMatched.captured(1).toDouble(&ret) /** (double)1000000.0*/);
                if(!ret) isMatch = false;

                if (line.contains('[')) //the expanded format
                {
                    //(1551774790.942758) can1 7A8 [8] F4 DC D1 83 0E 02 00 00
                    //     0               1     2   3  4 5  6  7  8  9  10 11
                    if (tokens.count() < 4)
                    {
                        isMatch = false;
                        continue;
                    }
                    int ID = tokens[2].toULong(nullptr, 16);
                    if (ID > 0x1FFFFFFF || ID == 0) isMatch = false;
                    if (tokens[3].size() < 2) {
                        isMatch = false;
                        continue;
                    }
                    int len = tokens[3].at(1) - '0';
                    if (len < 0 || len > 8) isMatch = false;
                }
                else  //the more concise format
                {
                    /* ID & value */
                    //qDebug() << tokens[2];
                    if (tokens.count() < 3)
                    {
                        isMatch = false;
                        continue;
                    }


                    QRegularExpressionMatch IdValExpMatched = IdValExp.match(tokens[2]);
                    if(!IdValExpMatched.hasMatch())
                    {
                        isMatch = false;
                        continue;
                    }

                    /* ID */
                    /*int ID = */IdValExpMatched.captured(1).toInt(&ret, 16);
                    const bool isFD = (IdValExpMatched.captured(2) == "##");
                    QString val= IdValExpMatched.captured(3);
                    if (isFD) val = val.mid(1); //skip the CAN FD flags digit
                    const int maxLen = isFD ? 64 : 8;
                    int len = 0;
                    if (!isFD && val.startsWith("R") && val.length() > 1 && val.at(1).isDigit()) {
                        len = val.at(1).toLatin1() - '0';
                        if (len < 0 || len > 8)
                        {
                            isMatch = false;
                            continue;
                        }
                    } else {
                        /* val byte per byte */
                        int lng = 0;
                        QRegularExpressionMatch valExpMatch;
                        QRegularExpressionMatchIterator i = valExp.globalMatch(val);
                        while (i.hasNext()) {
                            valExpMatch = i.next();
                            lng++;
                            if (lng > maxLen)
                            {
                                isMatch = false;
                                break;
                            }
                            bool ret;
                            /*int data = */valExpMatch.captured(1).toInt(&ret, 16);
                            if(!ret)
                            {
                                isMatch = false;
                                break;
                            }

                        }
                    }
                }
            }
        }
    }
    catch (...)
    {
        isMatch = false;
    }
    return isMatch;
}

/*
   (0.003800) vcan0 164#0000c01aa8000013
                       or
   (1551774790.942758) can1 7A8 [8] F4 DC D1 83 0E 02 00 00
*/
bool FrameFileIO::loadCanDumpFile(QString filename, QVector<CommFrame>* frames)
{
    QFile inFile(filename);
    CommFrame thisFrame;
    QRegularExpression timeExp(QRegularExpression::anchoredPattern("^\\((\\S+)\\)$")); //anchored pattern causes exact match
    //id#data (CAN) or id##<flags digit><data> (CAN FD)
    QRegularExpression IdValExp(QRegularExpression::anchoredPattern("^([0-9A-F]+)(##?)(\\S*)$"));
    QRegularExpression valExp("(\\S{2})");
    int lineCounter = 0;

    if (!inFile.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        return false;
    }

    while (!inFile.atEnd()) {
        lineCounter++;
        if (lineCounter > 100)
        {
            qApp->processEvents();
            lineCounter = 0;
        }

        QByteArray line = inFile.readLine().toUpper();
        if (line.length() > 1)
        {
            /* tokenize */
            QList<QByteArray> tokens = line.simplified().split(' ');
            if(tokens.count()<3) continue;

            /* timestamp */
            QRegularExpressionMatch timeExpMatched = timeExp.match(tokens[0]);
            if(!timeExpMatched.hasMatch()) continue;
            
            //Sort out the bus
            std::string busString = tokens[1].toStdString();
            const char* busStringPtr = busString.c_str();
            
            int busNum = 0;
            
            //Search for where we have a bus number (skipping the can or vcan text)
            for (unsigned int i = 0; i < busString.length(); i++)
            {
                if (busStringPtr[i] >= '0' && busStringPtr[i] <= '9')
                {
                    //Found where the number starts
                    busNum = atoi(busStringPtr + i);
                    break;
                }
            }
            
            thisFrame.setBus(busNum);
            
            bool ret;
            thisFrame.setTimeStamp(CommFrame::TimeStamp(0, (uint64_t)(timeExpMatched.captured(1).toDouble(&ret) * (double)1000000.0)));
            if(!ret) continue;

            if (line.contains('[')) //the expanded format (second one from the above list)
            {
                //(1551774790.942758) can1 7A8 [8] F4 DC D1 83 0E 02 00 00
                //(1551774790.942758) can1 7A8 [08] F4 DC D1 83 0E 02 00 00
                //     0               1     2   3  4 5  6  7  8  9  10 11
                thisFrame.setFrameId(tokens[2].toLong(nullptr, 16));
                if (thisFrame.frameId() > 0x7FF) thisFrame.setExtendedFrameFormat(true);
                else thisFrame.setExtendedFrameFormat(false);
                thisFrame.setFrameType(CommFrame::CANDataFrame);
                int numBytes;
                if (tokens[3].at(2) == ']')
                    numBytes = tokens[3].at(1) - '0';
                else
                    numBytes = (tokens[3].at(1) - '0')*10 + (tokens[3].at(2) - '0');
                QByteArray bytes(numBytes, 0);
                for (int c = 0; c < numBytes; c++)
                {
                    if ((4 + c) < tokens.size()) bytes[c] = static_cast<char>(tokens[4 + c].toInt(nullptr, 16));
                }
                thisFrame.setPayload(bytes);
                if (numBytes > 8) thisFrame.setFlexibleDataRateFormat(true); //only CAN FD carries more than 8 bytes
            }
            else  //the more concise format (first one from list above)
            {
                /* ID & value */
                //qDebug() << tokens[2];
                QRegularExpressionMatch IdValExpMatched = IdValExp.match(tokens[2]);
                if(!IdValExpMatched.hasMatch())
                {
                    qDebug() << "ID regex didn't match!";
                    continue;
                }

                /* ID */
                bool ret;
                thisFrame.setFrameId(static_cast<uint32_t>(IdValExpMatched.captured(1).toInt(&ret, 16)));
                if (IdValExpMatched.captured(1).length() > 3)
                {
                    thisFrame.setExtendedFrameFormat(true);
                }
                else
                {
                    thisFrame.setExtendedFrameFormat(false);
                }

                const bool isFD = (IdValExpMatched.captured(2) == "##");
                QString val = IdValExpMatched.captured(3);
                QByteArray bytes;
                if (!isFD && val.startsWith("R")) {
                    //remote frame: "R" with an optional length digit. The length used to be written to a
                    //temporary copy of the payload, so it was lost.
                    int rtrLen = (val.length() > 1 && val.at(1).isDigit()) ? (val.at(1).toLatin1() - '0') : 0;
                    bytes = QByteArray(rtrLen, 0);
                    thisFrame.setFrameType(CommFrame::RemoteRequestFrame);
                } else if (isFD) {
                    //CAN FD: one hex digit of flags (1 = bit rate switch, 2 = error state indicator), then the data
                    int fdFlags = val.left(1).toInt(nullptr, 16);
                    val = val.mid(1);
                    thisFrame.setFrameType(CommFrame::CANFDDataFrame);
                    thisFrame.setBitrateSwitch(fdFlags & 1);
                    thisFrame.setErrorStateIndicator(fdFlags & 2);
                    QRegularExpressionMatchIterator i = valExp.globalMatch(val);
                    while (i.hasNext())
                    {
                        bytes.append((char)i.next().captured(1).toInt(nullptr, 16));
                    }
                } else {
                    thisFrame.setFrameType(CommFrame::CANDataFrame);
                    /* val byte per byte */
                    QRegularExpressionMatch valExpMatch;
                    QRegularExpressionMatchIterator i = valExp.globalMatch(val);
                    while (i.hasNext())
                    {
                        valExpMatch = i.next();
                        bool ret;
                        bytes.append((char)valExpMatch.captured(1).toInt(&ret, 16));
                        if(!ret) continue;
                    }
                }
                thisFrame.setPayload(bytes);
            }

            //longer than the frame type allows (CAN FD 64 bytes, classic 8): not a valid frame, skip the line
            if (thisFrame.payload().size() > (thisFrame.hasFlexibleDataRateFormat() ? 64 : 8)) continue;
            thisFrame.setReceived(true);
            frames->append(thisFrame); //was outside this block, so a blank line added the previous frame again
       }
    }
    return true;
}

bool FrameFileIO::isLawicelFile(QString filename)
{
    QFile inFile(filename);
    int lineCounter = 0;
    bool isMatch = false;

    if (!inFile.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        return false;
    }

    try
    {
        while (!inFile.atEnd() && lineCounter < 100) {
            lineCounter++;

            QByteArray line = inFile.readLine().toUpper();
            if (line.length() > 4 && !line.startsWith("S"))
            {
                int ID = line.mid(0, 3).toInt(nullptr, 16);
                if (ID > 0 && ID < 0x800)
                {
                    line.remove(0, 3);
                    int len = line.length() / 2;
                    if (len > -1 && len < 9) isMatch = true;
                }
            }
        }
    }
    catch (...)
    {
        isMatch = false;
    }
    return isMatch;
}

/*Example line:
1D5210000000000E0D7
The first three digits are the ID, all bytes are then two hex digits after that. So, the length is determined by line length
Skip all lines that start with an S
*/
bool FrameFileIO::loadLawicelFile(QString filename, QVector<CommFrame>* frames)
{
    QFile inFile(filename);
    int lineCounter = 0;
    bool foundErrors = false;
    quint64 timeStamp = 0;

    if (!inFile.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        return false;
    }

    while (!inFile.atEnd()) {
        lineCounter++;
        if (lineCounter > 100)
        {
            qApp->processEvents();
            lineCounter = 0;
        }
        QByteArray line = inFile.readLine().simplified();
        if (line.length() > 4 && !line.startsWith("S"))
        {
            CommFrame thisFrame;
            thisFrame.setTimeStamp(CommFrame::TimeStamp(0, timeStamp += 100));
            thisFrame.setFrameId( line.mid(0, 3).toInt(nullptr, 16) );
            thisFrame.setExtendedFrameFormat(false);
            thisFrame.setReceived(true);
            thisFrame.setFrameType(CommFrame::CANDataFrame);
            thisFrame.setBus(0);
            line.remove(0, 3);
            int numBytes = line.length() / 2;
            QByteArray bytes(numBytes, 0);
            for (int d = 0; d < numBytes; d++)
            {
                bytes[d] = static_cast<char>(line.mid(d * 2, 2).toInt(nullptr, 16));
            }
            thisFrame.setPayload(bytes);
            frames->append(thisFrame);
        }
    }
    return !foundErrors;
}

bool FrameFileIO::isKvaserFile(QString filename)
{
    QFile inFile(filename);
    int lineCounter = 0;
    bool isMatch = true;

    if (!inFile.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        return false;
    }
    try
    {
        QByteArray line = inFile.readLine().simplified().toUpper();
        if (!line.contains("CHN")) isMatch = false;
        if (!line.contains("FLG")) isMatch = false;
        if (!line.contains("D0")) isMatch = false;

        if (inFile.atEnd()) isMatch = false;

        while (!inFile.atEnd() && lineCounter < 10) {
            lineCounter++;

            line = inFile.readLine().toUpper();

            if (line.length() > 70) {
                //Chn Identifier Flg   DLC  D0...1...2...3...4...5...6..D7       Time     Dir
                // 0    000000AD         8  FF  FF  00  00  00  00  00  00     154.266550 R
                int len = line.mid(21, 3).simplified().toInt();
                if (len > 8 || len < 0) isMatch = false;
            }
            else isMatch = false;
        }
    }
    catch (...)
    {
        isMatch = false;
    }
    return isMatch;
}

//Chn Identifier Flg   DLC  D0...1...2...3...4...5...6..D7       Time     Dir
// 0    000000AD         8  FF  FF  00  00  00  00  00  00     154.266550 R
bool FrameFileIO::loadKvaserFile(QString filename, QVector<CommFrame> *frames, bool useHex)
{
    QFile inFile(filename);
    CommFrame thisFrame;
    int lineCounter = 0;
    int base = 10;
    bool foundErrors = false;
    thisFrame.setFrameType(CommFrame::CANDataFrame);

    if (useHex) base = 16;

    if (!inFile.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        return false;
    }

    //ignore header
    inFile.readLine();

    if (inFile.atEnd()) foundErrors = true;

    while (!inFile.atEnd()) {
        lineCounter++;
        if (lineCounter > 100)
        {
            qApp->processEvents();
            lineCounter = 0;
        }
        QByteArray line = inFile.readLine().toUpper();

        qDebug() << line.length();

        if (line.length() > 70) {
            //Chn Identifier Flg   DLC  D0...1...2...3...4...5...6..D7       Time     Dir
            // 0    000000AD         8  FF  FF  00  00  00  00  00  00     154.266550 R
            thisFrame.setBus(line.mid(0,3).simplified().toInt());
            thisFrame.setFrameId(line.mid(4,10).simplified().toInt(nullptr, base));
            if (thisFrame.frameId() > 0x7FF) thisFrame.setExtendedFrameFormat(true);
                else thisFrame.setExtendedFrameFormat(false);
            thisFrame.setFrameType(CommFrame::CANDataFrame);
            int numBytes = line.mid(21, 3).simplified().toInt();
            QByteArray bytes(numBytes, 0);
            for (int i = 0; i < numBytes; i++) {
                bytes[i] = line.mid(25 + i * 4, 3).simplified().toInt(nullptr, base);
            }
            thisFrame.setTimeStamp(CommFrame::TimeStamp(0, line.mid(57, 14).simplified().toDouble() * 1000000));
            if (line.mid(72, 1).toUpper() == "R") thisFrame.setReceived(true);
                else thisFrame.setReceived(false);
            thisFrame.setPayload(bytes);
            frames->append(thisFrame);
        }
        //else foundErrors = true;
    }
    return !foundErrors;
}

bool FrameFileIO::isCabanaFile(QString filename)
{
    QFile inFile(filename);
    int lineCounter = 0;
    bool isMatch = true;

    if (!inFile.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        return false;
    }
    try
    {
        QByteArray line = inFile.readLine().toUpper(); //read out the header first and discard it.
        if (!line.contains("TIME")) isMatch = false;
        if (!line.contains("ADDR")) isMatch = false;

        while (!inFile.atEnd() || lineCounter < 100) {
            lineCounter++;

            line = inFile.readLine().simplified();
            if (line.length() > 2)
            {
                QList<QByteArray> tokens = line.split(',');
                if (tokens.length() >= 3 && tokens.length() < 5)
                {
                    int ID = tokens[1].toInt();
                    if (ID < 1 || ID > 0x1FFFFFFF) isMatch = false;
                }
                else isMatch = false;
            }
        }
    }
    catch (...)
    {
        isMatch = false;
    }
    return isMatch;
}

//Cabana uses a CSV file with four columns
//time,addr,bus,data
//time is in seconds, with quite a bit of resolution after the decimal point. Does not start at 0, probably time-since-boot?
//addr is the arbitrarion ID in decimal, not hex
//bus is which CAN bus this was captured on
//data is the data in hex
//There also may or may not be some blank lines in between the csv column headers and the beginning of data.
bool FrameFileIO::loadCabanaFile(QString filename, QVector<CommFrame>* frames)
{
    QFile inFile(filename);
    CommFrame thisFrame;
    bool timeStampBaseSet = false;
    uint64_t timeStampBase = 0;
    uint64_t lastTimeStamp = 0;
    int lineCounter = 0;
    bool foundErrors = false;
    thisFrame.setFrameType(CommFrame::CANDataFrame);

    if (!inFile.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        return false;
    }

    inFile.readLine(); //read out the header first and discard it.

    while (!inFile.atEnd()) {
        lineCounter++;
        if (lineCounter > 100)
        {
            qApp->processEvents();
            lineCounter = 0;
        }

        QByteArray line = inFile.readLine().simplified();
        if (line.length() > 2)
        {
            QList<QByteArray> tokens = line.split(',');
            if (tokens.length() >= 3)
            {
                if (tokens[0].length() > 1)
                {
                    double temp = tokens[0].toDouble();
                    temp = temp * 1000000;

                    if(!timeStampBaseSet)
                    {
                        timeStampBase = (uint64_t)(temp);
                        timeStampBaseSet = true;
                    }

                    if(timeStampBaseSet) {
                        thisFrame.setTimeStamp(CommFrame::TimeStamp(0, ((uint64_t)(temp) - timeStampBase)));
                        lastTimeStamp = thisFrame.timeStamp().microSeconds();
                    } else {
                        thisFrame.setTimeStamp(CommFrame::TimeStamp(0, (lastTimeStamp + 1)));
                        lastTimeStamp = thisFrame.timeStamp().microSeconds();
                    }

                }
                else
                {
                    thisFrame.setTimeStamp(CommFrame::TimeStamp(0, (lastTimeStamp + 1)));
                    lastTimeStamp = thisFrame.timeStamp().microSeconds();
                }

                thisFrame.setFrameId(tokens[1].toInt());
                if (thisFrame.frameId() > 0x7ff) thisFrame.setExtendedFrameFormat(true);
                    else thisFrame.setExtendedFrameFormat(false);

                thisFrame.setFrameType(CommFrame::CANDataFrame);

                thisFrame.setReceived(true);
                thisFrame.setBus(tokens[2].toInt());
                QByteArray bytes(8,0);
                {
                    unsigned long long int tempData = tokens[3].toULongLong(nullptr, 16);
                    bytes[0] = ((tempData >> 56) & 0xFF);
                    bytes[1] = ((tempData >> 48) & 0xFF);
                    bytes[2] = ((tempData >> 40) & 0xFF);
                    bytes[3] = ((tempData >> 32) & 0xFF);
                    bytes[4] = ((tempData >> 24) & 0xFF);
                    bytes[5] = ((tempData >> 16) & 0xFF);
                    bytes[6] = ((tempData >> 8) & 0xFF);
                    bytes[7] = (tempData & 0xFF);
                }
                
                // Shift the bytes back correctly so we have a frame that is the proper length
                unsigned int framelength = tokens[3].length() / 2;
                QByteArray finalbytes(framelength,0);
                uint8_t bytes_shifted_by = 8 - framelength;
                for (unsigned int j = 0; j < framelength; j++)
                {
                    finalbytes[j] = bytes[j + bytes_shifted_by];
                }
                
                thisFrame.setPayload(finalbytes);
                frames->append(thisFrame);
            }
            else foundErrors = true;
        }
    }
    return !foundErrors;
}

bool FrameFileIO::saveCabanaFile(QString filename, const QVector<CommFrame>* frames)
{
    QFile outFile(filename);
    int lineCounter = 0;

    if (!outFile.open(QIODevice::WriteOnly | QIODevice::Text))
    {
        return false;
    }
    
    outFile.write("time,addr,bus,data");
    outFile.write("\n");

    for (int c = 0; c < frames->count(); c++)
    {
        lineCounter++;
        if (lineCounter > 100)
        {
            qApp->processEvents();
            lineCounter = 0;
        }

        const CommFrame *frame = &frames->at(c);
        const unsigned char *data = reinterpret_cast<const unsigned char *>(frame->payload().constData());
        int dataLen = frame->payload().length();

        double tempTimeStamp = frame->timeStamp().microSeconds();
        tempTimeStamp /= 1000000;

        outFile.write(QString::number(tempTimeStamp, 'f').toUtf8());
        outFile.write(".0");
        outFile.putChar(44);

        outFile.write(QString::number(frame->frameId(), 10).toUpper().toUtf8());
        outFile.putChar(44);

        outFile.write(QString::number(frame->getBus()).toUtf8());
        outFile.putChar(44);

        //only the bytes the frame has: the loader takes the frame length from the length of the data column
        for (int temp = 0; temp < dataLen && temp < 8; temp++)
        {
            outFile.write(QString::number(data[temp], 16).toUpper().rightJustified(2, '0').toUtf8());
        }

        outFile.write("\n");

    }
    return true;
}

bool FrameFileIO::isTeslaAPFile(QString filename)
{
    QFile inFile(filename);
    bool isValidFile = true;

    if (!inFile.open(QIODevice::ReadOnly))
    {
        return false;
    }

    while (!inFile.atEnd())
    {
        TeslaAPCANRecord record;
        inFile.read((char *)&record, sizeof(TeslaAPCANRecord));
        if (record.id > 0x7FF) isValidFile = false;
        if ((record.ctr >> 4) > 8) isValidFile = false;
        if ((record.ctr & 0xF) > 6) isValidFile = false;
    }
    return isValidFile;
}

bool FrameFileIO::loadTeslaAPFile(QString filename, QVector<CommFrame>* frames)
{
    QFile inFile(filename);
    CommFrame thisFrame;
    int lineCounter = 0;
    bool foundErrors = false;
    thisFrame.setFrameType(CommFrame::CANDataFrame);

    if (!inFile.open(QIODevice::ReadOnly))
    {
        return false;
    }

    while (!inFile.atEnd())
    {
        lineCounter++;
        if (lineCounter > 100)
        {
            qApp->processEvents();
            lineCounter = 0;
        }

        TeslaAPCANRecord record;
        inFile.read((char *)&record, sizeof(TeslaAPCANRecord));

        thisFrame.setReceived(true);
        thisFrame.setExtendedFrameFormat(false); //format is incapable of extended frames
        thisFrame.setFrameType(CommFrame::CANDataFrame);
        qint64 tempStamp;
        tempStamp = record.sec * 1000000 + (record.nano/1000);
        thisFrame.setTimeStamp(CommFrame::TimeStamp(0, tempStamp));
        thisFrame.setFrameId(record.id);
        int numBytes = (record.ctr >> 4);
        thisFrame.setBus((record.ctr & 0xF));
        QByteArray bytes(numBytes, 0);

        if (numBytes <= 8)
        {
            for (int d = 0; d < numBytes; d++) bytes[d] = record.data[d];
            thisFrame.setPayload(bytes);
            frames->append(thisFrame);
        }
        else foundErrors = true;
    }
    return !foundErrors;
}

bool FrameFileIO::isCLX000File(QString filename) {
    QFile inFile(filename);

    if (!inFile.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        qDebug() << "Could not open the file!";
        return false;
    }

    QTextStream fileStream(&inFile);
    //bool foundErrors = false;

    // Contains 16 lines of header prior to (potential) data.
    QString headerLine;
    headerLine = fileStream.readLine();
    if(!headerLine.startsWith("# Logger type: ")) {
        qDebug() << "Not the correct first header line:" << headerLine;
        return false;
    }

    // Skip to next usable field.
    fileStream.readLine();
    fileStream.readLine();
    fileStream.readLine();
    fileStream.readLine();
    fileStream.readLine();

    // Extract base time.
    headerLine = fileStream.readLine();
    if(!headerLine.startsWith("# Time: ")) {
        qDebug() << "Not the correct start time:" << headerLine;
        return false;
    }
    headerLine = headerLine.right(15);

    QDateTime startDate = QDateTime::fromString(headerLine, "yyyyMMddThhmmss");
    if(!startDate.isValid()) {
        qDebug() << "Could not parse " << headerLine << "using \"yyyyMMddThhmmss\" as format string";
        return false;
    }

    QString const validSeparators(" -~");

    // Decode separators and format for later decoding.
    headerLine = fileStream.readLine();
    QString const valueSeparatorPattern = "# Value separator: \"(?<valueSeparator>[" + validSeparators + "])\"";
    QRegularExpression valueSeparatorRegEx(valueSeparatorPattern);
    auto matchValueSeparator = valueSeparatorRegEx.match(headerLine);
    if(!matchValueSeparator.hasMatch()) {
        qDebug() << "Could not decode value separator" << headerLine << "using pattern" << valueSeparatorPattern;
        return false;
    }
    QChar valueSeparator = matchValueSeparator.captured("valueSeparator").front();

    headerLine = fileStream.readLine();
    QString const timeFormatPattern = "# Time format: (?<timeFormat>\\d)";
    QRegularExpression timeFormatRegEx(timeFormatPattern);
    auto matchTimeFormat = timeFormatRegEx.match(headerLine);
    if(!matchTimeFormat.hasMatch()) {
        qDebug() << "Could not decode time format" << headerLine << "using pattern" << timeFormatPattern;
        return false;
    }
    //auto timeFormat = matchTimeFormat.captured("timeFormat").front().digitValue();

    headerLine = fileStream.readLine();
    QString const timeSeparatorPattern = "# Time separator: \"(?<timeSeparator>[" + validSeparators + "]?)\"";
    QRegularExpression timeSeparatorRegEx(timeSeparatorPattern);
    auto matchTimeSeparator = timeSeparatorRegEx.match(headerLine);
    if( !matchTimeSeparator.hasMatch()) {
        qDebug() << "Could not decode time format" << headerLine << "using pattern" << timeSeparatorPattern;
        return false;
    }
    //QChar timeSeparator = matchTimeSeparator.captured("timeSeparator").front();

    headerLine = fileStream.readLine();
    QString const timeSeparatorMsPattern = "# Time separator ms: \"(?<timeSeparatorMs>[" + validSeparators + "]?)\"";
    QRegularExpression timeSeparatorMsRegEx(timeSeparatorMsPattern);
    auto matchTimeSeparatorMs = timeSeparatorMsRegEx.match(headerLine);
    if( !matchTimeSeparatorMs.hasMatch()) {
        qDebug() << "Could not decode time format ms" << headerLine << "using pattern" << timeSeparatorMsPattern;
        return false;
    }
    //QChar timeSeparatorMs = matchTimeSeparatorMs.captured("timeSeparatorMs").front();

    headerLine = fileStream.readLine();
    QString const dateSeparatorPattern = "# Date separator: \"(?<dateSeparator>[" + validSeparators + "]?)\"";
    QRegularExpression dateSeparatorRegEx(dateSeparatorPattern);
    auto matchDateSeparator = dateSeparatorRegEx.match(headerLine);
    if( !matchDateSeparator.hasMatch()) {
        qDebug() << "Could not decode time format ms" << headerLine << "using pattern" << dateSeparatorPattern;
        return false;
    }
    //QChar dateSeparator = matchDateSeparator.captured("dateSeparator").front();

    headerLine = fileStream.readLine();
    QString const timeDateSeparatorPattern = "# Time and date separator: \"(?<timeDateSeparator>[" + validSeparators + "]?)\"";
    QRegularExpression timeDateSeparatorRegEx(timeDateSeparatorPattern);
    auto matchTimeDateSeparator = timeDateSeparatorRegEx.match(headerLine);
    if( !matchTimeDateSeparator.hasMatch()) {
        qDebug() << "Could not decode time format ms" << headerLine << "using pattern" << timeDateSeparatorPattern;
        return false;
    }
    //QChar timeDateSeparator = matchTimeDateSeparator.captured("timeDateSeparator").front();

    // Skip remaining header lines.
    fileStream.readLine();
    fileStream.readLine();
    fileStream.readLine();

    // Decode which fields are present.
    headerLine = fileStream.readLine();
    auto const presentFields = headerLine.split(valueSeparator);
    QStringList const validStrings = {"Timestamp", "Type", "ID", "Length", "Data"};

    if(!std::all_of(
        presentFields.cbegin(),
        presentFields.cend(),
        [&validStrings](QString const& entry){return validStrings.contains(entry);})
        ) {
        return false;
    }

    return true;
}

bool FrameFileIO::loadCLX000File(QString filename, QVector<CommFrame>* frames) {
    QFile inFile(filename);

    if (!inFile.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        qDebug() << "Could not open the file!";
        return false;
    }

    QTextStream fileStream(&inFile);
    bool foundErrors = false;

    // Contains 16 lines of header prior to (potential) data.
    QString headerLine;
    headerLine = fileStream.readLine();
    if(!headerLine.startsWith("# Logger type: ")) {
        qDebug() << "Not the correct first header line:" << headerLine;
        return false;
    }

    // Skip to next usable field.
    fileStream.readLine();
    fileStream.readLine();
    fileStream.readLine();
    fileStream.readLine();
    fileStream.readLine();

    // Extract base time.
    headerLine = fileStream.readLine();
    if(!headerLine.startsWith("# Time: ")) {
        qDebug() << "Not the correct start time:" << headerLine;
        return false;
    }
    headerLine = headerLine.right(15);

    QDateTime startDate = QDateTime::fromString(headerLine, "yyyyMMddThhmmss");
    if(!startDate.isValid()) {
        qDebug() << "Could not parse " << headerLine << "using \"yyyyMMddThhmmss\" as format string";
        return false;
    }

    QString const validSeparators(" -~;");

    // Decode separators and format for later decoding.
    headerLine = fileStream.readLine();
    QString const valueSeparatorPattern = "# Value separator: \"(?<valueSeparator>[" + validSeparators + "])\"";
    QRegularExpression valueSeparatorRegEx(valueSeparatorPattern);
    auto matchValueSeparator = valueSeparatorRegEx.match(headerLine);
    if(!matchValueSeparator.hasMatch()) {
        qDebug() << "Could not decode value separator" << headerLine << "using pattern" << valueSeparatorPattern;
        return false;
    }
    QChar valueSeparator = matchValueSeparator.captured("valueSeparator").front();

    headerLine = fileStream.readLine();
    QString const timeFormatPattern = "# Time format: (?<timeFormat>\\d)";
    QRegularExpression timeFormatRegEx(timeFormatPattern);
    auto matchTimeFormat = timeFormatRegEx.match(headerLine);
    if(!matchTimeFormat.hasMatch()) {
        qDebug() << "Could not decode time format" << headerLine << "using pattern" << timeFormatPattern;
        return false;
    }
    auto timeFormat = matchTimeFormat.captured("timeFormat").front().digitValue();

    headerLine = fileStream.readLine();
    QString const timeSeparatorPattern = "# Time separator: \"(?<timeSeparator>[" + validSeparators + "]?)\"";
    QRegularExpression timeSeparatorRegEx(timeSeparatorPattern);
    auto matchTimeSeparator = timeSeparatorRegEx.match(headerLine);
    if( !matchTimeSeparator.hasMatch()) {
        qDebug() << "Could not decode time format" << headerLine << "using pattern" << timeSeparatorPattern;
        return false;
    }
    QChar timeSeparator = matchTimeSeparator.captured("timeSeparator").front();

    headerLine = fileStream.readLine();
    QString const timeSeparatorMsPattern = "# Time separator ms: \"(?<timeSeparatorMs>[" + validSeparators + "]?)\"";
    QRegularExpression timeSeparatorMsRegEx(timeSeparatorMsPattern);
    auto matchTimeSeparatorMs = timeSeparatorMsRegEx.match(headerLine);
    if( !matchTimeSeparatorMs.hasMatch()) {
        qDebug() << "Could not decode time format ms" << headerLine << "using pattern" << timeSeparatorMsPattern;
        return false;
    }
    QChar timeSeparatorMs = matchTimeSeparatorMs.captured("timeSeparatorMs").front();

    headerLine = fileStream.readLine();
    QString const dateSeparatorPattern = "# Date separator: \"(?<dateSeparator>[" + validSeparators + "]?)\"";
    QRegularExpression dateSeparatorRegEx(dateSeparatorPattern);
    auto matchDateSeparator = dateSeparatorRegEx.match(headerLine);
    if( !matchDateSeparator.hasMatch()) {
        qDebug() << "Could not decode time format ms" << headerLine << "using pattern" << dateSeparatorPattern;
        return false;
    }
    QChar dateSeparator = matchDateSeparator.captured("dateSeparator").front();

    headerLine = fileStream.readLine();
    QString const timeDateSeparatorPattern = "# Time and date separator: \"(?<timeDateSeparator>[" + validSeparators + "]?)\"";
    QRegularExpression timeDateSeparatorRegEx(timeDateSeparatorPattern);
    auto matchTimeDateSeparator = timeDateSeparatorRegEx.match(headerLine);
    if( !matchTimeDateSeparator.hasMatch()) {
        qDebug() << "Could not decode time format ms" << headerLine << "using pattern" << timeDateSeparatorPattern;
        return false;
    }
    QChar timeDateSeparator = matchTimeDateSeparator.captured("timeDateSeparator").front();

    // Skip remaining header lines.
    fileStream.readLine();
    fileStream.readLine();
    fileStream.readLine();

    // Decode which fields are present.
    headerLine = fileStream.readLine();
    auto const presentFields = headerLine.split(valueSeparator);
    QStringList const validStrings = {"Timestamp", "Type", "ID", "Length", "Data"};

    if(!std::all_of(
        presentFields.cbegin(),
        presentFields.cend(),
        [&validStrings](QString const& entry){return validStrings.contains(entry);})
        ) {
        return false;
    }

#ifdef QT_DEBUG
    qDebug() << "Found CLX000 file";
    qDebug() << "Base time:" << startDate;
    qDebug() << "Time format:" << timeFormat;
    qDebug() << "Value separator:" << valueSeparator;
    qDebug() << "Time separator:" << timeSeparator;
    qDebug() << "Time separator ms:" << timeSeparatorMs;
    qDebug() << "Date separator:" << dateSeparator;
    qDebug() << "Time and date separator:" << timeDateSeparator;
    qDebug() << "Found" << presentFields;
#endif

    // Prepare regex.
    QString pattern = "";

    if(presentFields.contains("Timestamp")) {
        switch (timeFormat) {
            case 6: {
                // Handle year.
                pattern += "(?<year>\\d\\d\\d\\d)";

                if (dateSeparator != '\0') {
                    pattern += dateSeparator;
                }

                // Fallthrough
                [[fallthrough]];
            }
            case 5: {
                // Handle month.
                pattern += "(?<month>\\d\\d)";

                if (dateSeparator != '\0') {
                    pattern += dateSeparator;
                }

                // Fallthrough
                [[fallthrough]];
            }
            case 4: {
                // Handle day.
                pattern += "(?<day>\\d\\d)";

                if (timeDateSeparator != '\0') {
                    pattern += timeDateSeparator;
                }

                // Fallthrough
                [[fallthrough]];
            }
            case 3: {
                // Handle hours.
                pattern += "(?<hours>\\d\\d)";

                if (timeSeparator != '\0') {
                    pattern += timeSeparator;
                }

                // Fallthrough
                [[fallthrough]];
            }
            case 2: {
                // Handle minutes.
                pattern += "(?<minutes>\\d\\d)";

                if (timeSeparator != '\0') {
                    pattern += timeSeparator;
                }

                // Fallthrough
                [[fallthrough]];
            }
            case 1: {
                // Handle seconds.
                pattern += "(?<seconds>\\d\\d)";

                if (timeSeparatorMs != '\0') {
                    pattern += timeSeparatorMs;
                }

                // Fallthrough
                [[fallthrough]];
            }
            case 0: {
                // Handle milliseconds.
                pattern += "(?<ms>\\d\\d\\d)";
                break;
            }
            default:
                qDebug() << "Unsupported time format" << timeFormat;
                return false;
        }

        pattern += valueSeparator;
    }
    if(presentFields.contains("Type")) {
        pattern += "(?<type>\\d)";
        pattern += valueSeparator;
    }
    if(presentFields.contains("ID")) {
        pattern += "(?<id>[a-fA-F\\d]{1,8})";
        pattern += valueSeparator;
    }
    if(presentFields.contains("Length")) {
        pattern += "(?<length>\\d)";
        pattern += valueSeparator;
    }
    if(presentFields.contains("Data")) {
        pattern += "(?<data>([a-fA-F\\d]{2}){0,64})";
    }

    QRegularExpression re(pattern);
    re.optimize();

    // Parse records.
    QString recordLine;
    CommFrame currentFrame;
    unsigned lineCounter = 0;

    while(fileStream.readLineInto(&recordLine)) {
        auto res = re.match(recordLine);

        if(res.hasMatch()) {
            QDateTime currentTime = startDate;

            currentFrame.setFrameType(CommFrame::CANDataFrame);
            currentFrame.setBus(0);

            //currentTime is already initialized with startDate so it already has year,month,etc filled out.
            //For each timestamp on the line we need to figure out how it differs from the already set time
            //and move the timestamp accordingly.
            if (res.captured("year").length() > 0)
            {
                //for all of these, only add the difference not the whole value!
                currentTime = currentTime.addYears(res.captured("year").toUInt() - startDate.date().year());
            }

            if (res.captured("month").length() > 0)
            {
                currentTime = currentTime.addMonths(res.captured("month").toUInt() - startDate.date().month());
            }

            if (res.captured("day").length() > 0)
            {
                currentTime = currentTime.addMonths(res.captured("day").toUInt() - startDate.date().day());
            }

            unsigned int seconds = res.captured("hours").toUInt() * 60 * 60 + res.captured("minutes").toUInt() * 60 +
                    res.captured("seconds").toUInt() - (startDate.time().msecsSinceStartOfDay() / 1000);

            currentTime = currentTime.addSecs(seconds);
            currentTime = currentTime.addMSecs(res.captured("ms").toUInt() - (startDate.time().msecsSinceStartOfDay() % 1000));

            //time is stored in microseconds so we need to get the timestamp as milliseconds since the epoch
            //then multiplyby 1000 to get microseconds since the epoch.
            currentFrame.setTimeStamp(CommFrame::TimeStamp(0, currentTime.toMSecsSinceEpoch() * 1000));

            if(res.captured("type").length() != 0) {
                auto frameType = res.captured("type").toUInt();

                currentFrame.setReceived(!(frameType & 0x08));
                currentFrame.setExtendedFrameFormat(frameType & 0x01);
            }

            if(res.captured("id").length() != 0) {
                auto frameID = res.captured("id").toULong(nullptr, 16);
                currentFrame.setFrameId(frameID);

                if(res.captured("type").length() == 0) {
                    currentFrame.setExtendedFrameFormat(frameID > 0x7FFu);
                }
            }

            if(res.captured("data").length() != 0) {
                // Ensure field is valid.
                if(res.captured("data").length() % 2 != 0) {
                    qDebug() << "Could not decode data field, un-even number of bytes";
                    continue;
                }

                currentFrame.setPayload(QByteArray::fromHex(res.captured("data").toLatin1()));
            } else {
                currentFrame.setPayload(QByteArray());
            }

            frames->append(currentFrame);
        } else {
            qDebug() << "Could not parse:" << recordLine;
        }

        if(++lineCounter >= 100) {
            qApp->processEvents();
            lineCounter = 0;
        }
    }

    return !foundErrors;
}

bool FrameFileIO::isCANServerFile(QString filename)
{
    QFile inFile(filename);
    bool isMatch = false;

    if (!inFile.open(QIODevice::ReadOnly))
    {
        return false;
    }
    try
    {
        //Read the first 20 bytes from the file to check for the matching signature
        QByteArray headerData = inFile.read(22);

        //qDebug() << "header.length: " << headerData.length();

        if (headerData.length() == 22)
        {
            //qDebug() << "header: " << headerData;
            //We have enough bytes to make up our header.  Lets check if it matches
            if (headerData == "CANSERVER_v2_CANSERVER" || headerData == "CANSERVER_v3_CANSERVER")
            {
                isMatch = true;
            }
        }
    }
    catch (...)
    {
        isMatch = false;
    }
    return isMatch;
}

bool FrameFileIO::loadCANServerFile(QString filename, QVector<CommFrame>* frames)
{
    QFile inFile(filename);
    
    union framedata_U
    {
        char data[8];
        std::uint64_t u64;
    };

    framedata_U framedata;

    uint64_t timeStampBase = 0;
    
    int frameCounter = 0;
    bool foundErrors = false;

    if (!inFile.open(QIODevice::ReadOnly))
    {
        return false;
    }

    //Skip the header

    bool fileIsGood = false;
    uint8_t logVersion = 1;
    QByteArray headerData = inFile.read(22);
    if (headerData.length() == 22)
    {
        //qDebug() << "header: " << headerData;
        //We have enough bytes to make up our header.  Lets check if it matches
        if (headerData == "CANSERVER_v2_CANSERVER")
        {
            logVersion = 1;
            fileIsGood = true;
        }
        else if (headerData == "CANSERVER_v3_CANSERVER")
        {
            logVersion = 2;
            fileIsGood = true;
        }
    }

    if (fileIsGood)
    {
        //uint64_t lastFrameTime = 0;
        
        uint8_t data[1];
        while (!inFile.atEnd())
        {
            inFile.read((char*)&data, 1);

            if (data[0] == 'C')
            {
                //We might have a new header here (if files were just concatenated together)
                //Check to see if we have our full signature
                qint64 originalPos = inFile.pos();

                QByteArray possibleHeaderData = inFile.read(21);
                if (possibleHeaderData.length() == 21)
                {
                    if (possibleHeaderData == "ANSERVER_v2_CANSERVER" )
                    {
                        //We found another header (in this case a version 1 format).  Lets just ignore things and move on
                        logVersion = 1;
                    }
                    else if (possibleHeaderData == "ANSERVER_v3_CANSERVER" )
                    {
                        //We found another header (in this case a version 2 format).  Lets just ignore things and move on
                        logVersion = 2;
                    }
                    else
                    {
                        //Hmm.  header wasn't right.  Just move the file pointer back and keep processing
                        inFile.seek(originalPos);
                    }
                }
            }
            else if ((logVersion == 1 && data[0] == 0xCD) || (logVersion == 2 && data[0] == 0xD0))
            {
                //Log mark message (the same format in v1 or v2.  Just a different identifier byte)

                //Read in the size of the mark
                uint8_t markSize[1];
                inFile.read((char*)&markSize, 1);
                
                //Read in the mark message
                QByteArray markData = inFile.read(markSize[0]);
                
                /*
                 Log Marks aren't yet supported by SavvyCAN
                 
                //Add this log mark to the list of frames so that it shows up
                CommFrame markFrame;
                markFrame.setTimeStamp(CommFrame::TimeStamp(0, lastFrameTime));
                
                markFrame.isMark = true;
                markFrame.markMessage = QString(markData);
                
                frames->append(markFrame);
                 */
            }
            else if ((logVersion == 1 && data[0] == 0xCE) || (logVersion == 2 && data[0] == 0xA0))
            {
                //Timesync message (v1 log format)
                framedata_U timesyncvalue;
                ::memset(timesyncvalue.data, 0, sizeof(timesyncvalue.data));
                inFile.read(timesyncvalue.data, 8);
                
                //This data is a uint64_t that tells us the current file time in us
                //qDebug() << "Found a time sync message: " << timesyncvalue.u64;
                timeStampBase = timesyncvalue.u64;
            }
            else if ((logVersion == 1 && data[0] == 0xCF) || (logVersion == 2 && (data[0] & 0xF0) == 0xB0))
            {
                // Can frame format (either a v1 or a v2)
                if (frameCounter++ > 10000)
                {
                    qApp->processEvents();
                    frameCounter = 0;
                }

                uint8_t frameheaderdata[5];
                inFile.read((char*)frameheaderdata, 5);
                
                uint32_t frametimeoffset = 0;
                if (logVersion == 1)
                {
                    //The frame time offset is how long since the last time sync message (now in ms) this frame is
                    frametimeoffset = ((uint16_t)frameheaderdata[1] << 8) | frameheaderdata[0];
                    frametimeoffset *= 1000;
                }
                else if (logVersion == 2)
                {
                    frametimeoffset = (data[0] & 0x0F) + (frameheaderdata[0] << 4) + (frameheaderdata[1] << 12) + (((frameheaderdata[2] & 0xF8) >> 3) << 20);
                }

                uint16_t messageId = 0;
                if (logVersion == 1)
                {
                    messageId = ((uint16_t)frameheaderdata[3] << 8) | frameheaderdata[2];
                }
                else if (logVersion == 2)
                {
                    messageId = ((frameheaderdata[2] & 0x07) << 8) + (frameheaderdata[3] & 0xFF);
                }

                uint8_t framelength = (frameheaderdata[4] & 0x0F);
                uint8_t busid = (frameheaderdata[4] & 0xF0) >> 4;

                framelength = framelength > 8 ? 8 : framelength;

                //Now that we have a length lets read those bytes
                ::memset(framedata.data, 0, sizeof(framedata.data));

                if (framelength > 0)
                {
                    inFile.read(framedata.data, framelength);
                }

                //Setup the frame object and populate it
                CommFrame thisFrame;
                thisFrame.setFrameType(CommFrame::CANDataFrame);

                thisFrame.setFrameId(messageId);
                thisFrame.setReceived(true);
                thisFrame.setBus(busid);

                uint64_t frameTime = timeStampBase;
                uint64_t frameoffset = frametimeoffset;

                frameTime += frameoffset;
                thisFrame.setTimeStamp(CommFrame::TimeStamp(0, frameTime));

                QByteArray bytes(framelength,0);
                for (int i = 0; i < framelength; i++)
                {
                    bytes[i] = ((framedata.u64 >> (i*8)) & 0xFF);
                }
                
                thisFrame.setPayload(bytes);
                frames->append(thisFrame);
            }
        }
    }
    else
    {
        foundErrors = true;
    }
    return !foundErrors;
}

bool FrameFileIO::loadWiresharkFile(QString filename, QVector<CommFrame>* frames)
{
    CommFrame thisFrame;
    long long startTimestamp = 0;
    int lineCounter = 0;
    bool foundErrors = false;
	  char errbuf[PCAP_ERRBUF_SIZE];

    thisFrame.setFrameType(CommFrame::CANDataFrame);
    
    QByteArray ba = filename.toLocal8Bit();

    pcap_t *pcap_data_file = pcap_open_offline(ba.data(), errbuf, PCAP_LINKTYPE_ANY);
    if (!pcap_data_file) {
        return false;
    }

    pcap_pkthdr packetHeader;
    const char *packetData = (const char*)pcap_next(pcap_data_file, &packetHeader);

    while (packetData) {
        lineCounter++;
        if (lineCounter > 100)
        {
            qApp->processEvents();
            lineCounter = 0;
        }
        
        long long timeStamp = packetHeader.ts.tv_sec * 1000000 + packetHeader.ts.tv_usec;
        if (0 == startTimestamp) 
        {
            startTimestamp = timeStamp;
        }

        timeStamp -= startTimestamp;

        thisFrame.setTimeStamp(CommFrame::TimeStamp(0, timeStamp));
        thisFrame.setReceived(true); // TODO: check if tx detection is possible

        //a record too short for the CAN header (16 bytes before it, then 8 bytes of ID, length and padding)
        if (packetHeader.caplen < 24)
        {
            foundErrors = true;
            packetData = (const char*)pcap_next(pcap_data_file, &packetHeader);
            continue;
        }

        thisFrame.setFrameType(CommFrame::CANDataFrame);
        if ((0x80 & *(packetData+19)))  {
            thisFrame.setExtendedFrameFormat(true);
            thisFrame.setFrameId((0x3f & *(packetData+19))<<24 | (0xff & *(packetData+18)) << 16 | (0xff & *(packetData+17)) << 8 | (0xff & *(packetData+16)));
        } else {
            thisFrame.setExtendedFrameFormat(false);
            thisFrame.setFrameId((0xff & *(packetData+17)) << 8 | (0xff & *(packetData+16)));
        }
        thisFrame.setBus(0);
        //classic CAN, so no more than 8 bytes, and no more than the record has
        int numBytes = qMin(int(0xff & *(packetData+20)), qMin(8, int(packetHeader.caplen) - 24));
        QByteArray bytes(numBytes, 0);
        for (int d = 0; d < numBytes; d++) 
        { 
            bytes[d] = *(packetData + 24 + d);
        }
        thisFrame.setPayload(bytes);
        frames->append(thisFrame);

        packetData = (const char*)pcap_next(pcap_data_file, &packetHeader);
    }

    pcap_close(pcap_data_file);
	pcap_data_file = NULL;
    
    return !foundErrors;
}

bool FrameFileIO::isWiresharkFile(QString filename)
{
    char errbuf[PCAP_ERRBUF_SIZE];
    QByteArray ba = filename.toLocal8Bit();

    pcap_t *pcap_data_file = pcap_open_offline(ba.data(), errbuf, PCAP_LINKTYPE_ANY);
    if (!pcap_data_file) {
        return false;
    }

    pcap_close(pcap_data_file);
    pcap_data_file = NULL;

    return true;
}

bool FrameFileIO::loadWiresharkSocketCANFile(QString filename, QVector<CommFrame>* frames)
{
    long long startTimestamp = 0;
    int lineCounter = 0;
    bool foundErrors = false;
    char errbuf[PCAP_ERRBUF_SIZE];

    QByteArray ba = filename.toLocal8Bit();

    pcap_t *pcap_data_file = pcap_open_offline(ba.data(), errbuf, PCAP_LINKTYPE_SOCKETCAN);
    if (!pcap_data_file) {
        return false;
    }

    pcap_pkthdr packetHeader;
    const char *packetData = (const char*)pcap_next(pcap_data_file, &packetHeader);
    while (packetData) {
        lineCounter++;
        if (lineCounter > 100) {
            qApp->processEvents();
            lineCounter = 0;
        }

        CommFrame thisFrame;
        thisFrame.setBus(0);

        // Timestamp
        long long timeStamp = packetHeader.ts.tv_sec * 1000000 + packetHeader.ts.tv_usec;
        if (0 == startTimestamp) {
            startTimestamp = timeStamp;
        }
        timeStamp -= startTimestamp;
        thisFrame.setTimeStamp(CommFrame::TimeStamp(0, timeStamp));

        // ID and extended frame format
        const quint32 can_id = qFromBigEndian<quint32>(packetData);
        if (can_id & 0x80000000) {
            thisFrame.setExtendedFrameFormat(true);
                thisFrame.setFrameId(0x1fffffff & can_id);
        } else {
            thisFrame.setExtendedFrameFormat(false);
            thisFrame.setFrameId(0x7ff & can_id);
        }

        // Frame type
        if (can_id & 0x20000000U) {
            thisFrame.setFrameType(CommFrame::ErrorFrame);
        } else if (can_id & 0x40000000U) {
            thisFrame.setFrameType(CommFrame::RemoteRequestFrame);
        } else {
            thisFrame.setFrameType(CommFrame::CANDataFrame);
        }

        // Direction - This isn't actually officially supported, but CAN Bus Debugger device logs set this byte to 1 to indicate a TX frame and 0 for RX
        quint8 direction = (quint8) *(packetData + 6);
        thisFrame.setReceived((direction != 1));

        // Data. A CAN FD frame is captured as 72 bytes (struct canfd_frame) instead of 16, and byte 5 holds
        // its flags: 0x01 = bit rate switch, 0x02 = error state indicator, 0x04 = FD frame (newer kernels).
        const quint8 fdFlags = (quint8) *(packetData + 5);
        const bool isFD = !(can_id & 0x60000000U) && ((packetHeader.caplen > 16) || (fdFlags & 0x04));
        int numBytes = (quint8) *(packetData + 4);
        if (numBytes > (isFD ? 64 : 8)) {
            numBytes = isFD ? 64 : 8;
        }
        if (numBytes > (int)packetHeader.caplen - 8) { // never read past the captured data
            numBytes = qMax(0, (int)packetHeader.caplen - 8);
        }
        QByteArray bytes(numBytes, 0);
        for (int d = 0; d < numBytes; d++) {
            bytes[d] = *(packetData + 8 + d);
        }
        thisFrame.setPayload(bytes);
        if (isFD) {
            thisFrame.setFlexibleDataRateFormat(true);
            thisFrame.setBitrateSwitch(fdFlags & 0x01);
            thisFrame.setErrorStateIndicator(fdFlags & 0x02);
        }
        frames->append(thisFrame);

        packetData = (const char*) pcap_next(pcap_data_file, &packetHeader);
    }
    pcap_close(pcap_data_file);
    pcap_data_file = NULL;
    return !foundErrors;
}

bool FrameFileIO::isWiresharkSocketCANFile(QString filename)
{
    char errbuf[PCAP_ERRBUF_SIZE];
    QByteArray ba = filename.toLocal8Bit();

    pcap_t *pcap_data_file = pcap_open_offline(ba.data(), errbuf, PCAP_LINKTYPE_SOCKETCAN);
    if (!pcap_data_file) {
        return false;
    }
    pcap_close(pcap_data_file);
    pcap_data_file = NULL;
    return true;
}

bool FrameFileIO::isIXXATCsvFile(QString filename)
{
    QFile inFile(filename);
    bool isMatch = true;

    if (!inFile.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        return false;
    }
    try
    {
        bool tableHeaderFound = false;
        // "Bus","No","Time","State","ID (hex)","DLC","Data (hex)","ASCII"
        // "USB-to-CAN V2 compact  CAN-1","1","00:00:00.083","      ","19D","8","40 00 3F FF 00 0E BD FF","@.?....."
        for (int lineCounter = 0; isMatch && lineCounter < 100; lineCounter++)
        {
            if (inFile.atEnd())
            {
                if (!tableHeaderFound)
                    isMatch = false;
                break;
            }

            QByteArray line = inFile.readLine().simplified();
            QStringList tokens = Utility::splitQuotedString(line);
            if (tokens.length() != 8)
                continue;

            if (!tableHeaderFound)
            {
                if (tokens[0] == "Bus" &&
                    tokens[1] == "No" &&
                    tokens[2] == "Time" &&
                    tokens[4] == "ID (hex)" &&
                    tokens[5] == "DLC" &&
                    tokens[6] == "Data (hex)")
                        tableHeaderFound = true;
            }
            else
            {
                bool isOk = false;

                // pkt ID / bus error
                tokens[4].toUInt(&isOk, 16);
                if (!isOk && tokens[4] != "Error") isMatch = false;
                // DLC
                uint dlc = tokens[5].toUInt(&isOk);
                if (!isOk) isMatch = false;
                // data
                QStringList data = tokens[6].split(" ");
                if (data.size() != dlc) isMatch = false;
            }
        }
    }
    catch (...)
    {
        isMatch = false;
    }

    inFile.close();
    return isMatch;
}

bool FrameFileIO::loadIXXATCsvFile(QString filename, QVector<CommFrame>* frames)
{
    QFile inFile(filename);
    bool isMatch = true;

    if (!inFile.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        return false;
    }
    try
    {
        // read out the header
        // Start Time  Thursday May 01 2025 10:47:15
        // Bitrate   500 kbit/s
        // Operating Mode  Std ErrDet TxPass
        // Driver Version  4.1.212.0

        uint64_t timeBase = 0;
        uint prevTime = 0;
        QByteArray timeStr = inFile.readLine().simplified();
        if (timeStr.startsWith("Start Time "))
        {
            QByteArrayList timeStrPieces = timeStr.split(' ');
            timeStrPieces.remove(0, 2);
            // Thursday May 01 2025 10:47:15
            QDateTime time = QDateTime::fromString(timeStrPieces.join(' '), "dddd MMMM dd yyyy HH:mm:ss");
            if (time.isValid())
                timeBase = time.toMSecsSinceEpoch();
            else
                qDebug() << "Cannot parse time: " << timeStrPieces.join(' ');
        }

        bool tableHeaderFound = false;
        // "Bus","No","Time","State","ID (hex)","DLC","Data (hex)","ASCII"
        // "USB-to-CAN V2 compact  CAN-1","1","00:00:00.083","      ","19D","8","40 00 3F FF 00 0E BD FF","@.?....."
        for (int lineCounter = 0; isMatch; lineCounter++)
        {
            if (inFile.atEnd())
            {
                if (!tableHeaderFound)
                    isMatch = false;
                break;
            }

            QByteArray line = inFile.readLine().simplified();
            QStringList tokens = Utility::splitQuotedString(line);
            if (tokens.length() != 8)
                continue;

            if (!tableHeaderFound)
            {
                if (lineCounter > 20)
                    isMatch = false;

                if (tokens[0] == "Bus" &&
                    tokens[1] == "No" &&
                    tokens[2] == "Time" &&
                    tokens[4] == "ID (hex)" &&
                    tokens[5] == "DLC" &&
                    tokens[6] == "Data (hex)")
                    tableHeaderFound = true;
            }
            else
            {
                CommFrame frame;
                bool isOk = false;

                // bus no
                uint busNo = 0;
                if (tokens[0].endsWith('1')) busNo = 1;
                if (tokens[0].endsWith('2')) busNo = 2;
                // time
                uint timeOffset = QTime::fromString(tokens[2], "HH:mm:ss.zzz").msecsSinceStartOfDay();
                // pkt ID / bus error
                if (tokens[4] == "Error") {
                    // what is it?!
                    qDebug() << line;
                    continue;
                }
                uint pktId = tokens[4].toUInt(&isOk, 16);
                if (!isOk) isMatch = false;
                // DLC
                uint dlc = tokens[5].toUInt(&isOk);
                if (!isOk) isMatch = false;
                // data
                QStringList data = tokens[6].split(" ");
                if (data.size() != dlc) isMatch = false;

                // timestamps may wrap ?!?!
                if (prevTime > timeOffset)
                    timeBase += prevTime;
                prevTime = timeOffset;

                frame.setFrameType(CommFrame::CANDataFrame);
                frame.setFrameId(pktId);
                frame.setReceived(true);
                frame.setBus(busNo);
                frame.setTimeStamp(CommFrame::TimeStamp(0,
                            (timeBase + timeOffset) * 1000u));

                QByteArray bytes(dlc,0);
                for (uint i = 0; i < dlc; i++)
                {
                    bytes[i] = data[i].toUInt(&isOk, 16);
                    if (!isOk) isMatch = false;
                }
                frame.setPayload(bytes);

                frames->append(frame);
            }
        }
    }
    catch (...)
    {
        isMatch = false;
    }

    inFile.close();
    return isMatch;
}

bool FrameFileIO::isCanWise(QString filename)
{
/*
EV NUM/ERR F/F ID     LEN R/D   D0  D1  D2  D3  D4  D5  D6  D7 TIMESTAMP  DD MM YYYY TIME
RX 0103662 EFF 18FFB306 8 HEX   00  FF  03  FF  3F  FC  03  FE 0310582008 07.05.2022 17:58:05.991 0030958140 0014920560
*/
    QFile inFile(filename);
    if (!inFile.open(QIODevice::ReadOnly | QIODevice::Text))
        return false;

    QByteArray headerLine = inFile.readLine();
    if (headerLine.startsWith("EV NUM/ERR F/F ID     LEN R/D   D0  D1  D2  D3  D4  D5  D6  D7")) {
        // header found
        //return true;
    }
    QRegularExpression lineRe(R"x((?'dir'[RT]X) (?'number'\d+) (?'ext'[ES]FF) (?'id'[\dA-F]+) (?'dlc'\d) HEX +(?'data'(?:[\dA-F]{2} +)+)(?'timestamp'\d+))x");
    if (lineRe.match(inFile.readLine()).hasMatch())
        return true;


    return false;
}

bool FrameFileIO::loadCanWise(QString filename, QVector<CommFrame>* frames)
{
    QFile inFile(filename);
    if (!inFile.open(QIODevice::ReadOnly | QIODevice::Text))
        return false;

    try
    {
        QRegularExpression lineRe(R"x((?'dir'[RT]X) (?'number'\d+) (?'ext'[ES]FF) (?'id'[\dA-F]+) (?'dlc'\d) HEX +(?'data'(?:[\dA-F]{2} +)+)(?'timestamp'\d+))x");
        QRegularExpression dataRe(R"x(([\dA-F]{2}))x");
        for (int lineCounter = 0; !inFile.atEnd(); lineCounter++)
        {
            if (lineCounter % 100 == 0) {
                qApp->processEvents();
            }

            auto line = lineRe.match(inFile.readLine());
            if (! line.hasMatch()) {
                if (lineCounter == 0) {
                    // skip the header
                    continue;
                }
                else {
                    qDebug("CANWise: Cannot read line %d", lineCounter);
                    return false;
                }
            }
            CommFrame frame;
            frame.setBus(0);
            frame.setReceived(line.captured("dir") != "TX");
            frame.setExtendedFrameFormat(line.captured("ext") == "EFF");
            frame.setFrameId(line.captured("id").toUInt(nullptr, 16));
            int dlc = line.captured("dlc").toInt();
            QByteArray frameData;
            for (auto & match : dataRe.globalMatch(line.captured("data"))) {
                frameData.append(match.captured().toUInt(nullptr, 16));
            }
            if (frameData.size() != dlc) throw std::logic_error("Wrong DLC");
            frame.setPayload(frameData);
            quint64 timeus = line.captured("timestamp").toULongLong();
            frame.setTimeStamp(CommFrame::TimeStamp(0, timeus));

            frames->append(frame);
        }
    }
    catch (...)
    {
        return false;
    }
    return true;
}

//CANedge/CANsub CSV: written by the CANsub's webCAN, the python-can-cansub plugin and the CANedge's mdf2csv
//converter (its <log>_CAN.csv). Semicolon separated, one header line:
//TimestampEpoch;BusChannel;ID;IDE;DLC;DataLength;Dir;EDL;BRS;ESI;RTR;DataBytes
//1733992158.000100;1;123;0;2;2;0;0;0;0;0;0001
//1733992158.002500;1;18FEF100;1;9;12;1;1;1;0;0;000102030405060708090A0B
//TimestampEpoch is Unix time in seconds with 6 decimals, BusChannel starts at 1, ID is hex, Dir is 0 = Rx, 1 = Tx,
//EDL/BRS/ESI are the CAN FD flags. Remote frames (RTR = 1) have the requested length in DataLength and no DataBytes.
static const char canSubCSVHeader[] = "TimestampEpoch;BusChannel;ID;IDE;DLC;DataLength;Dir;EDL;BRS;ESI;RTR;DataBytes";

//true if the first line of the file is the CANedge/CANsub CSV header (UTF-8 BOM and line end ignored)
static bool readCANsubCSVHeader(QFile &inFile)
{
    QByteArray line = inFile.readLine();
    if (line.startsWith("\xEF\xBB\xBF")) line.remove(0, 3);
    return line.trimmed().compare(canSubCSVHeader, Qt::CaseInsensitive) == 0;
}

//one CANedge/CANsub CSV row to a frame, false if the row can't be read or DataLength doesn't match DataBytes
static bool parseCANsubCSVRow(const QByteArray &line, CommFrame &frame)
{
    const QList<QByteArray> tokens = line.split(';');
    if (tokens.length() < 12) return false;

    //seconds and microseconds read separately, so the epoch timestamp keeps its full resolution
    const QList<QByteArray> stamp = tokens[0].split('.');
    bool ok = stamp.length() <= 2;
    bool fieldOk = false;
    const qint64 seconds = stamp[0].toLongLong(&fieldOk);
    ok = ok && fieldOk && seconds >= 0;
    qint64 micros = 0;
    if (stamp.length() == 2)
    {
        micros = stamp[1].left(6).leftJustified(6, '0').toLongLong(&fieldOk);
        ok = ok && fieldOk && micros >= 0;
    }
    const int channel = tokens[1].toInt(&fieldOk);
    ok = ok && fieldOk;
    const quint32 id = tokens[2].toUInt(&fieldOk, 16);
    ok = ok && fieldOk && id <= 0x1FFFFFFF;
    const int dataLength = tokens[5].toInt(&fieldOk);
    ok = ok && fieldOk && dataLength >= 0 && dataLength <= 64;
    if (!ok) return false;

    const bool remote = (tokens[10] == "1");
    const QByteArray hexData = tokens[11].trimmed();
    const QByteArray data = QByteArray::fromHex(hexData);
    if (!remote && (hexData.length() != dataLength * 2 || data.length() != dataLength)) return false;

    frame.setTimeStamp(CommFrame::TimeStamp(0, seconds * 1000000 + micros));
    frame.setBus(qMax(0, channel - 1)); //BusChannel starts at 1
    frame.setExtendedFrameFormat(tokens[3] == "1");
    frame.setFrameId(id);
    frame.setReceived(tokens[6] != "1");
    if (remote)
    {
        frame.setFrameType(CommFrame::RemoteRequestFrame);
        frame.setPayload(QByteArray(qMin(dataLength, 8), 0)); //the requested length, as the BLF loader does
    }
    else
    {
        frame.setFrameType(CommFrame::CANDataFrame);
        frame.setPayload(data);
        if (tokens[7] == "1")
        {
            frame.setFlexibleDataRateFormat(true);
            frame.setBitrateSwitch(tokens[8] == "1");
            frame.setErrorStateIndicator(tokens[9] == "1");
        }
    }
    return true;
}

bool FrameFileIO::isCANsubCSVFile(QString filename)
{
    QFile inFile(filename);
    if (!inFile.open(QIODevice::ReadOnly | QIODevice::Text)) return false;
    if (!readCANsubCSVHeader(inFile)) return false;

    while (!inFile.atEnd()) //the first data row, if there is one, has all 12 columns
    {
        const QByteArray line = inFile.readLine().trimmed();
        if (line.isEmpty()) continue;
        return line.count(';') >= 11;
    }
    return true;
}

bool FrameFileIO::loadCANsubCSVFile(QString filename, QVector<CommFrame>* frames)
{
    QFile inFile(filename);
    int lineCounter = 0;
    int skipped = 0;

    if (!inFile.open(QIODevice::ReadOnly | QIODevice::Text)) return false;
    if (!readCANsubCSVHeader(inFile)) return false;

    while (!inFile.atEnd())
    {
        lineCounter++;
        if (lineCounter > 100)
        {
            qApp->processEvents();
            lineCounter = 0;
        }

        const QByteArray line = inFile.readLine().trimmed();
        if (line.isEmpty()) continue;
        CommFrame frame;
        if (parseCANsubCSVRow(line, frame)) frames->append(frame);
        else skipped++;
    }
    if (skipped > 0) qWarning() << "CANedge/CANsub CSV:" << skipped << "rows skipped (unreadable, or DataLength not matching DataBytes)";
    return true;
}

//CAN FD data length code for a payload length
static int canSubCSVDlc(int length)
{
    if (length <= 8) return length;
    if (length <= 12) return 9;
    if (length <= 16) return 10;
    if (length <= 20) return 11;
    if (length <= 24) return 12;
    if (length <= 32) return 13;
    if (length <= 48) return 14;
    return 15;
}

bool FrameFileIO::saveCANsubCSVFile(QString filename, const QVector<CommFrame>* frames)
{
    QFile outFile(filename);
    int lineCounter = 0;

    if (!outFile.open(QIODevice::WriteOnly | QIODevice::Text)) return false;

    outFile.write(canSubCSVHeader);
    outFile.write("\n");

    for (const CommFrame &frame : *frames)
    {
        lineCounter++;
        if (lineCounter > 100)
        {
            qApp->processEvents();
            lineCounter = 0;
        }

        const CommFrame::FrameType type = frame.frameType();
        const bool remote = (type == CommFrame::RemoteRequestFrame);
        if (type != CommFrame::CANDataFrame && type != CommFrame::CANFDDataFrame && !remote) continue; //CAN frames only

        const QByteArray data = frame.payload();
        const bool fd = frame.hasFlexibleDataRateFormat();
        const qint64 micros = qMax<qint64>(0, frame.timeStamp().microSeconds());

        QByteArray row;
        row.append(QByteArray::number(micros / 1000000) + '.' + QByteArray::number(micros % 1000000).rightJustified(6, '0') + ';');
        row.append(QByteArray::number(frame.getBus() + 1) + ';');
        row.append(QByteArray::number(frame.frameId(), 16).toUpper().rightJustified(frame.hasExtendedFrameFormat() ? 8 : 3, '0') + ';');
        row.append(frame.hasExtendedFrameFormat() ? "1;" : "0;");
        row.append(QByteArray::number(canSubCSVDlc(int(data.length()))) + ';');
        row.append(QByteArray::number(data.length()) + ';');
        row.append(frame.isReceived() ? "0;" : "1;");
        row.append(fd ? "1;" : "0;");
        row.append(frame.hasBitrateSwitch() ? "1;" : "0;");
        row.append(frame.hasErrorStateIndicator() ? "1;" : "0;");
        row.append(remote ? "1;" : "0;");
        if (!remote) row.append(data.toHex().toUpper());
        row.append('\n');
        outFile.write(row);
    }
    outFile.close();
    return true;
}
