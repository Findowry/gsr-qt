#include "core/AppConfig.h"
#include "desktop/DbusControlAdaptor.h"
#include "ui/MainWindow.h"

#include <QApplication>
#include <QIcon>
#include <QLibraryInfo>
#include <QLocale>
#include <QTranslator>

#ifndef GSR_QT_VERSION
#define GSR_QT_VERSION "1.0.0"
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

    if (gsr::DbusControlAdaptor::activateExistingInstance()) {
        return 0;
    }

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

    gsr::MainWindow window;
    window.show();

    return app.exec();
}
