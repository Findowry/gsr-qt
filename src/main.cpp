#include "core/AppConfig.h"
#include "desktop/DbusControlAdaptor.h"
#include "ui/MainWindow.h"

#include <QApplication>
#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QIcon>
#include <QLibraryInfo>
#include <QLocale>
#include <QTranslator>

#ifndef GSR_QT_VERSION
#define GSR_QT_VERSION "1.1.0"
#endif

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("gsr-qt"));
    app.setApplicationDisplayName(QStringLiteral("GSR Qt"));
    app.setOrganizationName(QStringLiteral("Findowry"));
    app.setOrganizationDomain(QStringLiteral("findowry.org"));
    app.setApplicationVersion(QStringLiteral(GSR_QT_VERSION));
    app.setDesktopFileName(QStringLiteral("org.findowry.gsrqt"));
    app.setWindowIcon(QIcon::fromTheme(
        QStringLiteral("gsr-qt"),
        QIcon(QStringLiteral(":/icons/gsr-qt.svg"))));
    app.setQuitOnLastWindowClosed(false);

    const gsr::AppConfig startupCfg = gsr::AppConfig::load();
    const QString langCode = gsr::AppConfig::resolveLanguageCode(startupCfg.ui.language);

    QTranslator qtTranslator;
    QTranslator appTranslator;
    if (langCode == QLatin1String("tr")) {
        const QString qtTranslationsPath = QLibraryInfo::path(QLibraryInfo::TranslationsPath);
        if (qtTranslator.load(QStringLiteral("qtbase_tr"), qtTranslationsPath)) {
            app.installTranslator(&qtTranslator);
        }
        if (appTranslator.load(QStringLiteral(":/i18n/gsr-qt_tr.qm"))) {
            app.installTranslator(&appTranslator);
        }
    }

    QCommandLineParser parser;
    parser.setApplicationDescription(QCoreApplication::translate(
        "main", "The good old desktop window for GPU Screen Recorder."));
    parser.addHelpOption();
    parser.addVersionOption();

    const QCommandLineOption minimizedOption(
        QStringLiteral("minimized"),
        QCoreApplication::translate("main", "Start minimized in the system tray without showing the main window."));
    parser.addOption(minimizedOption);
    parser.process(app);

    const bool startMinimized = parser.isSet(minimizedOption);

    if (gsr::DbusControlAdaptor::activateExistingInstance(!startMinimized)) {
        return 0;
    }

    gsr::MainWindow window(startMinimized);
    if (!startMinimized) {
        window.show();
    }

    return app.exec();
}
