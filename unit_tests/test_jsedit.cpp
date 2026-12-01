#include <QtTest/QtTest>
#include <QApplication>
#include <QTextBlock>
#include <QTextLayout>
#include "jsedit.h"
#include "utility.h"

class TestJSEdit : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanup();

    void testLightSchemeKeepsOriginalColors();
    void testDarkSchemeIsReadable();
    void testFollowsPaletteChange();
    void testUserOverrideSurvivesThemeChange();
    void testDarkBackgroundOverridePicksDarkScheme();

    void testDivisionIsNotRegex();
    void testRegexLiteral();
    void testEscapedBackslashEndsString();
    void testUnterminatedStringColorsToEndOfLine();

private:
    static QPalette makePalette(bool dark);
    static void switchPalette(bool dark);
    static QColor colorAt(JSEdit &edit, int line, int column);
    QPalette originalPalette;
};

QPalette TestJSEdit::makePalette(bool dark)
{
    QPalette pal;
    pal.setColor(QPalette::Window, dark ? QColor("#2d2d2d") : QColor("#efefef"));
    pal.setColor(QPalette::WindowText, dark ? QColor("#f0f0f0") : QColor("#101010"));
    pal.setColor(QPalette::Base, dark ? QColor("#1e1e1e") : QColor("#ffffff"));
    pal.setColor(QPalette::Text, dark ? QColor("#f0f0f0") : QColor("#101010"));
    return pal;
}

//Existing widgets receive the palette change through posted events
void TestJSEdit::switchPalette(bool dark)
{
    QApplication::setPalette(makePalette(dark));
    QCoreApplication::processEvents();
}

void TestJSEdit::initTestCase()
{
    originalPalette = QApplication::palette();
}

void TestJSEdit::cleanup()
{
    QApplication::setPalette(originalPalette);
}

void TestJSEdit::testLightSchemeKeepsOriginalColors()
{
    QApplication::setPalette(makePalette(false));
    JSEdit edit;
    QCOMPARE(edit.color(JSEdit::Keyword), QColor("#000080"));
    QCOMPARE(edit.color(JSEdit::Comment), QColor("#808080"));
    QCOMPARE(edit.color(JSEdit::Cursor), QColor(255, 255, 192));
    QCOMPARE(edit.color(JSEdit::Normal), QColor("#101010"));
}

void TestJSEdit::testDarkSchemeIsReadable()
{
    QApplication::setPalette(makePalette(true));
    JSEdit edit;
    const QColor base = edit.color(JSEdit::Background);
    QCOMPARE(base, QColor("#1e1e1e"));

    const JSEdit::ColorComponent syntax[] = {JSEdit::Normal, JSEdit::Comment, JSEdit::Number, JSEdit::String,
                                             JSEdit::Operator, JSEdit::Identifier, JSEdit::Keyword,
                                             JSEdit::BuiltIn, JSEdit::Custom};
    const QColor bases[] = {base, QColor("#2d2d2d")};
    for (JSEdit::ColorComponent c : syntax)
    {
        for (const QColor &bg : bases)
        {
            const double ratio = Utility::contrastRatio(edit.color(c), bg);
            QVERIFY2(ratio >= 4.5, qPrintable(QString("component %1 on %2: %3").arg(int(c)).arg(bg.name()).arg(ratio)));
        }
    }

    //plain text must stay readable on the current line, bracket and marker highlights
    const QColor text = edit.color(JSEdit::Normal);
    QVERIFY(Utility::contrastRatio(text, edit.color(JSEdit::Cursor)) >= 4.5);
    QVERIFY(Utility::contrastRatio(text, edit.color(JSEdit::BracketMatch)) >= 4.5);
    QVERIFY(Utility::contrastRatio(text, edit.color(JSEdit::BracketError)) >= 4.5);
    QVERIFY(Utility::contrastRatio(text, edit.color(JSEdit::Marker)) >= 4.5);
    QVERIFY(Utility::contrastRatio(edit.color(JSEdit::LineNumber), edit.color(JSEdit::Sidebar)) >= 4.5);
}

void TestJSEdit::testFollowsPaletteChange()
{
    QApplication::setPalette(makePalette(false));
    JSEdit edit;
    QCOMPARE(edit.color(JSEdit::Keyword), QColor("#000080"));

    switchPalette(true);
    QCOMPARE(edit.color(JSEdit::Keyword), QColor("#569cd6"));
    QCOMPARE(edit.color(JSEdit::Normal), QColor("#f0f0f0"));

    switchPalette(false);
    QCOMPARE(edit.color(JSEdit::Keyword), QColor("#000080"));
}

