#include "AppSettings.h"

#include <QApplication>
#include <QSettings>
#include <QStyle>
#include <QStyleFactory>
#include <QWidget>

namespace AppSettings {

namespace {

// The standard, widely-used "Fusion dark" palette recipe - Fusion is the style applied
// regardless of theme choice (set in applyToApplication()) because it is the one Qt style
// that reliably respects an arbitrary custom QPalette; native platform styles often ignore
// or only partially honor palette overrides.
QPalette darkPalette() {
    QPalette p;
    p.setColor(QPalette::Window, QColor(53, 53, 53));
    p.setColor(QPalette::WindowText, Qt::white);
    p.setColor(QPalette::Base, QColor(25, 25, 25));
    p.setColor(QPalette::AlternateBase, QColor(53, 53, 53));
    p.setColor(QPalette::ToolTipBase, Qt::white);
    p.setColor(QPalette::ToolTipText, Qt::white);
    p.setColor(QPalette::Text, Qt::white);
    p.setColor(QPalette::Button, QColor(53, 53, 53));
    p.setColor(QPalette::ButtonText, Qt::white);
    p.setColor(QPalette::BrightText, Qt::red);
    p.setColor(QPalette::Link, QColor(42, 130, 218));
    p.setColor(QPalette::Highlight, QColor(42, 130, 218));
    p.setColor(QPalette::HighlightedText, Qt::black);
    p.setColor(QPalette::Disabled, QPalette::Text, Qt::darkGray);
    p.setColor(QPalette::Disabled, QPalette::ButtonText, Qt::darkGray);
    p.setColor(QPalette::Disabled, QPalette::WindowText, Qt::darkGray);
    return p;
}

} // namespace

Theme theme() {
    QSettings settings;
    return settings.value("appearance/theme", 0).toInt() == 1 ? Theme::Dark : Theme::Light;
}

void setTheme(Theme t) {
    QSettings settings;
    settings.setValue("appearance/theme", t == Theme::Dark ? 1 : 0);
}

QFont font() {
    QSettings settings;
    QFont defaultFont = QApplication::font();
    QString family = settings.value("appearance/fontFamily", defaultFont.family()).toString();
    int size = settings.value("appearance/fontSize", defaultFont.pointSize()).toInt();
    return QFont(family, size > 0 ? size : defaultFont.pointSize());
}

void setFont(const QFont &f) {
    QSettings settings;
    settings.setValue("appearance/fontFamily", f.family());
    settings.setValue("appearance/fontSize", f.pointSize());
}

void applyToApplication() {
    qApp->setStyle(QStyleFactory::create("Fusion"));
    qApp->setPalette(theme() == Theme::Dark ? darkPalette() : qApp->style()->standardPalette());
    qApp->setFont(font());

    // Any widget with its OWN style sheet set (the file/remote browser panels' QTableViews
    // set one to kill grid lines/padding - see DirectoryBrowserWidget) caches the palette
    // it was styled under at the time; QApplication::setPalette() alone does not
    // invalidate that cache, so those specific widgets silently kept their old colors
    // until something else forced a repolish - this is why the bug only showed up on the
    // file/FTP panels specifically, and why clicking Dark a second time "fixed" it (the
    // second apply happened to coincide with an unrelated repaint that caught them up).
    // Explicitly unpolishing/polishing every widget forces that recompute immediately, for
    // every widget, not just ones without a local style sheet.
    for (QWidget *widget : qApp->allWidgets()) {
        widget->style()->unpolish(widget);
        widget->style()->polish(widget);
        widget->update();
    }
}

} // namespace AppSettings
