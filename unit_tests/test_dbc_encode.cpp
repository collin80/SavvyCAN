#include <QtTest/QtTest>
#include <QLoggingCategory>
#include <QRandomGenerator>
#include <QTemporaryDir>
#include <cmath>
#include <cstring>
#include <memory>

#include "dbc/dbc_encode.h"
#include "dbc/signalvaluesdialog.h"
#include "dbc/dbchandler.h"
#include "utility.h"

/*
 * The DBC signal encoder (dashboard phase 7a) against the decoder: whatever is encoded must decode back to the same
 * value, and only the signal's own bits may change.
 */
class TestDbcEncode : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void testKnownLayouts();
    void testWriteBitsMatchesDecoder();
    void testWriteBitsRefusals();
    void testFactorOffsetRounding();
    void testIntegerRanges();
    void testSigned();
    void test64Bit();
    void testMinMaxWarning();
    void testRefusedValues();
    void testFloats();
    void testValueNames();
    void testMultiplexed();
    void testExtendedMultiplexing();
    void testPayloadLength();
    void testSignalAttributesLoad();
    void testStartPayload();
    void testRoundTripExampleDbcs();
    void testRemoveSignalsAndMessages();
    void testSignalValuesDialog();

private:
    static DBC_SIGNAL makeSignal(int startBit, int size, bool intel, DBC_SIG_VAL_TYPE type = UNSIGNED_INT,
                                 double factor = 1.0, double bias = 0.0);
    static bool decode(DBC_SIGNAL &sig, const QByteArray &payload, double &value);
    std::unique_ptr<DBCFile> load(const QString &text);

    QTemporaryDir dir;
    int fileCount = 0;
};

DBC_SIGNAL TestDbcEncode::makeSignal(int startBit, int size, bool intel, DBC_SIG_VAL_TYPE type, double factor,
                                     double bias)
{
    DBC_SIGNAL sig;
    sig.name = "Sig";
    sig.startBit = startBit;
    sig.signalSize = size;
    sig.intelByteOrder = intel;
    sig.valType = type;
    sig.factor = factor;
    sig.bias = bias;
    sig.min = 0;
    sig.max = 0;
    return sig;
}

bool TestDbcEncode::decode(DBC_SIGNAL &sig, const QByteArray &payload, double &value)
{
    CommFrame frame;
    frame.setFrameId(0x123);
    frame.setPayload(payload);
    return sig.processAsDouble(frame, value);
}

std::unique_ptr<DBCFile> TestDbcEncode::load(const QString &text)
{
    const QString path = dir.filePath(QString("encode_%1.dbc").arg(fileCount++));
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) return nullptr;
    file.write(text.toUtf8());
    file.close();
    auto dbc = std::make_unique<DBCFile>();
    if (!dbc->loadFile(path)) return nullptr;
    return dbc;
}

void TestDbcEncode::initTestCase()
{
    QLoggingCategory::setFilterRules("default.debug=false"); //the DBC loader's line by line debug output
}

// Layouts worked out by hand, including the Motorola example in dbc_classes.cpp (start 12, 8 bits: bits 12 to 8,
// then 23 to 21)
void TestDbcEncode::testKnownLayouts()
{
    QByteArray data(8, '\0');
    QVERIFY(DbcEncode::writeBits(data, 0, 16, true, 0x1234));
    QCOMPARE(data.toHex(), QByteArray("3412000000000000"));

    data.fill('\0');
    QVERIFY(DbcEncode::writeBits(data, 7, 16, false, 0x1234));
    QCOMPARE(data.toHex(), QByteArray("1234000000000000"));

    data.fill('\0');
    QVERIFY(DbcEncode::writeBits(data, 12, 8, false, 0xFF));
    QCOMPARE(data.toHex(), QByteArray("001fe00000000000")); //byte 1 bits 4-0, byte 2 bits 7-5

    data.fill('\0');
    QVERIFY(DbcEncode::writeBits(data, 12, 8, true, 0xA5));
    QCOMPARE(data.toHex(), QByteArray("00500a0000000000"));

    data.fill('\0');
    QVERIFY(DbcEncode::writeBits(data, 63, 1, true, 1));
    QCOMPARE(data.toHex(), QByteArray("0000000000000080"));

    QCOMPARE(DbcEncode::lastByte(12, 8, false), 2);
    QCOMPARE(DbcEncode::lastByte(7, 64, false), 7);
    QCOMPARE(DbcEncode::lastByte(0, 64, true), 7);
    QCOMPARE(DbcEncode::lastByte(56, 9, true), 8);
}

