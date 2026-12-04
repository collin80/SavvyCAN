#include "mcpserver.h"

#include <QDebug>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QRandomGenerator>
#include <QTcpServer>
#include <QTcpSocket>
#include <QPointer>
#include <memory>
#include <QTimer>
#include <QUuid>

#include "config.h"

McpServer::McpServer(QObject *parent)
    : QObject(parent), mDispatcher("savvycan", QString::number(VERSION))
{
    mDispatcher.onToolCalled = [this](const McpCallRecord &call) { emit toolCalled(call); };
}

McpServer::~McpServer()
{
    stop();
}

QString McpServer::generateToken()
{
    QByteArray bytes(24, Qt::Uninitialized);
    QRandomGenerator::system()->fillRange(reinterpret_cast<quint32 *>(bytes.data()), bytes.size() / 4);
    return QString::fromLatin1(bytes.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
}

bool McpServer::isRunning() const
{
    return !mListeners.isEmpty();
}

QString McpServer::url() const
{
    return QString("http://127.0.0.1:%1/mcp").arg(mPort);
}

bool McpServer::start(quint16 port, const QString &token)
{
    stop();
    mError.clear();

    if (token.isEmpty())
    {
        mError = tr("No access token set");
        return false;
    }
    mToken = token;
    mPort = port;

    //IPv4 is required; IPv6 loopback is a bonus so "localhost" works wherever it resolves to ::1 first.
    const QList<QHostAddress> addrs{QHostAddress::LocalHost, QHostAddress::LocalHostIPv6};
    for (const QHostAddress &addr : addrs)
    {
        auto *srv = new QTcpServer(this);
        if (srv->listen(addr, port))
        {
            connect(srv, &QTcpServer::newConnection, this, &McpServer::onNewConnection);
            mListeners.append(srv);
        }
        else
        {
            if (addr == QHostAddress::LocalHost) mError = srv->errorString();
            delete srv;
            if (addr == QHostAddress::LocalHost) break;
        }
    }

    if (mListeners.isEmpty())
    {
        qWarning() << "MCP server failed to listen on port" << port << ":" << mError;
        emit runningChanged(false);
        return false;
    }

    qDebug() << "MCP server listening on" << url();
    emit runningChanged(true);
    return true;
}

void McpServer::stop()
{
    const bool wasRunning = isRunning();
    const QList<Waiting> waiting = mWaiting.values();
    mWaiting.clear();
    for (const Waiting &w : waiting) mDispatcher.cancel(w.id, w.session);
    for (QTcpSocket *sock : mBuffers.keys())
    {
        sock->disconnect(this);
        sock->abort();
    }
    mBuffers.clear();
    mSessions.clear();
    qDeleteAll(mListeners); //also deletes their sockets, which are children of the listener
    mListeners.clear();
    if (wasRunning) emit runningChanged(false);
}

void McpServer::onNewConnection()
{
    auto *srv = qobject_cast<QTcpServer *>(sender());
    if (!srv) return;
    while (QTcpSocket *sock = srv->nextPendingConnection())
    {
        mBuffers.insert(sock, QByteArray());
        connect(sock, &QTcpSocket::readyRead, this, [this, sock]() { onReadyRead(sock); });
        connect(sock, &QTcpSocket::disconnected, this, [this, sock]() {
            mBuffers.remove(sock);
            //a client that gives up on a waiting call (timeout, user pressed Esc) just closes the connection
            if (mWaiting.contains(sock))
            {
                const Waiting w = mWaiting.take(sock);
                mDispatcher.cancel(w.id, w.session);
            }
            sock->deleteLater();
        });
    }
}

void McpServer::onReadyRead(QTcpSocket *sock)
{
    if (!mBuffers.contains(sock)) return;
    mBuffers[sock] += sock->readAll();
    processBuffer(sock);
}

void McpServer::processBuffer(QTcpSocket *sock)
{
    //A client may pipeline several requests on one keep-alive connection. They are answered in
    //order, so the next one waits while a tool is still working on this connection's last one.
    //Nothing is started while another tool runs; drainBuffers picks those requests up afterwards.
    while (mBuffers.contains(sock) && !mWaiting.contains(sock) && !mBusy)
    {
        McpHttpRequest req;
        int consumed = 0, errStatus = 0;
        QByteArray errReason;
        const McpHttp::ParseStatus st = McpHttp::parse(mBuffers[sock], req, consumed, errStatus, errReason);
        if (st == McpHttp::Incomplete) return;
        if (st == McpHttp::Bad)
        {
            send(sock, errStatus, errReason, QByteArray(), {}, true);
            return;
        }
        mBuffers[sock].remove(0, consumed);
        handleRequest(sock, req);
    }
}

void McpServer::drainBuffers()
{
    for (QTcpSocket *sock : mBuffers.keys())
        if (!mBuffers.value(sock).isEmpty()) processBuffer(sock);
}

bool McpServer::tokenMatches(const QByteArray &authHeader) const
{
    static const QByteArray prefix = "bearer ";
    if (!authHeader.toLower().startsWith(prefix)) return false;
    const QByteArray given = authHeader.mid(prefix.size()).trimmed();
    const QByteArray expected = mToken.toUtf8();
    //compare without stopping at the first difference
    unsigned char diff = given.size() == expected.size() ? 0 : 1;
    for (int i = 0; i < expected.size(); i++)
        diff |= static_cast<unsigned char>(expected[i] ^ (i < given.size() ? given[i] : 0));
    return diff == 0;
}

void McpServer::handleRequest(QTcpSocket *sock, const McpHttpRequest &req)
{
    const bool close = req.wantsClose();

    //Checked before anything else: a web page in a browser must not be able to talk to us.
    if (!McpHttp::isLocalOrigin(req.header("origin")))
    {
        send(sock, 403, "Forbidden", "Origin not allowed", {{"Content-Type", "text/plain"}}, close);
        return;
    }

    if (req.path != "/mcp")
    {
        send(sock, 404, "Not Found", "SavvyCAN MCP endpoint is /mcp", {{"Content-Type", "text/plain"}}, close);
        return;
    }

    if (!tokenMatches(req.header("authorization")))
    {
        send(sock, 401, "Unauthorized", "Missing or wrong access token. Copy it from SavvyCAN Preferences.",
             {{"Content-Type", "text/plain"}, {"WWW-Authenticate", "Bearer"}}, close);
        return;
    }

    const QByteArray protoVersion = req.header("mcp-protocol-version");
    if (!protoVersion.isEmpty() && !McpDispatcher::supportedProtocolVersions().contains(QString::fromLatin1(protoVersion)))
    {
        send(sock, 400, "Bad Request", "Unsupported MCP-Protocol-Version", {{"Content-Type", "text/plain"}}, close);
        return;
    }

    const QByteArray sessionId = req.header("mcp-session-id");

    if (req.method == "DELETE")
    {
        if (!sessionId.isEmpty() && mSessions.remove(sessionId))
            send(sock, 200, "OK", QByteArray(), {}, close);
        else
            send(sock, 404, "Not Found", QByteArray(), {}, close);
        return;
    }

    if (req.method != "POST")
    {
        //No server-initiated stream (GET) yet: the spec allows answering 405.
        send(sock, 405, "Method Not Allowed", QByteArray(), {{"Allow", "POST, DELETE"}}, close);
        return;
    }

    if (!sessionId.isEmpty() && !mSessions.contains(sessionId))
    {
        //Unknown or expired session (e.g. SavvyCAN was restarted): the client should initialize again.
        send(sock, 404, "Not Found", "Unknown session", {{"Content-Type", "text/plain"}}, close);
        return;
    }

    QJsonParseError perr;
    const QJsonDocument doc = QJsonDocument::fromJson(req.body, &perr);
    if (perr.error != QJsonParseError::NoError)
    {
        sendJson(sock, 400, "Bad Request",
                 McpDispatcher::makeError(QJsonValue::Null, McpDispatcher::ParseError, perr.errorString()), {}, close);
        return;
    }
    if (!doc.isObject())
    {
        sendJson(sock, 400, "Bad Request",
                 McpDispatcher::makeError(QJsonValue::Null, McpDispatcher::InvalidRequest,
                                          "Send one JSON-RPC message per request (batches are not supported)"), {}, close);
        return;
    }

    const QJsonObject msg = doc.object();
    const bool isInitialize = msg.value("method").toString() == "initialize";
    //Shared with the reply, which a waiting tool calls after this function has returned.
    struct CallState { bool replied = false; bool deferred = false; };
    auto state = std::make_shared<CallState>();
    QPointer<QTcpSocket> guard(sock);
    auto reply = [this, guard, close, isInitialize, state](const QJsonObject &answer) {
        state->replied = true;
        QTcpSocket *s = guard.data();
        if (state->deferred)
        {
            //a tool that waited: this connection may go on to its next request
            if (s) mWaiting.remove(s);
            QTimer::singleShot(0, this, &McpServer::drainBuffers);
        }
        if (!s || s->state() != QAbstractSocket::ConnectedState) return;
        QList<QPair<QByteArray, QByteArray>> extra;
        if (isInitialize && answer.contains("result"))
        {
            const QByteArray newId = QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
            mSessions.insert(newId);
            extra.append({"Mcp-Session-Id", newId});
        }
        sendJson(s, 200, "OK", answer, extra, close);
    };

    const QString session = QString::fromLatin1(sessionId);
    mBusy = true;
    const bool finished = mDispatcher.handleMessage(msg, reply, session);
    mBusy = false;

    //some tools (loading a log) run the event loop, during which the client may have gone away
    if (!guard || guard->state() != QAbstractSocket::ConnectedState)
    {
        if (!finished) mDispatcher.cancel(msg.value("id"), session);
    }
    else if (!finished)
    {
        state->deferred = true;
        mWaiting.insert(sock, Waiting{msg.value("id"), session});
    }
    else if (!state->replied)
    {
        //notification or a response from the client
        send(sock, 202, "Accepted", QByteArray(), {}, close);
    }
    dropCancelled();
    //requests that arrived on other connections while the tool ran
    QTimer::singleShot(0, this, &McpServer::drainBuffers);
}

//A waiting call the client cancelled (notifications/cancelled) gets no JSON-RPC reply, but its HTTP
//request still has to end: close that connection.
void McpServer::dropCancelled()
{
    QList<QTcpSocket *> dropped;
    for (auto it = mWaiting.begin(); it != mWaiting.end();)
    {
        if (mDispatcher.isPending(it->id, it->session)) { ++it; continue; }
        dropped.append(it.key());
        it = mWaiting.erase(it);
    }
    for (QTcpSocket *s : dropped)
    {
        mBuffers.remove(s);
        s->abort(); //emits disconnected, which deletes it
    }
}

void McpServer::sendJson(QTcpSocket *sock, int status, const QByteArray &reason, const QJsonObject &obj,
                         const QList<QPair<QByteArray, QByteArray>> &extraHeaders, bool close)
{
    QList<QPair<QByteArray, QByteArray>> headers{{"Content-Type", "application/json"}};
    headers.append(extraHeaders);
    send(sock, status, reason, QJsonDocument(obj).toJson(QJsonDocument::Compact), headers, close);
}

void McpServer::send(QTcpSocket *sock, int status, const QByteArray &reason, const QByteArray &body,
                     const QList<QPair<QByteArray, QByteArray>> &headers, bool close)
{
    sock->write(McpHttp::buildResponse(status, reason, headers, body, close));
    if (close)
    {
        mBuffers.remove(sock);
        sock->disconnectFromHost();
    }
}
