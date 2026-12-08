#include "messagepickerdialog.h"
#include "dbc/dbchandler.h"
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMap>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace {
enum Column { IdColumn, NameColumn, SeenColumn };
constexpr int IdRole = Qt::UserRole;
constexpr int BusRole = Qt::UserRole + 1; //the only bus it was seen on; -1 for several or none
}

MessagePickerDialog::MessagePickerDialog(DBCHandler *handler, const QList<MessageRef> &seen, int numBuses,
                                         QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Choose a Message"));
    resize(560, 460);
    auto *layout = new QVBoxLayout(this);
    search = new QLineEdit(this);
    search->setPlaceholderText(tr("Search IDs and names"));
    search->setClearButtonEnabled(true);
    layout->addWidget(search);

    tree = new QTreeWidget(this);
    tree->setColumnCount(3);
    tree->setHeaderLabels({tr("ID"), tr("Name (DBC)"), tr("Seen on")});
    tree->setRootIsDecorated(false);
    tree->setSortingEnabled(true);
    tree->header()->setSectionResizeMode(NameColumn, QHeaderView::Stretch);
    layout->addWidget(tree, 1);

    auto *form = new QFormLayout();
    idBox = new QLineEdit(this);
    idBox->setPlaceholderText(tr("hex, such as 1A0 or 18FEF100"));
    form->addRow(tr("ID (hex):"), idBox);
    busBox = new QComboBox(this);
    busBox->addItem(tr("Any bus"), -1);
    int buses = std::max(numBuses, 1);
    for (const MessageRef &ref : seen) buses = std::max(buses, ref.bus + 1);
    for (int b = 0; b < buses; b++) busBox->addItem(tr("Bus %1 only").arg(b), b);
    form->addRow(tr("Bus:"), busBox);
    nameLabel = new QLabel(this);
    nameLabel->setWordWrap(true);
    form->addRow(QString(), nameLabel);
    layout->addLayout(form);

    buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(search, &QLineEdit::textChanged, this, &MessagePickerDialog::applyFilter);
    connect(tree, &QTreeWidget::currentItemChanged, this, &MessagePickerDialog::itemChosen);
    connect(tree, &QTreeWidget::itemDoubleClicked, this, [this]() {
        if (selected().isValid()) accept();
    });
    connect(idBox, &QLineEdit::textChanged, this, &MessagePickerDialog::updateButtons);

    populate(handler, seen);
    updateButtons();
}

bool MessagePickerDialog::parseId(const QString &text, quint32 *id)
{
    QString t = text.trimmed();
    if (t.startsWith("0x", Qt::CaseInsensitive)) t = t.mid(2);
    if (t.isEmpty() || t.size() > 8) return false;
    bool ok = false;
    const qulonglong value = t.toULongLong(&ok, 16);
    if (!ok || value > 0x1FFFFFFF) return false;
    if (id) *id = quint32(value);
    return true;
}

void MessagePickerDialog::populate(DBCHandler *handler, const QList<MessageRef> &seen)
{
    struct Row
    {
        QString name;
        QList<int> buses;
    };
    QMap<quint32, Row> list;
    if (handler)
    {
        for (int i = 0; i < handler->getFileCount(); i++)
        {
            DBCFile *file = handler->getFileByIdx(i);
            if (!file || !file->messageHandler) continue;
            for (DBC_MESSAGE *msg : file->messageHandler->getMsgsAsList())
            {
                if (!msg) continue;
                Row &row = list[msg->ID & 0x1FFFFFFF];
                if (row.name.isEmpty()) row.name = msg->name;
            }
        }
    }
    for (const MessageRef &ref : seen)
    {
        if (!ref.isValid()) continue;
        Row &row = list[ref.id];
        if (ref.bus >= 0 && !row.buses.contains(ref.bus)) row.buses.append(ref.bus);
    }

    tree->setSortingEnabled(false);
    for (auto it = list.constBegin(); it != list.constEnd(); ++it)
    {
        auto *item = new QTreeWidgetItem(tree);
        item->setText(IdColumn, MessageRef::of(it.key()).idText());
        item->setText(NameColumn, it->name);
        QList<int> buses = it->buses;
        std::sort(buses.begin(), buses.end());
        QStringList busText;
        for (int b : buses) busText << QString::number(b);
        item->setText(SeenColumn, buses.isEmpty() ? QString() : tr("bus %1").arg(busText.join(", ")));
        item->setData(IdColumn, IdRole, qint64(it.key()));
        item->setData(IdColumn, BusRole, buses.size() == 1 ? buses.first() : -1);
    }
    tree->setSortingEnabled(true);
    tree->sortByColumn(IdColumn, Qt::AscendingOrder);
    tree->resizeColumnToContents(IdColumn);
}

