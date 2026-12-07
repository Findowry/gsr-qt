#include "core/GsrInfoParser.h"

#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

class TestGsrInfoParser : public QObject {
    Q_OBJECT

private slots:
    void parseSystemSnapshot();
    void parseX11AndUnknownSections();
    void parseAudioDevices();
    void parseApplicationAudioDeduplicatesCaseInsensitively();
    void asyncQueryInfoReportsRealExitCodeAndStderr();
};

void TestGsrInfoParser::parseSystemSnapshot() {
    QFile fixtureFile(QStringLiteral(GSR_FIXTURE_INFO_FILE));
    QVERIFY2(fixtureFile.open(QIODevice::ReadOnly), "Failed to open fixture sistem-cli-info.txt");
    const QByteArray fixtureBytes = fixtureFile.readAll();

    const gsr::GsrCapabilities caps = gsr::GsrInfoParser::parseInfoOutput(QString::fromUtf8(fixtureBytes));

    QCOMPARE(caps.displayServer, gsr::DisplayServer::Wayland);
    QCOMPARE(caps.displayServerName(), QStringLiteral("Wayland"));
    QCOMPARE(caps.supportsAppAudio, true);
    QCOMPARE(caps.isSteamDeck, false);
    QCOMPARE(caps.gsrVersion, QStringLiteral("6.2.1"));

    QCOMPARE(caps.gpuVendor, gsr::GpuVendor::Nvidia);
    QCOMPARE(caps.vendorDisplayName(), QStringLiteral("NVIDIA"));
    QCOMPARE(caps.cardPath, QStringLiteral("/dev/dri/card2"));

    QCOMPARE(caps.videoCodecs.size(), 15);
    QVERIFY(caps.hasVideoCodec(QStringLiteral("h264")));
    QVERIFY(caps.hasVideoCodec(QStringLiteral("h264_software")));
    QVERIFY(caps.hasVideoCodec(QStringLiteral("hevc_hdr")));
    QVERIFY(caps.hasVideoCodec(QStringLiteral("h264_vulkan")));
    QVERIFY(caps.hasVideoCodec(QStringLiteral("hevc_hdr_vulkan")));
    QVERIFY(caps.hasVideoCodec(QStringLiteral("av1_10bit_vulkan")));
    QVERIFY(caps.hasHardwareCodec());

    QCOMPARE(caps.yuv444Codecs.size(), 8);
    QVERIFY(caps.supportsYuv444(QStringLiteral("hevc_hdr")));
    QVERIFY(caps.supportsYuv444(QStringLiteral("hevc_10bit_vulkan")));
    QVERIFY(!caps.supportsYuv444(QStringLiteral("av1")));
    QVERIFY(!caps.supportsYuv444(QStringLiteral("h264_vulkan")));

    QCOMPARE(caps.imageFormats, (QStringList{QStringLiteral("jpeg"), QStringLiteral("png")}));
    QCOMPARE(caps.containers, (QStringList{
        QStringLiteral("mp4"),
        QStringLiteral("mkv"),
        QStringLiteral("webm"),
        QStringLiteral("flv"),
        QStringLiteral("mov"),
        QStringLiteral("ts"),
        QStringLiteral("m3u8"),
        QStringLiteral("whip"),
    }));

    QCOMPARE(caps.supportsWindow, false);
    QCOMPARE(caps.supportsFocused, false);
    QCOMPARE(caps.supportsRegion, true);
    QCOMPARE(caps.supportsPortal, true);

    QCOMPARE(caps.monitors.size(), 1);
    QCOMPARE(caps.monitors.first().name, QStringLiteral("HDMI-A-1"));
    QCOMPARE(caps.monitors.first().width, 3840);
    QCOMPARE(caps.monitors.first().height, 2160);

    QCOMPARE(caps.v4l2Modes.size(), 16);
    QCOMPARE(caps.uniqueV4l2Devices(), (QStringList{QStringLiteral("/dev/video0")}));
    QCOMPARE(caps.v4l2Modes.first(), (gsr::V4l2DeviceMode{
        QStringLiteral("/dev/video0"), 1920, 1080, 30, QStringLiteral("mjpeg")}));
    QCOMPARE(caps.v4l2Modes.last(), (gsr::V4l2DeviceMode{
        QStringLiteral("/dev/video0"), 640, 360, 15, QStringLiteral("mjpeg")}));
}

