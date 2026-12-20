#include "core/CommandBuilder.h"
#include "core/FormatUtils.h"
#include "core/GsrInfoParser.h"

#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

class TestCommandBuilder : public QObject {
    Q_OBJECT

private:
    static gsr::GsrCapabilities loadSampleCaps();

private slots:
    void normalRecordingDefaultAndDateFolders();
    void replayBufferWithFullAdvancedOptions();
    void softwareEncoderAndContainerMapping();
    void multiTrackAudioFormatting();
    void unloadedCapabilitiesPreservePipeWireAppAudio();
    void warningsForFlacYuv444AndPortalHdr();
    void validationRejectsInvalidInputs();
    void hardeningValidationForContainerPosixArgsAndZeroRegion();
    void formatUtilsShellQuotingAndDuration();
    void replayRamUsageEstimation();
};

gsr::GsrCapabilities TestCommandBuilder::loadSampleCaps() {
    QFile file(QStringLiteral(GSR_FIXTURE_INFO_FILE));
    if (file.open(QIODevice::ReadOnly)) {
        return gsr::GsrInfoParser::parseInfoOutput(QString::fromUtf8(file.readAll()));
    }
    gsr::GsrCapabilities caps;
    caps.supportsAppAudio = true;
    caps.supportsPortal = true;
    caps.supportsRegion = true;
    caps.yuv444Codecs = {QStringLiteral("h264"), QStringLiteral("hevc_hdr")};
    return caps;
}

void TestCommandBuilder::normalRecordingDefaultAndDateFolders() {
    const gsr::GsrCapabilities caps = loadSampleCaps();
    gsr::AppConfig cfg = gsr::AppConfig::createDefault();
    cfg.capture.target = QStringLiteral("HDMI-A-1");
    cfg.recording.outputDir = QStringLiteral("/tmp/videos/");
    cfg.recording.container = QStringLiteral("mkv");
    cfg.recording.dateFolders = false;

    gsr::BuildOptions opts;
    opts.mode = gsr::RecordingMode::Normal;
    opts.timestamp = QDateTime(QDate(2026, 12, 6), QTime(15, 4, 5));

    const gsr::BuildResult res1 = gsr::CommandBuilder::build(cfg, caps, opts);
    QVERIFY2(res1.ok, qPrintable(res1.error));
    QCOMPARE(res1.resolvedOutputPath, QStringLiteral("/tmp/videos/Video_2026-12-06_15-04-05.mkv"));
    QVERIFY(res1.arguments.contains(QStringLiteral("-c")));
    const qsizetype cIdx = res1.arguments.indexOf(QStringLiteral("-c"));
    QCOMPARE(res1.arguments.at(cIdx + 1), QStringLiteral("matroska"));
    const qsizetype oIdx = res1.arguments.indexOf(QStringLiteral("-o"));
    QCOMPARE(res1.arguments.at(oIdx + 1), QStringLiteral("/tmp/videos/Video_2026-12-06_15-04-05.mkv"));

    cfg.recording.dateFolders = true;
    const gsr::BuildResult res2 = gsr::CommandBuilder::build(cfg, caps, opts);
    QVERIFY(res2.ok);
    QCOMPARE(res2.resolvedOutputPath, QStringLiteral("/tmp/videos/2026-12-06/Video_15-04-05.mkv"));
}

