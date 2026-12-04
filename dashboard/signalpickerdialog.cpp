#include "signalpickerdialog.h"
#include "dashboardcanvas.h"
#include "dbc/dbchandler.h"
#include <QDialogButtonBox>
#include <QHeaderView>
#include <QLineEdit>
#include <QPushButton>
#include <QTreeWidgetItemIterator>
#include <QVBoxLayout>
#include <algorithm>

namespace {
enum { RoleFile = Qt::UserRole, RoleMessage, RoleSignal, RoleDerived };
}

// ---------- tree view ----------

SignalRef SignalTreeView::refFromItem(const QTreeWidgetItem *item)
{
    SignalRef ref;
    if (!item) return ref;
    if (item->data(0, RoleDerived).toBool()) return SignalRef::derivedSignal(item->data(0, RoleSignal).toString());
    ref.file = item->data(0, RoleFile).toString();
    ref.message = item->data(0, RoleMessage).toString();
    ref.signal = item->data(0, RoleSignal).toString();
    return ref;
}

QStringList SignalTreeView::mimeTypes() const
{
    return {DashboardCanvas::SignalMimeType};
}

QMimeData *SignalTreeView::mimeData(const QList<QTreeWidgetItem *> &items) const
{
    QList<SignalRef> refs;
    for (const QTreeWidgetItem *item : items)
    {
        SignalRef ref = refFromItem(item);
        if (ref.isValid() && !refs.contains(ref)) refs.append(ref);
    }
    if (refs.isEmpty()) return nullptr;
    return DashboardCanvas::signalMime(refs);
}

// ---------- tree with search ----------

SignalTree::SignalTree(DBCHandler *handler, QWidget *parent) : QWidget(parent), dbcHandler(handler)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);

    search = new QLineEdit(this);
    search->setPlaceholderText(tr("Search signals, messages and comments"));
    search->setClearButtonEnabled(true);
    layout->addWidget(search);

    tree = new SignalTreeView(this);
    tree->setColumnCount(3);
    tree->setHeaderLabels({tr("Name"), tr("Unit / ID"), tr("Comment")});
    tree->header()->setSectionResizeMode(0, QHeaderView::Interactive);
    tree->setColumnWidth(0, 240);
    tree->setColumnWidth(1, 80);
    tree->setUniformRowHeights(true);
    layout->addWidget(tree, 1);

    connect(search, &QLineEdit::textChanged, this, &SignalTree::applyFilter);
    connect(tree, &QTreeWidget::currentItemChanged, this, &SignalTree::currentChanged);
    connect(tree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *item) {
        SignalRef ref = SignalTreeView::refFromItem(item);
        if (ref.isValid()) emit activated(ref);
    });

    populate();
}

QString SignalTree::dbcSignature(DBCHandler *handler)
{
    if (!handler) return QString();
    QStringList parts;
    for (int f = 0; f < handler->getFileCount(); f++)
    {
        DBCFile *file = handler->getFileByIdx(f);
        if (!file || !file->messageHandler) continue;
        int sigs = 0;
        QList<DBC_MESSAGE *> msgs = file->messageHandler->getMsgsAsList();
        for (DBC_MESSAGE *msg : msgs) sigs += msg->sigHandler ? msg->sigHandler->getCount() : 0;
        parts << QString("%1:%2:%3:%4").arg(file->getFilename()).arg(file->getAssocBus()).arg(msgs.count()).arg(sigs);
    }
    return parts.join("|");
}

void SignalTree::populateIfChanged()
{
    if (currentSignature() != signature) populate();
}

QString SignalTree::currentSignature() const
{
    QStringList names;
    for (const DerivedSignal &d : derivedList) names << d.name + "=" + d.unit;
    return dbcSignature(dbcHandler) + "#" + names.join("|");
}

void SignalTree::setDerivedSignals(const QList<DerivedSignal> &list)
{
    derivedList = list;
    std::sort(derivedList.begin(), derivedList.end(), [](const DerivedSignal &a, const DerivedSignal &b) {
        return a.name.compare(b.name, Qt::CaseInsensitive) < 0;
    });
    populate();
}

QTreeWidgetItem *SignalTree::derivedItem() const
{
    for (int i = 0; i < tree->topLevelItemCount(); i++)
        if (tree->topLevelItem(i)->data(0, RoleDerived).toBool()) return tree->topLevelItem(i);
    return nullptr;
}

