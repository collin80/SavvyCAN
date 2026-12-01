#include <QtTest/QtTest>
#include <QApplication>
#include <QLabel>
#include <QLineEdit>
#include <QSignalSpy>
#include "themewatcher.h"
#include "utility.h"

class TestTheme : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanup();

    void testIsDarkTheme();
    void testSemanticTextContrast();
    void testSemanticBackgroundContrast();
    void testSemanticTextFollowsThemeChange();
    void testSemanticNoneReturnsToTheme();
    void testSemanticBaseColor();
    void testBitCellColors();

private:
    static QPalette makePalette(bool dark);
    QPalette originalPalette;
};

QPalette TestTheme::makePalette(bool dark)
{
    QPalette pal;
    const QColor window = dark ? QColor("#2d2d2d") : QColor("#efefef");
    const QColor base   = dark ? QColor("#1e1e1e") : QColor("#ffffff");
    const QColor text   = dark ? QColor("#f0f0f0") : QColor("#101010");
    pal.setColor(QPalette::Window, window);
    pal.setColor(QPalette::WindowText, text);
    pal.setColor(QPalette::Base, base);
    pal.setColor(QPalette::Text, text);
    return pal;
}

void TestTheme::initTestCase()
{
    originalPalette = QApplication::palette();
    ThemeWatcher::instance();
}

void TestTheme::cleanup()
{
    QApplication::setPalette(originalPalette);
}

void TestTheme::testIsDarkTheme()
{
    QVERIFY(Utility::isDarkTheme(makePalette(true)));
    QVERIFY(!Utility::isDarkTheme(makePalette(false)));

    QApplication::setPalette(makePalette(true));
    QVERIFY(Utility::isDarkTheme());
    QApplication::setPalette(makePalette(false));
    QVERIFY(!Utility::isDarkTheme());
}

void TestTheme::testSemanticTextContrast()
{
    const SemanticColor roles[] = {SemanticColor::Error, SemanticColor::Warning, SemanticColor::Success, SemanticColor::Info};
    const QColor lightBackgrounds[] = {QColor("#ffffff"), QColor("#efefef")};
    const QColor darkBackgrounds[] = {QColor("#1e1e1e"), QColor("#2d2d2d"), QColor("#3c3c3c")};

    for (SemanticColor role : roles)
    {
        for (const QColor &bg : lightBackgrounds)
        {
            const double ratio = Utility::contrastRatio(Utility::semanticTextColor(role, false), bg);
            QVERIFY2(ratio >= 4.5, qPrintable(QString("light role %1 on %2: %3").arg(int(role)).arg(bg.name()).arg(ratio)));
        }
        for (const QColor &bg : darkBackgrounds)
        {
            const double ratio = Utility::contrastRatio(Utility::semanticTextColor(role, true), bg);
            QVERIFY2(ratio >= 4.5, qPrintable(QString("dark role %1 on %2: %3").arg(int(role)).arg(bg.name()).arg(ratio)));
        }
    }
    QVERIFY(!Utility::semanticTextColor(SemanticColor::None, false).isValid());
}

void TestTheme::testSemanticBackgroundContrast()
{
    const SemanticColor roles[] = {SemanticColor::Error, SemanticColor::Warning, SemanticColor::Success, SemanticColor::Info};
    for (SemanticColor role : roles)
    {
        //the theme's own text color must stay readable on top of the fill
        QVERIFY(Utility::contrastRatio(Utility::semanticBackgroundColor(role, false), QColor("#101010")) >= 4.5);
        QVERIFY(Utility::contrastRatio(Utility::semanticBackgroundColor(role, true), QColor("#f0f0f0")) >= 4.5);
    }
}

