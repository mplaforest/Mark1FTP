#include "AppSettings.h"
#include "MainWindow.h"

#include <QApplication>

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    app.setApplicationName("Mark 1 FTP");
    app.setOrganizationName("Mark LaForest");

    AppSettings::applyToApplication();

    MainWindow window;
    window.show();

    return app.exec();
}
