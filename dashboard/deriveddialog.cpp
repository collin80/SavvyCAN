#include "deriveddialog.h"
#include "dashexpr.h"
#include "signalpickerdialog.h"
#include "dbc/dbchandler.h"
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSet>
#include <QVBoxLayout>
#include <algorithm>

DerivedSignalsDialog::DerivedSignalsDialog(const QList<DerivedSignal> &derived, DBCHandler *handler, QWidget *parent)
    : QDialog(parent), dbcHandler(handler)
{
    setWindowTitle(tr("Derived Signals"));
    for (const DerivedSignal &d : derived) rows.append({d, d.name});

    auto *layout = new QVBoxLayout(this);
    auto *top = new QHBoxLayout();
    layout->addLayout(top, 1);

    auto *left = new QVBoxLayout();
    list = new QListWidget(this);
    list->setMinimumWidth(160);
    left->addWidget(list, 1);
    auto *listButtons = new QHBoxLayout();
    auto *add = new QPushButton(tr("New"), this);
    auto *remove = new QPushButton(tr("Delete"), this);
    listButtons->addWidget(add);
    listButtons->addWidget(remove);
    left->addLayout(listButtons);
    top->addLayout(left);

    editor = new QWidget(this);
    auto *form = new QFormLayout(editor);
    form->setContentsMargins(0, 0, 0, 0);
    nameEdit = new QLineEdit(editor);
    nameEdit->setPlaceholderText(tr("Power"));
    form->addRow(tr("Name:"), nameEdit);

    auto *formulaRow = new QWidget(editor);
    auto *formulaLayout = new QHBoxLayout(formulaRow);
    formulaLayout->setContentsMargins(0, 0, 0, 0);
    formulaEdit = new QLineEdit(formulaRow);
    formulaEdit->setPlaceholderText(tr("Pack_V * Pack_I / 1000"));
    formulaEdit->setMinimumWidth(320);
    auto *insert = new QPushButton(tr("Insert Signal..."), formulaRow);
    formulaLayout->addWidget(formulaEdit, 1);
    formulaLayout->addWidget(insert);
    form->addRow(tr("Formula:"), formulaRow);

    statusLabel = new QLabel(editor);
    statusLabel->setWordWrap(true);
    statusLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    form->addRow(QString(), statusLabel);

    unitEdit = new QLineEdit(editor);
    unitEdit->setPlaceholderText(tr("kW"));
    form->addRow(tr("Unit:"), unitEdit);

    auto *rangeRow = new QWidget(editor);
    auto *rangeLayout = new QHBoxLayout(rangeRow);
    rangeLayout->setContentsMargins(0, 0, 0, 0);
    rangeCheck = new QCheckBox(tr("Set"), rangeRow);
    rangeCheck->setToolTip(tr("Gauges and bars use it like a DBC signal's range"));
    minSpin = new QDoubleSpinBox(rangeRow);
    maxSpin = new QDoubleSpinBox(rangeRow);
    for (QDoubleSpinBox *spin : {minSpin, maxSpin})
    {
        spin->setRange(-1e9, 1e9);
        spin->setDecimals(3);
    }
    maxSpin->setValue(100.0);
    rangeLayout->addWidget(rangeCheck);
    rangeLayout->addWidget(new QLabel(tr("Min"), rangeRow));
    rangeLayout->addWidget(minSpin, 1);
    rangeLayout->addWidget(new QLabel(tr("Max"), rangeRow));
    rangeLayout->addWidget(maxSpin, 1);
    form->addRow(tr("Range:"), rangeRow);

    auto *help = new QLabel(editor);
    help->setWordWrap(true);
    help->setTextFormat(Qt::RichText);
    help->setText(tr("<small>Write signals by name: <b>RPM</b>, or <b>ENGINE.RPM</b> when more than one message has "
                     "one, or <b>[Any Name]</b> in brackets. Operators: + - * / % ^ (power), &lt; &lt;= &gt; &gt;= "
                     "== != (1 or 0), &amp;&amp; || !, <i>a</i> ? <i>b</i> : <i>c</i>, and &amp; | &lt;&lt; &gt;&gt; "
                     "on whole numbers. Functions: abs, min, max, sqrt, pow, round, floor, ceil, clamp, log, log10, "
                     "exp, sin, cos, tan, atan2, sign, if. Constants: pi, e.<br>"
                     "The value is worked out each time one of its signals changes, once all of them have a value."
                     "</small>"));
    form->addRow(QString(), help);
    top->addWidget(editor, 1);

    errorLabel = new QLabel(this);
    errorLabel->setStyleSheet("color: #c03c3c;");
    errorLabel->setWordWrap(true);
    errorLabel->hide();
    layout->addWidget(errorLabel);
    buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    layout->addWidget(buttons);

    connect(buttons, &QDialogButtonBox::accepted, this, &DerivedSignalsDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(add, &QPushButton::clicked, this, &DerivedSignalsDialog::addDerived);
    connect(remove, &QPushButton::clicked, this, &DerivedSignalsDialog::removeCurrent);
    connect(insert, &QPushButton::clicked, this, &DerivedSignalsDialog::pickSignal);
    connect(list, &QListWidget::currentRowChanged, this, &DerivedSignalsDialog::load);
    connect(nameEdit, &QLineEdit::textEdited, this, &DerivedSignalsDialog::editedName);
    connect(formulaEdit, &QLineEdit::textChanged, this, &DerivedSignalsDialog::editedFormula);
    connect(unitEdit, &QLineEdit::textEdited, this, &DerivedSignalsDialog::editedOther);
    connect(rangeCheck, &QCheckBox::toggled, this, &DerivedSignalsDialog::editedOther);
    connect(minSpin, &QDoubleSpinBox::valueChanged, this, &DerivedSignalsDialog::editedOther);
    connect(maxSpin, &QDoubleSpinBox::valueChanged, this, &DerivedSignalsDialog::editedOther);

    for (const Row &row : rows) list->addItem(row.def.name);
    if (!rows.isEmpty()) list->setCurrentRow(0);
    else load(-1);
    resize(760, 420);
}

// ---------- tying names to signals ----------

QList<SignalRef> DerivedSignalsDialog::findSignals(const QString &name, DBCHandler *handler)
{
    QList<SignalRef> found;
    if (!handler) return found;
    auto add = [&](DBCFile *file, DBC_MESSAGE *msg, DBC_SIGNAL *sig) {
        SignalRef ref;
        ref.file = file->getFilename();
        ref.message = msg->name;
        ref.signal = sig->name;
        if (!found.contains(ref)) found.append(ref);
    };
    const int dot = name.lastIndexOf('.');
    for (int f = 0; f < handler->getFileCount(); f++)
    {
        DBCFile *file = handler->getFileByIdx(f);
        if (!file || !file->messageHandler) continue;
        if (dot > 0)
        {
            DBC_MESSAGE *msg = file->messageHandler->findMsgByName(name.left(dot));
            DBC_SIGNAL *sig = msg && msg->sigHandler ? msg->sigHandler->findSignalByName(name.mid(dot + 1)) : nullptr;
            if (sig) add(file, msg, sig);
        }
    }
    if (!found.isEmpty()) return found;
    //a signal on its own, or one with a dot in its name
    for (int f = 0; f < handler->getFileCount(); f++)
    {
        DBCFile *file = handler->getFileByIdx(f);
        if (!file || !file->messageHandler) continue;
        for (DBC_MESSAGE *msg : file->messageHandler->getMsgsAsList())
        {
            DBC_SIGNAL *sig = msg->sigHandler ? msg->sigHandler->findSignalByName(name) : nullptr;
            if (sig) add(file, msg, sig);
        }
    }
    return found;
}

bool DerivedSignalsDialog::bindInputs(DerivedSignal &d, DBCHandler *handler, QString *error, const QStringList &derivedNames)
{
    DashExpression expr;
    QString parseError;
    if (!expr.parse(d.expression, &parseError))
    {
        if (error) *error = parseError;
        return false;
    }
    QList<DerivedInput> bound;
    for (const QString &name : expr.variables())
    {
        auto kept = std::find_if(d.inputs.cbegin(), d.inputs.cend(), [&](const DerivedInput &in) { return in.name == name; });
        if (kept != d.inputs.cend())
        {
            bound.append(*kept);
            continue;
        }
        QList<SignalRef> found = findSignals(name, handler);
        if (name == d.name && !d.name.isEmpty())
        {
            if (error) *error = tr("\"%1\" can't use itself").arg(name);
            return false;
        }
        if (derivedNames.contains(name))
        {
            if (!found.isEmpty())
            {
                if (error) *error = tr("\"%1\" is a derived signal and a DBC signal: use Insert Signal to pick one").arg(name);
                return false;
            }
            bound.append({name, SignalRef::derivedSignal(name)});
            continue;
        }
        if (found.isEmpty())
        {
            if (error) *error = tr("\"%1\" isn't a signal in the loaded DBC files or a derived signal").arg(name);
            return false;
        }
        if (found.count() > 1)
        {
            QStringList where;
            for (const SignalRef &ref : found) where << ref.message + "." + ref.signal;
            where.removeDuplicates();
            if (error)
            {
                *error = where.count() > 1
                             ? tr("\"%1\" is in more than one message: write one of %2, or use Insert Signal")
                                   .arg(name, where.join(", "))
                             : tr("\"%1\" is in more than one DBC file: use Insert Signal to pick one").arg(name);
            }
            return false;
        }
        bound.append({name, found.first()});
    }
    d.inputs = bound;
    return true;
}

// ---------- editing ----------

QString DerivedSignalsDialog::uniqueName(const QString &base) const
{
    auto taken = [this](const QString &name) {
        for (const Row &row : rows)
            if (row.def.name == name) return true;
        return false;
    };
    if (!taken(base)) return base;
    for (int n = 2;; n++)
        if (!taken(QString("%1 %2").arg(base).arg(n))) return QString("%1 %2").arg(base).arg(n);
}

void DerivedSignalsDialog::addDerived()
{
    Row row;
    row.def.name = uniqueName(tr("Derived"));
    rows.append(row);
    list->addItem(row.def.name);
    list->setCurrentRow(rows.count() - 1);
    nameEdit->setFocus();
    nameEdit->selectAll();
}

void DerivedSignalsDialog::removeCurrent()
{
    if (current < 0 || current >= rows.count()) return;
    int row = current;
    rows.removeAt(row);
    current = -1;
    delete list->takeItem(row);
    if (rows.isEmpty()) load(-1);
    else list->setCurrentRow(std::min(row, int(rows.count()) - 1));
}

int DerivedSignalsDialog::count() const
{
    return rows.count();
}

void DerivedSignalsDialog::selectRow(int row)
{
    list->setCurrentRow(row);
}

void DerivedSignalsDialog::load(int row)
{
    current = row >= 0 && row < rows.count() ? row : -1;
    editor->setEnabled(current >= 0);
    loading = true;
    const DerivedSignal d = current >= 0 ? rows[current].def : DerivedSignal();
    nameEdit->setText(d.name);
    formulaEdit->setText(d.expression);
    unitEdit->setText(d.unit);
    rangeCheck->setChecked(d.hasRange);
    minSpin->setValue(d.min);
    maxSpin->setValue(d.max);
    minSpin->setEnabled(d.hasRange);
    maxSpin->setEnabled(d.hasRange);
    loading = false;
    updateStatus();
}

void DerivedSignalsDialog::editedName()
{
    if (loading || current < 0) return;
    const QString was = rows[current].def.name;
    const QString now = nameEdit->text().trimmed();
    rows[current].def.name = now;
    list->item(current)->setText(now);
    //formulas using it follow it to its new name
    if (!was.isEmpty() && was != now)
        for (Row &row : rows)
            for (DerivedInput &in : row.def.inputs)
                if (in.ref.derived && in.ref.signal == was) in.ref = SignalRef::derivedSignal(now);
    errorLabel->hide();
}

void DerivedSignalsDialog::editedFormula()
{
    if (loading || current < 0) return;
    rows[current].def.expression = formulaEdit->text();
    QString error;
    bindInputs(rows[current].def, dbcHandler, &error, otherNames(current));
    updateStatus();
    errorLabel->hide();
}

void DerivedSignalsDialog::editedOther()
{
    if (loading || current < 0) return;
    DerivedSignal &d = rows[current].def;
    d.unit = unitEdit->text().trimmed();
    d.hasRange = rangeCheck->isChecked();
    d.min = minSpin->value();
    d.max = maxSpin->value();
    minSpin->setEnabled(d.hasRange);
    maxSpin->setEnabled(d.hasRange);
}

void DerivedSignalsDialog::pickSignal()
{
    if (current < 0) return;
    SignalPickerDialog picker(dbcHandler, this);
    picker.setWindowTitle(tr("Insert a Signal"));
    QList<DerivedSignal> others; //a formula can use the other derived signals
    for (int i = 0; i < rows.size(); i++)
        if (i != current && !rows[i].def.name.isEmpty()) others.append(rows[i].def);
    picker.setDerivedSignals(others);
    if (picker.exec() != QDialog::Accepted || !picker.selected().isValid()) return;
    insertSignal(picker.selected());
}

void DerivedSignalsDialog::insertSignal(const SignalRef &picked)
{
    if (current < 0 || !picked.isValid()) return;
    DerivedSignal &d = rows[current].def;
    if (picked.derived)
    {
        if (picked.signal == d.name) return; //not itself
        //its own name, unless that's taken by another input or is also a DBC signal's
        QString name = picked.signal;
        auto bound = std::find_if(d.inputs.cbegin(), d.inputs.cend(), [&](const DerivedInput &in) { return in.name == name; });
        if ((bound != d.inputs.cend() && !(bound->ref == picked)) || !findSignals(name, dbcHandler).isEmpty())
            name = "derived." + picked.signal;
        d.inputs.erase(std::remove_if(d.inputs.begin(), d.inputs.end(), [&](const DerivedInput &in) { return in.name == name; }),
                       d.inputs.end());
        d.inputs.append({name, picked});
        formulaEdit->insert(DashExpression::quoteName(name));
        formulaEdit->setFocus();
        return;
    }
    SignalRef ref = picked;
    ref.bus = -1;
    //the shortest name that's free or already means this signal
    QString name;
    for (const QString &candidate : {ref.signal, ref.message + "." + ref.signal})
    {
        auto bound = std::find_if(d.inputs.cbegin(), d.inputs.cend(), [&](const DerivedInput &in) { return in.name == candidate; });
        const bool unique = findSignals(candidate, dbcHandler).count() <= 1;
        if ((bound != d.inputs.cend() && bound->ref == ref) || (bound == d.inputs.cend() && unique))
        {
            name = candidate;
            break;
        }
    }
    if (name.isEmpty()) name = ref.message + "." + ref.signal;
    d.inputs.erase(std::remove_if(d.inputs.begin(), d.inputs.end(), [&](const DerivedInput &in) { return in.name == name; }),
                   d.inputs.end());
    d.inputs.append({name, ref}); //tied to exactly the signal picked
    formulaEdit->insert(DashExpression::quoteName(name));
    formulaEdit->setFocus();
}

void DerivedSignalsDialog::setName(const QString &name)
{
    nameEdit->setText(name);
    editedName();
}

void DerivedSignalsDialog::setFormula(const QString &formula)
{
    formulaEdit->setText(formula);
}

void DerivedSignalsDialog::setUnit(const QString &unit)
{
    unitEdit->setText(unit);
    editedOther();
}

void DerivedSignalsDialog::setRange(bool on, double min, double max)
{
    rangeCheck->setChecked(on);
    minSpin->setValue(min);
    maxSpin->setValue(max);
    editedOther();
}

QString DerivedSignalsDialog::statusText() const
{
    return statusLabel->text();
}

void DerivedSignalsDialog::updateStatus()
{
    if (current < 0)
    {
        statusLabel->setText(rows.isEmpty() ? tr("No derived signals yet. Click New to make one.") : QString());
        statusLabel->setStyleSheet(QString());
        return;
    }
    DerivedSignal d = rows[current].def;
    if (d.expression.trimmed().isEmpty())
    {
        statusLabel->setText(tr("Write a formula, or start with Insert Signal."));
        statusLabel->setStyleSheet(QString());
        return;
    }
    QString error;
    if (!bindInputs(d, dbcHandler, &error, otherNames(current)))
    {
        statusLabel->setText(error);
        statusLabel->setStyleSheet("color: #c03c3c;");
        return;
    }
    QStringList uses;
    for (const DerivedInput &in : d.inputs)
        uses << QString("%1 = %2").arg(in.name, in.ref.fullName());
    statusLabel->setText(uses.isEmpty() ? tr("A constant: it uses no signals, so it never gets a value.")
                                        : tr("Uses %1").arg(uses.join("; ")));
    statusLabel->setStyleSheet(uses.isEmpty() ? "color: #c03c3c;" : QString());
}

// ---------- results ----------

QStringList DerivedSignalsDialog::otherNames(int row) const
{
    QStringList names;
    for (int i = 0; i < rows.size(); i++)
        if (i != row && !rows[i].def.name.isEmpty()) names << rows[i].def.name;
    return names;
}

QList<DerivedSignal> DerivedSignalsDialog::derivedSignals() const
{
    QList<DerivedSignal> out;
    for (const Row &row : rows) out.append(row.def);
    return out;
}

QHash<QString, QString> DerivedSignalsDialog::renames() const
{
    QHash<QString, QString> map;
    for (const Row &row : rows)
        if (!row.original.isEmpty() && row.original != row.def.name) map.insert(row.original, row.def.name);
    return map;
}

QString DerivedSignalsDialog::errorText() const
{
    QSet<QString> names;
    QList<DerivedSignal> checked;
    for (int i = 0; i < rows.size(); i++)
    {
        const DerivedSignal &d = rows[i].def;
        if (d.name.isEmpty()) return tr("Every derived signal needs a name.");
        if (names.contains(d.name)) return tr("Two derived signals are called \"%1\".").arg(d.name);
        names.insert(d.name);
        DerivedSignal check = d;
        QString error;
        if (!bindInputs(check, dbcHandler, &error, otherNames(i))) return tr("%1: %2").arg(d.name, error);
        if (check.inputs.isEmpty()) return tr("%1: the formula uses no signals.").arg(d.name);
        if (d.hasRange && !(d.max > d.min)) return tr("%1: Max must be more than Min.").arg(d.name);
        for (const DerivedInput &in : std::as_const(check.inputs))
        {
            if (in.ref.derived && !otherNames(i).contains(in.ref.signal))
                return tr("%1: there's no derived signal called \"%2\".").arg(d.name, in.ref.signal);
        }
        checked.append(check);
    }
    QList<QStringList> loops;
    DerivedSignal::evaluationOrder(checked, &loops);
    if (!loops.isEmpty())
    {
        const QStringList &loop = loops.first();
        return loop.size() == 1 ? tr("%1 uses itself.").arg(loop.first())
                                : tr("%1 use each other, going round in a loop.").arg(loop.join(", "));
    }
    return QString();
}

void DerivedSignalsDialog::accept()
{
    //tie the names once more, so what's returned matches what was checked
    for (int i = 0; i < rows.size(); i++) bindInputs(rows[i].def, dbcHandler, nullptr, otherNames(i));
    QString error = errorText();
    if (!error.isEmpty())
    {
        errorLabel->setText(error);
        errorLabel->show();
        return;
    }
    QDialog::accept();
}