void TestGsrInfoParser::parseX11AndUnknownSections() {
    const QString text = QStringLiteral(
        "section=system_info\r\n"
        "display_server|x11\r\n"
        "supports_app_audio|no\r\n"
        "is_steam_deck|yes\r\n"
        "gsr_version|6.2.1\r\n"
        "section=future_section\r\n"
        "some_future_key|ignored\r\n"
        "section=gpu_info\r\n"
        "vendor|amd\r\n"
        "card_path|/dev/dri/card0\r\n"
        "section=capture_options\r\n"
        "window\r\n"
        "focused\r\n"
        "DP-1|2560x1440\r\n"
        "LVDS-1\r\n");

    const gsr::GsrCapabilities caps = gsr::GsrInfoParser::parseInfoOutput(text);
    QCOMPARE(caps.displayServer, gsr::DisplayServer::X11);
    QCOMPARE(caps.supportsAppAudio, false);
    QCOMPARE(caps.isSteamDeck, true);
    QCOMPARE(caps.gpuVendor, gsr::GpuVendor::Amd);
    QCOMPARE(caps.cardPath, QStringLiteral("/dev/dri/card0"));
    QCOMPARE(caps.supportsWindow, true);
    QCOMPARE(caps.supportsFocused, true);
    QCOMPARE(caps.supportsRegion, false);
    QCOMPARE(caps.supportsPortal, false);
    QCOMPARE(caps.monitors.size(), 2);
    QCOMPARE(caps.monitors[0], (gsr::MonitorInfo{QStringLiteral("DP-1"), 2560, 1440}));
    QCOMPARE(caps.monitors[1], (gsr::MonitorInfo{QStringLiteral("LVDS-1"), 0, 0}));
}

void TestGsrInfoParser::parseAudioDevices() {
    const QString raw = QStringLiteral(
        "default_output|Default output\n"
        "default_input|Default input\n"
        "alsa_output.pci-0000_0c_00.4.analog-stereo.monitor|Monitor of Starship/Matisse|HD Audio\n"
        "malformed_line_without_separator\n"
        "\n"
        "alsa_input.usb-Mic|USB Mic\n");

    const QVector<gsr::AudioDevice> devices = gsr::GsrInfoParser::parseAudioDevicesOutput(raw);
    QCOMPARE(devices.size(), 4);
    QCOMPARE(devices[0].id, QStringLiteral("default_output"));
    QCOMPARE(devices[0].description, QStringLiteral("Default output"));
    QCOMPARE(devices[1].id, QStringLiteral("default_input"));
    QCOMPARE(devices[2].id, QStringLiteral("alsa_output.pci-0000_0c_00.4.analog-stereo.monitor"));
    QCOMPARE(devices[2].description, QStringLiteral("Monitor of Starship/Matisse|HD Audio"));
    QCOMPARE(devices[3].id, QStringLiteral("alsa_input.usb-Mic"));
}

void TestGsrInfoParser::parseApplicationAudioDeduplicatesCaseInsensitively() {
    const QString raw = QStringLiteral(
        "\n"
        "Firefox\n"
        "firefox\n"
        "Discord\n"
        "  obs \n"
        "OBS\n");

    const QStringList apps = gsr::GsrInfoParser::parseApplicationAudioOutput(raw);
    QCOMPARE(apps, (QStringList{
        QStringLiteral("Firefox"),
        QStringLiteral("Discord"),
        QStringLiteral("obs"),
    }));
}

void TestGsrInfoParser::asyncQueryInfoReportsRealExitCodeAndStderr() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString scriptPath = tempDir.filePath(QStringLiteral("mock_info_fail.sh"));

    QFile script(scriptPath);
    QVERIFY(script.open(QIODevice::WriteOnly));
    script.write("#!/bin/sh\necho 'custom gpu error' >&2\nexit 17\n");
    script.close();
    QVERIFY(script.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));

    gsr::GsrInfoParser parser;
    parser.setBinaryPath(scriptPath);

    QSignalSpy failSpy(&parser, &gsr::GsrInfoParser::infoFailed);
    parser.queryInfo();
    QTRY_COMPARE(failSpy.count(), 1);
    const QList<QVariant> args = failSpy.takeFirst();
    QCOMPARE(args.at(0).toInt(), 17);
    QCOMPARE(args.at(1).toString(), QStringLiteral("custom gpu error"));
}

QTEST_MAIN(TestGsrInfoParser)
#include "tst_gsr_info_parser.moc"
