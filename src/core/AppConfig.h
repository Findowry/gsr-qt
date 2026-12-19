#pragma once

#include <QJsonObject>
#include <QLocale>
#include <QString>
#include <QStringList>
#include <QVector>

namespace gsr {

struct AudioInputSource {
    enum class Type {
        Device,
        Application,
        CustomApplication
    };

    Type type = Type::Device;
    QString value;

    bool operator==(const AudioInputSource &other) const = default;
};

struct AudioTrackConfig {
    QString title;
    bool invertAppAudio = false;
    QVector<AudioInputSource> sources;

    bool operator==(const AudioTrackConfig &other) const = default;
};

struct CaptureConfig {
    QString target;
    QString regionGeometry;
    bool scaleResolution = false;
    int scaleWidth = 1920;
    int scaleHeight = 1080;
    bool recordCursor = true;
    bool restorePortalSession = true;
    QString portalSessionTokenPath;

    bool operator==(const CaptureConfig &other) const = default;
};

struct RecordingConfig {
    QString outputDir;
    QString container = QStringLiteral("mkv");
    bool dateFolders = false;

    bool operator==(const RecordingConfig &other) const = default;
};

struct ReplayConfig {
    QString outputDir;
    QString container = QStringLiteral("mkv");
    int bufferSeconds = 60;
    QString storage = QStringLiteral("ram");
    bool restartOnSave = false;
    bool dateFolders = false;
    QString parallelRecordDir;

    bool operator==(const ReplayConfig &other) const = default;
};

struct AudioConfig {
    QString codec = QStringLiteral("opus");
    int bitrateKbps = 0;
    QVector<AudioTrackConfig> tracks;

    bool operator==(const AudioConfig &other) const = default;
};

struct AdvancedConfig {
    QString videoCodec = QStringLiteral("auto");
    QString encoder = QStringLiteral("gpu");
    bool fallbackCpuEncoding = false;
    int fps = 60;
    QString framerateMode = QStringLiteral("vfr");
    QString bitrateMode = QStringLiteral("auto");
    QString qualityPreset = QStringLiteral("very_high");
    int cbrBitrateKbps = 15000;
    QString colorRange = QStringLiteral("limited");
    QString pixelFormat = QStringLiteral("yuv420");
    QString tune = QStringLiteral("performance");
    double keyintSeconds = 2.0;
    bool lowPower = false;
    bool excludeMetadata = false;
    bool writeFirstFrameTs = false;
    QString postRecordScript;
    QStringList plugins;
    QString ffmpegOpts;
    QString ffmpegVideoOpts;
    QString ffmpegAudioOpts;
    QString extraCliArgs;

    bool operator==(const AdvancedConfig &other) const = default;
};

struct UiConfig {
    bool hideToTrayOnClose = true;
    bool hideWhenRecordingStarts = false;
    bool notifyOnStart = false;
    bool notifyOnStop = false;
    bool notifyOnSaved = true;
    bool showLogPanel = true;
    double logSplitterRatio = 0.78;
    double cliLogSplitterRatio = 0.28;
    int windowWidth = 800;
    int windowHeight = 760;
    QString language = QStringLiteral("system");

    bool operator==(const UiConfig &other) const = default;
};

struct AppConfig {
    static constexpr int kCurrentSchemaVersion = 1;

    int schemaVersion = kCurrentSchemaVersion;
    CaptureConfig capture;
    RecordingConfig recording;
    ReplayConfig replay;
    AudioConfig audio;
    AdvancedConfig advanced;
    UiConfig ui;

    bool operator==(const AppConfig &other) const = default;

    [[nodiscard]] static AppConfig createDefault();
    [[nodiscard]] static QString defaultOutputDirectory();
    [[nodiscard]] static QString defaultConfigFilePath();
    [[nodiscard]] static QString resolveLanguageCode(
        const QString &configuredLanguage,
        QLocale::Language systemLanguage = QLocale::system().language());
    [[nodiscard]] static bool isAllowedContainer(const QString &container);
    [[nodiscard]] static QString sanitizeContainer(
        const QString &container,
        const QString &fallback = QStringLiteral("mkv"));

    [[nodiscard]] QJsonObject toJson() const;
    [[nodiscard]] static AppConfig fromJson(const QJsonObject &root);

    [[nodiscard]] static AppConfig load(const QString &filePath = defaultConfigFilePath(),
                                        bool *loadedFromDisk = nullptr);
    bool save(const QString &filePath = defaultConfigFilePath(), QString *errorOut = nullptr) const;
};

} // namespace gsr
