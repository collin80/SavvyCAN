#include "mcptools.h"

#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStringList>
#include <algorithm>

#include "canframemodel.h"
#include "dbc/dbchandler.h"
#include "lognotes.h"
#include "mcpdispatcher.h"
#include "mcpfiles.h"
#include "mcpframetap.h"
#include "mcphost.h"

/*
 * Tools that change what SavvyCAN shows or holds: filters, clearing, interpret mode, capture on/off,
 * markers, and loading and saving logs and DBC files. They are refused unless the user allowed
 * control in Preferences. Files are limited to one folder (McpFileSandbox).
 */

namespace {

//Format names agents use, and the index of that format in FrameFileIO::loadFilters() / saveFilters().
struct Format { const char *name; int index; const char *what; };

const Format LoadFormats[] = {
    {"auto", 0, "detect"}, {"gvret", 1, "SavvyCAN/GVRET CSV"}, {"crtd", 2, "CRTD"}, {"busmaster", 3, "BusMaster"},
    {"microchip", 4, "Microchip"}, {"vector_trace", 5, "Vector trace"}, {"ixxat", 6, "IXXAT MiniLog"},
    {"cando", 7, "CAN-DO"}, {"vehiclespy", 8, "Vehicle Spy"}, {"candump", 9, "candump/Kayak"},
    {"lawicel", 10, "candump Lawicel"}, {"pcan", 11, "PCAN Viewer .trc"}, {"kvaser_dec", 12, "Kvaser decimal"},
    {"kvaser_hex", 13, "Kvaser hex"}, {"asc", 14, "CANalyzer ASCII"}, {"blf", 15, "CANalyzer BLF"},
    {"carbus", 16, "CARBUS Analyzer"}, {"canhacker", 17, "CANHacker"}, {"generic_csv", 18, "generic ID/data CSV"},
    {"cabana", 19, "Cabana"}, {"canopen", 20, "CANOpen Magic"}, {"tesla_ap", 21, "Tesla Autopilot snapshot"},
    {"clx000", 22, "CLX000"}, {"canserver", 23, "CANServer binary"}, {"pcap", 24, "Wireshark pcap"},
    {"pcap_socketcan", 25, "Wireshark SocketCAN"}, {"ixxat_csv", 26, "IXXAT CSV export"}, {"canwise", 27, "CANWise"},
};

const Format SaveFormats[] = {
    {"gvret", 0, "SavvyCAN/GVRET CSV, keeps log notes"}, {"crtd", 1, "CRTD"}, {"generic_csv", 2, "generic ID/data CSV"},
    {"busmaster", 3, "BusMaster"}, {"microchip", 4, "Microchip"}, {"vector_trace", 5, "Vector trace"},
    {"ixxat", 6, "IXXAT MiniLog"}, {"cando", 7, "CAN-DO"}, {"candump", 8, "candump"}, {"cabana", 9, "Cabana"},
    {"asc", 10, "CANalyzer ASCII"}, {"carbus", 11, "CARBUS Analyzer"}, {"pcan", 12, "PCAN Viewer .trc"},
};

template <size_t N>
QJsonArray formatNames(const Format (&formats)[N])
{
    QJsonArray names;
    for (const Format &f : formats) names.append(QString::fromLatin1(f.name));
    return names;
}

template <size_t N>
int formatIndex(const Format (&formats)[N], const QString &name)
{
    for (const Format &f : formats)
        if (name.compare(QLatin1String(f.name), Qt::CaseInsensitive) == 0) return f.index;
    return -1;
}

//error, plus where agents may look, unless the error is about that folder itself
QString fileError(const McpFileSandbox *files, const QString &error)
{
    if (error.contains("Preferences")) return error;
    return error + QString(" Agents may use files in %1 (list_files shows them).").arg(QDir::toNativeSeparators(files->root()));
}

QString idList(const QList<int> &ids, int max = 40)
{
    QStringList s;
    for (int i = 0; i < ids.size() && i < max; i++) s << QString::number(ids[i], 16).toUpper();
    if (ids.size() > max) s << QString("... %1 more").arg(ids.size() - max);
    return s.join(' ');
}

// ---------------------------------------------------------------- set_filters

McpToolResult setFilters(McpHost *host, CommFrameModel *model, const QJsonObject &args)
{
    const QMap<int, bool> *filters = model->getFiltersReference();
    const QMap<int, bool> *busFilters = model->getBusFiltersReference();

    auto readIds = [](const QJsonValue &v, QList<int> *out, QString *error) {
        for (const QJsonValue &x : v.toArray())
        {
            quint32 id;
            if (!McpFrameTap::parseId(x, &id))
            {
                *error = "Could not read an ID. Use numbers or hex strings like \"0x7E8\".";
                return false;
            }
            out->append(int(id));
        }
        return true;
    };
    QList<int> showOnly, show, hide;
    QString error;
    if (!readIds(args.value("show_only"), &showOnly, &error) || !readIds(args.value("show"), &show, &error)
        || !readIds(args.value("hide"), &hide, &error))
        return McpToolResult::error(error);

    QList<int> unknown;
    QList<QPair<int, bool>> changes;
    auto setId = [&](int id, bool on) {
        if (filters->contains(id)) changes.append({id, on});
        else if (!unknown.contains(id)) unknown.append(id);
    };

    if (args.value("show_all").toBool(false)) model->setAllFilters(true);
    if (args.contains("show_only"))
    {
        model->setAllFilters(false);
        for (int id : showOnly) setId(id, true);
    }
    for (int id : show) setId(id, true);
    for (int id : hide) setId(id, false);
    if (!changes.isEmpty()) model->setFilterStatesBatch(changes);

    QList<int> unknownBuses;
    auto setBuses = [&](const QJsonValue &v, bool on) {
        for (const QJsonValue &b : v.toArray())
        {
            if (busFilters->contains(b.toInt())) model->setBusFilterState(b.toInt(), on);
            else unknownBuses.append(b.toInt());
        }
    };
    setBuses(args.value("show_buses"), true);
    setBuses(args.value("hide_buses"), false);

    host->mcpFiltersChanged();

    QList<int> hidden;
    for (auto it = filters->constBegin(); it != filters->constEnd(); ++it)
        if (!it.value()) hidden.append(it.key());
    QList<int> hiddenBuses;
    for (auto it = busFilters->constBegin(); it != busFilters->constEnd(); ++it)
        if (!it.value()) hiddenBuses.append(it.key());

    QStringList out;
    out << QString("IDs shown=%1 of %2, frames shown=%3 of %4")
               .arg(filters->size() - hidden.size()).arg(filters->size()).arg(model->rowCount()).arg(model->totalFrameCount());
    if (!hidden.isEmpty()) out << "hidden IDs: " + idList(hidden);
    if (!hiddenBuses.isEmpty())
    {
        QStringList b;
        for (int x : hiddenBuses) b << QString::number(x);
        out << "hidden buses: " + b.join(' ');
    }
    if (!unknown.isEmpty())
        out << "not in the main window (no frames with these IDs yet), unchanged: " + idList(unknown);
    if (!unknownBuses.isEmpty())
    {
        QStringList b;
        for (int x : unknownBuses) b << QString::number(x);
        out << "no frames on these buses, unchanged: " + b.join(' ');
    }
    return McpToolResult::ok(out.join('\n'));
}

// ---------------------------------------------------------------- markers and notes

McpToolResult addMarker(McpHost *host, const QJsonObject &args)
{
    const QString text = args.value("text").toString().trimmed();
    if (text.isEmpty()) return McpToolResult::error("text is empty");

    qint64 timeUs;
    if (args.contains("time"))
        timeUs = qRound64(args.value("time").toDouble() * 1000000.0);
    else if (!host->mcpNewestFrameTime(&timeUs))
        return McpToolResult::error("There are no frames in the main window to mark yet.");

    QString error;
    if (!host->mcpAddMarker(timeUs, text, &error)) return McpToolResult::error(error);
    return McpToolResult::ok(QString("Marker \"%1\" added at t=%2 s").arg(text, LogNotes::formatSeconds(timeUs)));
}

McpToolResult getLogNotes(McpHost *host)
{
    const LogNotes &n = host->mcpLogNotes();
    QStringList out;
    const QString file = host->mcpLoadedFileName();
    out << "log: " + (file.isEmpty() ? QString("(live capture, not saved)") : file)
               + (host->mcpUnsavedFrames() ? " (has unsaved frames)" : "");
    auto field = [&out](const char *name, const QString &v) {
        if (!v.trimmed().isEmpty()) out << QString("%1: %2").arg(QLatin1String(name), v.trimmed());
    };
    field("title", n.title);
    field("author", n.author);
    field("tags", n.tags.join(", "));
    field("system", n.system);
    field("setup", n.setup);
    field("scenario", n.scenario);
    field("observations", n.observations);
    if (!n.buses.isEmpty()) out << "buses: " + n.buses.join("; ");
    if (!n.dbcFiles.isEmpty()) out << "dbc files: " + n.dbcFiles.join("; ");
    out << QString("markers=%1 (t= is frame time in seconds, as in get_frames)").arg(n.markers.size());
    for (const LogMarker &m : n.markers) out << QString("t=%1 %2").arg(LogNotes::formatSeconds(m.timeUs), m.text);
    return McpToolResult::ok(out.join('\n'));
}

// ---------------------------------------------------------------- files

McpToolResult listFiles(const McpFileSandbox *files, const QJsonObject &args)
{
    QString dir, error;
    if (!files->resolve(args.value("folder").toString(), McpFileSandbox::ExistingFolder, &dir, &error))
        return McpToolResult::error(fileError(files, error));

    const QString pattern = args.value("pattern").toString();
    const bool recursive = args.value("recursive").toBool(false);
    const int limit = args.value("limit").toInt(200);

    QStringList nameFilters;
    if (!pattern.isEmpty()) nameFilters = pattern.split(QRegularExpression("[;, ]+"), Qt::SkipEmptyParts);

    struct Item { QString path; qint64 size; QDateTime modified; bool isDir; };
    QVector<Item> items;
    QDirIterator it(dir, nameFilters, QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot,
                    recursive ? QDirIterator::Subdirectories : QDirIterator::NoIteratorFlags);
    int total = 0;
    while (it.hasNext())
    {
        it.next();
        const QFileInfo fi = it.fileInfo();
        if (recursive && fi.isDir()) continue; //their files are listed
        total++;
        if (items.size() < limit) items.append({files->display(fi.absoluteFilePath()), fi.size(), fi.lastModified(), fi.isDir()});
    }
    std::sort(items.begin(), items.end(), [](const Item &a, const Item &b) {
        if (a.isDir != b.isDir) return a.isDir;
        return a.path.compare(b.path, Qt::CaseInsensitive) < 0;
    });

    QStringList out;
    out << QString("folder=%1 entries=%2%3 (paths are relative to the agent folder %4)")
               .arg(files->display(dir)).arg(total)
               .arg(total > limit ? QString(" (showing first %1)").arg(limit) : QString())
               .arg(QDir::toNativeSeparators(files->root()));
    for (const Item &i : items)
    {
        if (i.isDir) out << i.path + "/";
        else out << QString("%1  %2 bytes  %3").arg(i.path).arg(i.size).arg(i.modified.toString("yyyy-MM-dd HH:mm"));
    }
    if (items.isEmpty()) out << "(empty)";
    return McpToolResult::ok(out.join('\n'));
}

//What was lost when the main window's frames were thrown away, as a sentence starting with a
//space, or "" if they were all saved. n is how many frames it held.
QString lostFramesNote(McpHost *host, qint64 n)
{
    if (n <= 0 || !host->mcpUnsavedFrames()) return QString();
    const QString file = host->mcpLoadedFileName();
    const qint64 saved = host->mcpSavedFrameCount();
    if (file.isEmpty())
        return QString(" None of them had been saved.");
    if (saved >= 0 && n > saved)
        return QString(" %1 of them arrived after the last save or load (%2) and had not been saved; the other %3 are in that file.")
            .arg(n - saved).arg(file).arg(saved);
    return QString(" They had changed since the last save or load (%1), and the changes had not been saved.").arg(file);
}

McpToolResult loadLog(McpHost *host, CommFrameModel *model, const McpFileSandbox *files, const QJsonObject &args)
{
    QString path, error;
    if (!files->resolve(args.value("path").toString(), McpFileSandbox::ExistingFile, &path, &error))
        return McpToolResult::error(fileError(files, error));
    const int format = formatIndex(LoadFormats, args.value("format").toString("auto"));

    const qint64 before = model->totalFrameCount();
    const QString lost = lostFramesNote(host, before);
    if (!host->mcpLoadLog(path, format, &error)) return McpToolResult::error(error);

    QString text = QString("Loaded %1: %2 frames, %3 IDs. Use get_id_summary or get_frames with source=capture.")
                       .arg(files->display(path)).arg(model->totalFrameCount()).arg(model->getFiltersReference()->size());
    if (!lost.isEmpty()) text += QString(" It replaced the %1 frames that were in the main window.").arg(before) + lost;
    if (!host->mcpLogNotes().markers.isEmpty() || host->mcpLogNotes().hasUserFields())
        text += " The log has notes: get_log_notes.";
    return McpToolResult::ok(text);
}

McpToolResult saveLog(McpHost *host, CommFrameModel *model, const McpFileSandbox *files, const QJsonObject &args)
{
    QString path, error;
    if (!files->resolve(args.value("path").toString(), McpFileSandbox::NewFile, &path, &error))
        return McpToolResult::error(fileError(files, error));
    const int format = formatIndex(SaveFormats, args.value("format").toString("gvret"));
    if (QFileInfo::exists(path) && !args.value("overwrite").toBool(false))
        return McpToolResult::error(QString("%1 already exists. Pass overwrite=true to replace it, or pick another name.")
                                        .arg(files->display(path)));
    if (model->totalFrameCount() == 0) return McpToolResult::error("There are no frames in the main window to save.");

    QString saved;
    int count = 0;
    if (!host->mcpSaveLog(path, format, args.value("filtered").toBool(false), &saved, &count, &error))
        return McpToolResult::error(error);
    return McpToolResult::ok(QString("Saved %1 frames to %2").arg(count).arg(files->display(saved)));
}

McpToolResult loadDbc(McpHost *host, const McpFileSandbox *files, const QJsonObject &args)
{
    QString path, error;
    if (!files->resolve(args.value("path").toString(), McpFileSandbox::ExistingFile, &path, &error))
        return McpToolResult::error(fileError(files, error));

    const QString suffix = QFileInfo(path).suffix().toLower();
    const int format = suffix == "json" ? 1 : (suffix == "csv" ? 2 : 0);
    const int bus = args.value("bus").toInt(-1);
    DBCFile *file = host->mcpLoadDbc(path, format, bus, &error);
    if (!file) return McpToolResult::error(error);
    return McpToolResult::ok(QString("Loaded %1 for %2: %3 messages. list_dbc_messages shows them.")
                                 .arg(file->getFilename(), bus < 0 ? QString("all buses") : QString("bus %1").arg(bus))
                                 .arg(file->messageHandler ? file->messageHandler->getCount() : 0));
}

QJsonObject schema(const QJsonObject &props, const QJsonArray &required = QJsonArray())
{
    QJsonObject s{{"type", "object"}, {"properties", props}, {"additionalProperties", false}};
    if (!required.isEmpty()) s.insert("required", required);
    return s;
}

QJsonObject idArray(const QString &description)
{
    return QJsonObject{{"type", "array"}, {"items", QJsonObject{{"type", QJsonArray{"integer", "string"}}}},
                       {"description", description}};
}

} // namespace

