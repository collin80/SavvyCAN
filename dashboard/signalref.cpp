#include "signalref.h"
#include "dbc/dbchandler.h"
#include <QObject>
#include <QRegularExpression>

SignalRef SignalRef::derivedSignal(const QString &name)
{
    SignalRef ref;
    ref.signal = name;
    ref.derived = true;
    return ref;
}

QString SignalRef::displayName() const
{
    return signal;
}

QString SignalRef::fullName() const
{
    if (derived) return QObject::tr("Derived / %1").arg(signal);
    QString name = file + " / " + message + " / " + signal;
    if (bus >= 0) name += QString(" (bus %1)").arg(bus);
    return name;
}

QJsonObject SignalRef::toJson() const
{
    QJsonObject obj;
    if (derived)
    {
        obj["derived"] = signal;
        return obj;
    }
    obj["file"] = file;
    obj["message"] = message;
    obj["signal"] = signal;
    obj["bus"] = bus;
    return obj;
}

SignalRef SignalRef::fromJson(const QJsonObject &obj)
{
    if (obj.contains("derived")) return derivedSignal(obj.value("derived").toString());
    SignalRef ref;
    ref.file = obj.value("file").toString();
    ref.message = obj.value("message").toString();
    ref.signal = obj.value("signal").toString();
    ref.bus = obj.value("bus").toInt(-1);
    if (ref.bus < -1) ref.bus = -1;
    return ref;
}

bool SignalRef::operator==(const SignalRef &other) const
{
    if (derived != other.derived) return false;
    if (derived) return signal == other.signal;
    return bus == other.bus
        && file.compare(other.file, Qt::CaseInsensitive) == 0
        && message.compare(other.message, Qt::CaseInsensitive) == 0
        && signal == other.signal;
}

size_t qHash(const SignalRef &ref, size_t seed)
{
    if (ref.derived) return qHashMulti(seed, ref.signal, true);
    return qHashMulti(seed, ref.file.toLower(), ref.message.toLower(), ref.signal, ref.bus);
}

MessageRef MessageRef::of(quint32 id, int bus)
{
    MessageRef ref;
    ref.id = id;
    ref.bus = bus < -1 ? -1 : bus;
    ref.set = true;
    return ref;
}

QString MessageRef::idText() const
{
    if (!set) return QString();
    return "0x" + QString::number(id, 16).toUpper().rightJustified(id > 0x7FF ? 8 : 3, '0');
}

QString MessageRef::fullName() const
{
    if (!set) return QString();
    if (bus >= 0) return QObject::tr("%1 (bus %2)").arg(idText()).arg(bus);
    return idText();
}

QJsonObject MessageRef::toJson() const
{
    QJsonObject obj;
    if (!set) return obj;
    obj["id"] = qint64(id);
    obj["bus"] = bus;
    return obj;
}

MessageRef MessageRef::fromJson(const QJsonObject &obj)
{
    MessageRef ref;
    if (!obj.contains("id")) return ref;
    const qint64 id = obj.value("id").toInteger(-1);
    if (id < 0 || id > 0x1FFFFFFF) return ref;
    return of(quint32(id), obj.value("bus").toInt(-1));
}

size_t qHash(const MessageRef &ref, size_t seed)
{
    if (!ref.set) return qHash(-2, seed);
    return qHashMulti(seed, ref.id, ref.bus);
}

bool naturalLess(const QString &a, const QString &b)
{
    int i = 0, j = 0;
    while (i < a.size() && j < b.size())
    {
        if (a[i].isDigit() && b[j].isDigit())
        {
            int ie = i, je = j;
            while (ie < a.size() && a[ie].isDigit()) ie++;
            while (je < b.size() && b[je].isDigit()) je++;
            const qulonglong na = a.mid(i, ie - i).toULongLong(), nb = b.mid(j, je - j).toULongLong();
            if (na != nb) return na < nb;
            i = ie;
            j = je;
            continue;
        }
        const int c = QString::compare(QString(a[i]), QString(b[j]), Qt::CaseInsensitive);
        if (c != 0) return c < 0;
        i++;
        j++;
    }
    if ((a.size() - i) != (b.size() - j)) return (a.size() - i) < (b.size() - j);
    return a < b;
}

int nameNumber(const QString &name)
{
    static const QRegularExpression digits("(\\d+)(?!.*\\d)");
    const QRegularExpressionMatch m = digits.match(name);
    return m.hasMatch() ? m.captured(1).toInt() : -1;
}

QString patternFor(const SignalRef &ref)
{
    if (!ref.isValid() || ref.derived) return QString();
    static const QRegularExpression lastNumber("\\d+(?!.*\\d)");
    const QRegularExpressionMatch m = lastNumber.match(ref.signal);
    if (!m.hasMatch()) return ref.message + ".*";
    QString pattern = ref.signal;
    pattern.replace(m.capturedStart(), m.capturedLength(), "*");
    return pattern;
}

QList<SignalRef> matchSignals(const QString &pattern, DBCHandler *handler)
{
    QList<SignalRef> found;
    const QString p = pattern.trimmed();
    if (!handler || p.isEmpty()) return found;
    //"Message.Signal": the part before the last dot is the message
    QString messagePart, signalPart = p;
    const int dot = p.lastIndexOf('.');
    if (dot > 0)
    {
        messagePart = p.left(dot);
        signalPart = p.mid(dot + 1);
    }
    if (signalPart.isEmpty()) signalPart = "*";
    const QRegularExpression signalRe(QRegularExpression::wildcardToRegularExpression(signalPart),
                                      QRegularExpression::CaseInsensitiveOption);
    const QRegularExpression messageRe(QRegularExpression::wildcardToRegularExpression(messagePart.isEmpty() ? "*" : messagePart),
                                       QRegularExpression::CaseInsensitiveOption);
    for (int i = 0; i < handler->getFileCount(); i++)
    {
        DBCFile *file = handler->getFileByIdx(i);
        if (!file || !file->messageHandler) continue;
        for (DBC_MESSAGE *msg : file->messageHandler->getMsgsAsList())
        {
            if (!msg || !msg->sigHandler || !messageRe.match(msg->name).hasMatch()) continue;
            for (DBC_SIGNAL *sig : msg->sigHandler->getSignalsAsList())
            {
                if (!sig || !signalRe.match(sig->name).hasMatch()) continue;
                SignalRef ref;
                ref.file = file->getFilename();
                ref.message = msg->name;
                ref.signal = sig->name;
                if (!found.contains(ref)) found.append(ref);
            }
        }
    }
    std::stable_sort(found.begin(), found.end(), [](const SignalRef &a, const SignalRef &b) {
        if (a.signal.compare(b.signal, Qt::CaseInsensitive) != 0 || a.message == b.message) return naturalLess(a.signal, b.signal);
        return naturalLess(a.message, b.message);
    });
    return found;
}

ResolvedSignal resolveSignal(const SignalRef &ref, DBCHandler *handler)
{
    ResolvedSignal result;
    if (!handler || !ref.isValid() || ref.derived) return result;
    DBCFile *file = handler->getFileByName(ref.file);
    if (!file || !file->messageHandler) return result;
    DBC_MESSAGE *msg = file->messageHandler->findMsgByName(ref.message);
    if (!msg || !msg->sigHandler) return result;
    DBC_SIGNAL *sig = msg->sigHandler->findSignalByName(ref.signal);
    if (!sig) return result;

    result.file = file;
    result.message = msg;
    result.signal = sig;
    return result;
}
