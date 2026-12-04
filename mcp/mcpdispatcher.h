#ifndef MCPDISPATCHER_H
#define MCPDISPATCHER_H

#include <QJsonObject>
#include <QJsonValue>
#include <QList>
#include <QString>
#include <QStringList>
#include <functional>

/*
 * The Model Context Protocol (MCP) side of SavvyCAN's agent interface: JSON-RPC 2.0 messages in,
 * JSON-RPC replies out. It knows nothing about HTTP or about CAN; McpServer carries the messages
 * and the tool modules (mcptools_*.cpp) register what the agent can call.
 *
 * Depends on QtCore only, so it can be unit tested without a GUI.
 */

struct McpToolResult
{
    QString text;            //what the agent reads; keep it compact, it costs the agent tokens
    bool isError = false;    //a tool-level failure (bad arguments, nothing to report on, ...)

    static McpToolResult ok(const QString &text) { return {text, false}; }
    static McpToolResult error(const QString &text) { return {text, true}; }
};

struct McpTool
{
    QString name;
    QString title;
    QString description;
    QJsonObject inputSchema;  //JSON Schema for the arguments object
    bool readOnly = true;     //advertised to clients as readOnlyHint / destructiveHint
    std::function<McpToolResult(const QJsonObject &args)> handler;
};

class McpDispatcher
{
public:
    McpDispatcher(const QString &serverName, const QString &serverVersion);

    void registerTool(const McpTool &tool);
    const QList<McpTool> &tools() const { return mTools; }

    //Handle one JSON-RPC message. Returns the reply, or an empty object for a notification
    //(a message without an id), which gets no reply.
    QJsonObject handleMessage(const QJsonValue &message);

    //Protocol versions this server speaks, newest first.
    static QStringList supportedProtocolVersions();

    //Called after each tools/call, for activity display. Arguments: tool name, success.
    std::function<void(const QString &, bool)> onToolCalled;

    //JSON-RPC error codes
    enum ErrorCode {
        ParseError = -32700,
        InvalidRequest = -32600,
        MethodNotFound = -32601,
        InvalidParams = -32602,
        InternalError = -32603
    };

    static QJsonObject makeError(const QJsonValue &id, int code, const QString &message);

    //Check args against the subset of JSON Schema the tools use (object with typed properties,
    //required list). Returns an empty string if they fit, otherwise what is wrong.
    static QString validateArguments(const QJsonObject &schema, const QJsonObject &args);

private:
    QJsonObject handleInitialize(const QJsonValue &id, const QJsonObject &params);
    QJsonObject handleToolsList(const QJsonValue &id);
    QJsonObject handleToolsCall(const QJsonValue &id, const QJsonObject &params);
    static QJsonObject makeResult(const QJsonValue &id, const QJsonObject &result);

    QString mServerName;
    QString mServerVersion;
    QList<McpTool> mTools;
};

#endif // MCPDISPATCHER_H
