#include "desktop/AutostartManager.h"
#include "desktop/DbusControlAdaptor.h"
#include "desktop/PortalShortcuts.h"

#include <QDBusMetaType>
#include <QFile>
#include <QMetaClassInfo>
#include <QMetaMethod>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

class TestPortalShortcuts : public QObject {
    Q_OBJECT

private slots:
    void dbusSignaturesMatchPortalSpec();
    void requestPathPredictionSanitizesSender();
    void bindEntriesAndExtractionRoundTrip();
    void configureShortcutsEmitsFallbackWhenInactive();
    void initTimeoutRecoversAndDeinitRotatesSessionToken();
    void dbusControlAdaptorExportsAndSignals();
    void autostartDesktopFileRoundTrip();
};

void TestPortalShortcuts::dbusSignaturesMatchPortalSpec() {
    gsr::PortalShortcuts::registerMetaTypes();

    QCOMPARE(
        QByteArray(QDBusMetaType::typeToSignature(QMetaType::fromType<gsr::PortalShortcutEntry>())),
        QByteArray("(sa{sv})"));
    QCOMPARE(
        QByteArray(QDBusMetaType::typeToSignature(QMetaType::fromType<gsr::PortalShortcutList>())),
        QByteArray("a(sa{sv})"));
    QCOMPARE(
        QByteArray(QDBusMetaType::typeToSignature(QMetaType::fromType<qulonglong>())),
        QByteArray("t"));
}

void TestPortalShortcuts::requestPathPredictionSanitizesSender() {
    QCOMPARE(
        gsr::PortalShortcuts::predictRequestObjectPath(
            QStringLiteral(":1.42"),
            QStringLiteral("org_findowry_gsrqt_tok_1")),
        QStringLiteral("/org/freedesktop/portal/desktop/request/1_42/org_findowry_gsrqt_tok_1"));
}

void TestPortalShortcuts::bindEntriesAndExtractionRoundTrip() {
    const QVector<gsr::PortalBindSpec> defaults = gsr::PortalShortcuts::defaultShortcuts();
    QVERIFY(defaults.size() >= 4);

    gsr::PortalShortcutList entries = gsr::PortalShortcuts::buildBindEntries(defaults);
    QCOMPARE(entries.size(), defaults.size());
    QCOMPARE(entries.first().id, QStringLiteral("toggle_recording"));
    QCOMPARE(entries.first().properties.value(QStringLiteral("preferred_trigger")).toString(),
             QStringLiteral("ALT+1"));

    entries[0].properties.insert(QStringLiteral("trigger_description"), QStringLiteral("Alt+1"));

    QVariantMap results;
    results.insert(QStringLiteral("shortcuts"), QVariant::fromValue(entries));

    const QVector<gsr::PortalShortcutInfo> infos =
        gsr::PortalShortcuts::extractShortcutsFromResults(results);
    QCOMPARE(infos.size(), defaults.size());
    QCOMPARE(infos[0].id, QStringLiteral("toggle_recording"));
    QCOMPARE(infos[0].triggerDescription, QStringLiteral("Alt+1"));
}

void TestPortalShortcuts::configureShortcutsEmitsFallbackWhenInactive() {
    gsr::PortalShortcuts portal;
    QSignalSpy fallbackSpy(&portal, &gsr::PortalShortcuts::configureFallbackRequested);
    portal.configureShortcuts();
    QCOMPARE(fallbackSpy.count(), 1);
    QVERIFY(!fallbackSpy.takeFirst().at(0).toString().isEmpty());
}

void TestPortalShortcuts::initTimeoutRecoversAndDeinitRotatesSessionToken() {
    gsr::PortalShortcuts portal;
    const QString initialToken = portal.sessionTokenForTesting();
    QVERIFY(!initialToken.isEmpty());

    portal.setInitTimeoutMsForTesting(60);
    QSignalSpy sessionSpy(&portal, &gsr::PortalShortcuts::sessionReady);
    QSignalSpy errorSpy(&portal, &gsr::PortalShortcuts::portalError);
    QSignalSpy fallbackSpy(&portal, &gsr::PortalShortcuts::configureFallbackRequested);

    portal.simulatePendingInitForTesting(true);
    QTRY_COMPARE_WITH_TIMEOUT(sessionSpy.count(), 1, 1000);
    QCOMPARE(sessionSpy.first().at(0).toBool(), false);
    QVERIFY(sessionSpy.first().at(1).toString().contains(QStringLiteral("timed out")));
    QCOMPARE(errorSpy.count(), 1);
    QCOMPARE(fallbackSpy.count(), 1);

    portal.deinit();
    const QString rotatedToken = portal.sessionTokenForTesting();
    QVERIFY(!rotatedToken.isEmpty());
    QVERIFY(rotatedToken != initialToken);
}

