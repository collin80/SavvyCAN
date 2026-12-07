#ifndef PASTELAYOUTDIALOG_H
#define PASTELAYOUTDIALOG_H

#include <QDialog>
#include <QTimer>
#include "dashimport.h"

class QDialogButtonBox;
class QLabel;
class QPlainTextEdit;
class QRadioButton;

//Paste Layout...: JSON from the clipboard or typed in (a whole .sdash, a page or a list of widgets, typically from an
//AI chat), checked and repaired by DashLayoutImport, with a report of every change before anything is applied.
//The result goes onto the dashboard as new pages, or replaces it.
class PasteLayoutDialog : public QDialog
{
    Q_OBJECT
public:
    //current: the dashboard's derived signals, which pasted widgets may name when added as pages
    PasteLayoutDialog(DBCHandler *handler, const QList<DerivedSignal> &current, QWidget *parent = nullptr);

    void setText(const QString &text); //and checks it at once
    QString text() const;
    void pasteFromClipboard();
    void check(); //what typing does, after a moment

    bool canApply() const { return ok; }
    bool replaceChosen() const;
    void setReplace(bool replace);
    //the dashboard's "obd2" poll set: the report says what Add as pages does with a pasted one
    void setCurrentPollSet(const QJsonObject &obd2);
    DashLayout result() const { return importer.layout(); }
    QString reportText() const;
    const DashLayoutImport &import() const { return importer; }

private:
    DBCHandler *dbcHandler;
    QList<DerivedSignal> currentDerived;
    QJsonObject currentPollSet;
    DashLayoutImport importer;
    bool ok = false;

    QPlainTextEdit *input;
    QPlainTextEdit *report;
    QRadioButton *addRadio;
    QRadioButton *replaceRadio;
    QDialogButtonBox *buttons;
    QTimer checkTimer;
};

#endif // PASTELAYOUTDIALOG_H