// Every start bit and size that fits, both byte orders, in a classic and an FD payload: the decoder reads back the
// raw value, and putting the old value back restores the payload exactly (so no other bit changed)
void TestDbcEncode::testWriteBitsMatchesDecoder()
{
    QRandomGenerator rng(0x7A);
    for (int bytes : {8, 64})
    {
        for (int intel = 0; intel < 2; intel++)
        {
            for (int size = 1; size <= 64; size++)
            {
                for (int start = 0; start < bytes * 8; start++)
                {
                    if (DbcEncode::lastByte(start, size, intel) >= bytes) continue;
                    QByteArray original(bytes, '\0');
                    for (int i = 0; i < bytes; i++) original[i] = char(rng.bounded(256));
                    const quint64 mask = size == 64 ? ~0ULL : ((1ULL << size) - 1);
                    const quint64 raw = rng.generate64() & mask;
                    const quint64 before = quint64(Utility::processIntegerSignal(original, start, size, intel, false)) & mask;

                    QByteArray data = original;
                    QVERIFY(DbcEncode::writeBits(data, start, size, intel, raw));
                    const quint64 read = quint64(Utility::processIntegerSignal(data, start, size, intel, false)) & mask;
                    if (read != raw)
                        QFAIL(qPrintable(QString("start %1 size %2 %3: wrote %4, read %5").arg(start).arg(size)
                                         .arg(intel ? "Intel" : "Motorola").arg(raw, 0, 16).arg(read, 0, 16)));

                    QVERIFY(DbcEncode::writeBits(data, start, size, intel, before));
                    if (data != original)
                        QFAIL(qPrintable(QString("start %1 size %2 %3: other bits changed").arg(start).arg(size)
                                         .arg(intel ? "Intel" : "Motorola")));
                }
            }
        }
    }
}

void TestDbcEncode::testWriteBitsRefusals()
{
    QByteArray data(8, char(0x5A));
    const QByteArray original = data;
    QVERIFY(!DbcEncode::writeBits(data, 60, 8, true, 0xFF));  //past byte 7
    QVERIFY(!DbcEncode::writeBits(data, 63, 16, false, 0xFF)); //Motorola from the last byte into byte 8
    QVERIFY(!DbcEncode::writeBits(data, 0, 0, true, 0));
    QVERIFY(!DbcEncode::writeBits(data, 0, 65, true, 0));
    QVERIFY(!DbcEncode::writeBits(data, -1, 8, true, 0));
    QCOMPARE(data, original);
}

void TestDbcEncode::testFactorOffsetRounding()
{
    DBC_SIGNAL sig = makeSignal(0, 16, true, UNSIGNED_INT, 0.1, -40.0);
    quint64 raw = 0;
    QVERIFY(DbcEncode::rawForValue(sig, 25.04, raw));
    QCOMPARE(raw, quint64(650)); //(25.04 + 40) / 0.1 = 650.4
    QVERIFY(DbcEncode::rawForValue(sig, 25.06, raw));
    QCOMPARE(raw, quint64(651));
    QVERIFY(DbcEncode::rawForValue(sig, -40.0, raw));
    QCOMPARE(raw, quint64(0));

    QByteArray payload;
    QVERIFY(DbcEncode::encode(sig, 21.3, payload));
    double value = 0;
    QVERIFY(decode(sig, payload, value));
    QVERIFY(qAbs(value - 21.3) < 1e-9);

    //a negative factor
    DBC_SIGNAL neg = makeSignal(0, 8, true, UNSIGNED_INT, -0.5, 100.0);
    QVERIFY(DbcEncode::rawForValue(neg, 90.0, raw));
    QCOMPARE(raw, quint64(20));
    QString error;
    QVERIFY(!DbcEncode::rawForValue(neg, 101.0, raw, &error));
    QVERIFY2(error.contains("-27.5 to 100"), qPrintable(error));
}

void TestDbcEncode::testIntegerRanges()
{
    DBC_SIGNAL sig = makeSignal(8, 8, true);
    quint64 raw = 0;
    QString error;
    QVERIFY(DbcEncode::rawForValue(sig, 255, raw));
    QCOMPARE(raw, quint64(255));
    QVERIFY(DbcEncode::rawForValue(sig, 0, raw));
    QVERIFY(!DbcEncode::rawForValue(sig, 256, raw, &error));
    QVERIFY2(error.contains("256") && error.contains("0 to 255") && error.contains("8 bits"), qPrintable(error));
    QVERIFY(!DbcEncode::rawForValue(sig, -1, raw, &error));
    QVERIFY(DbcEncode::rawForValue(sig, 255.4, raw)); //rounds to 255
    QVERIFY(!DbcEncode::rawForValue(sig, 255.5, raw)); //rounds to 256

    //a refused value leaves the payload alone
    QByteArray payload = QByteArray::fromHex("1122334455667788");
    QVERIFY(!DbcEncode::encode(sig, 300, payload, &error));
    QCOMPARE(payload.toHex(), QByteArray("1122334455667788"));

    DBC_SIGNAL one = makeSignal(5, 1, true);
    QVERIFY(DbcEncode::rawForValue(one, 1, raw));
    QVERIFY(!DbcEncode::rawForValue(one, 2, raw));
}

void TestDbcEncode::testSigned()
{
    DBC_SIGNAL sig = makeSignal(4, 12, true, SIGNED_INT);
    quint64 raw = 0;
    QVERIFY(DbcEncode::rawForValue(sig, -1, raw));
    QCOMPARE(raw, quint64(0xFFF));
    QVERIFY(DbcEncode::rawForValue(sig, -2048, raw));
    QCOMPARE(raw, quint64(0x800));
    QVERIFY(DbcEncode::rawForValue(sig, 2047, raw));
    QCOMPARE(raw, quint64(0x7FF));
    QString error;
    QVERIFY(!DbcEncode::rawForValue(sig, 2048, raw, &error));
    QVERIFY2(error.contains("-2048 to 2047"), qPrintable(error));
    QVERIFY(!DbcEncode::rawForValue(sig, -2049, raw));

    for (int intel = 0; intel < 2; intel++)
    {
        DBC_SIGNAL s = makeSignal(intel ? 4 : 11, 12, intel, SIGNED_INT, 0.25, 10.0);
        for (double v : {-501.75, -0.25, 0.0, 10.0, 521.75})
        {
            QByteArray payload(8, char(0xFF));
            QVERIFY(DbcEncode::encode(s, v, payload));
            double back = 0;
            QVERIFY(decode(s, payload, back));
            QCOMPARE(back, v);
        }
    }
}

