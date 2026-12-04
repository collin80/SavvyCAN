#include "mcpdispatcher.h"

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

QJsonObject McpDispatcher::handleMessage(const QJsonValue &message)
{
    if (!message.isObject())
        return makeError(QJsonValue::Null, InvalidRequest, "Expected a JSON-RPC request object");

    const QJsonObject msg = message.toObject();
    const QJsonValue id = msg.value("id");
    const bool isNotification = id.isUndefined();

    if (msg.value("jsonrpc").toString() != "2.0" || !msg.value("method").isString())
    {
        if (isNotification) return QJsonObject(); //responses from the client, or junk: nothing to answer
        return makeError(id, InvalidRequest, "Not a JSON-RPC 2.0 request");
    }

    const QString method = msg.value("method").toString();
    const QJsonObject params = msg.value("params").toObject();

    //Notifications (notifications/initialized, notifications/cancelled, ...) need no action here.
    if (isNotification) return QJsonObject();

    if (method == "initialize") return handleInitialize(id, params);
    if (method == "ping") return makeResult(id, QJsonObject());
    if (method == "tools/list") return handleToolsList(id);
    if (method == "tools/call") return handleToolsCall(id, params);

    return makeError(id, MethodNotFound, "Method not found: " + method);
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
        {"instructions",
         "SavvyCAN is a CAN bus capture and reverse engineering tool that is running on the user's "
         "computer. These tools observe what it is doing: get_status first for connections and "
         "capture state, get_id_summary for a cheap overview of the traffic, then get_frames for raw frames. "
         "IDs and data bytes are hexadecimal."}
    };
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
                 {"openWorldHint", false}
             }}
        });
    }
    return makeResult(id, QJsonObject{{"tools", list}});
}

QJsonObject McpDispatcher::handleToolsCall(const QJsonValue &id, const QJsonObject &params)
{
    const QString name = params.value("name").toString();
    const McpTool *tool = nullptr;
    for (const McpTool &t : std::as_const(mTools))
        if (t.name == name) { tool = &t; break; }

    if (!tool) return makeError(id, InvalidParams, "Unknown tool: " + name);

    const QJsonValue argsVal = params.value("arguments");
    if (!argsVal.isUndefined() && !argsVal.isNull() && !argsVal.isObject())
        return makeError(id, InvalidParams, "arguments must be an object");
    const QJsonObject args = argsVal.toObject();

    //Bad arguments are reported as a tool error rather than a protocol error, so the model sees
    //the message and can correct its call.
    McpToolResult res;
    const QString problem = validateArguments(tool->inputSchema, args);
    if (!problem.isEmpty())
    {
        res = McpToolResult::error("Invalid arguments: " + problem);
    }
    else
    {
        try
        {
            res = tool->handler ? tool->handler(args) : McpToolResult::error("Tool has no handler");
        }
        catch (const std::exception &ex)
        {
            res = McpToolResult::error(QString("Tool failed: ") + ex.what());
        }
    }

    if (onToolCalled) onToolCalled(name, !res.isError);

    QJsonObject result{
        {"content", QJsonArray{QJsonObject{{"type", "text"}, {"text", res.text}}}},
        {"isError", res.isError}
    };
    return makeResult(id, result);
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
