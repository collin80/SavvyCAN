#ifndef SIGNALPICKERDIALOG_H
#define SIGNALPICKERDIALOG_H

#include <QDialog>
#include "signalref.h"

class QDialogButtonBox;
class QLineEdit;
class QTreeWidget;
class QTreeWidgetItem;

//Choose one signal from the loaded DBC files: files > messages > signals, with a search box that matches
//signal names, message names and comments.
class SignalPickerDialog : public QDialog
{
    Q_OBJECT
public:
    explicit SignalPickerDialog(DBCHandler *handler, QWidget *parent = nullptr);

    void setCurrent(const SignalRef &ref);
    SignalRef selected() const;
    void setFilterText(const QString &text);
    int visibleSignalCount() const;

private:
    void populate();
    void applyFilter(const QString &text);
    void updateButtons();
    static SignalRef refFromItem(const QTreeWidgetItem *item);

    DBCHandler *dbcHandler;
    QLineEdit *search;
    QTreeWidget *tree;
    QDialogButtonBox *buttons;
};

#endif // SIGNALPICKERDIALOG_H