void TestDbcEncode::test64Bit()
{
    DBC_SIGNAL u = makeSignal(0, 64, true);
    quint64 raw = 0;
    QVERIFY(DbcEncode::rawForValue(u, std::ldexp(1.0, 63), raw));
    QCOMPARE(raw, 1ULL << 63);
    QVERIFY(DbcEncode::rawForValue(u, std::ldexp(1.0, 64) - 2048.0, raw)); //the largest double below 2^64
    QCOMPARE(raw, 0xFFFFFFFFFFFFF800ULL);
    QVERIFY(!DbcEncode::rawForValue(u, std::ldexp(1.0, 64), raw));

    DBC_SIGNAL s = makeSignal(7, 64, false, SIGNED_INT);
    QVERIFY(DbcEncode::rawForValue(s, -1, raw));
    QCOMPARE(raw, ~0ULL);
    QVERIFY(DbcEncode::rawForValue(s, -std::ldexp(1.0, 63), raw));
    QCOMPARE(raw, 1ULL << 63);
    QVERIFY(!DbcEncode::rawForValue(s, std::ldexp(1.0, 63), raw));

    //the decoder used to shift by 64 for a negative 64-bit signed value (UBSan catches it if it comes back)
    QByteArray payload;
    QVERIFY(DbcEncode::encode(s, -1, payload));
    QCOMPARE(payload.toHex(), QByteArray("ffffffffffffffff"));
    double back = 0;
    QVERIFY(decode(s, payload, back));
    QCOMPARE(back, -1.0);
    QVERIFY(DbcEncode::encode(s, -std::ldexp(1.0, 62), payload));
    QVERIFY(decode(s, payload, back));
    QCOMPARE(back, -std::ldexp(1.0, 62));
}

void TestDbcEncode::testMinMaxWarning()
{
    DBC_SIGNAL sig = makeSignal(0, 8, true);
    sig.min = 0;
    sig.max = 100;
    quint64 raw = 0;
    QString error, warning = "stale";
    QVERIFY(DbcEncode::rawForValue(sig, 50, raw, &error, &warning));
    QVERIFY(warning.isEmpty());
    QVERIFY(DbcEncode::rawForValue(sig, 150, raw, &error, &warning));
    QCOMPARE(raw, quint64(150));
    QVERIFY2(warning.contains("0 to 100"), qPrintable(warning));

    sig.max = 0; //0/0: no range given
    QVERIFY(DbcEncode::rawForValue(sig, 150, raw, &error, &warning));
    QVERIFY(warning.isEmpty());
}

void TestDbcEncode::testRefusedValues()
{
    quint64 raw = 0;
    QString error;
    DBC_SIGNAL sig = makeSignal(0, 8, true);
    QVERIFY(!DbcEncode::rawForValue(sig, std::nan(""), raw, &error));
    QVERIFY(!DbcEncode::rawForValue(sig, HUGE_VAL, raw, &error));

    DBC_SIGNAL zero = makeSignal(0, 8, true, UNSIGNED_INT, 0.0);
    QVERIFY(!DbcEncode::rawForValue(zero, 1, raw, &error));
    QVERIFY2(error.contains("factor of 0"), qPrintable(error));

    DBC_SIGNAL text = makeSignal(0, 32, true, STRING);
    QVERIFY(!DbcEncode::rawForValue(text, 1, raw, &error));
    QByteArray payload;
    QVERIFY(!DbcEncode::encodeRaw(text, 1, payload, &error));
    QVERIFY(payload.isEmpty());

    DBC_SIGNAL wide = makeSignal(0, 65, true);
    QVERIFY(!DbcEncode::rawForValue(wide, 1, raw, &error));

    DBC_SIGNAL f = makeSignal(0, 32, true, SP_FLOAT);
    QVERIFY(!DbcEncode::rawForValue(f, 1e39, raw, &error)); //over a float's range
    QVERIFY(DbcEncode::rawForValue(f, 1e38, raw, &error));
}