void SignalTree::populate()
{
    signature = currentSignature();
    SignalRef current = selected();
    tree->clear();
    if (dbcHandler)
    {
        for (int f = 0; f < dbcHandler->getFileCount(); f++)
        {
            DBCFile *file = dbcHandler->getFileByIdx(f);
            if (!file || !file->messageHandler) continue;
            auto *fileItem = new QTreeWidgetItem(tree);
            int bus = file->getAssocBus();
            fileItem->setText(0, file->getFilename());
            fileItem->setText(1, bus < 0 ? tr("all buses") : tr("bus %1").arg(bus));
            fileItem->setFlags(Qt::ItemIsEnabled);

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
                msgItem->setFlags(Qt::ItemIsEnabled);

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
                    sigItem->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled);
                }
            }
        }
    }
    if (!derivedList.isEmpty())
    {
        auto *derivedRoot = new QTreeWidgetItem(tree);
        derivedRoot->setText(0, tr("Derived signals"));
        derivedRoot->setText(1, tr("formulas"));
        derivedRoot->setData(0, RoleDerived, true);
        derivedRoot->setFlags(Qt::ItemIsEnabled);
        for (const DerivedSignal &d : derivedList)
        {
            auto *item = new QTreeWidgetItem(derivedRoot);
            item->setText(0, d.name);
            item->setText(1, d.unit);
            item->setText(2, d.expression);
            item->setToolTip(2, d.expression);
            item->setData(0, RoleSignal, d.name);
            item->setData(0, RoleDerived, true);
            item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled);
        }
        derivedRoot->setExpanded(true);
    }
    if (tree->topLevelItemCount() == 1) tree->topLevelItem(0)->setExpanded(true);
    if (tree->topLevelItemCount() == 0)
    {
        auto *none = new QTreeWidgetItem(tree);
        none->setText(0, tr("No DBC files loaded. Load one in File > DBC File Manager first."));
        none->setFlags(Qt::ItemIsEnabled);
        tree->setFirstColumnSpanned(0, QModelIndex(), true);
    }
    applyFilter(search->text());
    if (current.isValid()) setCurrent(current);
}

void SignalTree::applyFilter(const QString &text)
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
    emit currentChanged();
}

void SignalTree::setFilterText(const QString &text)
{
    search->setText(text);
}

int SignalTree::visibleSignalCount() const
{
    int count = 0;
    for (QTreeWidgetItemIterator it(tree); *it; ++it)
    {
        QTreeWidgetItem *item = *it;
        if (!SignalTreeView::refFromItem(item).isValid()) continue;
        bool visible = true;
        for (QTreeWidgetItem *p = item; p; p = p->parent()) visible = visible && !p->isHidden();
        if (visible) count++;
    }
    return count;
}

void SignalTree::setCurrent(const SignalRef &ref)
{
    for (QTreeWidgetItemIterator it(tree); *it; ++it)
    {
        SignalRef itemRef = SignalTreeView::refFromItem(*it);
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

SignalRef SignalTree::selected() const
{
    QTreeWidgetItem *item = tree->currentItem();
    if (!item || item->isHidden()) return SignalRef();
    return SignalTreeView::refFromItem(item);
}

QList<SignalRef> SignalTree::selectedSignals() const
{
    QList<SignalRef> refs;
    for (QTreeWidgetItem *item : tree->selectedItems())
    {
        SignalRef ref = SignalTreeView::refFromItem(item);
        if (ref.isValid() && !item->isHidden()) refs.append(ref);
    }
    return refs;
}

void SignalTree::setDragEnabled(bool on)
{
    tree->setDragEnabled(on);
    tree->setDragDropMode(on ? QAbstractItemView::DragOnly : QAbstractItemView::NoDragDrop);
}

void SignalTree::setMultiSelect(bool on)
{
    tree->setSelectionMode(on ? QAbstractItemView::ExtendedSelection : QAbstractItemView::SingleSelection);
}

// ---------- dialog ----------

SignalPickerDialog::SignalPickerDialog(DBCHandler *handler, QWidget *parent) : QDialog(parent)
{
    setWindowTitle(tr("Choose a Signal"));
    auto *layout = new QVBoxLayout(this);
    tree = new SignalTree(handler, this);
    layout->addWidget(tree, 1);
    buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    layout->addWidget(buttons);

    connect(tree, &SignalTree::currentChanged, this, &SignalPickerDialog::updateButtons);
    connect(tree, &SignalTree::activated, this, [this]() { accept(); });
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    updateButtons();
    resize(640, 520);
}

void SignalPickerDialog::updateButtons()
{
    buttons->button(QDialogButtonBox::Ok)->setEnabled(tree->selected().isValid());
}