void TestCommandBuilder::replayBufferWithFullAdvancedOptions() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString scriptPath = tempDir.filePath(QStringLiteral("notify.sh"));
    QFile scriptFile(scriptPath);
    QVERIFY(scriptFile.open(QIODevice::WriteOnly));
    scriptFile.write("#!/bin/sh\nexit 0\n");
    scriptFile.close();
    QVERIFY(scriptFile.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));

    const gsr::GsrCapabilities caps = loadSampleCaps();
    gsr::AppConfig cfg = gsr::AppConfig::createDefault();
    cfg.capture.target = QStringLiteral("region");
    cfg.capture.regionGeometry = QStringLiteral("1280x720+10+20");
    cfg.capture.scaleResolution = true;
    cfg.capture.scaleWidth = 1920;
    cfg.capture.scaleHeight = 1080;
    cfg.capture.recordCursor = false;

    cfg.replay.outputDir = QStringLiteral("/tmp/replays");
    cfg.replay.container = QStringLiteral("ts");
    cfg.replay.bufferSeconds = 90;
    cfg.replay.storage = QStringLiteral("disk");
    cfg.replay.restartOnSave = true;
    cfg.replay.dateFolders = true;
    cfg.replay.parallelRecordDir = QStringLiteral("/tmp/parallel_rec");

    cfg.advanced.videoCodec = QStringLiteral("hevc_hdr_vulkan");
    cfg.advanced.encoder = QStringLiteral("gpu");
    cfg.advanced.fallbackCpuEncoding = true;
    cfg.advanced.fps = 120;
    cfg.advanced.framerateMode = QStringLiteral("content");
    cfg.advanced.bitrateMode = QStringLiteral("cbr");
    cfg.advanced.cbrBitrateKbps = 25000;
    cfg.advanced.colorRange = QStringLiteral("full");
    cfg.advanced.pixelFormat = QStringLiteral("yuv444");
    cfg.advanced.tune = QStringLiteral("quality");
    cfg.advanced.keyintSeconds = 1.5;
    cfg.advanced.lowPower = true;
    cfg.advanced.excludeMetadata = true;
    cfg.advanced.writeFirstFrameTs = true;
    cfg.advanced.postRecordScript = scriptPath;
    cfg.advanced.plugins = {QStringLiteral("/tmp/p1.so"), QStringLiteral("/tmp/p2.so")};
    cfg.advanced.ffmpegOpts = QStringLiteral("movflags=+faststart");
    cfg.advanced.ffmpegVideoOpts = QStringLiteral("bf=2");
    cfg.advanced.ffmpegAudioOpts = QStringLiteral("vbr=on");
    cfg.advanced.extraCliArgs = QStringLiteral("-gl-debug yes");

    cfg.audio.bitrateKbps = 192;

    gsr::BuildOptions opts;
    opts.mode = gsr::RecordingMode::Replay;
    opts.ipcSocketPath = QStringLiteral("/tmp/gsr-qt-test.sock");

    const gsr::BuildResult res = gsr::CommandBuilder::build(cfg, caps, opts);
    QVERIFY2(res.ok, qPrintable(res.error));
    QCOMPARE(res.warnings, QStringList());

    auto expectFlag = [&](const QString &flag, const QString &expectedVal) {
        const qsizetype idx = res.arguments.indexOf(flag);
        QVERIFY2(idx >= 0 && idx + 1 < res.arguments.size(), qPrintable("Missing flag: " + flag));
        QCOMPARE(res.arguments.at(idx + 1), expectedVal);
    };

    expectFlag(QStringLiteral("-w"), QStringLiteral("region"));
    expectFlag(QStringLiteral("-region"), QStringLiteral("1280x720+10+20"));
    expectFlag(QStringLiteral("-s"), QStringLiteral("1920x1080"));
    expectFlag(QStringLiteral("-cursor"), QStringLiteral("no"));
    expectFlag(QStringLiteral("-c"), QStringLiteral("mpegts"));
    expectFlag(QStringLiteral("-r"), QStringLiteral("90"));
    expectFlag(QStringLiteral("-replay-storage"), QStringLiteral("disk"));
    expectFlag(QStringLiteral("-restart-replay-on-save"), QStringLiteral("yes"));
    expectFlag(QStringLiteral("-df"), QStringLiteral("yes"));
    expectFlag(QStringLiteral("-o"), QStringLiteral("/tmp/replays"));
    expectFlag(QStringLiteral("-ro"), QStringLiteral("/tmp/parallel_rec"));
    expectFlag(QStringLiteral("-k"), QStringLiteral("hevc_hdr_vulkan"));
    expectFlag(QStringLiteral("-encoder"), QStringLiteral("gpu"));
    expectFlag(QStringLiteral("-fallback-cpu-encoding"), QStringLiteral("yes"));
    expectFlag(QStringLiteral("-f"), QStringLiteral("120"));
    expectFlag(QStringLiteral("-fm"), QStringLiteral("content"));
    expectFlag(QStringLiteral("-bm"), QStringLiteral("cbr"));
    expectFlag(QStringLiteral("-q"), QStringLiteral("25000"));
    expectFlag(QStringLiteral("-cr"), QStringLiteral("full"));
    expectFlag(QStringLiteral("-pixfmt"), QStringLiteral("yuv444"));
    expectFlag(QStringLiteral("-tune"), QStringLiteral("quality"));
    expectFlag(QStringLiteral("-keyint"), QStringLiteral("1.5"));
    expectFlag(QStringLiteral("-ab"), QStringLiteral("192"));
    expectFlag(QStringLiteral("-low-power"), QStringLiteral("yes"));
    expectFlag(QStringLiteral("-exclude-metadata"), QStringLiteral("yes"));
    expectFlag(QStringLiteral("-write-first-frame-ts"), QStringLiteral("yes"));
    expectFlag(QStringLiteral("-sc"), scriptPath);
    expectFlag(QStringLiteral("-ffmpeg-opts"), QStringLiteral("movflags=+faststart"));
    expectFlag(QStringLiteral("-ffmpeg-video-opts"), QStringLiteral("bf=2"));
    expectFlag(QStringLiteral("-ffmpeg-audio-opts"), QStringLiteral("vbr=on"));
    expectFlag(QStringLiteral("-ipc"), QStringLiteral("/tmp/gsr-qt-test.sock"));
    expectFlag(QStringLiteral("-v"), QStringLiteral("no"));
    expectFlag(QStringLiteral("-gl-debug"), QStringLiteral("yes"));

    QCOMPARE(res.arguments.count(QStringLiteral("-p")), 2);
}