// Floats in both byte orders, checked against the IEEE 754 bytes. The decoder used to read every float as
// Motorola in processAsDouble (graphs, gauges) while processAsText used the signal's byte order.
void TestDbcEncode::testFloats()
{
    const float f = 3.5f;
    quint32 fbits;
    std::memcpy(&fbits, &f, 4);
    const double d = -1234.5678;
    quint64 dbits;
    std::memcpy(&dbits, &d, 8);

    QByteArray le(4, '\0'), be(4, '\0');
    for (int i = 0; i < 4; i++)
    {
        le[i] = char((fbits >> (8 * i)) & 0xFF);
        be[3 - i] = char((fbits >> (8 * i)) & 0xFF);
    }

    DBC_SIGNAL intel = makeSignal(0, 32, true, SP_FLOAT);
    QByteArray payload(8, '\0');
    QVERIFY(DbcEncode::encode(intel, 3.5, payload));
    QCOMPARE(payload.left(4), le);
    double back = 0;
    QVERIFY(decode(intel, payload, back));
    QCOMPARE(back, 3.5);
    CommFrame frame;
    frame.setPayload(payload);
    QString text;
    QVERIFY(intel.processAsText(frame, text, false, false));
    QCOMPARE(text.trimmed(), QString("3.5"));

    DBC_SIGNAL moto = makeSignal(7, 32, false, SP_FLOAT);
    payload.fill('\0');
    QVERIFY(DbcEncode::encode(moto, 3.5, payload));
    QCOMPARE(payload.left(4), be);
    QVERIFY(decode(moto, payload, back));
    QCOMPARE(back, 3.5);

    //doubles at byte 8 of an FD payload, with a factor
    DBC_SIGNAL dIntel = makeSignal(64, 64, true, DP_FLOAT, 2.0, 1.0);
    payload = QByteArray(16, '\0');
    QVERIFY(DbcEncode::encode(dIntel, d * 2.0 + 1.0, payload));
    for (int i = 0; i < 8; i++) QCOMPARE(quint8(payload[8 + i]), quint8((dbits >> (8 * i)) & 0xFF));
    QVERIFY(decode(dIntel, payload, back));
    QCOMPARE(back, d * 2.0 + 1.0);

    DBC_SIGNAL dMoto = makeSignal(71, 64, false, DP_FLOAT);
    payload = QByteArray(16, '\0');
    QVERIFY(DbcEncode::encode(dMoto, d, payload));
    for (int i = 0; i < 8; i++) QCOMPARE(quint8(payload[15 - i]), quint8((dbits >> (8 * i)) & 0xFF));
    QVERIFY(decode(dMoto, payload, back));
    QCOMPARE(back, d);

    //a float that doesn't fit in the frame isn't decoded
    QVERIFY(!decode(dIntel, QByteArray(8, '\0'), back));
}

void TestDbcEncode::testValueNames()
{
    DBC_SIGNAL sig = makeSignal(24, 8, true);
    sig.valList = {{0, "Off"}, {1, "On"}, {2, "Auto"}, {300, "TooBig"}};
    quint64 raw = 0;
    QString error;
    QVERIFY(DbcEncode::rawForName(sig, "auto", raw));
    QCOMPARE(raw, quint64(2));
    QVERIFY(DbcEncode::rawForName(sig, " On ", raw));
    QCOMPARE(raw, quint64(1));
    QVERIFY(!DbcEncode::rawForName(sig, "Manual", raw, &error));
    QVERIFY2(error.contains("Manual"), qPrintable(error));
    QVERIFY(!DbcEncode::rawForName(sig, "TooBig", raw, &error));
    QVERIFY2(error.contains("300"), qPrintable(error));

    QByteArray payload(8, '\0');
    QVERIFY(DbcEncode::encodeName(sig, "Auto", payload));
    QCOMPARE(quint8(payload[3]), quint8(2));

    DBC_SIGNAL s = makeSignal(0, 4, true, SIGNED_INT);
    s.valList = {{-1, "Error"}};
    QVERIFY(DbcEncode::rawForName(s, "Error", raw));
    QCOMPARE(raw, quint64(0xF));

    DBC_SIGNAL f = makeSignal(0, 32, true, SP_FLOAT);
    f.valList = {{1, "One"}};
    QVERIFY(!DbcEncode::rawForName(f, "One", raw, &error));
}

void TestDbcEncode::testMultiplexed()
{
    auto dbc = load(
        "VERSION \"\"\n\nNS_ :\n\nBS_:\n\nBU_: ECU\n\n"
        "BO_ 256 Mux: 8 ECU\n"
        " SG_ Selector M : 0|8@1+ (1,0) [0|255] \"\" ECU\n"
        " SG_ ValueA m1 : 8|16@1+ (0.1,0) [0|1000] \"\" ECU\n"
        " SG_ ValueB m2 : 8|16@1- (1,-100) [0|0] \"\" ECU\n"
        " SG_ Plain : 63|8@0+ (1,0) [0|0] \"\" ECU\n");
    QVERIFY(dbc);
    DBC_MESSAGE *msg = dbc->messageHandler->findMsgByID(256);
    QVERIFY(msg);
    DBC_SIGNAL *a = msg->sigHandler->findSignalByName("ValueA");
    DBC_SIGNAL *b = msg->sigHandler->findSignalByName("ValueB");
    DBC_SIGNAL *plain = msg->sigHandler->findSignalByName("Plain");
    QVERIFY(a && b && plain);
    QCOMPARE(b->multiplexParent, msg->multiplexorSignal);

    QByteArray payload;
    QVERIFY(DbcEncode::encode(*b, -50, payload));
    QCOMPARE(payload.size(), 8);
    QCOMPARE(quint8(payload[0]), quint8(2));
    CommFrame frame;
    frame.setPayload(payload);
    QVERIFY(b->isSignalInMessage(frame));
    QVERIFY(!a->isSignalInMessage(frame));
    double back = 0;
    QVERIFY(decode(*b, payload, back));
    QCOMPARE(back, -50.0);

    //switching to ValueA changes the selector; a signal that isn't multiplexed leaves it alone
    QVERIFY(DbcEncode::encode(*a, 12.5, payload));
    QCOMPARE(quint8(payload[0]), quint8(1));
    QVERIFY(DbcEncode::encode(*plain, 7, payload));
    QCOMPARE(quint8(payload[0]), quint8(1));
    QCOMPARE(quint8(payload[7]), quint8(7));

    //a multiplexed signal with no multiplexor
    DBC_SIGNAL orphan = makeSignal(16, 8, true);
    orphan.addMultiplexRange(3, 3);
    QString error;
    QByteArray other(8, '\0');
    QVERIFY(!DbcEncode::encode(orphan, 1, other, &error));
    QVERIFY2(error.contains("no multiplexor"), qPrintable(error));
    QCOMPARE(other, QByteArray(8, '\0'));

    //a selecting value the multiplexor can't hold
    DBC_SIGNAL mux = makeSignal(0, 2, true);
    mux.name = "Mux";
    DBC_SIGNAL child = makeSignal(8, 8, true);
    child.addMultiplexRange(5, 5);
    child.multiplexParent = &mux;
    QVERIFY(!DbcEncode::encode(child, 1, other, &error));
    QVERIFY2(error.contains("Mux") && error.contains("5"), qPrintable(error));
}

