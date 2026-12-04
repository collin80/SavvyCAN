#include "signalpickerdialog.h"
#include "dbc/dbchandler.h"
#include <QDialogButtonBox>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QVBoxLayout>
#include <algorithm>

namespace {
enum { RoleFile = Qt::UserRole, RoleMessage, RoleSignal };
}

SignalPickerDialog::SignalPickerDialog(DBCHandler *handler, QWidget *parent)
    : QDialog(parent), dbcHandler(handler)
{
    setWindowTitle(tr("Choose a Signal"));
    auto *layout = new QVBoxLayout(this);

    search = new QLineEdit(this);
    search->setPlaceholderText(tr("Search signals, messages and comments"));
    search->setClearButtonEnabled(true);
    layout->addWidget(search);

    tree = new QTreeWidget(this);
    tree->setColumnCount(3);
    tree->setHeaderLabels({tr("Name"), tr("Unit / ID"), tr("Comment")});
    tree->header()->setSectionResizeMode(0, QHeaderView::Interactive);
    tree->setColumnWidth(0, 260);
    tree->setColumnWidth(1, 90);
    tree->setUniformRowHeights(true);
    layout->addWidget(tree, 1);

    buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    layout->addWidget(buttons);

    connect(search, &QLineEdit::textChanged, this, &SignalPickerDialog::applyFilter);
    connect(tree, &QTreeWidget::currentItemChanged, this, &SignalPickerDialog::updateButtons);
    connect(tree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *item) {
        if (refFromItem(item).isValid()) accept();
    });
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    populate();
    updateButtons();
    resize(640, 520);
    search->setFocus();
}

void SignalPickerDialog::populate()
{
    tree->clear();
    if (!dbcHandler) return;
    for (int f = 0; f < dbcHandler->getFileCount(); f++)
    {
        DBCFile *file = dbcHandler->getFileByIdx(f);
        if (!file || !file->messageHandler) continue;
        auto *fileItem = new QTreeWidgetItem(tree);
        int bus = file->getAssocBus();
        fileItem->setText(0, file->getFilename());
        fileItem->setText(1, bus < 0 ? tr("all buses") : tr("bus %1").arg(bus));

        QList<DBC_MESSAGE *> msgs = file->messageHandler->getMsgsAsList();
        std::sort(msgs.begin(), msgs.end(), [](DBC_MESSAGE *a, DBC_MESSAGE *b) {
            return a->name.compare(b->name, Qt::CaseInsensitive) < 0;
        });
        for (DBC_MESSAGE *msg : msgs)
        {
            if (!msg->sigHandler || msg->sigHandler->getCount() == 0) continue;
            auto *msgItem = new QTreeWidgetItem(fileItem);
            msgItem->setText(0, msg->name);
            msgItem->setText(1, "0x" + QString::number(msg->ID, 16).toUpper());
            msgItem->setText(2, msg->comment);

            QList<DBC_SIGNAL *> sigs = msg->sigHandler->getSignalsAsList();
            std::sort(sigs.begin(), sigs.end(), [](DBC_SIGNAL *a, DBC_SIGNAL *b) {
                return a->name.compare(b->name, Qt::CaseInsensitive) < 0;
            });
            for (DBC_SIGNAL *sig : sigs)
            {
                auto *sigItem = new QTreeWidgetItem(msgItem);
                sigItem->setText(0, sig->name);
                sigItem->setText(1, sig->unitName);
                sigItem->setText(2, sig->comment);
                sigItem->setToolTip(2, sig->comment);
                sigItem->setData(0, RoleFile, file->getFilename());
                sigItem->setData(0, RoleMessage, msg->name);
                sigItem->setData(0, RoleSignal, sig->name);
            }
        }
    }
    if (tree->topLevelItemCount() == 1) tree->topLevelItem(0)->setExpanded(true);
    if (tree->topLevelItemCount() == 0)
    {
        auto *none = new QTreeWidgetItem(tree);
        none->setText(0, tr("No DBC files loaded. Load one in File > DBC File Manager first."));
        none->setFlags(Qt::ItemIsEnabled);
        tree->setFirstColumnSpanned(0, QModelIndex(), true);
    }
}

void SignalPickerDialog::applyFilter(const QString &text)
{
    const QString needle = text.trimmed();
    for (int f = 0; f < tree->topLevelItemCount(); f++)
    {
        QTreeWidgetItem *fileItem = tree->topLevelItem(f);
        bool fileShown = needle.isEmpty() || fileItem->childCount() == 0;
        for (int m = 0; m < fileItem->childCount(); m++)
        {
            QTreeWidgetItem *msgItem = fileItem->child(m);
            bool msgMatches = needle.isEmpty() || msgItem->text(0).contains(needle, Qt::CaseInsensitive);
            bool msgShown = msgMatches;
            for (int s = 0; s < msgItem->childCount(); s++)
            {
                QTreeWidgetItem *sigItem = msgItem->child(s);
                bool show = msgMatches || sigItem->text(0).contains(needle, Qt::CaseInsensitive)
                         || sigItem->text(2).contains(needle, Qt::CaseInsensitive);
                sigItem->setHidden(!show);
                msgShown = msgShown || show;
            }
            msgItem->setHidden(!msgShown);
            if (!needle.isEmpty()) msgItem->setExpanded(msgShown && !msgMatches);
            fileShown = fileShown || msgShown;
        }
        fileItem->setHidden(!fileShown);
        if (!needle.isEmpty()) fileItem->setExpanded(fileShown);
    }
    updateButtons();
}

void SignalPickerDialog::setFilterText(const QString &text)
{
    search->setText(text);
}

int SignalPickerDialog::visibleSignalCount() const
{
    int count = 0;
    for (QTreeWidgetItemIterator it(tree); *it; ++it)
    {
        QTreeWidgetItem *item = *it;
        if (!refFromItem(item).isValid()) continue;
        bool visible = true;
        for (QTreeWidgetItem *p = item; p; p = p->parent()) visible = visible && !p->isHidden();
        if (visible) count++;
    }
    return count;
}

void SignalPickerDialog::setCurrent(const SignalRef &ref)
{
    for (QTreeWidgetItemIterator it(tree); *it; ++it)
    {
        SignalRef itemRef = refFromItem(*it);
        if (!itemRef.isValid()) continue;
        itemRef.bus = ref.bus;
        if (itemRef == ref)
        {
            for (QTreeWidgetItem *p = (*it)->parent(); p; p = p->parent()) p->setExpanded(true);
            tree->setCurrentItem(*it);
            tree->scrollToItem(*it);
            return;
        }
    }
}

SignalRef SignalPickerDialog::selected() const
{
    return refFromItem(tree->currentItem());
}

SignalRef SignalPickerDialog::refFromItem(const QTreeWidgetItem *item)
{
    SignalRef ref;
    if (!item) return ref;
    ref.file = item->data(0, RoleFile).toString();
    ref.message = item->data(0, RoleMessage).toString();
    ref.signal = item->data(0, RoleSignal).toString();
    return ref;
}

void SignalPickerDialog::updateButtons()
{
    QTreeWidgetItem *item = tree->currentItem();
    bool ok = item && !item->isHidden() && refFromItem(item).isValid();
    buttons->button(QDialogButtonBox::Ok)->setEnabled(ok);
}
