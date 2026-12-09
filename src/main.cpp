#include "AppSettings.h"
#include "MainWindow.h"

#include <QApplication>
#include <QIcon>

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    app.setApplicationName("Mark 1 FTP");
    app.setOrganizationName("Mark LaForest");
    // Covers the title bar/taskbar preview Qt draws itself, on every platform - separate
    // from the exe's own embedded icon (packaging/windows/app.rc) and the macOS bundle
    // icon (CMakeLists.txt's MACOSX_BUNDLE_ICON_FILE), neither of which Qt reaches into on
    // its own.
    app.setWindowIcon(QIcon(":/icons/icon.png"));

    AppSettings::applyToApplication();

    MainWindow window;

    // Applied again now that the menu bar actually exists - the first call (above, before
    // any widgets exist) already got the palette/font/style set as early as possible so
    // nothing visibly "flashes" to a default look, but the menu-bar-specific stylesheet
    // needs a real QMenuBar instance to find via qApp->allWidgets().
    AppSettings::applyToApplication();

    window.show();

    return app.exec();
}
