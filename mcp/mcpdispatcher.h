#ifndef MCPDISPATCHER_H
#define MCPDISPATCHER_H

#include <QJsonObject>
#include <QJsonValue>
#include <QList>
#include <QString>
#include <QStringList>
#include <functional>
#include <map>
#include <memory>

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

//Hands a tool's result back when it is ready. Calling it more than once does nothing.
using McpToolReply = std::function<void(const McpToolResult &)>;

struct McpTool
{
    QString name;
    QString title;
    QString description;
    QJsonObject inputSchema;  //JSON Schema for the arguments object
    bool readOnly = true;     //advertised to clients as readOnlyHint / destructiveHint. A tool that
                              //changes SavvyCAN is refused unless control is allowed.
    std::function<McpToolResult(const QJsonObject &args)> handler;

    //Instead of handler, for a tool that answers later (e.g. waits for a frame): start the work,
    //call reply when done, and return a function that stops it early (the request was cancelled
    //or the client went away). The reply must not be called after the stop function has run.
    std::function<std::function<void()>(const QJsonObject &args, McpToolReply reply)> asyncHandler = nullptr;

    //Sends onto a bus. Refused unless transmit is allowed (a switch of its own: allowing control
    //does not allow it, and it does not need control).
    bool transmit = false;
};

//One finished tools/call, for the activity log.
struct McpCallRecord
{
    QString tool;
    QJsonObject arguments;
    bool ok = true;
    bool cancelled = false;
    QString resultText;
    qint64 durationMs = 0;
};

class McpDispatcher
{
public:
    McpDispatcher(const QString &serverName, const QString &serverVersion);

    void registerTool(const McpTool &tool);
    const QList<McpTool> &tools() const { return mTools; }

    //Handle one JSON-RPC message. reply is called with the answer, at once or (for a tool that
    //waits) later; it is not called for a notification (a message without an id), which gets no
    //reply, or for a request that is cancelled first. Returns true if reply has already been called
    //or never will be, false if the answer is still to come.
    //session tells clients apart: request ids are only unique within one client's session.
    using Reply = std::function<void(const QJsonObject &)>;
    bool handleMessage(const QJsonValue &message, const Reply &reply, const QString &session = QString());

    //Synchronous form: the reply, or an empty object for a notification. A tool that has not
    //answered by the time it returns is cancelled and reported as an internal error.
    QJsonObject handleMessage(const QJsonValue &message);

    //Stop a request that is still waiting (its client disconnected, or sent notifications/cancelled).
    //Its reply is never sent.
    void cancel(const QJsonValue &requestId, const QString &session = QString());
    bool isPending(const QJsonValue &requestId, const QString &session = QString()) const;
    int pendingCount() const { return int(mPending.size()); }

    //Tools that are not read-only are refused while this is false.
    void setControlAllowed(bool allowed) { mControlAllowed = allowed; }
    bool controlAllowed() const { return mControlAllowed; }
    //What the refusal says, e.g. where in the GUI to turn control on.
    void setControlRefusal(const QString &text) { mControlRefusal = text; }

    //Tools marked transmit are refused while this is false.
    void setTransmitAllowed(bool allowed) { mTransmitAllowed = allowed; }
    bool transmitAllowed() const { return mTransmitAllowed; }
    void setTransmitRefusal(const QString &text) { mTransmitRefusal = text; }

    void setInstructions(const QString &text) { mInstructions = text; }

    //Protocol versions this server speaks, newest first.
    static QStringList supportedProtocolVersions();

    //Called after each tools/call finishes (or is cancelled), for activity display.
    std::function<void(const McpCallRecord &)> onToolCalled;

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
    bool handleToolsCall(const QJsonValue &id, const QJsonObject &params, const Reply &reply, const QString &session);
    static QJsonObject makeResult(const QJsonValue &id, const QJsonObject &result);
    static QJsonObject toolResultJson(const McpToolResult &res);
    static QString idKey(const QJsonValue &id, const QString &session);

    QString mServerName;
    QString mServerVersion;
    QString mInstructions;
    QList<McpTool> mTools;
    bool mControlAllowed = false;
    QString mControlRefusal;
    bool mTransmitAllowed = false;
    QString mTransmitRefusal;

    struct Pending
    {
        std::function<void()> stop;
        std::shared_ptr<bool> done;
    };
    std::map<QString, Pending> mPending; //requests whose tool has not answered yet, by id
};

#endif // MCPDISPATCHER_H
