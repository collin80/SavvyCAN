#include "themewatcher.h"
#include "utility.h"

#include <QApplication>
#include <QEvent>
#include <QStyleHints>
#include <QWidget>

ThemeWatcher *ThemeWatcher::instance()
{
    static ThemeWatcher *watcher = nullptr;
    if (!watcher)
    {
        Q_ASSERT(qApp);
        watcher = new ThemeWatcher(qApp);
    }
    return watcher;
}

ThemeWatcher::ThemeWatcher(QObject *parent)
    : QObject(parent),
      m_dark(Utility::isDarkTheme())
{
    //Several notifications arrive for a single theme switch (color scheme, then the palette, possibly
    //more than once) and the palette is still being propagated to widgets while they do. Wait until
    //things settle and then handle it once.
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(50);
    connect(&m_debounce, &QTimer::timeout, this, &ThemeWatcher::refresh);

    //ApplicationPaletteChange is sent to the application object itself whenever the app palette changes
    qApp->installEventFilter(this);

#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, this, &ThemeWatcher::scheduleRefresh);
#endif
}

bool ThemeWatcher::eventFilter(QObject *obj, QEvent *event)
{
    //An application wide filter sees every event, so keep this check cheap
    if (obj == qApp && event->type() == QEvent::ApplicationPaletteChange)
    {
        scheduleRefresh();
    }
    return QObject::eventFilter(obj, event);
}

void ThemeWatcher::scheduleRefresh()
{
    m_debounce.start();
}

void ThemeWatcher::refresh()
{
    m_dark = Utility::isDarkTheme();

    const QWidgetList widgets = QApplication::allWidgets();
    for (QWidget *w : widgets)
    {
        if (Utility::isSemanticColorManaged(w)) Utility::applySemanticColors(w);
    }

    emit themeChanged(m_dark);
}
