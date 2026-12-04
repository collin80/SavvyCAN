#include <QtTest>
#include <QJsonArray>
#include <QJsonObject>

#include "mcp/mcpdispatcher.h"
#include "mcp/mcpframetap.h"
#include "mcp/mcphttp.h"

/*
 * Tests for the MCP (AI agent access) pieces that do not need a GUI or a network:
 * the JSON-RPC dispatcher, the HTTP request parser and the live frame recorder.
 */
class TestMcp : public QObject
{
    Q_OBJECT

private:
    static QJsonObject request(int id, const QString &method, const QJsonObject &params = QJsonObject())
    {
        QJsonObject o{{"jsonrpc", "2.0"}, {"id", id}, {"method", method}};
        if (!params.isEmpty()) o.insert("params", params);
        return o;
    }

    static McpDispatcher makeDispatcher()
    {
        McpDispatcher d("savvycan", "test");
        d.registerTool(McpTool{
            "echo", "Echo", "Repeats its text",
            QJsonObject{{"type", "object"},
                        {"properties", QJsonObject{
                             {"text", QJsonObject{{"type", "string"}}},
                             {"count", QJsonObject{{"type", "integer"}, {"minimum", 1}, {"maximum", 3}}},
                             {"mode", QJsonObject{{"type", "string"}, {"enum", QJsonArray{"a", "b"}}}}}},
                        {"required", QJsonArray{"text"}},
                        {"additionalProperties", false}},
            true,
            [](const QJsonObject &args) {
                return McpToolResult::ok(args.value("text").toString().repeated(args.value("count").toInt(1)));
            }});
        return d;
    }

    static CommFrame frame(quint32 id, const QByteArray &data, int bus = 0, qint64 us = 0)
    {
        CommFrame f;
        f.setFrameId(id);
        f.setPayload(data);
        f.setBus(bus);
        f.setTimeStamp(CommFrame::TimeStamp(0, us));
        return f;
    }

private slots:
    // ------------------------------------------------ dispatcher

    void initializeNegotiatesVersion()
    {
        McpDispatcher d = makeDispatcher();
        QJsonObject r = d.handleMessage(request(1, "initialize", {{"protocolVersion", "2025-06-18"}}));
        QCOMPARE(r.value("id").toInt(), 1);
        QCOMPARE(r.value("result").toObject().value("protocolVersion").toString(), QString("2025-06-18"));
        QVERIFY(r.value("result").toObject().value("capabilities").toObject().contains("tools"));

        r = d.handleMessage(request(2, "initialize", {{"protocolVersion", "1999-01-01"}}));
        QCOMPARE(r.value("result").toObject().value("protocolVersion").toString(),
                 McpDispatcher::supportedProtocolVersions().first());
    }

    void notificationsGetNoReply()
    {
        McpDispatcher d = makeDispatcher();
        QVERIFY(d.handleMessage(QJsonObject{{"jsonrpc", "2.0"}, {"method", "notifications/initialized"}}).isEmpty());
    }

    void unknownMethodAndBadRequests()
    {
        McpDispatcher d = makeDispatcher();
        QJsonObject r = d.handleMessage(request(3, "resources/list"));
        QCOMPARE(r.value("error").toObject().value("code").toInt(), (int)McpDispatcher::MethodNotFound);

        r = d.handleMessage(QJsonObject{{"jsonrpc", "1.0"}, {"id", 4}, {"method", "ping"}});
        QCOMPARE(r.value("error").toObject().value("code").toInt(), (int)McpDispatcher::InvalidRequest);

        r = d.handleMessage(QJsonValue(QJsonArray{}));
        QCOMPARE(r.value("error").toObject().value("code").toInt(), (int)McpDispatcher::InvalidRequest);

        r = d.handleMessage(request(5, "ping"));
        QVERIFY(r.value("result").isObject());
    }

    void toolsListHasSchemaAndAnnotations()
    {
        McpDispatcher d = makeDispatcher();
        const QJsonArray tools = d.handleMessage(request(1, "tools/list")).value("result").toObject().value("tools").toArray();
        QCOMPARE(tools.size(), 1);
        const QJsonObject t = tools.first().toObject();
        QCOMPARE(t.value("name").toString(), QString("echo"));
        QCOMPARE(t.value("inputSchema").toObject().value("type").toString(), QString("object"));
        QCOMPARE(t.value("annotations").toObject().value("readOnlyHint").toBool(), true);
        QCOMPARE(t.value("annotations").toObject().value("destructiveHint").toBool(), false);
    }