void TestDbcEncode::testExtendedMultiplexing()
{
    DBC_SIGNAL root = makeSignal(0, 8, true);
    root.name = "Root";
    root.isMultiplexor = true;
    DBC_SIGNAL mid = makeSignal(8, 8, true);
    mid.name = "Mid";
    mid.isMultiplexor = true;
    mid.addMultiplexRange(7, 9);
    mid.addMultiplexRange(3, 5);
    mid.multiplexParent = &root;
    DBC_SIGNAL leaf = makeSignal(16, 8, true);
    leaf.name = "Leaf";
    leaf.addMultiplexRange(20, 22);
    leaf.multiplexParent = &mid;

    QByteArray payload;
    QVERIFY(DbcEncode::encode(leaf, 99, payload));
    QCOMPARE(payload.toHex(), QByteArray("031463")); //Root 3 (the lowest that selects Mid), Mid 20, Leaf 99

    //a loop in the multiplexors is refused, not followed forever
    root.addMultiplexRange(1, 1);
    root.multiplexParent = &leaf;
    leaf.isMultiplexor = true;
    QString error;
    QByteArray other;
    QVERIFY(!DbcEncode::encode(leaf, 1, other, &error));
    QVERIFY2(error.contains("loop"), qPrintable(error));
    QVERIFY(other.isEmpty());
}

void TestDbcEncode::testPayloadLength()
{
    DBC_MESSAGE msg;
    msg.len = 8;
    DBC_SIGNAL sig = makeSignal(0, 8, true);
    sig.parentMessage = &msg;

    QByteArray payload;
    QVERIFY(DbcEncode::encode(sig, 1, payload));
    QCOMPARE(payload.size(), 8);

    payload = QByteArray(12, char(0xEE)); //longer than the DBC says: kept
    QVERIFY(DbcEncode::encode(sig, 1, payload));
    QCOMPARE(payload.size(), 12);
    QCOMPARE(quint8(payload[11]), quint8(0xEE));

    msg.len = 64;
    DBC_SIGNAL fd = makeSignal(500, 12, true);
    fd.parentMessage = &msg;
    payload.clear();
    QVERIFY(DbcEncode::encode(fd, 0xABC, payload));
    QCOMPARE(payload.size(), 64);
    double back = 0;
    QVERIFY(decode(fd, payload, back));
    QCOMPARE(back, double(0xABC));

    DBC_SIGNAL noMsg = makeSignal(20, 8, false); //Motorola from byte 2 into byte 3
    payload.clear();
    QVERIFY(DbcEncode::encode(noMsg, 0x81, payload));
    QCOMPARE(payload.size(), 4);

    DBC_SIGNAL tooFar = makeSignal(2048, 8, true);
    QString error;
    payload.clear();
    QVERIFY(!DbcEncode::encode(tooFar, 1, payload, &error));
    QVERIFY2(error.contains("256"), qPrintable(error));
    QVERIFY(payload.isEmpty());
}

// Signal attribute values used to load as the signal's name read as a number (so always 0 for numbers)
void TestDbcEncode::testSignalAttributesLoad()
{
    auto dbc = load(
        "VERSION \"\"\n\nNS_ :\n\nBS_:\n\nBU_: ECU\n\n"
        "BO_ 512 Starts: 8 ECU\n"
        " SG_ Speed : 0|16@1+ (0.01,0) [0|655] \"km/h\" ECU\n"
        " SG_ Temp : 16|8@1- (1,0) [-40|80] \"C\" ECU\n\n"
        "BA_DEF_ SG_ \"GenSigStartValue\" INT -1000 65535;\n"
        "BA_DEF_ SG_ \"Note\" STRING ;\n"
        "BA_DEF_DEF_ \"GenSigStartValue\" 0;\n"
        "BA_DEF_DEF_ \"Note\" \"\";\n"
        "BA_ \"GenSigStartValue\" SG_ 512 Speed 1234;\n"
        "BA_ \"GenSigStartValue\" SG_ 512 Temp -40;\n"
        "BA_ \"Note\" SG_ 512 Speed \"fast\";\n");
    QVERIFY(dbc);
    DBC_MESSAGE *msg = dbc->messageHandler->findMsgByID(512);
    QVERIFY(msg);
    DBC_SIGNAL *speed = msg->sigHandler->findSignalByName("Speed");
    DBC_SIGNAL *temp = msg->sigHandler->findSignalByName("Temp");
    QVERIFY(speed && temp);
    QVERIFY(speed->findAttrValByName("GenSigStartValue"));
    QCOMPARE(speed->findAttrValByName("GenSigStartValue")->value.toInt(), 1234);
    QVERIFY(temp->findAttrValByName("GenSigStartValue"));
    QCOMPARE(temp->findAttrValByName("GenSigStartValue")->value.toInt(), -40);
    QVERIFY(speed->findAttrValByName("Note"));
    QCOMPARE(speed->findAttrValByName("Note")->value.toString(), QString("fast"));
}

