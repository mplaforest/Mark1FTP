#include "AppSettings.h"

#include <QApplication>
#include <QSettings>
#include <QStyle>
#include <QStyleFactory>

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
}

} // namespace AppSettings
