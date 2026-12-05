#include "signalref.h"
#include "dbc/dbchandler.h"
#include <QObject>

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