void TestDbcEncode::testStartPayload()
{
    auto dbc = load(
        "VERSION \"\"\n\nNS_ :\n\nBS_:\n\nBU_: ECU\n\n"
        "BO_ 512 Starts: 8 ECU\n"
        " SG_ Speed : 0|16@1+ (0.01,0) [0|655] \"km/h\" ECU\n"
        " SG_ Gear : 23|4@0+ (1,0) [0|15] \"\" ECU\n"
        " SG_ Temp : 24|8@1- (1,0) [-40|80] \"C\" ECU\n"
        " SG_ Unset : 32|8@1+ (1,0) [0|0] \"\" ECU\n\n"
        "BO_ 513 MuxStarts: 4 ECU\n"
        " SG_ Sel M : 0|8@1+ (1,0) [0|255] \"\" ECU\n"
        " SG_ Inner m1 : 8|8@1+ (1,0) [0|255] \"\" ECU\n\n"
        "BO_ 514 Big: 64 ECU\n"
        " SG_ Far : 500|8@1+ (1,0) [0|255] \"\" ECU\n\n"
        "BA_DEF_ SG_ \"GenSigStartValue\" INT -1000 65535;\n"
        "BA_DEF_DEF_ \"GenSigStartValue\" 0;\n"
        "BA_ \"GenSigStartValue\" SG_ 512 Speed 1234;\n"
        "BA_ \"GenSigStartValue\" SG_ 512 Gear 5;\n"
        "BA_ \"GenSigStartValue\" SG_ 512 Temp -40;\n"
        "BA_ \"GenSigStartValue\" SG_ 513 Sel 1;\n"
        "BA_ \"GenSigStartValue\" SG_ 513 Inner 9;\n"
        "BA_ \"GenSigStartValue\" SG_ 514 Far 200;\n");
    QVERIFY(dbc);

    int set = -1;
    QByteArray payload = DbcEncode::startPayload(*dbc->messageHandler->findMsgByID(512), QVariant(), &set);
    QCOMPARE(set, 3);
    QCOMPARE(payload.toHex(), QByteArray("d204" "50" "d8" "00000000")); //Gear: Motorola from bit 23, bits 7-4 of byte 2

    //the file's default fills a signal without its own start value
    payload = DbcEncode::startPayload(*dbc->messageHandler->findMsgByID(512), QVariant(7), &set);
    QCOMPARE(set, 4);
    QCOMPARE(quint8(payload[4]), quint8(7));

    //a multiplexed signal's start value isn't used; the root multiplexor's is
    payload = DbcEncode::startPayload(*dbc->messageHandler->findMsgByID(513), QVariant(), &set);
    QCOMPARE(payload.toHex(), QByteArray("01000000"));
    QCOMPARE(set, 1);

    payload = DbcEncode::startPayload(*dbc->messageHandler->findMsgByID(514));
    QCOMPARE(payload.size(), 64);
    QCOMPARE(quint8(payload[62]), quint8(200 << 4 & 0xFF));
    QCOMPARE(quint8(payload[63]), quint8(200 >> 4));

    DBC_MESSAGE empty;
    empty.len = 8;
    empty.sigHandler = nullptr;
    QCOMPARE(DbcEncode::startPayload(empty), QByteArray(8, '\0'));
}

