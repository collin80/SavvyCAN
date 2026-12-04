#include "mcpdispatcher.h"

#include <QElapsedTimer>
#include <QJsonArray>
#include <exception>

McpDispatcher::McpDispatcher(const QString &serverName, const QString &serverVersion)
    : mServerName(serverName), mServerVersion(serverVersion)
{
}

QStringList McpDispatcher::supportedProtocolVersions()
{
    return {"2025-11-25", "2025-06-18", "2025-03-26"};
}

void McpDispatcher::registerTool(const McpTool &tool)
{
    for (int i = 0; i < mTools.count(); i++)
    {
        if (mTools[i].name == tool.name)
        {
            mTools[i] = tool;
            return;
        }
    }
    mTools.append(tool);
}

QJsonObject McpDispatcher::makeError(const QJsonValue &id, int code, const QString &message)
{
    return QJsonObject{
        {"jsonrpc", "2.0"},
        {"id", id.isUndefined() ? QJsonValue(QJsonValue::Null) : id},
        {"error", QJsonObject{{"code", code}, {"message", message}}}
    };
}

QJsonObject McpDispatcher::makeResult(const QJsonValue &id, const QJsonObject &result)
{
    return QJsonObject{{"jsonrpc", "2.0"}, {"id", id}, {"result", result}};
}

QString McpDispatcher::idKey(const QJsonValue &id, const QString &session)
{
    //1 and "1" are different ids
    return session + (id.isString() ? "|s:" + id.toString() : "|n:" + QString::number(id.toDouble(), 'g', 17));
}

bool McpDispatcher::isPending(const QJsonValue &requestId, const QString &session) const
{
    return mPending.count(idKey(requestId, session)) > 0;
}

QJsonObject McpDispatcher::handleMessage(const QJsonValue &message)
{
    QJsonObject out;
    bool answered = false;
    const bool finished = handleMessage(message, [&out, &answered](const QJsonObject &r) { out = r; answered = true; });
    if (!finished)
    {
        //a waiting tool: this caller cannot wait for it
        const QJsonValue id = message.toObject().value("id");
        cancel(id);
        return makeError(id, InternalError, "Tool did not answer at once");
    }
    return answered ? out : QJsonObject();
}

bool McpDispatcher::handleMessage(const QJsonValue &message, const Reply &reply, const QString &session)
{
    if (!message.isObject())
    {
        reply(makeError(QJsonValue::Null, InvalidRequest, "Expected a JSON-RPC request object"));
        return true;
    }

    const QJsonObject msg = message.toObject();
    const QJsonValue id = msg.value("id");
    const bool isNotification = id.isUndefined();

    if (msg.value("jsonrpc").toString() != "2.0" || !msg.value("method").isString())
    {
        //responses from the client, or junk: nothing to answer
        if (!isNotification) reply(makeError(id, InvalidRequest, "Not a JSON-RPC 2.0 request"));
        return true;
    }

    const QString method = msg.value("method").toString();
    const QJsonObject params = msg.value("params").toObject();

    if (isNotification)
    {
        //notifications/initialized needs nothing; a cancelled request stops waiting
        if (method == "notifications/cancelled") cancel(params.value("requestId"), session);
        return true;
    }

    if (method == "initialize") reply(handleInitialize(id, params));
    else if (method == "ping") reply(makeResult(id, QJsonObject()));
    else if (method == "tools/list") reply(handleToolsList(id));
    else if (method == "tools/call") return handleToolsCall(id, params, reply, session);
    else reply(makeError(id, MethodNotFound, "Method not found: " + method));
    return true;
}

void McpDispatcher::cancel(const QJsonValue &requestId, const QString &session)
{
    if (requestId.isUndefined() || requestId.isNull()) return;
    auto it = mPending.find(idKey(requestId, session));
    if (it == mPending.end()) return;
    Pending p = it->second;
    mPending.erase(it);
    *p.done = true;      //a late reply is dropped
    if (p.stop) p.stop();
}

