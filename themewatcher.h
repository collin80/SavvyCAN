#ifndef THEMEWATCHER_H
#define THEMEWATCHER_H

#include <QObject>
#include <QTimer>

/*
 * Single place to find out that the application's colors changed: the system switched between light
 * and dark, the user changed accent/palette, or the app palette was replaced.
 *
 * - Re-applies semantic colors set through Utility::setSemanticTextColor / setSemanticBaseColor.
 * - Emits themeChanged() once per change (palette and color scheme notifications are coalesced) so
 *   code that caches colors (custom painted widgets, plots, syntax highlighters) can rebuild them.
 *
 * Widgets that read QApplication::palette() / Utility::isDarkTheme() at paint time don't need this;
 * Qt repaints them on palette changes anyway.
 */
class ThemeWatcher : public QObject
{
    Q_OBJECT

public:
    //Created on first use; must be called after the QApplication exists
    static ThemeWatcher *instance();

    bool isDark() const { return m_dark; }

signals:
    void themeChanged(bool dark);

protected:
    bool eventFilter(QObject *obj, QEvent *event) override;

private:
    explicit ThemeWatcher(QObject *parent);
    void scheduleRefresh();
    void refresh();

    QTimer m_debounce;
    bool m_dark;
};

#endif // THEMEWATCHER_H