// Every signal of the example DBCs over pseudo-random payloads: the value decoded, encoded again, gives back the
// same bits; for a signal that isn't multiplexed, encoding it into the payload it came from changes nothing. A raw
// integer over 2^53 can't pass through a double exactly (encodeRaw takes those bits as they are), so those are
// left out of the value round trip.
void TestDbcEncode::testRoundTripExampleDbcs()
{
    QRandomGenerator rng(0xDBC);
    int checked = 0;
    int wide = 0;
    for (const char *name : {"ThinkCity.dbc", "LeafPowertrainBus.dbc", "bms.dbc"})
    {
        const QString path = QFINDTESTDATA(QString("../examples/") + name);
        QVERIFY2(!path.isEmpty(), name);
        DBCFile dbc;
        QVERIFY2(dbc.loadFile(path), name);
        for (DBC_MESSAGE *msg : dbc.messageHandler->getMsgsAsList())
        {
            const int bytes = int(qMax(msg->len, 8u));
            for (int round = 0; round < 25; round++)
            {
                QByteArray original(bytes, '\0');
                for (int i = 0; i < bytes; i++) original[i] = char(rng.bounded(256));
                for (DBC_SIGNAL *sig : msg->sigHandler->getSignalsAsList())
                {
                    if (sig->valType == STRING) continue;
                    double value = 0;
                    if (!decode(*sig, original, value)) continue;
                    const int bits = DbcEncode::bitsUsed(*sig);
                    const bool isSigned = sig->valType == SIGNED_INT;
                    const qint64 rawBefore = Utility::processIntegerSignal(original, sig->startBit, bits,
                                                                           sig->intelByteOrder, isSigned);
                    const bool isFloat = sig->valType == SP_FLOAT || sig->valType == DP_FLOAT;
                    if (!isFloat && (rawBefore > (qint64(1) << 53) || rawBefore < -(qint64(1) << 53)))
                    {
                        QByteArray exact;
                        quint64 mask = bits >= 64 ? ~0ULL : ((1ULL << bits) - 1);
                        QVERIFY(DbcEncode::encodeRaw(*sig, quint64(rawBefore) & mask, exact));
                        QCOMPARE(Utility::processIntegerSignal(exact, sig->startBit, bits, sig->intelByteOrder,
                                                               isSigned), rawBefore);
                        wide++;
                        continue;
                    }
                    QString error;
                    QByteArray fresh;
                    if (!DbcEncode::encode(*sig, value, fresh, &error))
                        QFAIL(qPrintable(QString("%1 %2 = %3: %4").arg(msg->name, sig->name).arg(value).arg(error)));
                    const qint64 rawAfter = Utility::processIntegerSignal(fresh, sig->startBit, bits,
                                                                          sig->intelByteOrder, isSigned);
                    if (rawAfter != rawBefore)
                        QFAIL(qPrintable(QString("%1 %2: raw %3 came back as %4").arg(msg->name, sig->name)
                                         .arg(rawBefore).arg(rawAfter)));
                    if (!sig->isMultiplexed)
                    {
                        QByteArray same = original;
                        QVERIFY(DbcEncode::encode(*sig, value, same, &error));
                        if (same != original)
                            QFAIL(qPrintable(QString("%1 %2: other bits changed").arg(msg->name, sig->name)));
                    }
                    checked++;
                }
            }
        }
    }
    QVERIFY2(checked > 10000, qPrintable(QString::number(checked)));
    QVERIFY(wide > 0); //the Leaf DBC's 64-bit security IDs
}

// Not the encoder, but the same DBC classes: removing signals and messages deletes them (they were freed with free()
// although made with new; AddressSanitizer reports that) and leaves nothing pointing at them
void TestDbcEncode::testRemoveSignalsAndMessages()
{
    auto file = load(R"(VERSION ""

BU_: ECU

BO_ 512 MUXED: 8 ECU
 SG_ Mux M : 0|8@1+ (1,0) [0|255] "" Vector__XXX
 SG_ SigA m1 : 8|8@1+ (1,0) [0|255] "" Vector__XXX
 SG_ SigB m2 : 8|8@1+ (1,0) [0|255] "" Vector__XXX
 SG_ Plain : 16|8@1+ (1,0) [0|255] "" Vector__XXX

BO_ 256 ENGINE: 8 ECU
 SG_ RPM : 0|16@1+ (0.25,0) [0|16000] "rpm" Vector__XXX

BO_ 768 OTHER: 8 ECU
 SG_ Speed : 0|8@1+ (1,0) [0|255] "km/h" Vector__XXX
)");
    QVERIFY(file);
    DBCMessageHandler *messages = file->messageHandler;
    DBC_MESSAGE *muxed = messages->findMsgByID(512);
    QVERIFY(muxed);
    DBC_SIGNAL *mux = muxed->sigHandler->findSignalByName("Mux");
    DBC_SIGNAL *sigA = muxed->sigHandler->findSignalByName("SigA");
    DBC_SIGNAL *sigB = muxed->sigHandler->findSignalByName("SigB");
    QVERIFY(mux && sigA && sigB);
    QCOMPARE(muxed->multiplexorSignal, mux);
    QCOMPARE(sigA->multiplexParent, mux);
    QVERIFY(mux->multiplexedChildren.contains(sigA));

    //a multiplexed signal: gone from its multiplexor's children
    QVERIFY(muxed->sigHandler->removeSignal("SigA"));
    QCOMPARE(muxed->sigHandler->getCount(), 3);
    QVERIFY(muxed->sigHandler->findSignalByName("SigA") == nullptr);
    QVERIFY(!mux->multiplexedChildren.contains(sigA));
    QVERIFY(!muxed->sigHandler->removeSignal("SigA"));

    //the multiplexor: what it multiplexed becomes a plain signal, and the message has no multiplexor
    QVERIFY(muxed->sigHandler->removeSignal("Mux"));
    QVERIFY(muxed->multiplexorSignal == nullptr);
    QVERIFY(sigB->multiplexParent == nullptr);
    QVERIFY(!sigB->isMultiplexed);
    CommFrame frame;
    frame.setFrameId(512);
    frame.setPayload(QByteArray::fromHex("0207030000000000"));
    QVERIFY(sigB->isSignalInMessage(frame));
    double value = 0;
    QVERIFY(sigB->processAsDouble(frame, value));
    QCOMPARE(value, 7.0);
    //and the file still saves
    QVERIFY(file->saveFile(dir.filePath("removed.dbc")));
    QFile saved(dir.filePath("removed.dbc"));
    QVERIFY(saved.open(QIODevice::ReadOnly));
    const QString text = QString::fromUtf8(saved.readAll());
    QVERIFY(text.contains("SigB"));
    QVERIFY(!text.contains("SG_MUL_VAL_ 512")); //the keyword itself is in the NS_ list

    //messages, with their signals, by ID and by name
    const int before = messages->getCount();
    QVERIFY(messages->removeMessage(256u));
    QVERIFY(messages->findMsgByID(256) == nullptr);
    QVERIFY(messages->removeMessage(QString("other")));
    QVERIFY(messages->findMsgByName("OTHER") == nullptr);
    QCOMPARE(messages->getCount(), before - 2);
    QVERIFY(!messages->removeMessage(256u));
    QVERIFY(messages->removeMessage(512u)); //the rest of MUXED: SigB and Plain
    QCOMPARE(messages->getCount(), before - 3);
}

