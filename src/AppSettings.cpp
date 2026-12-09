#include "AppSettings.h"

#include <QApplication>
#include <QFileInfo>
#include <QMenuBar>
#include <QSet>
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
    QPalette activePalette = theme() == Theme::Dark ? darkPalette() : qApp->style()->standardPalette();
    qApp->setPalette(activePalette);
    qApp->setFont(font());

    // Menu bar reads as its own distinct strip of chrome rather than blending into the
    // rest of the window - darker than the current theme's own Window color specifically
    // (not a fixed hardcoded color), so this stays correct in both Light and Dark rather
    // than looking right in only one of them.
    QColor menuBarColor = activePalette.color(QPalette::Window).darker(115);
    QString menuBarStyle = QString("QMenuBar { background-color: %1; }").arg(menuBarColor.name());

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
        if (auto *menuBar = qobject_cast<QMenuBar *>(widget))
            menuBar->setStyleSheet(menuBarStyle);
    }
}

TransferType transferType() {
    QSettings settings;
    int value = settings.value("transfer/type", 0).toInt();
    if (value == 1) return TransferType::Ascii;
    if (value == 2) return TransferType::Binary;
    return TransferType::Auto;
}

void setTransferType(TransferType type) {
    QSettings settings;
    settings.setValue("transfer/type", (int)type);
}

bool shouldTransferAsAscii(const QString &fileName) {
    TransferType type = transferType();
    if (type == TransferType::Ascii) return true;
    if (type == TransferType::Binary) return false;

    // Auto - the same short list of recognized plain-text extensions other FTP clients
    // (e.g. FileZilla) default to for their own Auto mode.
    static const QSet<QString> textExtensions = {
        "txt", "htm", "html", "xml", "csv", "log", "ini",  "cfg", "conf", "json",
        "md",  "yml", "yaml", "sh",  "bat", "c",   "cpp",  "h",   "hpp",  "py",
        "js",  "css", "sql",  "php", "pl",  "rb",  "java", "ts",
    };
    return textExtensions.contains(QFileInfo(fileName).suffix().toLower());
}

int concurrentTransfers() {
    QSettings settings;
    int value = settings.value("transfer/concurrentTransfers", 5).toInt();
    return qBound(1, value, 5);
}

void setConcurrentTransfers(int count) {
    QSettings settings;
    settings.setValue("transfer/concurrentTransfers", qBound(1, count, 5));
}

bool speedLimitEnabled() {
    QSettings settings;
    return settings.value("transfer/speedLimitEnabled", false).toBool();
}

void setSpeedLimitEnabled(bool enabled) {
    QSettings settings;
    settings.setValue("transfer/speedLimitEnabled", enabled);
}

int downloadLimitKiBs() {
    QSettings settings;
    return settings.value("transfer/downloadLimitKiBs", 0).toInt();
}

void setDownloadLimitKiBs(int kibs) {
    QSettings settings;
    settings.setValue("transfer/downloadLimitKiBs", qMax(0, kibs));
}

int uploadLimitKiBs() {
    QSettings settings;
    return settings.value("transfer/uploadLimitKiBs", 0).toInt();
}

void setUploadLimitKiBs(int kibs) {
    QSettings settings;
    settings.setValue("transfer/uploadLimitKiBs", qMax(0, kibs));
}

} // namespace AppSettings
