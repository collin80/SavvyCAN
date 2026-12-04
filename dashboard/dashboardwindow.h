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
class QScrollArea;
class DashboardCanvas;
class DashWidget;
class SignalHub;

//RE Tools > Dashboard: values of DBC signals laid out on a page, saved to and opened from .sdash files.
//Knows nothing about MainWindow: frames come in through updatedFrames() and help through a callback.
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

    DashWidget *addWidget(DashWidgetConfig config); //placed in the first free space when it overlaps
    DashWidget *addValueForSignal(const SignalRef &ref);
    DashWidget *addWidgetForSignal(const QString &type, const SignalRef &ref); //default size, first free space
    DashWidget *duplicateWidget(DashWidget *widget);
    //what OK in Properties does; a new type replaces the widget, and the one now in its place is returned
    DashWidget *applyConfig(DashWidget *widget, const DashWidgetConfig &config);
    void stepAnimations(qint64 ms); //what the animation timer does, about 30 times a second
    void removeWidget(DashWidget *widget);

    bool isDirty() const { return dirty; }
    bool isPaused() const { return paused; }
    void setPaused(bool pause);
    QString fileName() const { return filePath; }
    QString statusText() const;

    SignalHub *signalHub() const { return hub; }
    DashboardCanvas *canvas() const { return pageCanvas; }

    static constexpr int RefreshMs = 500; //stale state and DBC changes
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

private:
    DashWidget *createWidget(const DashWidgetConfig &config);
    bool maybeSave();
    void setDirty(bool isDirty);
    void updateTitle();
    void reloadValues();
    void repaintWidgets();

    const QVector<CommFrame> *modelFrames;
    DBCHandler *dbcHandler;
    int numBuses;
    SignalHub *hub;
    DashLayout layout; //pages and settings this version doesn't show are kept here and written back
    QString filePath;
    bool dirty = false;
    bool paused = false;
    bool reloadPending = false;
    QString openError;

    DashboardCanvas *pageCanvas;
    QScrollArea *scroll;
    QLabel *statusLabel;
    QAction *pauseAction;
    QTimer refreshTimer;
    QTimer animationTimer;
    QElapsedTimer animationClock;
    std::function<void()> helpCallback;
};

#endif // DASHBOARDWINDOW_H
