#ifndef MESSAGEPICKERDIALOG_H
#define MESSAGEPICKERDIALOG_H

#include <QDialog>
#include "signalref.h"

class DBCHandler;
class QComboBox;
class QDialogButtonBox;
class QLabel;
class QLineEdit;
class QTreeWidget;

//Choose a message for a raw message or message rate widget: from the loaded DBC files, from the frames captured
//so far, or by typing its ID. A message needs no DBC, which is the point on an unknown bus.
class MessagePickerDialog : public QDialog
{
    Q_OBJECT
public:
    //seen: messages in the frame list (ID and bus), listed whether or not a DBC has them
    MessagePickerDialog(DBCHandler *handler, const QList<MessageRef> &seen, int numBuses, QWidget *parent = nullptr);

    void setCurrent(const MessageRef &ref);
    MessageRef selected() const; //from the ID box and bus box; not set when the ID isn't a valid one
    void setFilterText(const QString &text);
    int visibleCount() const;
    int count() const;
    QLineEdit *idEdit() const { return idBox; }

    //"123", "0x123" or "18FEF100" as an ID; false when it isn't hex or is past 29 bits
    static bool parseId(const QString &text, quint32 *id);

private:
    void populate(DBCHandler *handler, const QList<MessageRef> &seen);
    void applyFilter(const QString &text);
    void itemChosen();
    void updateButtons();

    QLineEdit *search;
    QTreeWidget *tree;
    QLineEdit *idBox;
    QComboBox *busBox;
    QLabel *nameLabel;
    QDialogButtonBox *buttons;
};

#endif // MESSAGEPICKERDIALOG_H
