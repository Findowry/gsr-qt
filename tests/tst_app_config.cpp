#include "core/AppConfig.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

class TestAppConfig : public QObject {
    Q_OBJECT

private slots:
    void defaultsAreSensible();
    void jsonRoundTripSaveAndLoad();
    void corruptJsonFallsBackToDefaults();
    void outOfRangeValuesAreClamped();
    void containerPathTraversalFallsBackToSafeDefault();
    void languageResolutionHandlesSystemAndManualChoices();
};

void TestAppConfig::defaultsAreSensible() {
    const gsr::AppConfig cfg = gsr::AppConfig::createDefault();
    QCOMPARE(cfg.schemaVersion, gsr::AppConfig::kCurrentSchemaVersion);
    QVERIFY(!cfg.recording.outputDir.isEmpty());
    QVERIFY(!cfg.replay.outputDir.isEmpty());
    QCOMPARE(cfg.recording.container, QStringLiteral("mkv"));
    QCOMPARE(cfg.replay.bufferSeconds, 60);
    QCOMPARE(cfg.replay.storage, QStringLiteral("ram"));
    QCOMPARE(cfg.audio.codec, QStringLiteral("opus"));
    QCOMPARE(cfg.audio.tracks.size(), 1);
    QCOMPARE(cfg.audio.tracks.first().sources.size(), 1);
    QCOMPARE(cfg.audio.tracks.first().sources.first().value, QStringLiteral("default_output"));
    QCOMPARE(cfg.advanced.fps, 60);
    QCOMPARE(cfg.advanced.pixelFormat, QStringLiteral("yuv420"));
    QCOMPARE(cfg.ui.hideToTrayOnClose, true);
    QCOMPARE(cfg.ui.notifyOnSaved, true);
    QCOMPARE(cfg.ui.showLogPanel, true);
    QCOMPARE(cfg.ui.logSplitterRatio, 0.78);
    QCOMPARE(cfg.ui.cliLogSplitterRatio, 0.28);
    QCOMPARE(cfg.ui.windowWidth, 800);
    QCOMPARE(cfg.ui.windowHeight, 760);
    QCOMPARE(cfg.ui.language, QStringLiteral("system"));
}

