#include "ui/MainWindow.h"

#include <QApplication>
#include <QIcon>

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("gsr-qt"));
    app.setApplicationDisplayName(QStringLiteral("GPU Screen Recorder Qt"));
    app.setOrganizationName(QStringLiteral("gsr-qt"));
    app.setApplicationVersion(QStringLiteral("0.1.0"));
    app.setDesktopFileName(QStringLiteral("gsr-qt"));
    app.setWindowIcon(QIcon(QStringLiteral(":/icons/gsr-app.svg")));
    app.setQuitOnLastWindowClosed(false);

    gsr::MainWindow window;
    window.show();

    return app.exec();
}