QJsonObject McpDispatcher::toolResultJson(const McpToolResult &res)
{
    return QJsonObject{
        {"content", QJsonArray{QJsonObject{{"type", "text"}, {"text", res.text}}}},
        {"isError", res.isError}
    };
}

QJsonObject McpDispatcher::handleInitialize(const QJsonValue &id, const QJsonObject &params)
{
    //Answer with the client's version if we speak it, otherwise our newest; the client decides
    //whether it can live with that.
    const QString requested = params.value("protocolVersion").toString();
    const QStringList supported = supportedProtocolVersions();
    const QString version = supported.contains(requested) ? requested : supported.first();

    QJsonObject result{
        {"protocolVersion", version},
        {"capabilities", QJsonObject{{"tools", QJsonObject{{"listChanged", false}}}}},
        {"serverInfo", QJsonObject{{"name", mServerName}, {"title", "SavvyCAN"}, {"version", mServerVersion}}},
    };
    if (!mInstructions.isEmpty()) result.insert("instructions", mInstructions);
    return makeResult(id, result);
}

QJsonObject McpDispatcher::handleToolsList(const QJsonValue &id)
{
    QJsonArray list;
    for (const McpTool &tool : std::as_const(mTools))
    {
        QJsonObject schema = tool.inputSchema;
        if (schema.isEmpty()) schema = QJsonObject{{"type", "object"}, {"properties", QJsonObject()}};
        list.append(QJsonObject{
            {"name", tool.name},
            {"title", tool.title},
            {"description", tool.description},
            {"inputSchema", schema},
            {"annotations", QJsonObject{
                 {"title", tool.title},
                 {"readOnlyHint", tool.readOnly},
                 {"destructiveHint", !tool.readOnly},
                 {"openWorldHint", tool.transmit}
             }}
        });
    }
    return makeResult(id, QJsonObject{{"tools", list}});
}

bool McpDispatcher::handleToolsCall(const QJsonValue &id, const QJsonObject &params, const Reply &reply,
                                    const QString &session)
{
    const QString name = params.value("name").toString();
    const McpTool *tool = nullptr;
    for (const McpTool &t : std::as_const(mTools))
        if (t.name == name) { tool = &t; break; }

    if (!tool)
    {
        reply(makeError(id, InvalidParams, "Unknown tool: " + name));
        return true;
    }

    const QJsonValue argsVal = params.value("arguments");
    if (!argsVal.isUndefined() && !argsVal.isNull() && !argsVal.isObject())
    {
        reply(makeError(id, InvalidParams, "arguments must be an object"));
        return true;
    }
    const QJsonObject args = argsVal.toObject();

    QElapsedTimer timer;
    timer.start();
    auto finish = [this, name, args, timer, id, reply](const McpToolResult &res, bool cancelled) {
        if (onToolCalled)
        {
            McpCallRecord rec;
            rec.tool = name;
            rec.arguments = args;
            rec.ok = !res.isError && !cancelled;
            rec.cancelled = cancelled;
            rec.resultText = res.text;
            rec.durationMs = timer.elapsed();
            onToolCalled(rec);
        }
        if (!cancelled) reply(makeResult(id, toolResultJson(res)));
    };

    //Bad arguments and refusals are reported as a tool error rather than a protocol error, so the
    //model sees the message and can correct its call or tell the user what to change.
    const QString problem = validateArguments(tool->inputSchema, args);
    if (!problem.isEmpty())
    {
        finish(McpToolResult::error("Invalid arguments: " + problem), false);
        return true;
    }
    if (tool->transmit && !mTransmitAllowed)
    {
        finish(McpToolResult::error(mTransmitRefusal.isEmpty()
                                        ? QString("This tool sends frames onto the bus, and the user has not allowed that.")
                                        : mTransmitRefusal), false);
        return true;
    }
    if (!tool->transmit && !tool->readOnly && !mControlAllowed)
    {
        finish(McpToolResult::error(mControlRefusal.isEmpty()
                                        ? QString("This tool changes SavvyCAN, and the user has not allowed that.")
                                        : mControlRefusal), false);
        return true;
    }

    if (tool->asyncHandler)
    {
        const QString key = idKey(id, session);
        if (mPending.count(key))
        {
            finish(McpToolResult::error("A request with this id is still running"), false);
            return true;
        }
        auto done = std::make_shared<bool>(false);
        McpToolReply toolReply = [this, key, done, finish](const McpToolResult &res) {
            if (*done) return;
            *done = true;
            mPending.erase(key);
            finish(res, false);
        };
        mPending[key] = Pending{nullptr, done};
        std::function<void()> stop;
        try
        {
            stop = tool->asyncHandler(args, toolReply);
        }
        catch (const std::exception &ex)
        {
            toolReply(McpToolResult::error(QString("Tool failed: ") + ex.what()));
        }
        if (*done) return true; //answered at once
        mPending[key].stop = [stop, finish]() {
            if (stop) stop();
            finish(McpToolResult::error("Cancelled"), true);
        };
        return false;
    }

    McpToolResult res;
    try
    {
        res = tool->handler ? tool->handler(args) : McpToolResult::error("Tool has no handler");
    }
    catch (const std::exception &ex)
    {
        res = McpToolResult::error(QString("Tool failed: ") + ex.what());
    }
    finish(res, false);
    return true;
}

