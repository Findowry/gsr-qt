#include "core/AppConfig.h"
#include "ui/MainWindow.h"
#include "ui/TrayController.h"

#include <QApplication>
#include <QMetaObject>
#include <QTemporaryDir>
#include <QTimer>
#include <QtTest>

class TestUiWidgets : public QObject {
    Q_OBJECT

private slots:
    void closeEventQuitsAppWhenHideToTrayDisabled();
    void trayUnavailableSignalRestoresMinimizedWindow();
};

void TestUiWidgets::closeEventQuitsAppWhenHideToTrayDisabled() {
    QTemporaryDir configHome;
    QVERIFY(configHome.isValid());
    const QByteArray prevXdg = qgetenv("XDG_CONFIG_HOME");
    qputenv("XDG_CONFIG_HOME", configHome.path().toUtf8());

    auto restoreEnv = qScopeGuard([&]() {
        if (prevXdg.isEmpty()) {
            qunsetenv("XDG_CONFIG_HOME");
        } else {
            qputenv("XDG_CONFIG_HOME", prevXdg);
        }
    });

    gsr::AppConfig cfg = gsr::AppConfig::createDefault();
    cfg.ui.hideToTrayOnClose = false;
    QString err;
    QVERIFY2(cfg.save(gsr::AppConfig::defaultConfigFilePath(), &err), qPrintable(err));

    qApp->setQuitOnLastWindowClosed(false);

    gsr::MainWindow window(false);
    window.show();
    QCoreApplication::processEvents();

    bool timedOut = false;
    QTimer::singleShot(0, &window, &QWidget::close);
    QTimer::singleShot(400, qApp, [&]() {
        timedOut = true;
        QCoreApplication::exit(1);
    });
    const int exitCode = QCoreApplication::exec();

    QVERIFY2(!timedOut, "Closing MainWindow with hideToTrayOnClose=false must quit the application");
    QCOMPARE(exitCode, 0);
}

void TestUiWidgets::trayUnavailableSignalRestoresMinimizedWindow() {
    const int sigIdx = gsr::TrayController::staticMetaObject.indexOfSignal("trayUnavailable()");
    QVERIFY2(sigIdx >= 0, "TrayController must expose trayUnavailable() signal for --minimized fallback");

    QTemporaryDir configHome;
    QVERIFY(configHome.isValid());
    const QByteArray prevXdg = qgetenv("XDG_CONFIG_HOME");
    qputenv("XDG_CONFIG_HOME", configHome.path().toUtf8());

    auto restoreEnv = qScopeGuard([&]() {
        if (prevXdg.isEmpty()) {
            qunsetenv("XDG_CONFIG_HOME");
        } else {
            qputenv("XDG_CONFIG_HOME", prevXdg);
        }
    });

    gsr::MainWindow window(true);
    QVERIFY(!window.isVisible());

    auto *tray = window.findChild<gsr::TrayController *>();
    QVERIFY(tray != nullptr);
    QVERIFY(QMetaObject::invokeMethod(tray, "trayUnavailable", Qt::DirectConnection));
    QCoreApplication::processEvents();

    QVERIFY2(window.isVisible(), "MainWindow started with --minimized must become visible when tray is unavailable");
}

QTEST_MAIN(TestUiWidgets)
#include "tst_ui_widgets.moc"
