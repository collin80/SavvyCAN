#ifndef MCPHTTP_H
#define MCPHTTP_H

#include <QByteArray>
#include <QHash>
#include <QString>

/*
 * Just enough HTTP/1.1 for the MCP Streamable HTTP transport: requests with a Content-Length body,
 * keep-alive, no chunked uploads. QtCore only so it can be unit tested.
 */

struct McpHttpRequest
{
    QByteArray method;
    QByteArray path;                       //without any query string
    QHash<QByteArray, QByteArray> headers; //names lower-cased
    QByteArray body;

    QByteArray header(const QByteArray &name) const { return headers.value(name.toLower()); }
    bool wantsClose() const;
};

class McpHttp
{
public:
    enum ParseStatus { Incomplete, Complete, Bad };

    static constexpr int MaxHeaderBytes = 16 * 1024;
    static constexpr int MaxBodyBytes = 1024 * 1024;

    //Try to take one request off the front of buffer. On Complete, req is filled in and consumed
    //says how many bytes it used. On Bad, error holds the status code and reason to send back.
    static ParseStatus parse(const QByteArray &buffer, McpHttpRequest &req, int &consumed,
                             int &errorStatus, QByteArray &errorReason);

    static QByteArray buildResponse(int status, const QByteArray &reason,
                                    const QList<QPair<QByteArray, QByteArray>> &headers,
                                    const QByteArray &body, bool close);

    //true for an Origin header that points at this computer (or no Origin at all). The MCP spec
    //requires checking it so a web page cannot use the browser to reach the local server.
    static bool isLocalOrigin(const QByteArray &origin);
};

#endif // MCPHTTP_H
