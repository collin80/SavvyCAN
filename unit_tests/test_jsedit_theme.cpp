#include <QtTest/QtTest>
#include <QApplication>
#include "jsedit.h"
#include "utility.h"

class TestJSEditTheme : public QObject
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

private:
    static QPalette makePalette(bool dark);
    static void switchPalette(bool dark);
    QPalette originalPalette;
};

QPalette TestJSEditTheme::makePalette(bool dark)
{
    QPalette pal;
    pal.setColor(QPalette::Window, dark ? QColor("#2d2d2d") : QColor("#efefef"));
    pal.setColor(QPalette::WindowText, dark ? QColor("#f0f0f0") : QColor("#101010"));
    pal.setColor(QPalette::Base, dark ? QColor("#1e1e1e") : QColor("#ffffff"));
    pal.setColor(QPalette::Text, dark ? QColor("#f0f0f0") : QColor("#101010"));
    return pal;
}

//Existing widgets receive the palette change through posted events
void TestJSEditTheme::switchPalette(bool dark)
{
    QApplication::setPalette(makePalette(dark));
    QCoreApplication::processEvents();
}

void TestJSEditTheme::initTestCase()
{
    originalPalette = QApplication::palette();
}

void TestJSEditTheme::cleanup()
{
    QApplication::setPalette(originalPalette);
}

void TestJSEditTheme::testLightSchemeKeepsOriginalColors()
{
    QApplication::setPalette(makePalette(false));
    JSEdit edit;
    QCOMPARE(edit.color(JSEdit::Keyword), QColor("#000080"));
    QCOMPARE(edit.color(JSEdit::Comment), QColor("#808080"));
    QCOMPARE(edit.color(JSEdit::Cursor), QColor(255, 255, 192));
    QCOMPARE(edit.color(JSEdit::Normal), QColor("#101010"));
}

void TestJSEditTheme::testDarkSchemeIsReadable()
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

void TestJSEditTheme::testFollowsPaletteChange()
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

void TestJSEditTheme::testUserOverrideSurvivesThemeChange()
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

void TestJSEditTheme::testDarkBackgroundOverridePicksDarkScheme()
{
    QApplication::setPalette(makePalette(false));
    JSEdit edit;
    edit.setColor(JSEdit::Background, QColor("#101010"));
    edit.setColor(JSEdit::Normal, QColor("#e0e0e0"));
    QCOMPARE(edit.color(JSEdit::Background), QColor("#101010"));
    QCOMPARE(edit.color(JSEdit::Keyword), QColor("#569cd6"));
}

QTEST_MAIN(TestJSEditTheme)
#include "test_jsedit_theme.moc"