void TestCommandBuilder::softwareEncoderAndContainerMapping() {
    const gsr::GsrCapabilities caps = loadSampleCaps();
    gsr::AppConfig cfg = gsr::AppConfig::createDefault();
    cfg.capture.target = QStringLiteral("HDMI-A-1");
    cfg.recording.outputDir = QStringLiteral("/tmp/out");
    cfg.recording.container = QStringLiteral("mp4");
    cfg.advanced.videoCodec = QStringLiteral("h264_software");
    cfg.advanced.bitrateMode = QStringLiteral("qp");
    cfg.advanced.qualityPreset = QStringLiteral("ultra");

    const gsr::BuildResult res = gsr::CommandBuilder::build(cfg, caps);
    QVERIFY(res.ok);
    const qsizetype kIdx = res.arguments.indexOf(QStringLiteral("-k"));
    QCOMPARE(res.arguments.at(kIdx + 1), QStringLiteral("h264"));
    const qsizetype encIdx = res.arguments.indexOf(QStringLiteral("-encoder"));
    QCOMPARE(res.arguments.at(encIdx + 1), QStringLiteral("cpu"));
    const qsizetype qIdx = res.arguments.indexOf(QStringLiteral("-q"));
    QCOMPARE(res.arguments.at(qIdx + 1), QStringLiteral("ultra"));

    cfg.advanced.videoCodec = QStringLiteral("vp9");
    cfg.recording.container = QStringLiteral("mp4");
    const gsr::BuildResult vp9Res = gsr::CommandBuilder::build(cfg, caps);
    QVERIFY(vp9Res.ok);
    QVERIFY(!vp9Res.warnings.isEmpty());
    QVERIFY(vp9Res.resolvedOutputPath.endsWith(QStringLiteral(".webm")));
    const qsizetype cIdx = vp9Res.arguments.indexOf(QStringLiteral("-c"));
    QCOMPARE(vp9Res.arguments.at(cIdx + 1), QStringLiteral("webm"));
}