void registerMcpControlTools(McpDispatcher &dispatcher, McpHost *host, CommFrameModel *model, McpFileSandbox *files)
{
    // ---- read-only helpers that go with the control tools

    dispatcher.registerTool(McpTool{
        "get_log_notes", "Log notes and markers",
        "The notes of the log in the main window (title, system, setup, scenario, observations) and its markers "
        "with their frame times. Markers often say what the user was doing at that moment.",
        schema(QJsonObject()), true,
        [host](const QJsonObject &) { return getLogNotes(host); }});

    dispatcher.registerTool(McpTool{
        "list_files", "List log and DBC files",
        "Files in the folder agents may load from and save to, with size and date. Paths are relative to that folder.",
        schema(QJsonObject{
            {"folder", QJsonObject{{"type", "string"}, {"description", "Subfolder to list. Default: the folder itself."}}},
            {"pattern", QJsonObject{{"type", "string"}, {"description", "Only names matching, e.g. \"*.dbc\" or \"*.csv *.asc\"."}}},
            {"recursive", QJsonObject{{"type", "boolean"}, {"description", "Include subfolders."}}},
            {"limit", QJsonObject{{"type", "integer"}, {"minimum", 1}, {"maximum", 2000}, {"description", "Most entries. Default 200."}}}}),
        true,
        [files](const QJsonObject &args) { return listFiles(files, args); }});

    // ---- control

    dispatcher.registerTool(McpTool{
        "set_filters", "Show or hide IDs",
        "Changes which frame IDs and buses the main window shows (the filter list on its left). Applied in "
        "this order: show_all, show_only, show, hide, then the bus lists. Filters only change what the user "
        "sees in the list; these tools always see every frame.",
        schema(QJsonObject{
            {"show_all", QJsonObject{{"type", "boolean"}, {"description", "Show every ID first."}}},
            {"show_only", idArray("Hide every ID except these.")},
            {"show", idArray("Show these IDs.")},
            {"hide", idArray("Hide these IDs.")},
            {"show_buses", QJsonObject{{"type", "array"}, {"items", QJsonObject{{"type", "integer"}}}, {"description", "Show frames from these buses."}}},
            {"hide_buses", QJsonObject{{"type", "array"}, {"items", QJsonObject{{"type", "integer"}}}, {"description", "Hide frames from these buses."}}}}),
        false,
        [host, model](const QJsonObject &args) { return setFilters(host, model, args); }});

    dispatcher.registerTool(McpTool{
        "clear_frames", "Clear the frame list",
        "Removes every frame from the main window, as its Clear Frames button does. Unsaved frames are lost; "
        "save_log them first if they matter. The live record agents read (get_frames) is not affected.",
        schema(QJsonObject()), false,
        [host, model](const QJsonObject &) {
            const qint64 n = model->totalFrameCount();
            const QString lost = lostFramesNote(host, n);
            host->mcpClearFrames();
            return McpToolResult::ok(QString("Cleared %1 frames.").arg(n) + lost);
        }});

    dispatcher.registerTool(McpTool{
        "set_interpret", "Interpret frames",
        "Turns the main window's Interpret Frames option on or off, which decodes frames with the loaded DBC files in the list.",
        schema(QJsonObject{{"on", QJsonObject{{"type", "boolean"}}}}, QJsonArray{"on"}), false,
        [host](const QJsonObject &args) {
            host->mcpSetInterpret(args.value("on").toBool());
            return McpToolResult::ok(args.value("on").toBool() ? "Interpret frames is on." : "Interpret frames is off.");
        }});

    dispatcher.registerTool(McpTool{
        "set_capture", "Suspend or resume capture",
        "Suspends or resumes capturing into the main window (its Suspend Capturing button). While suspended, "
        "the connections stop delivering frames, including to get_frames.",
        schema(QJsonObject{{"running", QJsonObject{{"type", "boolean"}, {"description", "true to capture, false to suspend."}}}},
               QJsonArray{"running"}),
        false,
        [host](const QJsonObject &args) {
            const bool run = args.value("running").toBool();
            if (host->mcpCaptureRunning() == run)
                return McpToolResult::ok(run ? "Capture was already running." : "Capture was already suspended.");
            host->mcpSetCapture(run);
            return McpToolResult::ok(run ? "Capture resumed." : "Capture suspended.");
        }});

    dispatcher.registerTool(McpTool{
        "add_marker", "Add a marker",
        "Adds a marker to the log notes, shown in SavvyCAN's notes panel and saved with the log. Use it to "
        "note what happened when, e.g. \"brake pressed\".",
        schema(QJsonObject{
                   {"text", QJsonObject{{"type", "string"}}},
                   {"time", QJsonObject{{"type", "number"},
                                        {"description", "Frame time in seconds (the t= of get_frames). Default: the newest frame."}}}},
               QJsonArray{"text"}),
        false,
        [host](const QJsonObject &args) { return addMarker(host, args); }});

    QString loadFormatHelp, saveFormatHelp;
    for (const Format &f : LoadFormats) loadFormatHelp += QString("%1 (%2), ").arg(f.name, f.what);
    for (const Format &f : SaveFormats) saveFormatHelp += QString("%1 (%2), ").arg(f.name, f.what);
    loadFormatHelp.chop(2);
    saveFormatHelp.chop(2);

    dispatcher.registerTool(McpTool{
        "load_log", "Load a log file",
        "Loads a log file into the main window, replacing the frames it holds, as File > Load Log File does. "
        "The path is relative to the agent file folder (see list_files).",
        schema(QJsonObject{
                   {"path", QJsonObject{{"type", "string"}}},
                   {"format", QJsonObject{{"type", "string"}, {"enum", formatNames(LoadFormats)},
                                          {"description", "File format. Default auto. " + loadFormatHelp}}}},
               QJsonArray{"path"}),
        false,
        [host, model, files](const QJsonObject &args) { return loadLog(host, model, files, args); }});

    dispatcher.registerTool(McpTool{
        "save_log", "Save the frames to a file",
        "Saves the main window's frames to a log file in the agent file folder, with the log notes and markers "
        "when the format keeps them.",
        schema(QJsonObject{
                   {"path", QJsonObject{{"type", "string"}, {"description", "File name, relative to the agent file folder."}}},
                   {"format", QJsonObject{{"type", "string"}, {"enum", formatNames(SaveFormats)},
                                          {"description", "File format. Default gvret. " + saveFormatHelp}}},
                   {"filtered", QJsonObject{{"type", "boolean"}, {"description", "Only the frames the filters show. Default false: all."}}},
                   {"overwrite", QJsonObject{{"type", "boolean"}, {"description", "Replace the file if it exists. Default false."}}}},
               QJsonArray{"path"}),
        false,
        [host, model, files](const QJsonObject &args) { return saveLog(host, model, files, args); }});

    dispatcher.registerTool(McpTool{
        "load_dbc", "Load a DBC file",
        "Loads a DBC file (or Tesla JSON / signal CSV) from the agent file folder, adding it to the DBC files in use.",
        schema(QJsonObject{
                   {"path", QJsonObject{{"type", "string"}}},
                   {"bus", QJsonObject{{"type", "integer"}, {"minimum", -1},
                                       {"description", "Bus the file applies to. Default -1: all buses."}}}},
               QJsonArray{"path"}),
        false,
        [host, files](const QJsonObject &args) { return loadDbc(host, files, args); }});
}