void MessagePickerDialog::applyFilter(const QString &text)
{
    const QString t = text.trimmed();
    for (int i = 0; i < tree->topLevelItemCount(); i++)
    {
        QTreeWidgetItem *item = tree->topLevelItem(i);
        const bool match = t.isEmpty() || item->text(IdColumn).contains(t, Qt::CaseInsensitive)
                           || item->text(NameColumn).contains(t, Qt::CaseInsensitive);
        item->setHidden(!match);
    }
}

void MessagePickerDialog::setFilterText(const QString &text)
{
    search->setText(text);
}

int MessagePickerDialog::visibleCount() const
{
    int n = 0;
    for (int i = 0; i < tree->topLevelItemCount(); i++) n += tree->topLevelItem(i)->isHidden() ? 0 : 1;
    return n;
}

int MessagePickerDialog::count() const
{
    return tree->topLevelItemCount();
}

void MessagePickerDialog::itemChosen()
{
    QTreeWidgetItem *item = tree->currentItem();
    if (!item) return;
    const quint32 id = quint32(item->data(IdColumn, IdRole).toLongLong());
    idBox->setText(MessageRef::of(id).idText().mid(2));
    //seen on one bus only: that bus; otherwise leave the bus box as it is
    const int bus = item->data(IdColumn, BusRole).toInt();
    if (bus >= 0 && busBox->findData(bus) >= 0) busBox->setCurrentIndex(busBox->findData(bus));
}

void MessagePickerDialog::setCurrent(const MessageRef &ref)
{
    if (!ref.isValid()) return;
    for (int i = 0; i < tree->topLevelItemCount(); i++)
    {
        QTreeWidgetItem *item = tree->topLevelItem(i);
        if (quint32(item->data(IdColumn, IdRole).toLongLong()) != ref.id) continue;
        tree->setCurrentItem(item);
        break;
    }
    idBox->setText(ref.idText().mid(2));
    if (busBox->findData(ref.bus) < 0) busBox->addItem(tr("Bus %1 only").arg(ref.bus), ref.bus);
    busBox->setCurrentIndex(busBox->findData(ref.bus));
}

MessageRef MessagePickerDialog::selected() const
{
    quint32 id = 0;
    if (!parseId(idBox->text(), &id)) return MessageRef();
    return MessageRef::of(id, busBox->currentData().toInt());
}

void MessagePickerDialog::updateButtons()
{
    quint32 id = 0;
    const bool ok = parseId(idBox->text(), &id);
    buttons->button(QDialogButtonBox::Ok)->setEnabled(ok);
    if (idBox->text().trimmed().isEmpty()) nameLabel->setText(tr("Pick a message or type its ID."));
    else if (!ok) nameLabel->setText(tr("Not an ID: hex digits, up to 1FFFFFFF."));
    else
    {
        QString name;
        for (int i = 0; i < tree->topLevelItemCount() && name.isEmpty(); i++)
            if (quint32(tree->topLevelItem(i)->data(IdColumn, IdRole).toLongLong()) == id)
                name = tree->topLevelItem(i)->text(NameColumn);
        nameLabel->setText(name.isEmpty() ? tr("No loaded DBC file has this ID: the payload is shown as it is.")
                                          : tr("%1 in the loaded DBC files").arg(name));
    }
}