void TestJSEdit::testUserOverrideSurvivesThemeChange()
{
    QApplication::setPalette(makePalette(false));
    JSEdit edit;
    edit.setColor(JSEdit::Keyword, QColor("#ff8800"));
    edit.setColor(JSEdit::Cursor, QColor("#123456"));

    switchPalette(true);
    QCOMPARE(edit.color(JSEdit::Keyword), QColor("#ff8800"));
    QCOMPARE(edit.color(JSEdit::Cursor), QColor("#123456"));
    QCOMPARE(edit.color(JSEdit::String), QColor("#ce9178")); //non-overridden colors still switch
}

void TestJSEdit::testDarkBackgroundOverridePicksDarkScheme()
{
    QApplication::setPalette(makePalette(false));
    JSEdit edit;
    edit.setColor(JSEdit::Background, QColor("#101010"));
    edit.setColor(JSEdit::Normal, QColor("#e0e0e0"));
    QCOMPARE(edit.color(JSEdit::Background), QColor("#101010"));
    QCOMPARE(edit.color(JSEdit::Keyword), QColor("#569cd6"));
}

//Foreground color the highlighter applied at a position, or an invalid color if unformatted
QColor TestJSEdit::colorAt(JSEdit &edit, int line, int column)
{
    const QTextBlock block = edit.document()->findBlockByNumber(line);
    const QList<QTextLayout::FormatRange> ranges = block.layout()->formats();
    for (const QTextLayout::FormatRange &r : ranges)
    {
        if (column >= r.start && column < r.start + r.length) return r.format.foreground().color();
    }
    return QColor();
}

void TestJSEdit::testDivisionIsNotRegex()
{
    QApplication::setPalette(makePalette(false));
    JSEdit edit;
    const QString line = "var avg = total / 2; if (avg > 1) return avg;";
    edit.setPlainText(line + "\nvar u = (a + b) / c / d;");

    const QColor keyword = edit.color(JSEdit::Keyword);
    QCOMPARE(colorAt(edit, 0, line.indexOf("/")), edit.color(JSEdit::Operator));
    QCOMPARE(colorAt(edit, 0, line.indexOf("2;")), edit.color(JSEdit::Number));
    QCOMPARE(colorAt(edit, 0, line.indexOf("if")), keyword);
    QCOMPARE(colorAt(edit, 0, line.indexOf("return")), keyword);

    //"/ c /" after a ')' is two divisions, not a regex
    QVERIFY(colorAt(edit, 1, 18) != edit.color(JSEdit::String));
    QCOMPARE(colorAt(edit, 1, 16), edit.color(JSEdit::Operator));
}

void TestJSEdit::testRegexLiteral()
{
    QApplication::setPalette(makePalette(false));
    JSEdit edit;
    const QString line = "var r = /a[/]b\\/c/gi; return /x/.test(s);";
    edit.setPlainText(line);

    const QColor str = edit.color(JSEdit::String);
    const int start = line.indexOf("/a");
    const int end = line.indexOf("gi") + 2;
    for (int c = start; c < end; c++) QCOMPARE(colorAt(edit, 0, c), str);
    QCOMPARE(colorAt(edit, 0, line.indexOf("return")), edit.color(JSEdit::Keyword));
    QCOMPARE(colorAt(edit, 0, line.indexOf("/x/")), str); //regex allowed after "return"
}

void TestJSEdit::testEscapedBackslashEndsString()
{
    QApplication::setPalette(makePalette(false));
    JSEdit edit;
    const QString line = "var s = \"a\\\\\"; var t = 'it\\'s'; var u = 1;";
    edit.setPlainText(line);

    QCOMPARE(colorAt(edit, 0, line.indexOf("var t")), edit.color(JSEdit::Keyword));
    QCOMPARE(colorAt(edit, 0, line.indexOf("var u")), edit.color(JSEdit::Keyword));
    QCOMPARE(colorAt(edit, 0, line.indexOf("1;")), edit.color(JSEdit::Number));
    QCOMPARE(colorAt(edit, 0, line.indexOf("s'")), edit.color(JSEdit::String)); //escaped quote stays inside
}

void TestJSEdit::testUnterminatedStringColorsToEndOfLine()
{
    QApplication::setPalette(makePalette(false));
    JSEdit edit;
    edit.setPlainText("var s = \"oops\nvar t = 2;");

    QCOMPARE(colorAt(edit, 0, 12), edit.color(JSEdit::String));
    //and the next line starts fresh
    QCOMPARE(colorAt(edit, 1, 0), edit.color(JSEdit::Keyword));
}

QTEST_MAIN(TestJSEdit)
#include "test_jsedit.moc"