void TestCommandBuilder::multiTrackAudioFormatting() {
    const gsr::GsrCapabilities caps = loadSampleCaps();
    gsr::AppConfig cfg = gsr::AppConfig::createDefault();
    cfg.capture.target = QStringLiteral("HDMI-A-1");
    cfg.recording.outputDir = QStringLiteral("/tmp/out");
    cfg.audio.tracks.clear();

    gsr::AudioTrackConfig t1;
    t1.title = QStringLiteral("Game|Audio");
    t1.sources.append({gsr::AudioInputSource::Type::Device, QStringLiteral("default_output")});
    t1.sources.append({gsr::AudioInputSource::Type::Device, QStringLiteral("alsa|sink.0")});
    t1.sources.append({gsr::AudioInputSource::Type::Application, QStringLiteral("Firefox")});
    t1.sources.append({gsr::AudioInputSource::Type::CustomApplication, QStringLiteral("my|app")});

    gsr::AudioTrackConfig t2;
    t2.invertAppAudio = true;

    gsr::AudioTrackConfig t3;
    t3.title = QStringLiteral("Empty Title Only");

    cfg.audio.tracks << t1 << t2 << t3;

    const gsr::BuildResult res = gsr::CommandBuilder::build(cfg, caps);
    QVERIFY(res.ok);

    QStringList audioFlags;
    for (qsizetype i = 0; i + 1 < res.arguments.size(); ++i) {
        if (res.arguments.at(i) == QLatin1String("-a")) {
            audioFlags.append(res.arguments.at(i + 1));
        }
    }

    QCOMPARE(audioFlags.size(), 2);
    QCOMPARE(audioFlags[0], QStringLiteral("name:Game_Audio|default_output|device:alsa_sink.0|app:Firefox|app:my_app"));
    QCOMPARE(audioFlags[1], QStringLiteral("app-inverse:"));
}

void TestCommandBuilder::unloadedCapabilitiesPreservePipeWireAppAudio() {
    const gsr::GsrCapabilities unloadedCaps; // Before --info finishes
    gsr::AppConfig cfg = gsr::AppConfig::createDefault();
    cfg.capture.target = QStringLiteral("HDMI-A-1");
    cfg.recording.outputDir = QStringLiteral("/tmp/out");
    cfg.audio.tracks.clear();

    gsr::AudioTrackConfig appTrack;
    appTrack.sources.append({gsr::AudioInputSource::Type::Application, QStringLiteral("Firefox")});

    gsr::AudioTrackConfig invTrack;
    invTrack.invertAppAudio = true;

    cfg.audio.tracks << appTrack << invTrack;

    const gsr::BuildResult res = gsr::CommandBuilder::build(cfg, unloadedCaps);
    QVERIFY2(res.ok, qPrintable(res.error));

    QStringList audioFlags;
    for (qsizetype i = 0; i + 1 < res.arguments.size(); ++i) {
        if (res.arguments.at(i) == QLatin1String("-a")) {
            audioFlags.append(res.arguments.at(i + 1));
        }
    }
    QCOMPARE(audioFlags, (QStringList{QStringLiteral("app:Firefox"), QStringLiteral("app-inverse:")}));

    // When --info explicitly reports supportsAppAudio=false, app sources are excluded with a warning
    gsr::GsrCapabilities noAppCaps;
    noAppCaps.capabilitiesLoaded = true;
    noAppCaps.supportsAppAudio = false;
    const gsr::BuildResult resNoApp = gsr::CommandBuilder::build(cfg, noAppCaps);
    QVERIFY(resNoApp.ok);
    QVERIFY(!resNoApp.arguments.contains(QStringLiteral("-a")));
    QVERIFY(!resNoApp.warnings.isEmpty());
}