void TestTheme::testSemanticTextFollowsThemeChange()
{
    QApplication::setPalette(makePalette(false));
    QLabel label;
    Utility::setSemanticTextColor(&label, SemanticColor::Error);
    QCOMPARE(label.palette().color(QPalette::WindowText), Utility::semanticTextColor(SemanticColor::Error, false));

    QSignalSpy spy(ThemeWatcher::instance(), &ThemeWatcher::themeChanged);
    QApplication::setPalette(makePalette(true));
    QVERIFY(spy.wait(1000));
    QCOMPARE(spy.count(), 1); //coalesced into one notification
    QCOMPARE(spy.at(0).at(0).toBool(), true);
    QVERIFY(ThemeWatcher::instance()->isDark());

    QCOMPARE(label.palette().color(QPalette::WindowText), Utility::semanticTextColor(SemanticColor::Error, true));
    //roles that weren't overridden still come from the new application palette
    QCOMPARE(label.palette().color(QPalette::Window), makePalette(true).color(QPalette::Window));
}

void TestTheme::testSemanticNoneReturnsToTheme()
{
    QApplication::setPalette(makePalette(true));
    QLabel label;
    Utility::setSemanticTextColor(&label, SemanticColor::Warning);
    Utility::setSemanticTextColor(&label, SemanticColor::None);
    QCOMPARE(label.palette().color(QPalette::WindowText), makePalette(true).color(QPalette::WindowText));

    QSignalSpy spy(ThemeWatcher::instance(), &ThemeWatcher::themeChanged);
    QApplication::setPalette(makePalette(false));
    QVERIFY(spy.wait(1000));
    QCOMPARE(label.palette().color(QPalette::WindowText), makePalette(false).color(QPalette::WindowText));
}

void TestTheme::testSemanticBaseColor()
{
    QApplication::setPalette(makePalette(false));
    QLineEdit edit;
    Utility::setSemanticBaseColor(&edit, SemanticColor::Error);
    QCOMPARE(edit.palette().color(QPalette::Base), Utility::semanticBackgroundColor(SemanticColor::Error, false));
    QCOMPARE(edit.palette().color(QPalette::Text), makePalette(false).color(QPalette::Text));

    QSignalSpy spy(ThemeWatcher::instance(), &ThemeWatcher::themeChanged);
    QApplication::setPalette(makePalette(true));
    QVERIFY(spy.wait(1000));
    QCOMPARE(edit.palette().color(QPalette::Base), Utility::semanticBackgroundColor(SemanticColor::Error, true));

    Utility::setSemanticBaseColor(&edit, SemanticColor::None);
    QCOMPARE(edit.palette().color(QPalette::Base), makePalette(true).color(QPalette::Base));
}

void TestTheme::testBitCellColors()
{
    for (bool dark : {false, true})
    {
        const QPalette pal = makePalette(dark);
        const Utility::BitCellColors c = Utility::bitCellColors(pal);
        QCOMPARE(c.unset, pal.color(QPalette::Base));
        QCOMPARE(c.set, pal.color(QPalette::Text));
        QVERIFY(Utility::contrastRatio(c.set, c.unset) >= 7.0);       //set vs unset bits clearly distinct
        QVERIFY(Utility::contrastRatio(c.setText, c.set) >= 4.5);     //dimmed label on a set bit still readable
        QVERIFY(Utility::contrastRatio(c.border, c.unset) >= 3.0);    //cell outlines visible
        QVERIFY(Utility::contrastRatio(Utility::readableTextColor(c.rising), c.rising) >= 4.5);
        QVERIFY(Utility::contrastRatio(Utility::readableTextColor(c.falling), c.falling) >= 4.5);
        QVERIFY(Utility::contrastRatio(c.muted, c.unset) > 1.1);      //notched bits distinguishable
    }
    //light theme keeps the classic look: black set bits with Qt::gray labels on white
    const Utility::BitCellColors light = Utility::bitCellColors(makePalette(false));
    QVERIFY(Utility::contrastRatio(light.setText, QColor(160, 160, 160)) < 1.1);
}

QTEST_MAIN(TestTheme)
#include "test_theme.moc"
