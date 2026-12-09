#include "AppSettings.h"
#include "MainWindow.h"

#include <QApplication>

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    app.setApplicationName("Mark 1 FTP");
    app.setOrganizationName("Mark LaForest");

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