void TestCommandBuilder::warningsForFlacYuv444AndPortalHdr() {
    const gsr::GsrCapabilities caps = loadSampleCaps();
    gsr::AppConfig cfg = gsr::AppConfig::createDefault();
    cfg.capture.target = QStringLiteral("portal");
    cfg.capture.restorePortalSession = true;
    cfg.recording.outputDir = QStringLiteral("/tmp/out");
    cfg.advanced.videoCodec = QStringLiteral("av1_hdr");
    cfg.advanced.pixelFormat = QStringLiteral("yuv444");
    cfg.audio.codec = QStringLiteral("flac");

    const gsr::BuildResult res = gsr::CommandBuilder::build(cfg, caps);
    QVERIFY(res.ok);
    QCOMPARE(res.warnings.size(), 3);
    QVERIFY(res.arguments.contains(QStringLiteral("-restore-portal-session")));
}

void TestCommandBuilder::validationRejectsInvalidInputs() {
    const gsr::GsrCapabilities caps = loadSampleCaps();
    gsr::AppConfig cfg = gsr::AppConfig::createDefault();
    cfg.capture.target.clear();

    const gsr::BuildResult emptyTarget = gsr::CommandBuilder::build(cfg, caps);
    QCOMPARE(emptyTarget.ok, false);
    QVERIFY(!emptyTarget.error.isEmpty());

    cfg.capture.target = QStringLiteral("region");
    cfg.capture.regionGeometry = QStringLiteral("invalid");
    const gsr::BuildResult badRegion = gsr::CommandBuilder::build(cfg, caps);
    QCOMPARE(badRegion.ok, false);
    QVERIFY(!badRegion.error.isEmpty());

    gsr::BuildOptions badIpc;
    cfg.capture.target = QStringLiteral("HDMI-A-1");
    badIpc.ipcSocketPath = QString(120, QLatin1Char('x'));
    const gsr::BuildResult longIpc = gsr::CommandBuilder::build(cfg, caps, badIpc);
    QCOMPARE(longIpc.ok, false);
    QVERIFY(!longIpc.error.isEmpty());

    // Post-recording script missing
    cfg.advanced.postRecordScript = QStringLiteral("/nonexistent/path/post_hook.sh");
    const gsr::BuildResult missingScript = gsr::CommandBuilder::build(cfg, caps);
    QCOMPARE(missingScript.ok, false);
    QVERIFY(missingScript.error.contains(QStringLiteral("does not exist")));

    // Post-recording script not executable
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString nonExecPath = tempDir.filePath(QStringLiteral("noexec.sh"));
    QFile nonExecFile(nonExecPath);
    QVERIFY(nonExecFile.open(QIODevice::WriteOnly));
    nonExecFile.write("#!/bin/sh\n");
    nonExecFile.close();
    QVERIFY(nonExecFile.setPermissions(QFile::ReadOwner | QFile::WriteOwner));
    cfg.advanced.postRecordScript = nonExecPath;
    const gsr::BuildResult nonExecRes = gsr::CommandBuilder::build(cfg, caps);
    QCOMPARE(nonExecRes.ok, false);
    QVERIFY(nonExecRes.error.contains(QStringLiteral("executable")));
    cfg.advanced.postRecordScript.clear();

    // Extra CLI args: unclosed quote
    cfg.advanced.extraCliArgs = QStringLiteral("-gl-debug \"yes");
    const gsr::BuildResult unclosedQuote = gsr::CommandBuilder::build(cfg, caps);
    QCOMPARE(unclosedQuote.ok, false);
    QVERIFY(unclosedQuote.error.contains(QStringLiteral("quote")));

    // Extra CLI args: conflicting flags -ipc, -o, -w
    for (const QString &flag : {QStringLiteral("-ipc /tmp/x"), QStringLiteral("-o /tmp/a.mkv"), QStringLiteral("-w DP-1")}) {
        cfg.advanced.extraCliArgs = flag;
        const gsr::BuildResult conflictRes = gsr::CommandBuilder::build(cfg, caps);
        QCOMPARE(conflictRes.ok, false);
        QVERIFY(!conflictRes.error.isEmpty());
    }
}