    void toolsCall()
    {
        McpDispatcher d = makeDispatcher();
        QString called;
        d.onToolCalled = [&called](const QString &n, bool) { called = n; };

        QJsonObject r = d.handleMessage(request(1, "tools/call", {{"name", "echo"}, {"arguments", QJsonObject{{"text", "ab"}, {"count", 2}}}}));
        QJsonObject res = r.value("result").toObject();
        QCOMPARE(res.value("isError").toBool(), false);
        QCOMPARE(res.value("content").toArray().first().toObject().value("text").toString(), QString("abab"));
        QCOMPARE(called, QString("echo"));

        //unknown tool: protocol error
        r = d.handleMessage(request(2, "tools/call", {{"name", "nope"}}));
        QCOMPARE(r.value("error").toObject().value("code").toInt(), (int)McpDispatcher::InvalidParams);

        //bad arguments: tool error the model can read and fix
        r = d.handleMessage(request(3, "tools/call", {{"name", "echo"}, {"arguments", QJsonObject{{"count", 2}}}}));
        res = r.value("result").toObject();
        QCOMPARE(res.value("isError").toBool(), true);
        QVERIFY(res.value("content").toArray().first().toObject().value("text").toString().contains("text"));
    }

    void validateArguments_data()
    {
        QTest::addColumn<QJsonObject>("args");
        QTest::addColumn<bool>("valid");
        QTest::newRow("ok") << QJsonObject{{"text", "x"}} << true;
        QTest::newRow("missing required") << QJsonObject{{"count", 1}} << false;
        QTest::newRow("wrong type") << QJsonObject{{"text", 5}} << false;
        QTest::newRow("not an integer") << QJsonObject{{"text", "x"}, {"count", 1.5}} << false;
        QTest::newRow("below minimum") << QJsonObject{{"text", "x"}, {"count", 0}} << false;
        QTest::newRow("above maximum") << QJsonObject{{"text", "x"}, {"count", 4}} << false;
        QTest::newRow("enum ok") << QJsonObject{{"text", "x"}, {"mode", "b"}} << true;
        QTest::newRow("enum bad") << QJsonObject{{"text", "x"}, {"mode", "c"}} << false;
        QTest::newRow("unknown argument") << QJsonObject{{"text", "x"}, {"extra", 1}} << false;
    }

    void validateArguments()
    {
        QFETCH(QJsonObject, args);
        QFETCH(bool, valid);
        const QJsonObject schema = makeDispatcher().tools().first().inputSchema;
        QCOMPARE(McpDispatcher::validateArguments(schema, args).isEmpty(), valid);
    }

    // ------------------------------------------------ HTTP

    void httpParse()
    {
        McpHttpRequest req;
        int consumed = 0, status = 0;
        QByteArray reason;

        const QByteArray one = "POST /mcp?x=1 HTTP/1.1\r\nHost: localhost\r\nContent-Length: 4\r\nAuthorization: Bearer abc\r\n\r\n{}{}";
        QCOMPARE(McpHttp::parse(one.left(one.size() - 2), req, consumed, status, reason), McpHttp::Incomplete);
        QCOMPARE(McpHttp::parse(one, req, consumed, status, reason), McpHttp::Complete);
        QCOMPARE(req.method, QByteArray("POST"));
        QCOMPARE(req.path, QByteArray("/mcp"));
        QCOMPARE(req.header("Authorization"), QByteArray("Bearer abc"));
        QCOMPARE(req.body, QByteArray("{}{}"));
        QCOMPARE(consumed, one.size());

        //two pipelined requests: the first is taken, the second left
        const QByteArray two = one + "GET /mcp HTTP/1.1\r\n\r\n";
        QCOMPARE(McpHttp::parse(two, req, consumed, status, reason), McpHttp::Complete);
        QCOMPARE(McpHttp::parse(two.mid(consumed), req, consumed, status, reason), McpHttp::Complete);
        QCOMPARE(req.method, QByteArray("GET"));
    }

    void httpParseRejects()
    {
        McpHttpRequest req;
        int consumed = 0, status = 0;
        QByteArray reason;

        QCOMPARE(McpHttp::parse("POST /mcp HTTP/1.1\r\nTransfer-Encoding: chunked\r\n\r\n", req, consumed, status, reason), McpHttp::Bad);
        QCOMPARE(status, 411);
        QCOMPARE(McpHttp::parse("POST /mcp HTTP/1.1\r\nContent-Length: 99999999\r\n\r\n", req, consumed, status, reason), McpHttp::Bad);
        QCOMPARE(status, 413);
        QCOMPARE(McpHttp::parse("garbage\r\n\r\n", req, consumed, status, reason), McpHttp::Bad);
        QCOMPARE(status, 400);
        QCOMPARE(McpHttp::parse(QByteArray(McpHttp::MaxHeaderBytes + 10, 'a'), req, consumed, status, reason), McpHttp::Bad);
        QCOMPARE(status, 431);
    }

