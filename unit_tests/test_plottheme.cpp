#include <QtTest/QtTest>
#include <QApplication>
#include <QSignalSpy>
#include "plottheme.h"
#include "qcustomplot.h"
#include "themewatcher.h"
#include "utility.h"

class TestPlotTheme : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanup();

    void testChromeFollowsPalette();
    void testDarkSeriesAdjustedAndRestored();
    void testApplicationColorChangeIsRespected();
    void testTextItemsAndLegendReadable();
    void testRandomSeriesColorVisible();
    void testDisplayColorMatchesDrawnPen();

private:
    static QPalette makePalette(bool dark);
    static void switchPalette(bool dark);
    QPalette originalPalette;
};

QPalette TestPlotTheme::makePalette(bool dark)
{
    QPalette pal;
    pal.setColor(QPalette::Window, dark ? QColor("#2d2d2d") : QColor("#efefef"));
    pal.setColor(QPalette::WindowText, dark ? QColor("#f0f0f0") : QColor("#101010"));
    pal.setColor(QPalette::Base, dark ? QColor("#1e1e1e") : QColor("#ffffff"));
    pal.setColor(QPalette::Text, dark ? QColor("#f0f0f0") : QColor("#101010"));
    pal.setColor(QPalette::Highlight, dark ? QColor("#3daee9") : QColor("#308cc6"));
    return pal;
}

//switch the app palette and wait for ThemeWatcher's (debounced) notification
void TestPlotTheme::switchPalette(bool dark)
{
    QSignalSpy spy(ThemeWatcher::instance(), &ThemeWatcher::themeChanged);
    QApplication::setPalette(makePalette(dark));
    QVERIFY(spy.wait(1000));
}

void TestPlotTheme::initTestCase()
{
    originalPalette = QApplication::palette();
    ThemeWatcher::instance();
}

void TestPlotTheme::cleanup()
{
    QApplication::setPalette(originalPalette);
    QCoreApplication::processEvents();
}

void TestPlotTheme::testChromeFollowsPalette()
{
    QApplication::setPalette(makePalette(false));
    QCustomPlot plot;
    PlotTheme::attach(&plot);
    QCOMPARE(QColor(plot.toPixmap(120, 120).toImage().pixel(1, 1)), QColor("#ffffff"));
    QCOMPARE(plot.xAxis->tickLabelColor(), QColor("#101010"));
    QCOMPARE(plot.yAxis->basePen().color(), QColor("#101010"));

    switchPalette(true);
    QCOMPARE(QColor(plot.toPixmap(120, 120).toImage().pixel(1, 1)), QColor("#1e1e1e"));
    QCOMPARE(plot.xAxis->tickLabelColor(), QColor("#f0f0f0"));
    QCOMPARE(plot.yAxis->labelColor(), QColor("#f0f0f0"));
    QCOMPARE(plot.legend->textColor(), QColor("#f0f0f0"));
    QCOMPARE(plot.legend->brush().color(), QColor("#1e1e1e"));
    //grid is visible but subtle
    const double gridContrast = Utility::contrastRatio(plot.xAxis->grid()->pen().color(), QColor("#1e1e1e"));
    QVERIFY(gridContrast > 1.3 && gridContrast < 4.5);
}

void TestPlotTheme::testDarkSeriesAdjustedAndRestored()
{
    QApplication::setPalette(makePalette(false));
    QCustomPlot plot;
    PlotTheme::attach(&plot);
    QCPGraph *graph = plot.addGraph();
    graph->setPen(QPen(Qt::black));
    plot.replot();
    QCOMPARE(graph->pen().color(), QColor(Qt::black)); //fine on white, left alone

    switchPalette(true);
    QVERIFY(Utility::contrastRatio(graph->pen().color(), QColor("#1e1e1e")) >= PlotTheme::kMinContrast);

    switchPalette(false);
    QCOMPARE(graph->pen().color(), QColor(Qt::black)); //original restored exactly
}

void TestPlotTheme::testApplicationColorChangeIsRespected()
{
    QApplication::setPalette(makePalette(true));
    QCustomPlot plot;
    PlotTheme::attach(&plot);
    QCPGraph *graph = plot.addGraph();
    graph->setPen(QPen(QColor("#000080")));
    plot.replot();
    QVERIFY(graph->pen().color() != QColor("#000080"));

    //the application picks a new color: it becomes the new base
    graph->setPen(QPen(QColor("#ff8800")));
    plot.replot();
    QCOMPARE(graph->pen().color(), QColor("#ff8800"));

    switchPalette(false);
    QVERIFY(Utility::contrastRatio(graph->pen().color(), QColor("#ffffff")) >= PlotTheme::kMinContrast);
    switchPalette(true);
    QCOMPARE(graph->pen().color(), QColor("#ff8800"));
}

void TestPlotTheme::testTextItemsAndLegendReadable()
{
    QApplication::setPalette(makePalette(true));
    QCustomPlot plot;
    PlotTheme::attach(&plot);
    plot.legend->setVisible(true);
    QCPGraph *graph = plot.addGraph();
    graph->setName("Series");
    graph->setPen(QPen(Qt::blue));
    QCPItemText *label = new QCPItemText(&plot); //QCustomPlot default: black text
    label->setText("X: 0");
    plot.replot();

    QVERIFY(Utility::contrastRatio(label->color(), QColor("#1e1e1e")) >= PlotTheme::kMinContrast);
    QCPAbstractLegendItem *legendItem = plot.legend->itemWithPlottable(graph);
    QVERIFY(legendItem);
    QCOMPARE(legendItem->textColor(), QColor("#f0f0f0"));
}

void TestPlotTheme::testRandomSeriesColorVisible()
{
    for (bool dark : {false, true})
    {
        QApplication::setPalette(makePalette(dark));
        const QColor bg = makePalette(dark).color(QPalette::Base);
        for (int i = 0; i < 300; i++)
        {
            const QColor c = PlotTheme::randomSeriesColor();
            const double ratio = Utility::contrastRatio(c, bg);
            QVERIFY2(ratio >= PlotTheme::kMinContrast, qPrintable(QString("%1 on %2: %3").arg(c.name(), bg.name()).arg(ratio)));
        }
    }
}

//Tables etc. that show a series color next to the plot use displayColor(); it must be exactly what is drawn
void TestPlotTheme::testDisplayColorMatchesDrawnPen()
{
    QApplication::setPalette(makePalette(true));
    QCustomPlot plot;
    PlotTheme::attach(&plot);
    const QColor bases[] = {Qt::blue, Qt::green, Qt::black, Qt::red, Qt::gray, Qt::darkYellow, Qt::cyan, Qt::darkMagenta};
    for (const QColor &base : bases)
    {
        QCPGraph *graph = plot.addGraph();
        graph->setPen(QPen(base));
        plot.replot();
        QCOMPARE(graph->pen().color(), PlotTheme::displayColor(base, plot.palette().color(QPalette::Base)));
    }
    QCOMPARE(PlotTheme::displayColor(Qt::black, QColor("#ffffff")), QColor(Qt::black)); //untouched when readable
}

QTEST_MAIN(TestPlotTheme)
#include "test_plottheme.moc"