void TestCommandBuilder::hardeningValidationForContainerPosixArgsAndZeroRegion() {
    const gsr::GsrCapabilities caps = loadSampleCaps();

    // Container path traversal must be rejected directly by CommandBuilder
    {
        gsr::AppConfig cfg = gsr::AppConfig::createDefault();
        cfg.capture.target = QStringLiteral("HDMI-A-1");
        cfg.recording.outputDir = QStringLiteral("/tmp/out");
        cfg.recording.container = QStringLiteral("mkv/../../../../tmp/evil");
        const gsr::BuildResult res = gsr::CommandBuilder::build(cfg, caps);
        QCOMPARE(res.ok, false);
        QVERIFY(!res.error.isEmpty());
    }

    // Zero region dimensions must be rejected
    QVERIFY(!gsr::CommandBuilder::isValidRegionGeometry(QStringLiteral("0x0+0+0")));
    QVERIFY(!gsr::CommandBuilder::isValidRegionGeometry(QStringLiteral("0x720+10+20")));
    QVERIFY(!gsr::CommandBuilder::isValidRegionGeometry(QStringLiteral("1280x0+10+20")));
    QVERIFY(gsr::CommandBuilder::isValidRegionGeometry(QStringLiteral("1280x720+-10+20")));

    // POSIX single-quoted extra CLI args must preserve content cleanly
    {
        QStringList parsed;
        QString err;
        QVERIFY2(gsr::CommandBuilder::validateExtraCliArgs(
                     QStringLiteral("-ffmpeg-opts 'preset=fast' -gl-debug 'yes'"), &parsed, &err),
                 qPrintable(err));
        QCOMPARE(parsed, (QStringList{
            QStringLiteral("-ffmpeg-opts"),
            QStringLiteral("preset=fast"),
            QStringLiteral("-gl-debug"),
            QStringLiteral("yes"),
        }));
    }

    // Unclosed single quote must be rejected
    {
        QString err;
        QCOMPARE(gsr::CommandBuilder::validateExtraCliArgs(QStringLiteral("-gl-debug 'yes"), nullptr, &err), false);
        QVERIFY(err.contains(QStringLiteral("quote")));
    }

    // Expanded managed/forbidden flags must all be rejected
    const QStringList forbidden = {
        QStringLiteral("-r 60"),
        QStringLiteral("-ro /tmp/parallel"),
        QStringLiteral("-region 100x100+0+0"),
        QStringLiteral("-portal-session-token-filepath /tmp/tok"),
        QStringLiteral("--info"),
        QStringLiteral("--list-monitors"),
        QStringLiteral("--help"),
        QStringLiteral("-h"),
        QStringLiteral("--version"),
        QStringLiteral("-sc /tmp/evil.sh"),
        QStringLiteral("-p /tmp/evil.so"),
    };
    for (const QString &extra : forbidden) {
        QString err;
        QCOMPARE(gsr::CommandBuilder::validateExtraCliArgs(extra, nullptr, &err), false);
        QVERIFY2(!err.isEmpty(), qPrintable("Expected error for: " + extra));
    }
}