static bool matchesType(const QJsonValue &v, const QString &type)
{
    if (type == "string") return v.isString();
    if (type == "boolean") return v.isBool();
    if (type == "number") return v.isDouble();
    if (type == "integer")
    {
        if (!v.isDouble()) return false;
        const double d = v.toDouble();
        return d == static_cast<double>(static_cast<qint64>(d));
    }
    if (type == "array") return v.isArray();
    if (type == "object") return v.isObject();
    return true; //a type we do not check
}

static bool matchesSchemaType(const QJsonValue &v, const QJsonValue &typeSpec)
{
    if (typeSpec.isString()) return matchesType(v, typeSpec.toString());
    if (typeSpec.isArray())
    {
        for (const QJsonValue &t : typeSpec.toArray())
            if (matchesType(v, t.toString())) return true;
        return false;
    }
    return true;
}

QString McpDispatcher::validateArguments(const QJsonObject &schema, const QJsonObject &args)
{
    const QJsonObject props = schema.value("properties").toObject();

    for (const QJsonValue &req : schema.value("required").toArray())
    {
        if (!args.contains(req.toString()))
            return QString("missing required argument '%1'").arg(req.toString());
    }

    for (auto it = args.constBegin(); it != args.constEnd(); ++it)
    {
        if (!props.contains(it.key()))
        {
            if (schema.value("additionalProperties").toBool(true)) continue;
            return QString("unknown argument '%1'").arg(it.key());
        }
        const QJsonObject prop = props.value(it.key()).toObject();
        if (prop.contains("type") && !matchesSchemaType(it.value(), prop.value("type")))
            return QString("argument '%1' should be of type %2").arg(it.key(),
                       prop.value("type").isArray() ? "one of the listed types" : prop.value("type").toString());

        if (prop.contains("enum"))
        {
            if (!prop.value("enum").toArray().contains(it.value()))
                return QString("argument '%1' must be one of the listed values").arg(it.key());
        }

        if (it.value().isDouble())
        {
            const double d = it.value().toDouble();
            if (prop.contains("minimum") && d < prop.value("minimum").toDouble())
                return QString("argument '%1' must be at least %2").arg(it.key()).arg(prop.value("minimum").toDouble());
            if (prop.contains("maximum") && d > prop.value("maximum").toDouble())
                return QString("argument '%1' must be at most %2").arg(it.key()).arg(prop.value("maximum").toDouble());
        }
    }
    return QString();
}