    void origin()
    {
        QVERIFY(McpHttp::isLocalOrigin(""));
        QVERIFY(McpHttp::isLocalOrigin("http://localhost:3000"));
        QVERIFY(McpHttp::isLocalOrigin("http://127.0.0.1"));
        QVERIFY(McpHttp::isLocalOrigin("http://[::1]:8080"));
        QVERIFY(!McpHttp::isLocalOrigin("https://evil.example.com"));
        QVERIFY(!McpHttp::isLocalOrigin("http://localhost.evil.example.com"));
        QVERIFY(!McpHttp::isLocalOrigin("null"));
    }

    // ------------------------------------------------ frame tap

    void tapRingAndCursor()
    {
        McpFrameTap tap(5);
        QVector<CommFrame> frames;
        for (int i = 0; i < 8; i++) frames.append(frame(0x100 + (i % 2), QByteArray(1, char(i)), 0, i * 1000));
        tap.addFrames(frames);

        QCOMPARE(tap.totalFrames(), quint64(8));
        QCOMPARE(tap.oldestSeq(), quint64(3)); //5 held: seq 3..7

        quint64 next = 0, missed = 0;
        auto got = tap.framesSince(0, 100, nullptr, &next, &missed);
        QCOMPARE(missed, quint64(3));
        QCOMPARE(got.size(), 5);
        QCOMPARE(got.first().seq, quint64(3));
        QCOMPARE(next, quint64(8));

        //limit, then continue from the cursor
        got = tap.framesSince(3, 2, nullptr, &next, &missed);
        QCOMPARE(got.size(), 2);
        QCOMPARE(next, quint64(5));
        got = tap.framesSince(next, 100, nullptr, &next, &missed);
        QCOMPARE(got.size(), 3);
        QCOMPARE(missed, quint64(0));

        //filter: only ID 0x101 (odd seqs)
        auto only101 = [](const CommFrame &f) { return f.frameId() == 0x101; };
        got = tap.framesSince(3, 100, only101, &next, &missed);
        QCOMPARE(got.size(), 3);
        QCOMPARE(got.first().seq, quint64(3));
        got = tap.latestFrames(2, only101, &next);
        QCOMPARE(got.size(), 2);
        QCOMPARE(got[0].seq, quint64(5));
        QCOMPARE(got[1].seq, quint64(7));
        QCOMPARE(next, quint64(8));

        //nothing new
        got = tap.framesSince(8, 100, nullptr, &next, &missed);
        QVERIFY(got.isEmpty());
        QCOMPARE(next, quint64(8));
    }

    void tapStats()
    {
        McpFrameTap tap(10);
        tap.addFrames({frame(0x7E8, QByteArray::fromHex("0102030405"), 0, 0),
                       frame(0x7E8, QByteArray::fromHex("01FF030405"), 0, 10000),
                       frame(0x7E8, QByteArray::fromHex("01FF0304AA"), 0, 20000),
                       frame(0x7E8, QByteArray::fromHex("00"), 1, 0)}); //same ID, other bus

        QCOMPARE(tap.idStats().size(), 2);
        const McpFrameTap::IdStats st = tap.idStats().value(McpFrameTap::statsKey(frame(0x7E8, {}, 0)));
        QCOMPARE(st.count, quint64(3));
        QCOMPARE(st.changedMask, quint64((1 << 1) | (1 << 4)));
        QCOMPARE(st.lastUs - st.firstUs, qint64(20000));

        tap.resetStats();
        QVERIFY(tap.idStats().isEmpty());
        QCOMPARE(tap.totalFrames(), quint64(4)); //frames are kept
    }

    void formatting()
    {
        CommFrame f = frame(0x7E8, QByteArray::fromHex("02410c"), 2);
        QCOMPARE(McpFrameTap::formatFrame(f), QString("b2 7E8 [3] 02 41 0C"));
        f.setExtendedFrameFormat(true);
        f.setFrameId(0x18FEF100);
        QCOMPARE(McpFrameTap::formatFrame(f), QString("b2 18FEF100 [3] 02 41 0C ext"));

        quint32 id = 0;
        QVERIFY(McpFrameTap::parseId(QJsonValue("0x7E8"), &id));
        QCOMPARE(id, 0x7E8u);
        QVERIFY(McpFrameTap::parseId(QJsonValue("7e8"), &id));
        QCOMPARE(id, 0x7E8u);
        QVERIFY(McpFrameTap::parseId(QJsonValue(2024), &id));
        QCOMPARE(id, 2024u);
        QVERIFY(!McpFrameTap::parseId(QJsonValue("xyz"), &id));
        QVERIFY(!McpFrameTap::parseId(QJsonValue(-1), &id));
        QVERIFY(!McpFrameTap::parseId(QJsonValue(1.5), &id));
    }
};

QTEST_GUILESS_MAIN(TestMcp)
#include "tst_mcp.moc"
