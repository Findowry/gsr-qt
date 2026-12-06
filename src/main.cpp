#include "ui/MainWindow.h"

#include <QApplication>
#include <QIcon>

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("gsr-qt"));
    app.setApplicationDisplayName(QStringLiteral("GPU Screen Recorder Qt"));
    app.setOrganizationName(QStringLiteral("gsr-qt"));
    app.setOrganizationDomain(QStringLiteral("findowry.org"));
    app.setApplicationVersion(QStringLiteral("0.1.0"));
    app.setDesktopFileName(QStringLiteral("gsr-qt"));
    app.setWindowIcon(QIcon::fromTheme(
        QStringLiteral("media-record"),
        QIcon::fromTheme(QStringLiteral("camera-video"))));
    app.setQuitOnLastWindowClosed(false);

    gsr::MainWindow window;
    window.show();

    return app.exec();
}
