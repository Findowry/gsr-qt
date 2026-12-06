#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLatin1StringView>
#include <QSvgRenderer>
#include <QTranslator>
#include <QtTest>

class TestAssetsI18n : public QObject {
    Q_OBJECT

private slots:
    void appIconSvgHasNoClipPathAndRenders();
    void traySvgIconsAreValid();
    void desktopEntryMatchesUnifiedIdentity();
    void turkishTranslatorCoversAllContexts();
};

void TestAssetsI18n::appIconSvgHasNoClipPathAndRenders() {
    QFile svgFile(QStringLiteral(GSR_APP_SVG_FILE));
    QVERIFY2(svgFile.open(QIODevice::ReadOnly | QIODevice::Text),
             "Failed to open application SVG file");
    const QString content = QString::fromUtf8(svgFile.readAll());
    QVERIFY(!content.isEmpty());
    QVERIFY2(!content.contains(QStringLiteral("<clipPath")),
             "Application SVG must not contain <clipPath elements for QtSvg compatibility");

    QSvgRenderer renderer(QStringLiteral(":/icons/gsr-qt.svg"));
    QVERIFY(renderer.isValid());
    QVERIFY(!renderer.defaultSize().isEmpty());
}

void TestAssetsI18n::traySvgIconsAreValid() {
    const QStringList paths = {
        QStringLiteral(":/icons/tray-idle.svg"),
        QStringLiteral(":/icons/tray-recording.svg"),
        QStringLiteral(":/icons/tray-paused.svg"),
    };

    for (const QString& path : paths) {
        QSvgRenderer renderer(path);
        QVERIFY2(renderer.isValid(), qPrintable(QStringLiteral("Invalid tray SVG: ") + path));
        QVERIFY(!renderer.defaultSize().isEmpty());
    }
}

void TestAssetsI18n::desktopEntryMatchesUnifiedIdentity() {
    const QString desktopPath = QStringLiteral(GSR_DESKTOP_FILE);
    QVERIFY(desktopPath.endsWith(QStringLiteral("/org.findowry.gsrqt.desktop")));

    const QFileInfo desktopInfo(desktopPath);
    QVERIFY(!QFile::exists(desktopInfo.dir().filePath(QStringLiteral("com.github.findowry.gsr_qt.desktop"))));

    QFile desktopFile(desktopPath);
    QVERIFY2(desktopFile.open(QIODevice::ReadOnly | QIODevice::Text),
             "Failed to open desktop entry file");
    const QString content = QString::fromUtf8(desktopFile.readAll());
    QVERIFY(content.contains(QStringLiteral("[Desktop Entry]")));
    QVERIFY(content.contains(QStringLiteral("Exec=gsr-qt")));
    QVERIFY(content.contains(QStringLiteral("Icon=gsr-qt")));
    QVERIFY(content.contains(QStringLiteral("StartupWMClass=gsr-qt")));
    QVERIFY(!content.contains(QStringLiteral("com.github.findowry.gsr_qt")));
}

void TestAssetsI18n::turkishTranslatorCoversAllContexts() {
    QTranslator translator;
    QVERIFY2(translator.load(QStringLiteral(GSR_TR_QM_FILE)),
             "Failed to load compiled Turkish .qm file");

    QCOMPARE(translator.translate("gsr::MainWindow", "&File"),
             QStringLiteral("&Dosya"));
    QCOMPARE(translator.translate("gsr::MainWindow", "&Edit"),
             QStringLiteral("Dü&zenle"));
    QCOMPARE(translator.translate("gsr::MainWindow", "&View"),
             QStringLiteral("&Görünüm"));
    QCOMPARE(translator.translate("gsr::MainWindow", "&Help"),
             QStringLiteral("&Yardım"));
    QCOMPARE(translator.translate("gsr::MainWindow", "1. Normal Recording"),
             QStringLiteral("1. Normal Kayıt"));

    QCOMPARE(translator.translate("gsr::AudioTracksTab", "General Audio Settings"),
             QStringLiteral("Genel Ses Ayarları"));
    QCOMPARE(translator.translate("gsr::TrayController", "Hide Window"),
             QStringLiteral("Pencereyi Gizle"));
    QCOMPARE(translator.translate("gsr::RecorderController", "Success"),
             QStringLiteral("Başarılı"));
    QCOMPARE(translator.translate("gsr::PortalShortcuts", "Save full replay buffer"),
             QStringLiteral("Tam replay arabelleğini kaydet"));
}

QTEST_MAIN(TestAssetsI18n)
#include "tst_assets_i18n.moc"
