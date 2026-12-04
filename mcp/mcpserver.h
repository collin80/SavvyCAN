#ifndef MCPSERVER_H
#define MCPSERVER_H

#include <QHash>
#include <QObject>
#include <QSet>
#include <QString>

#include "mcpdispatcher.h"
#include "mcphttp.h"

class QTcpServer;
class QTcpSocket;

/*
 * MCP server using the Streamable HTTP transport, listening on this computer only
 * (127.0.0.1 and ::1). Every request needs "Authorization: Bearer <token>".
 *
 * Runs on the GUI thread: the tools read the frame model and connection list directly, and each
 * request is small, so there is no locking to get wrong.
 */
class McpServer : public QObject
{
    Q_OBJECT

public:
    static constexpr quint16 DefaultPort = 8765;

    explicit McpServer(QObject *parent = nullptr);
    ~McpServer() override;

    McpDispatcher &dispatcher() { return mDispatcher; }

    bool start(quint16 port, const QString &token);
    void stop();
    bool isRunning() const;
    quint16 port() const { return mPort; }
    QString errorString() const { return mError; }

    //Endpoint URL clients connect to.
    QString url() const;

    //A new random token for Settings.
    static QString generateToken();

signals:
    void runningChanged(bool running);
    void toolCalled(const QString &name, bool ok);

private slots:
    void onNewConnection();

private:
    void onReadyRead(QTcpSocket *sock);
    void handleRequest(QTcpSocket *sock, const McpHttpRequest &req);
    void send(QTcpSocket *sock, int status, const QByteArray &reason, const QByteArray &body,
              const QList<QPair<QByteArray, QByteArray>> &headers, bool close);
    void sendJson(QTcpSocket *sock, int status, const QByteArray &reason, const QJsonObject &obj,
                  const QList<QPair<QByteArray, QByteArray>> &extraHeaders, bool close);
    bool tokenMatches(const QByteArray &authHeader) const;

    McpDispatcher mDispatcher;
    QList<QTcpServer *> mListeners;
    QHash<QTcpSocket *, QByteArray> mBuffers;
    QSet<QByteArray> mSessions;
    QString mToken;
    quint16 mPort = 0;
    QString mError;
};

#endif // MCPSERVER_H