// The Send Frames window's Signal Values dialog: the frame's data set by signal value with the encoder
void TestDbcEncode::testSignalValuesDialog()
{
    auto file = load(R"(VERSION ""

BU_: ECU

BO_ 256 ENGINE: 8 ECU
 SG_ RPM : 0|16@1+ (0.25,0) [0|16000] "rpm" Vector__XXX
 SG_ Gear : 16|8@1+ (1,0) [0|5] "" Vector__XXX
 SG_ Coolant : 24|8@1+ (1,-40) [-40|215] "degC" Vector__XXX

BO_ 512 MUXED: 8 ECU
 SG_ Mux M : 0|8@1+ (1,0) [0|255] "" Vector__XXX
 SG_ SigA m1 : 8|8@1+ (1,0) [0|255] "" Vector__XXX
 SG_ SigB m2 : 8|8@1+ (1,0) [0|255] "" Vector__XXX

VAL_ 256 Gear 0 "Park" 1 "Reverse" 2 "Neutral" 3 "Drive" ;
)");
    QVERIFY(file);
    DBC_MESSAGE *engine = file->messageHandler->findMsgByID(256);
    QVERIFY(engine);
    const QByteArray start = QByteArray::fromHex("a00f0182"); //RPM 1000, Reverse, 90 degC (only 4 bytes)
    SignalValuesDialog dialog(engine, start);
    QCOMPARE(dialog.rowCount(), 3);
    const int rpm = dialog.rowOf("RPM"), gear = dialog.rowOf("Gear"), coolant = dialog.rowOf("Coolant");
    QCOMPARE(rpm, 0); //by start bit
    QCOMPARE(dialog.valueText(rpm), QString("1000"));
    QCOMPARE(dialog.valueText(gear), QString("Reverse"));
    QCOMPARE(dialog.valueText(coolant), QString("90"));
    QCOMPARE(dialog.payload(), start); //nothing changed, nothing touched
    QCOMPARE(dialog.rowOf("Nope"), -1);

    //a value name; the frame grows to the message's 8 bytes and the rest stays
    dialog.setValueText(gear, "Drive");
    QVERIFY(dialog.isChanged(gear));
    QVERIFY(!dialog.isChanged(rpm));
    QCOMPARE(dialog.payload().toHex(), QByteArray("a00f038200000000"));
    QVERIFY(dialog.errorText().isEmpty());

    //a value the signal can't hold: an error until it's put right
    dialog.setValueText(coolant, "300");
    QVERIFY2(dialog.errorText().startsWith("Coolant: "), qPrintable(dialog.errorText()));
    dialog.setValueText(coolant, "warm");
    QVERIFY2(dialog.errorText().contains("\"warm\" isn't a number"), qPrintable(dialog.errorText()));
    dialog.setValueText(coolant, "100");
    QVERIFY(dialog.errorText().isEmpty());
    QCOMPARE(quint8(dialog.payload()[3]), quint8(140));

    //outside the DBC's min/max but in its bits: written, with a warning
    dialog.setValueText(rpm, "16100");
    QVERIFY(dialog.errorText().isEmpty());
    QVERIFY2(dialog.warningText().startsWith("RPM: "), qPrintable(dialog.warningText()));
    QCOMPARE(quint8(dialog.payload()[0]) | (quint8(dialog.payload()[1]) << 8), 64400);
    const QString shots = qEnvironmentVariable("SAVVYCAN_SCREENSHOTS");
    if (!shots.isEmpty())
    {
        dialog.show();
        QTest::qWait(50);
        dialog.grab().save(shots + "/signal-values-dialog.png");
    }

    //multiplexed: setting a signal sets its multiplexor, which then shows the new value
    DBC_MESSAGE *muxed = file->messageHandler->findMsgByID(512);
    QVERIFY(muxed);
    SignalValuesDialog mux(muxed, QByteArray::fromHex("0105000000000000"));
    QCOMPARE(mux.signalName(0), QString("Mux")); //multiplexors first
    QCOMPARE(mux.valueText(mux.rowOf("SigA")), QString("5"));
    mux.setValueText(mux.rowOf("SigB"), "9");
    QCOMPARE(mux.payload().toHex(), QByteArray("0209000000000000"));
    QCOMPARE(mux.valueText(0), QString("2"));
}

QTEST_MAIN(TestDbcEncode)
#include "test_dbc_encode.moc"
