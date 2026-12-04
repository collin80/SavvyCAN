#include "mcphttp.h"

#include <QList>
#include <QUrl>

bool McpHttpRequest::wantsClose() const
{
    return header("connection").toLower().contains("close");
}

McpHttp::ParseStatus McpHttp::parse(const QByteArray &buffer, McpHttpRequest &req, int &consumed,
                                    int &errorStatus, QByteArray &errorReason)
{
    consumed = 0;
    const int headerEnd = buffer.indexOf("\r\n\r\n");
    if (headerEnd < 0)
    {
        if (buffer.size() > MaxHeaderBytes)
        {
            errorStatus = 431;
            errorReason = "Request Header Fields Too Large";
            return Bad;
        }
        return Incomplete;
    }
    if (headerEnd > MaxHeaderBytes)
    {
        errorStatus = 431;
        errorReason = "Request Header Fields Too Large";
        return Bad;
    }

    const QList<QByteArray> lines = buffer.left(headerEnd).split('\n');
    const QList<QByteArray> requestLine = lines.first().trimmed().split(' ');
    if (requestLine.size() != 3 || !requestLine[2].startsWith("HTTP/1."))
    {
        errorStatus = 400;
        errorReason = "Bad Request";
        return Bad;
    }

    req = McpHttpRequest();
    req.method = requestLine[0];
    req.path = requestLine[1];
    const int q = req.path.indexOf('?');
    if (q >= 0) req.path.truncate(q);

    for (int i = 1; i < lines.size(); i++)
    {
        const QByteArray line = lines[i].trimmed();
        if (line.isEmpty()) continue;
        const int colon = line.indexOf(':');
        if (colon <= 0)
        {
            errorStatus = 400;
            errorReason = "Bad Request";
            return Bad;
        }
        req.headers.insert(line.left(colon).trimmed().toLower(), line.mid(colon + 1).trimmed());
    }

    if (req.headers.contains("transfer-encoding"))
    {
        errorStatus = 411;
        errorReason = "Length Required";
        return Bad;
    }

    int bodyLen = 0;
    if (req.headers.contains("content-length"))
    {
        bool ok = false;
        bodyLen = req.headers.value("content-length").toInt(&ok);
        if (!ok || bodyLen < 0)
        {
            errorStatus = 400;
            errorReason = "Bad Request";
            return Bad;
        }
        if (bodyLen > MaxBodyBytes)
        {
            errorStatus = 413;
            errorReason = "Content Too Large";
            return Bad;
        }
    }

    const int bodyStart = headerEnd + 4;
    if (buffer.size() < bodyStart + bodyLen) return Incomplete;

    req.body = buffer.mid(bodyStart, bodyLen);
    consumed = bodyStart + bodyLen;
    return Complete;
}

QByteArray McpHttp::buildResponse(int status, const QByteArray &reason,
                                  const QList<QPair<QByteArray, QByteArray>> &headers,
                                  const QByteArray &body, bool close)
{
    QByteArray out = "HTTP/1.1 " + QByteArray::number(status) + " " + reason + "\r\n";
    for (const auto &h : headers)
        out += h.first + ": " + h.second + "\r\n";
    out += "Content-Length: " + QByteArray::number(body.size()) + "\r\n";
    out += close ? "Connection: close\r\n" : "Connection: keep-alive\r\n";
    out += "\r\n";
    out += body;
    return out;
}

bool McpHttp::isLocalOrigin(const QByteArray &origin)
{
    if (origin.isEmpty()) return true; //not from a browser
    if (origin == "null") return false;
    const QUrl url(QString::fromUtf8(origin));
    if (!url.isValid()) return false;
    const QString host = url.host().toLower();
    return host == "localhost" || host == "127.0.0.1" || host == "::1";
}