void TestAppConfig::jsonRoundTripSaveAndLoad() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString path = tempDir.filePath(QStringLiteral("nested/gsr-qt/config.json"));

    gsr::AppConfig cfg = gsr::AppConfig::createDefault();
    cfg.capture.target = QStringLiteral("HDMI-A-1");
    cfg.capture.regionGeometry = QStringLiteral("1280x720+100+50");
    cfg.capture.scaleResolution = true;
    cfg.capture.scaleWidth = 2560;
    cfg.capture.scaleHeight = 1440;
    cfg.capture.recordCursor = false;
    cfg.capture.restorePortalSession = false;
    cfg.capture.portalSessionTokenPath = QStringLiteral("/tmp/portal.token");

    cfg.recording.outputDir = tempDir.filePath(QStringLiteral("rec"));
    cfg.recording.container = QStringLiteral("mp4");
    cfg.recording.dateFolders = true;

    cfg.replay.outputDir = tempDir.filePath(QStringLiteral("rep"));
    cfg.replay.container = QStringLiteral("ts");
    cfg.replay.bufferSeconds = 120;
    cfg.replay.storage = QStringLiteral("disk");
    cfg.replay.restartOnSave = true;
    cfg.replay.dateFolders = true;
    cfg.replay.parallelRecordDir = tempDir.filePath(QStringLiteral("parallel"));

    cfg.audio.codec = QStringLiteral("aac");
    cfg.audio.bitrateKbps = 256;
    cfg.audio.tracks.clear();

    gsr::AudioTrackConfig track1;
    track1.title = QStringLiteral("Game + Mic");
    track1.invertAppAudio = false;
    track1.sources.append({gsr::AudioInputSource::Type::Device, QStringLiteral("default_output")});
    track1.sources.append({gsr::AudioInputSource::Type::Application, QStringLiteral("Firefox")});

    gsr::AudioTrackConfig track2;
    track2.title = QStringLiteral("No Discord");
    track2.invertAppAudio = true;
    track2.sources.append({gsr::AudioInputSource::Type::CustomApplication, QStringLiteral("Discord")});

    cfg.audio.tracks.append(track1);
    cfg.audio.tracks.append(track2);

    cfg.advanced.videoCodec = QStringLiteral("hevc_hdr_vulkan");
    cfg.advanced.encoder = QStringLiteral("gpu");
    cfg.advanced.fallbackCpuEncoding = true;
    cfg.advanced.fps = 144;
    cfg.advanced.framerateMode = QStringLiteral("content");
    cfg.advanced.bitrateMode = QStringLiteral("cbr");
    cfg.advanced.qualityPreset = QStringLiteral("ultra");
    cfg.advanced.cbrBitrateKbps = 45000;
    cfg.advanced.colorRange = QStringLiteral("full");
    cfg.advanced.pixelFormat = QStringLiteral("yuv444");
    cfg.advanced.tune = QStringLiteral("quality");
    cfg.advanced.keyintSeconds = 1.5;
    cfg.advanced.lowPower = true;
    cfg.advanced.excludeMetadata = true;
    cfg.advanced.writeFirstFrameTs = true;
    cfg.advanced.postRecordScript = QStringLiteral("/usr/local/bin/post.sh");
    cfg.advanced.plugins = {QStringLiteral("/tmp/a.so"), QStringLiteral("/tmp/b.so")};
    cfg.advanced.ffmpegOpts = QStringLiteral("movflags=+faststart");
    cfg.advanced.ffmpegVideoOpts = QStringLiteral("rc-lookahead=10");
    cfg.advanced.ffmpegAudioOpts = QStringLiteral("compression_level=10");
    cfg.advanced.extraCliArgs = QStringLiteral("-gl-debug yes");

    cfg.ui.hideToTrayOnClose = false;
    cfg.ui.hideWhenRecordingStarts = true;
    cfg.ui.notifyOnStart = true;
    cfg.ui.notifyOnStop = true;
    cfg.ui.notifyOnSaved = false;
    cfg.ui.showLogPanel = false;
    cfg.ui.logSplitterRatio = 0.62;
    cfg.ui.cliLogSplitterRatio = 0.42;
    cfg.ui.windowWidth = 1280;
    cfg.ui.windowHeight = 900;
    cfg.ui.language = QStringLiteral("tr");

    QString saveErr;
    QVERIFY2(cfg.save(path, &saveErr), qPrintable(saveErr));

    bool loadedFromDisk = false;
    const gsr::AppConfig loaded = gsr::AppConfig::load(path, &loadedFromDisk);
    QVERIFY(loadedFromDisk);
    QCOMPARE(loaded, cfg);
}

void TestAppConfig::corruptJsonFallsBackToDefaults() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString path = tempDir.filePath(QStringLiteral("bad.json"));

    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("{ this is not valid json");
    file.close();

    bool loadedFromDisk = true;
    const gsr::AppConfig loaded = gsr::AppConfig::load(path, &loadedFromDisk);
    QCOMPARE(loadedFromDisk, false);
    QCOMPARE(loaded, gsr::AppConfig::createDefault());
}