void TestPortalShortcuts::dbusControlAdaptorExportsAndSignals() {
    QCOMPARE(QByteArray(gsr::DbusControlAdaptor::kServiceName), QByteArray("org.findowry.gsrqt"));
    QCOMPARE(QByteArray(gsr::DbusControlAdaptor::kObjectPath), QByteArray("/org/findowry/gsrqt"));
    QCOMPARE(QByteArray(gsr::DbusControlAdaptor::kInterfaceName), QByteArray("org.findowry.gsrqt"));

    QObject owner;
    auto *adaptor = new gsr::DbusControlAdaptor(&owner);

    const QMetaObject *mo = adaptor->metaObject();
    const int classInfoIdx = mo->indexOfClassInfo("D-Bus Interface");
    QVERIFY(classInfoIdx >= 0);
    QCOMPARE(QByteArray(mo->classInfo(classInfoIdx).value()), QByteArray("org.findowry.gsrqt"));

    QVERIFY(mo->indexOfMethod("ShowWindow()") >= 0);
    QVERIFY(mo->indexOfMethod("ToggleRecording()") >= 0);
    QVERIFY(mo->indexOfMethod("SaveReplay()") >= 0);
    QVERIFY(mo->indexOfMethod("SavePartialReplay(int)") >= 0);
    QVERIFY(mo->indexOfMethod("TogglePause()") >= 0);
    QVERIFY(mo->indexOfMethod("ToggleParallelRecording()") >= 0);

    QSignalSpy showWinSpy(adaptor, &gsr::DbusControlAdaptor::showWindowRequested);
    QSignalSpy toggleRecSpy(adaptor, &gsr::DbusControlAdaptor::toggleRecordingRequested);
    QSignalSpy saveReplaySpy(adaptor, &gsr::DbusControlAdaptor::saveReplayRequested);
    QSignalSpy savePartialSpy(adaptor, &gsr::DbusControlAdaptor::savePartialReplayRequested);
    QSignalSpy togglePauseSpy(adaptor, &gsr::DbusControlAdaptor::togglePauseRequested);
    QSignalSpy toggleParallelSpy(adaptor, &gsr::DbusControlAdaptor::toggleParallelRecordingRequested);

    QVERIFY(QMetaObject::invokeMethod(adaptor, "ShowWindow", Qt::DirectConnection));
    QVERIFY(QMetaObject::invokeMethod(adaptor, "ToggleRecording", Qt::DirectConnection));
    QVERIFY(QMetaObject::invokeMethod(adaptor, "SaveReplay", Qt::DirectConnection));
    QVERIFY(QMetaObject::invokeMethod(adaptor, "SavePartialReplay", Qt::DirectConnection, Q_ARG(int, 30)));
    QVERIFY(QMetaObject::invokeMethod(adaptor, "TogglePause", Qt::DirectConnection));
    QVERIFY(QMetaObject::invokeMethod(adaptor, "ToggleParallelRecording", Qt::DirectConnection));

    QCOMPARE(showWinSpy.count(), 1);
    QCOMPARE(toggleRecSpy.count(), 1);
    QCOMPARE(saveReplaySpy.count(), 1);
    QCOMPARE(savePartialSpy.count(), 1);
    QCOMPARE(savePartialSpy.takeFirst().at(0).toInt(), 30);
    QCOMPARE(togglePauseSpy.count(), 1);
    QCOMPARE(toggleParallelSpy.count(), 1);
}

void TestPortalShortcuts::autostartDesktopFileRoundTrip() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    const QString cfgDir = tempDir.path();
    QCOMPARE(gsr::AutostartManager::isEnabled(cfgDir), false);

    QString err;
    QVERIFY2(gsr::AutostartManager::setEnabled(true, &err, cfgDir), qPrintable(err));
    QCOMPARE(gsr::AutostartManager::isEnabled(cfgDir), true);

    const QString filePath = gsr::AutostartManager::autostartFilePath(cfgDir);
    QVERIFY(filePath.endsWith(QStringLiteral("/autostart/org.findowry.gsrqt.desktop")));

    QFile file(filePath);
    QVERIFY(file.open(QIODevice::ReadOnly | QIODevice::Text));
    const QString content = QString::fromUtf8(file.readAll());
    QVERIFY(content.contains(QStringLiteral("Exec=gsr-qt --minimized")));
    QVERIFY(content.contains(QStringLiteral("Icon=gsr-qt")));
    QVERIFY(content.contains(QStringLiteral("X-GNOME-Autostart-enabled=true")));
    file.close();

    QVERIFY2(gsr::AutostartManager::setEnabled(false, &err, cfgDir), qPrintable(err));
    QCOMPARE(gsr::AutostartManager::isEnabled(cfgDir), false);
    QVERIFY(!QFile::exists(filePath));
}

QTEST_MAIN(TestPortalShortcuts)
#include "tst_portal_shortcuts.moc"
