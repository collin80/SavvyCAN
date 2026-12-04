#include <QtTest>
#include <QJsonArray>
#include <QJsonObject>
#include <QTemporaryDir>

#include "mcp/mcpdispatcher.h"
#include "mcp/mcpfiles.h"
#include "mcp/mcpframematch.h"
#include "mcp/mcpframetap.h"
#include "mcp/mcphttp.h"
#include "mcp/mcptransmit.h"

/*
 * Tests for the MCP (AI agent access) pieces that do not need a GUI or a network:
 * the JSON-RPC dispatcher, the HTTP request parser, the live frame recorder, the frame matcher
 * behind wait_for_frame, the folder agents' files are limited to, and the limits on what agents send.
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
        d.onToolCalled = [&called](const McpCallRecord &c) { called = c.tool; };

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

    // ------------------------------------------------ async tools, cancelling, control

    void asyncToolAnswersLater()
    {
        McpDispatcher d("savvycan", "test");
        McpToolReply saved;
        bool stopped = false;
        McpTool t;
        t.name = "wait";
        t.asyncHandler = [&saved, &stopped](const QJsonObject &, McpToolReply reply) -> std::function<void()> {
            saved = reply;
            return [&stopped]() { stopped = true; };
        };
        d.registerTool(t);
        QList<McpCallRecord> calls;
        d.onToolCalled = [&calls](const McpCallRecord &c) { calls.append(c); };

        QJsonObject answer;
        int answers = 0;
        auto reply = [&](const QJsonObject &r) { answer = r; answers++; };

        //pending until the tool answers
        QVERIFY(!d.handleMessage(request(7, "tools/call", {{"name", "wait"}}), reply, "s1"));
        QCOMPARE(answers, 0);
        QCOMPARE(d.pendingCount(), 1);
        QVERIFY(d.isPending(7, "s1"));
        QVERIFY(!d.isPending(7, "s2")); //ids belong to a session

        saved(McpToolResult::ok("got it"));
        QCOMPARE(answers, 1);
        QCOMPARE(answer.value("id").toInt(), 7);
        QCOMPARE(answer.value("result").toObject().value("content").toArray().first().toObject().value("text").toString(),
                 QString("got it"));
        QCOMPARE(d.pendingCount(), 0);
        QCOMPARE(calls.size(), 1);
        QVERIFY(calls.first().ok);

        saved(McpToolResult::ok("again")); //a second reply is ignored
        QCOMPARE(answers, 1);
        QVERIFY(!stopped);

        //cancelled by the client: stopped, never answered, logged as cancelled
        QVERIFY(!d.handleMessage(request(8, "tools/call", {{"name", "wait"}}), reply, "s1"));
        d.handleMessage(QJsonObject{{"jsonrpc", "2.0"}, {"method", "notifications/cancelled"},
                                    {"params", QJsonObject{{"requestId", 8}}}}, reply, "s2"); //other session: no effect
        QVERIFY(!stopped);
        d.handleMessage(QJsonObject{{"jsonrpc", "2.0"}, {"method", "notifications/cancelled"},
                                    {"params", QJsonObject{{"requestId", 8}}}}, reply, "s1");
        QVERIFY(stopped);
        QCOMPARE(d.pendingCount(), 0);
        saved(McpToolResult::ok("too late"));
        QCOMPARE(answers, 1);
        QCOMPARE(calls.size(), 2);
        QVERIFY(calls.last().cancelled);

        //the synchronous form cannot wait: internal error, and the tool is stopped
        stopped = false;
        const QJsonObject r = d.handleMessage(request(9, "tools/call", {{"name", "wait"}}));
        QCOMPARE(r.value("error").toObject().value("code").toInt(), (int)McpDispatcher::InternalError);
        QVERIFY(stopped);
        QCOMPARE(d.pendingCount(), 0);
    }

    void asyncToolAnswersAtOnce()
    {
        McpDispatcher d("savvycan", "test");
        McpTool t;
        t.name = "quick";
        t.asyncHandler = [](const QJsonObject &, McpToolReply reply) -> std::function<void()> {
            reply(McpToolResult::ok("now"));
            return nullptr;
        };
        d.registerTool(t);
        const QJsonObject r = d.handleMessage(request(1, "tools/call", {{"name", "quick"}}));
        QCOMPARE(r.value("result").toObject().value("isError").toBool(), false);
        QCOMPARE(d.pendingCount(), 0);
    }

    void controlToolsNeedPermission()
    {
        McpDispatcher d("savvycan", "test");
        int runs = 0;
        d.registerTool(McpTool{"change", "Change", "Changes something", QJsonObject(), false,
                               [&runs](const QJsonObject &) { runs++; return McpToolResult::ok("changed"); }});
        d.setControlRefusal("turn it on in Preferences");

        QJsonObject r = d.handleMessage(request(1, "tools/call", {{"name", "change"}}));
        QJsonObject res = r.value("result").toObject();
        QCOMPARE(res.value("isError").toBool(), true);
        QVERIFY(res.value("content").toArray().first().toObject().value("text").toString().contains("Preferences"));
        QCOMPARE(runs, 0);

        d.setControlAllowed(true);
        r = d.handleMessage(request(2, "tools/call", {{"name", "change"}}));
        QCOMPARE(r.value("result").toObject().value("isError").toBool(), false);
        QCOMPARE(runs, 1);

        //listed either way, marked as not read-only
        r = d.handleMessage(request(3, "tools/list"));
        const QJsonObject tool = r.value("result").toObject().value("tools").toArray().first().toObject();
        QCOMPARE(tool.value("annotations").toObject().value("readOnlyHint").toBool(), false);
    }

    void transmitToolsNeedTheirOwnPermission()
    {
        McpDispatcher d("savvycan", "test");
        int runs = 0;
        McpTool send{"send", "Send", "Sends a frame", QJsonObject(), false,
                     [&runs](const QJsonObject &) { runs++; return McpToolResult::ok("sent"); }};
        send.transmit = true;
        d.registerTool(send);
        d.setTransmitRefusal("allow sending in Preferences");

        auto isError = [&d](int id) {
            const QJsonObject r = d.handleMessage(request(id, "tools/call", {{"name", "send"}}));
            return r.value("result").toObject().value("isError").toBool();
        };

        //control does not allow sending
        d.setControlAllowed(true);
        QVERIFY(isError(1));
        QCOMPARE(runs, 0);

        //sending does not need control
        d.setControlAllowed(false);
        d.setTransmitAllowed(true);
        QVERIFY(!isError(2));
        QCOMPARE(runs, 1);

        d.setTransmitAllowed(false);
        const QJsonObject r = d.handleMessage(request(3, "tools/call", {{"name", "send"}}));
        QVERIFY(r.value("result").toObject().value("content").toArray().first().toObject().value("text").toString()
                    .contains("Preferences"));
        QCOMPARE(runs, 1);

        //advertised as reaching outside SavvyCAN
        const QJsonObject tool = d.handleMessage(request(4, "tools/list")).value("result").toObject()
                                     .value("tools").toArray().first().toObject();
        QCOMPARE(tool.value("annotations").toObject().value("openWorldHint").toBool(), true);
        QCOMPARE(tool.value("annotations").toObject().value("destructiveHint").toBool(), true);
    }

    // ------------------------------------------------ transmit limits

    void transmitBusList()
    {
        bool all;
        QSet<int> buses;
        QVERIFY(McpTransmitter::parseBuses(" All ", &all, &buses));
        QVERIFY(all);
        QVERIFY(McpTransmitter::parseBuses("0, 2;3  5", &all, &buses));
        QVERIFY(!all);
        QCOMPARE(buses, QSet<int>({0, 2, 3, 5}));
        QVERIFY(McpTransmitter::parseBuses("", &all, &buses));
        QVERIFY(!all && buses.isEmpty());
        QVERIFY(McpTransmitter::parseBuses("none", &all, &buses));
        QVERIFY(!all && buses.isEmpty());
        QVERIFY(!McpTransmitter::parseBuses("0, two", &all, &buses));
        QVERIFY(!McpTransmitter::parseBuses("-1", &all, &buses));

        QCOMPARE(McpTransmitter::busesText(true, {}), QString("all"));
        QCOMPARE(McpTransmitter::busesText(false, {}), QString("none"));
        QCOMPARE(McpTransmitter::busesText(false, {3, 0}), QString("0, 3"));
    }

    void transmitChecks()
    {
        McpTransmitter tx;
        QList<CommFrame> sent;
        tx.setSendFunction([&sent](const CommFrame &f) { sent << f; return true; });
        tx.setBusCheck([](int bus) { return bus == 1 ? QString("Bus 1 is listen-only") : QString(); });

        QString err;
        QVERIFY(!tx.send(frame(0x100, "a"), &err)); //not allowed yet
        QVERIFY(err.contains("Preferences"));

        tx.setAllowed(true);
        tx.setBuses(false, {0, 1});
        QVERIFY(tx.send(frame(0x100, "a"), &err));
        QVERIFY(!tx.send(frame(0x100, "a", 2), &err)); //not in the list
        QVERIFY(err.contains("bus 2"));
        QVERIFY(!tx.send(frame(0x100, "a", 1), &err)); //the bus check says no
        QVERIFY(err.contains("listen-only"));

        CommFrame big = frame(0x800, "a");
        big.setExtendedFrameFormat(false); //setFrameId turns it on for IDs above 7FF
        QVERIFY(!tx.send(big, &err)); //11-bit ID out of range
        QVERIFY(err.contains("extended=true"));
        big.setExtendedFrameFormat(true);
        QVERIFY(tx.send(big, &err));
        CommFrame longer = frame(0x100, QByteArray(12, 'x'));
        longer.setFlexibleDataRateFormat(false); //setPayload turns it on for more than 8 bytes
        QVERIFY(!tx.send(longer, &err)); //more than 8 bytes without FD
        longer.setFlexibleDataRateFormat(true);
        QVERIFY(tx.send(longer, &err));
        CommFrame odd = frame(0x100, QByteArray(10, 'x'));
        QVERIFY(!tx.send(odd, &err)); //not a CAN FD length
        QVERIFY(err.contains("12, 16"));

        QCOMPARE(sent.size(), 3);
        QCOMPARE(tx.framesSent(), quint64(3));
        QCOMPARE(tx.framesRefused(), quint64(6));

        //a connection that does not take the frame
        tx.setSendFunction([](const CommFrame &) { return false; });
        QVERIFY(!tx.send(frame(0x100, "a"), &err));
        QVERIFY(err.contains("did not take"));
    }

    void transmitRateLimit()
    {
        McpTransmitter tx;
        qint64 now = 0;
        int sent = 0;
        tx.setClock([&now]() { return now; });
        tx.setSendFunction([&sent](const CommFrame &) { sent++; return true; });
        tx.setAllowed(true);
        tx.setMaxPerSecond(10);

        for (int i = 0; i < 15; i++) tx.send(frame(0x100, "a"));
        QCOMPARE(sent, 10); //one second's worth at once, then nothing

        QString err;
        QVERIFY(!tx.send(frame(0x100, "a"), &err));
        QVERIFY(err.contains("10 frames per second"));

        now += 300; //three more frames' worth
        for (int i = 0; i < 5; i++) tx.send(frame(0x100, "a"));
        QCOMPARE(sent, 13);

        now += 10000; //refills only up to one second's worth
        for (int i = 0; i < 20; i++) tx.send(frame(0x100, "a"));
        QCOMPARE(sent, 23);
    }

    void transmitPeriodic()
    {
        McpTransmitter tx;
        int sent = 0;
        tx.setSendFunction([&sent](const CommFrame &) { sent++; return true; });
        tx.setAllowed(true);
        tx.setMaxPerSecond(1000);
        QSignalSpy changed(&tx, &McpTransmitter::periodicChanged);

        QString err;
        QCOMPARE(tx.startPeriodic(frame(0x100, "a"), 1, 0, &err), -1); //too fast
        tx.setMaxPerSecond(50);
        QCOMPARE(tx.startPeriodic(frame(0x100, "a"), 10, 0, &err), -1); //100/s is over the limit
        QVERIFY(err.contains("50 frames per second"));
        tx.setMaxPerSecond(1000);

        const int id = tx.startPeriodic(frame(0x100, "a"), 10, 0, &err);
        QVERIFY2(id > 0, qPrintable(err));
        QCOMPARE(sent, 1); //the first one at once
        QCOMPARE(tx.periodic().size(), 1);
        QTRY_VERIFY_WITH_TIMEOUT(sent >= 4, 2000);

        //a counted job ends by itself
        const int counted = tx.startPeriodic(frame(0x200, "b"), 10, 3, &err);
        QVERIFY(counted > 0);
        QTRY_VERIFY_WITH_TIMEOUT(tx.periodic().size() == 1, 2000);
        QVERIFY(tx.endReason(counted).contains("all 3"));

        QVERIFY(tx.stopPeriodic(id));
        QVERIFY(!tx.stopPeriodic(id));
        QVERIFY(tx.periodic().isEmpty());

        //turning sending off stops everything
        tx.startPeriodic(frame(0x100, "a"), 10, 0, &err);
        tx.startPeriodic(frame(0x101, "a"), 10, 0, &err);
        QCOMPARE(tx.periodic().size(), 2);
        tx.setAllowed(false);
        QVERIFY(tx.periodic().isEmpty());
        QCOMPARE(changed.last().first().toInt(), 0);

        //a connection that cannot send for a moment: frames are skipped, the job goes on
        tx.setAllowed(true);
        bool connected = false;
        tx.setBusCheck([&connected](int) { return connected ? QString() : QString("reconnecting"); });
        const int waits = tx.startPeriodic(frame(0x100, "a"), 10, 0, &err);
        QCOMPARE(waits, -1); //but it does not start on a bus that cannot send
        QVERIFY(err.contains("reconnecting"));
        connected = true;
        const int blips = tx.startPeriodic(frame(0x100, "a"), 10, 0, &err);
        QVERIFY(blips > 0);
        connected = false;
        QTRY_VERIFY_WITH_TIMEOUT(!tx.periodic().isEmpty() && tx.periodic().first().skipped >= 2, 2000);
        QCOMPARE(tx.periodic().first().lastSkip, QString("reconnecting"));
        connected = true;
        const quint64 before = tx.periodic().first().sent;
        QTRY_VERIFY_WITH_TIMEOUT(tx.periodic().first().sent > before, 2000);
        tx.stopAll();

        //a job whose bus stops being allowed ends with the reason
        tx.setBuses(false, {0});
        const int onBus0 = tx.startPeriodic(frame(0x100, "a"), 10, 0, &err);
        QVERIFY(onBus0 > 0);
        tx.setBuses(false, {});
        QTRY_VERIFY_WITH_TIMEOUT(tx.periodic().isEmpty(), 2000);
        QVERIFY(tx.endReason(onBus0).startsWith("Stopped"));
    }

    // ------------------------------------------------ frame matcher

    void dataPattern()
    {
        QByteArray v, m;
        QString err;
        QVERIFY(McpFrameMatch::parseDataPattern("02 4? xx 0C", &v, &m, &err));
        QCOMPARE(v, QByteArray::fromHex("0240000C"));
        QCOMPARE(m, QByteArray::fromHex("FFF000FF"));
        QVERIFY(McpFrameMatch::parseDataPattern("0x0241", &v, &m, &err));
        QCOMPARE(v, QByteArray::fromHex("0241"));
        QVERIFY(!McpFrameMatch::parseDataPattern("024", &v, &m, &err));
        QVERIFY(!McpFrameMatch::parseDataPattern("0G", &v, &m, &err));
    }

    void frameMatch()
    {
        McpFrameMatch m;
        QString err;
        QVERIFY(m.parse(QJsonObject{{"ids", QJsonArray{"0x7E8"}}, {"id_mask", "0x7F8"}, {"bus", 0}, {"data", "?? 41"}}, &err));
        QVERIFY(m.matches(frame(0x7E8, QByteArray::fromHex("0441"))));
        QVERIFY(m.matches(frame(0x7EF, QByteArray::fromHex("0241"))));     //mask
        QVERIFY(!m.matches(frame(0x7F0, QByteArray::fromHex("0241"))));
        QVERIFY(!m.matches(frame(0x7E8, QByteArray::fromHex("0441"), 1))); //bus
        QVERIFY(!m.matches(frame(0x7E8, QByteArray::fromHex("0442"))));    //data
        QVERIFY(!m.matches(frame(0x7E8, QByteArray::fromHex("04"))));      //too short for the pattern

        QVERIFY(!McpFrameMatch().parse(QJsonObject{{"id_mask", "0x7F8"}}, &err)); //mask without ids
        QVERIFY(!McpFrameMatch().parse(QJsonObject{{"ids", QJsonArray{"zz"}}}, &err));
    }

    void frameMatchChanged()
    {
        McpFrameMatch m;
        QString err;
        QVERIFY(m.parse(QJsonObject{{"changed", true}}, &err));
        m.setBaseline(frame(0x100, QByteArray::fromHex("00")));
        QVERIFY(!m.matches(frame(0x100, QByteArray::fromHex("00"))));  //same as before the wait
        QVERIFY(m.matches(frame(0x100, QByteArray::fromHex("01"))));   //changed
        QVERIFY(!m.matches(frame(0x100, QByteArray::fromHex("01"))));  //and stays: no new change
        QVERIFY(!m.matches(frame(0x200, QByteArray::fromHex("05"))));  //first sight of an ID is not a change
        QVERIFY(m.matches(frame(0x200, QByteArray::fromHex("06"))));
        QVERIFY(!m.matches(frame(0x100, QByteArray::fromHex("01"), 1))); //other bus: its own baseline

        //changed + pattern: only a change to data that fits
        McpFrameMatch p;
        QVERIFY(p.parse(QJsonObject{{"changed", true}, {"data", "?1"}}, &err));
        p.setBaseline(frame(0x100, QByteArray::fromHex("00")));
        QVERIFY(!p.matches(frame(0x100, QByteArray::fromHex("02")))); //changed, but not to ?1
        QVERIFY(p.matches(frame(0x100, QByteArray::fromHex("11"))));
    }

    // ------------------------------------------------ agent file folder

    void fileSandbox()
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const QString root = QFileInfo(tmp.path()).canonicalFilePath();
        QDir(root).mkpath("logs");
        QFile f(root + "/logs/a.csv");
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.close();

        QTemporaryDir outside;
        QFile secret(outside.path() + "/secret.txt");
        QVERIFY(secret.open(QIODevice::WriteOnly));
        secret.close();

        McpFileSandbox box;
        box.setRoot(tmp.path());
        QString abs, err;

        QVERIFY(box.resolve("logs/a.csv", McpFileSandbox::ExistingFile, &abs, &err));
        QCOMPARE(abs, root + "/logs/a.csv");
        QCOMPARE(box.display(abs), QString("logs/a.csv"));
        QVERIFY(box.resolve(root + "/logs/a.csv", McpFileSandbox::ExistingFile, &abs, &err)); //absolute, inside
        QVERIFY(box.resolve("", McpFileSandbox::ExistingFolder, &abs, &err));
        QCOMPARE(abs, root);

        QVERIFY(!box.resolve("logs/missing.csv", McpFileSandbox::ExistingFile, &abs, &err));
        QVERIFY(!box.resolve("logs", McpFileSandbox::ExistingFile, &abs, &err));
        QVERIFY(!box.resolve("../x.csv", McpFileSandbox::NewFile, &abs, &err));
        QVERIFY(err.contains("outside"));
        QVERIFY(!box.resolve("logs/../../x.csv", McpFileSandbox::NewFile, &abs, &err));
        QVERIFY(!box.resolve(outside.path() + "/secret.txt", McpFileSandbox::ExistingFile, &abs, &err));
        //a folder whose name starts like the root's is not inside it
        QVERIFY(!box.resolve(root + "x/file.csv", McpFileSandbox::NewFile, &abs, &err));

        QVERIFY(box.resolve("logs/new.csv", McpFileSandbox::NewFile, &abs, &err));
        QCOMPARE(abs, root + "/logs/new.csv");
        QVERIFY(!box.resolve("nofolder/new.csv", McpFileSandbox::NewFile, &abs, &err));

#ifndef Q_OS_WIN
        //links that lead out
        QVERIFY(QFile::link(outside.path(), root + "/out"));
        QVERIFY(!box.resolve("out/secret.txt", McpFileSandbox::ExistingFile, &abs, &err));
        QVERIFY(!box.resolve("out/new.txt", McpFileSandbox::NewFile, &abs, &err));
        QVERIFY(QFile::link(outside.path() + "/secret.txt", root + "/s.txt"));
        QVERIFY(!box.resolve("s.txt", McpFileSandbox::ExistingFile, &abs, &err));
        QVERIFY(!box.resolve("s.txt", McpFileSandbox::NewFile, &abs, &err));
#endif

        McpFileSandbox none;
        QVERIFY(!none.resolve("a.csv", McpFileSandbox::ExistingFile, &abs, &err));
        none.setRoot(root + "/does-not-exist");
        QVERIFY(!none.resolve("a.csv", McpFileSandbox::ExistingFile, &abs, &err));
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