void TestAppConfig::outOfRangeValuesAreClamped() {
    QJsonObject replayObj;
    replayObj.insert(QStringLiteral("bufferSeconds"), 999999);
    replayObj.insert(QStringLiteral("storage"), QStringLiteral("invalid_storage"));

    QJsonObject advObj;
    advObj.insert(QStringLiteral("fps"), -10);
    advObj.insert(QStringLiteral("framerateMode"), QStringLiteral("bogus"));
    advObj.insert(QStringLiteral("pixelFormat"), QStringLiteral("rgb"));
    advObj.insert(QStringLiteral("keyintSeconds"), 9999.0);

    QJsonObject uiObj;
    uiObj.insert(QStringLiteral("logSplitterRatio"), 1.5);
    uiObj.insert(QStringLiteral("cliLogSplitterRatio"), 1.5);
    uiObj.insert(QStringLiteral("windowWidth"), 99999);
    uiObj.insert(QStringLiteral("windowHeight"), 99999);

    QJsonObject root;
    root.insert(QStringLiteral("replay"), replayObj);
    root.insert(QStringLiteral("advanced"), advObj);
    root.insert(QStringLiteral("ui"), uiObj);

    const gsr::AppConfig cfg = gsr::AppConfig::fromJson(root);
    QCOMPARE(cfg.replay.bufferSeconds, 86400);
    QCOMPARE(cfg.replay.storage, QStringLiteral("ram"));
    QCOMPARE(cfg.advanced.fps, 1);
    QCOMPARE(cfg.advanced.framerateMode, QStringLiteral("vfr"));
    QCOMPARE(cfg.advanced.pixelFormat, QStringLiteral("yuv420"));
    QCOMPARE(cfg.advanced.keyintSeconds, 500.0);
    QCOMPARE(cfg.ui.logSplitterRatio, 0.95);
    QCOMPARE(cfg.ui.cliLogSplitterRatio, 0.90);
    QCOMPARE(cfg.ui.windowWidth, 7680);
    QCOMPARE(cfg.ui.windowHeight, 4320);

    uiObj.insert(QStringLiteral("logSplitterRatio"), 0.05);
    uiObj.insert(QStringLiteral("cliLogSplitterRatio"), 0.02);
    uiObj.insert(QStringLiteral("windowWidth"), 100);
    uiObj.insert(QStringLiteral("windowHeight"), 100);
    uiObj.insert(QStringLiteral("language"), QStringLiteral("fr"));
    root.insert(QStringLiteral("ui"), uiObj);
    const gsr::AppConfig clampedLow = gsr::AppConfig::fromJson(root);
    QCOMPARE(clampedLow.ui.logSplitterRatio, 0.10);
    QCOMPARE(clampedLow.ui.cliLogSplitterRatio, 0.10);
    QCOMPARE(clampedLow.ui.windowWidth, 480);
    QCOMPARE(clampedLow.ui.windowHeight, 400);
    QCOMPARE(clampedLow.ui.language, QStringLiteral("system"));
}

void TestAppConfig::containerPathTraversalFallsBackToSafeDefault() {
    QJsonObject recObj;
    recObj.insert(QStringLiteral("container"), QStringLiteral("mkv/../../../../tmp/evil"));

    QJsonObject repObj;
    repObj.insert(QStringLiteral("container"), QStringLiteral("../mp4"));

    QJsonObject root;
    root.insert(QStringLiteral("recording"), recObj);
    root.insert(QStringLiteral("replay"), repObj);

    const gsr::AppConfig cfg = gsr::AppConfig::fromJson(root);
    QCOMPARE(cfg.recording.container, QStringLiteral("mkv"));
    QCOMPARE(cfg.replay.container, QStringLiteral("mkv"));

    QVERIFY(!gsr::AppConfig::isAllowedContainer(QStringLiteral("mkv/../../../../tmp/evil")));
    QVERIFY(!gsr::AppConfig::isAllowedContainer(QStringLiteral("whip")));
    QVERIFY(gsr::AppConfig::isAllowedContainer(QStringLiteral("MP4")));
    QCOMPARE(gsr::AppConfig::sanitizeContainer(QStringLiteral("MP4")), QStringLiteral("mp4"));
}

void TestAppConfig::languageResolutionHandlesSystemAndManualChoices() {
    QCOMPARE(gsr::AppConfig::resolveLanguageCode(QStringLiteral("tr"), QLocale::English), QStringLiteral("tr"));
    QCOMPARE(gsr::AppConfig::resolveLanguageCode(QStringLiteral("en"), QLocale::Turkish), QStringLiteral("en"));
    QCOMPARE(gsr::AppConfig::resolveLanguageCode(QStringLiteral("system"), QLocale::Turkish), QStringLiteral("tr"));
    QCOMPARE(gsr::AppConfig::resolveLanguageCode(QStringLiteral("system"), QLocale::German), QStringLiteral("en"));
    QCOMPARE(gsr::AppConfig::resolveLanguageCode(QStringLiteral("system"), QLocale::English), QStringLiteral("en"));
}

QTEST_MAIN(TestAppConfig)
#include "tst_app_config.moc"
