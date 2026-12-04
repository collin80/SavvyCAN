#ifndef DASHBOARDWINDOW_H
#define DASHBOARDWINDOW_H

#include <QDialog>
#include <QElapsedTimer>
#include <QTimer>
#include <QVector>
#include <functional>
#include "can_structs.h"
#include "dashlayout.h"

class QAction;
class QLabel;
class QSplitter;
class QTabWidget;
class DashboardCanvas;
class DashWidget;
class SignalHub;
class SignalTree;

//RE Tools > Dashboard: DBC signals as values, gauges, bars, lamps and graphs laid out on pages, saved to and
//opened from .sdash files. Knows nothing about MainWindow: frames come in through updatedFrames() and help
//through a callback.
class DashboardWindow : public QDialog
{
    Q_OBJECT
public:
    DashboardWindow(const QVector<CommFrame> *frames, DBCHandler *handler, int numBuses, QWidget *parent = nullptr);
    ~DashboardWindow() override;

    void setHelpCallback(std::function<void()> callback) { helpCallback = std::move(callback); }

    bool openFile(const QString &path, QString *error);
    bool saveFile(const QString &path, QString *error);
    DashLayout currentLayout() const; //what saving would write
    void setDashLayout(const DashLayout &layout);

    //widgets on the current page
    DashWidget *addWidget(DashWidgetConfig config); //placed in the first free space when it overlaps
    DashWidget *addValueForSignal(const SignalRef &ref);
    DashWidget *addWidgetForSignal(const QString &type, const SignalRef &ref); //default size, first free space
    //widgets on any page
    DashWidget *duplicateWidget(DashWidget *widget);
    //what OK in Properties does; a new type replaces the widget, and the one now in its place is returned
    DashWidget *applyConfig(DashWidget *widget, const DashWidgetConfig &config);
    void removeWidget(DashWidget *widget);
    void stepAnimations(qint64 ms); //what the animation timer does, about 30 times a second

    //pages
    int pageCount() const;
    int currentPage() const;
    void setCurrentPage(int index);
    DashboardCanvas *canvas() const; //the current page
    DashboardCanvas *canvasAt(int index) const;
    DashboardCanvas *addPage(const QString &name = QString()); //at the end, made current
    bool removePage(int index); //not the last one
    void renamePage(int index, const QString &name);
    void movePage(int from, int to);

    //what dropping signals from the Signals panel does: onto a graph, add them as lines; elsewhere, one value each
    void dropSignals(DashboardCanvas *page, const QList<SignalRef> &refs, const QPoint &cell);
    void dropSignalsOn(DashWidget *widget, const QList<SignalRef> &refs);

    void setEditMode(bool on);
    bool isEditMode() const { return editing; }
    void setSignalsPanelVisible(bool on);
    bool isSignalsPanelVisible() const;
    SignalTree *signalsPanel() const { return signalTree; }
    void toggleFullScreen();

    bool isDirty() const { return dirty; }
    bool isPaused() const { return paused; }
    void setPaused(bool pause);
    QString fileName() const { return filePath; }
    QString statusText() const;

    SignalHub *signalHub() const { return hub; }

    static constexpr int RefreshMs = 500;  //stale state, graphs and DBC changes
    static constexpr int AnimationMs = 33; //gauge needles and bars easing to new values

public slots:
    void updatedFrames(int numFrames); //MainWindow::framesUpdated

protected:
    void hideEvent(QHideEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void showEvent(QShowEvent *event) override;

private slots:
    void newDashboard();
    void openDashboard();
    bool saveDashboard();
    bool saveDashboardAs();
    void addOfType(const QString &type);
    void editWidget(DashWidget *widget);
    void refresh();
    void updateStatus();
    void pageMenu(const QPoint &pos);
    void askRenamePage(int index);
    void askRemovePage(int index);

private:
    DashWidget *createWidget(const DashWidgetConfig &config, DashboardCanvas *page);
    DashboardCanvas *createPage(const DashPage &page, int index = -1);
    DashboardCanvas *canvasOf(DashWidget *widget) const;
    QList<DashWidget *> allWidgets() const;
    bool maybeSave();
    void setDirty(bool isDirty);
    void updateTitle();
    void reloadValues();
    void repaintWidgets();

    const QVector<CommFrame> *modelFrames;
    DBCHandler *dbcHandler;
    int numBuses;
    SignalHub *hub;
    DashLayout layout; //file-level settings this version doesn't know are kept here and written back
    QString filePath;
    bool dirty = false;
    bool paused = false;
    bool editing = false;
    bool reloadPending = false;
    QString openError;

    QSplitter *splitter;
    QWidget *signalPanel;
    SignalTree *signalTree;
    QTabWidget *tabs;
    QLabel *statusLabel;
    QAction *pauseAction;
    QAction *editAction;
    QAction *signalsAction;
    QAction *fullScreenAction;
    QTimer refreshTimer;
    QTimer animationTimer;
    QElapsedTimer animationClock;
    std::function<void()> helpCallback;
};

#endif // DASHBOARDWINDOW_H