void TestCommandBuilder::formatUtilsShellQuotingAndDuration() {
    QCOMPARE(gsr::formatDuration(-5), QStringLiteral("00:00:00"));
    QCOMPARE(gsr::formatDuration(3661), QStringLiteral("01:01:01"));

    QCOMPARE(gsr::shellQuoteArg(QStringLiteral("-w")), QStringLiteral("-w"));
    QCOMPARE(gsr::shellQuoteArg(QStringLiteral("HDMI-A-1")), QStringLiteral("HDMI-A-1"));
    QCOMPARE(gsr::shellQuoteArg(QStringLiteral("/home/user/My Videos/clip.mkv")),
             QStringLiteral("'/home/user/My Videos/clip.mkv'"));
    QCOMPARE(gsr::shellQuoteArg(QStringLiteral("name:Game + Mic|default_output")),
             QStringLiteral("'name:Game + Mic|default_output'"));
    QCOMPARE(gsr::shellQuoteArg(QStringLiteral("it's")), QStringLiteral("'it'\\''s'"));

    QCOMPARE(
        gsr::formatShellCommand(QStringLiteral("gpu-screen-recorder"),
                                {QStringLiteral("-o"), QStringLiteral("/tmp/My Videos/a.mkv")}),
        QStringLiteral("gpu-screen-recorder -o '/tmp/My Videos/a.mkv'"));

    QCOMPARE(
        gsr::formatRedactedShellCommand(
            QStringLiteral("gpu-screen-recorder"),
            {QStringLiteral("-auth"), QStringLiteral("super-secret-token"), QStringLiteral("-v"), QStringLiteral("no")}),
        QStringLiteral("gpu-screen-recorder -auth '***' -v no"));
    QCOMPARE(
        gsr::formatRedactedShellCommand(
            QStringLiteral("gpu-screen-recorder"),
            {QStringLiteral("-auth=secret123"), QStringLiteral("-v"), QStringLiteral("no")}),
        QStringLiteral("gpu-screen-recorder '-auth=***' -v no"));
}

void TestCommandBuilder::replayRamUsageEstimation() {
    const gsr::ReplayRamEstimate diskEst = gsr::estimateReplayRamUsage(
        QStringLiteral("disk"), 60, QStringLiteral("cbr"), 15000,
        QStringLiteral("very_high"), 1920, 1080, 60, 1, 128);
    QCOMPARE(diskEst.usesDisk, true);
    QCOMPARE(diskEst.exact, false);
    QCOMPARE(diskEst.megabytes, 0.0);

    const gsr::ReplayRamEstimate cbrEst = gsr::estimateReplayRamUsage(
        QStringLiteral("ram"), 60, QStringLiteral("cbr"), 15000,
        QStringLiteral("very_high"), 1920, 1080, 60, 1, 128);
    QCOMPARE(cbrEst.usesDisk, false);
    QCOMPARE(cbrEst.exact, true);
    QVERIFY(qAbs(cbrEst.megabytes - (15000.0 * 60.0 / 8.0 / 1024.0)) < 0.01);

    const gsr::ReplayRamEstimate qp1080 = gsr::estimateReplayRamUsage(
        QStringLiteral("ram"), 60, QStringLiteral("qp"), 15000,
        QStringLiteral("very_high"), 1920, 1080, 60, 1, 128);
    const gsr::ReplayRamEstimate qp4k = gsr::estimateReplayRamUsage(
        QStringLiteral("ram"), 60, QStringLiteral("qp"), 15000,
        QStringLiteral("very_high"), 3840, 2160, 60, 1, 128);
    QCOMPARE(qp1080.usesDisk, false);
    QCOMPARE(qp1080.exact, false);
    QVERIFY(qp1080.megabytes > 50.0);
    QVERIFY(qp4k.megabytes > qp1080.megabytes * 3.5);

    QCOMPARE(gsr::formatMegabytes(42.34), QStringLiteral("42.3 MB"));
    QCOMPARE(gsr::formatMegabytes(256.4), QStringLiteral("256 MB"));
    QCOMPARE(gsr::formatMegabytes(1536.0), QStringLiteral("1.50 GB"));
}

QTEST_MAIN(TestCommandBuilder)
#include "tst_command_builder.moc"
