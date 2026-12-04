#ifndef MCPHOST_H
#define MCPHOST_H

#include <QString>
#include <functional>

class LogNotes;
class DBCFile;

/*
 * What the control tools need from the main window, so they do not reach into its private parts.
 * MainWindow implements it. None of these may open a dialog that waits for the user: an agent
 * is on the other end, and the request would hang until someone clicks.
 */
class McpHost
{
public:
    virtual ~McpHost() = default;

    virtual bool mcpCaptureRunning() const = 0;   //false while "Suspend Capturing" is on
    virtual void mcpSetCapture(bool running) = 0;
    virtual void mcpClearFrames() = 0;
    virtual void mcpSetInterpret(bool on) = 0;
    virtual void mcpFiltersChanged() = 0;          //the frame model's filters were changed: update the lists

    //Adds a marker at timeUs (frame time, as in the frame list). Returns false with *error set if
    //there is nothing to mark.
    virtual bool mcpAddMarker(qint64 timeUs, const QString &text, QString *error) = 0;
    //Frame time of the newest frame in the main window. False if it is empty.
    virtual bool mcpNewestFrameTime(qint64 *timeUs) const = 0;
    virtual const LogNotes &mcpLogNotes() const = 0;
    virtual QString mcpLoadedFileName() const = 0;
    virtual bool mcpUnsavedFrames() const = 0;
    //How many frames the main window held when they were last saved or loaded (into or from
    //mcpLoadedFileName()). -1 if they were cleared or edited (cropped) since.
    virtual int mcpSavedFrameCount() const = 0;

    //Loads a log into the main window, replacing what it holds. formatIndex is an index into
    //FrameFileIO::loadFilters() (0 = detect). Returns false with *error set on failure.
    virtual bool mcpLoadLog(const QString &path, int formatIndex, QString *error) = 0;
    //Saves the main window's frames (all, or only those the filters show). formatIndex is an index
    //into FrameFileIO::saveFilters(). *savedPath gets the file name used (an extension may be added).
    virtual bool mcpSaveLog(const QString &path, int formatIndex, bool filtered, QString *savedPath,
                            int *frameCount, QString *error) = 0;
    //Loads a DBC (or other signal definition) file and associates it with a bus (-1 = all).
    virtual DBCFile *mcpLoadDbc(const QString &path, int formatIndex, int bus, QString *error) = 0;

    //Asks the user whether an agent may send what is described (the one place a tool shows a dialog:
    //a non-modal one, answered later). answer(true) means go ahead; no answer in time means no.
    //Returns a function that withdraws the question (the request was cancelled); answer is not
    //called after that.
    virtual std::function<void()> mcpConfirmTransmit(const QString &what, std::function<void(bool)> answer) = 0;
};

#endif // MCPHOST_H
