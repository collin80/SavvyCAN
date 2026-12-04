#ifndef SIGNALPICKERDIALOG_H
#define SIGNALPICKERDIALOG_H

#include <QDialog>
#include <QTreeWidget>
#include "dashlayout.h"
#include "signalref.h"

class QDialogButtonBox;
class QLineEdit;

//The tree inside SignalTree: signals can be dragged out of it onto a dashboard page
class SignalTreeView : public QTreeWidget
{
    Q_OBJECT
public:
    using QTreeWidget::QTreeWidget;
    static SignalRef refFromItem(const QTreeWidgetItem *item);

protected:
    QStringList mimeTypes() const override;
    QMimeData *mimeData(const QList<QTreeWidgetItem *> &items) const override;
};

//The loaded DBC files' signals: files > messages > signals, with a search box that matches signal names, message
//names and comments. Used by the signal picker and by the Dashboard's Signals panel.
class SignalTree : public QWidget
{
    Q_OBJECT
public:
    explicit SignalTree(DBCHandler *handler, QWidget *parent = nullptr);

    void populate(); //again from the loaded DBC files, keeping the search
    void populateIfChanged(); //only when files, messages or signals were added or removed since
    void setDerivedSignals(const QList<DerivedSignal> &list); //listed under "Derived signals" (repopulates)
    static QString dbcSignature(DBCHandler *handler);

    void setFilterText(const QString &text);
    int visibleSignalCount() const;
    void setCurrent(const SignalRef &ref);
    SignalRef selected() const;            //the current item's signal
    QList<SignalRef> selectedSignals() const;
    void setDragEnabled(bool on);
    void setMultiSelect(bool on);
    //the "Derived signals" node; null when there are none
    QTreeWidgetItem *derivedItem() const;
    SignalTreeView *view() const { return tree; }

signals:
    void currentChanged();
    void activated(const SignalRef &ref); //double-clicked

private:
    void applyFilter(const QString &text);

    QString currentSignature() const;

    DBCHandler *dbcHandler;
    QLineEdit *search;
    SignalTreeView *tree;
    QString signature;
    QList<DerivedSignal> derivedList;
};

//Choose one signal from the loaded DBC files
class SignalPickerDialog : public QDialog
{
    Q_OBJECT
public:
    explicit SignalPickerDialog(DBCHandler *handler, QWidget *parent = nullptr);
    void setDerivedSignals(const QList<DerivedSignal> &list) { tree->setDerivedSignals(list); }

    void setCurrent(const SignalRef &ref) { tree->setCurrent(ref); }
    SignalRef selected() const { return tree->selected(); }
    void setFilterText(const QString &text) { tree->setFilterText(text); }
    int visibleSignalCount() const { return tree->visibleSignalCount(); }

private:
    void updateButtons();

    SignalTree *tree;
    QDialogButtonBox *buttons;
};

#endif // SIGNALPICKERDIALOG_H
