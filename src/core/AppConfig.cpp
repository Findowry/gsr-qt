#include "AppConfig.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>

#include <algorithm>

namespace gsr {

namespace {

QString sourceTypeToString(AudioInputSource::Type type) {
    switch (type) {
    case AudioInputSource::Type::Device:
        return QStringLiteral("device");
    case AudioInputSource::Type::Application:
        return QStringLiteral("app");
    case AudioInputSource::Type::CustomApplication:
        return QStringLiteral("app-custom");
    }
    return QStringLiteral("device");
}

AudioInputSource::Type sourceTypeFromString(const QString &value) {
    if (value == QLatin1String("app"))
        return AudioInputSource::Type::Application;
    if (value == QLatin1String("app-custom"))
        return AudioInputSource::Type::CustomApplication;
    return AudioInputSource::Type::Device;
}

QString readChoice(const QJsonObject &obj,
                   const QString &key,
                   const QStringList &allowed,
                   const QString &fallback) {
    if (!obj.contains(key) || !obj.value(key).isString())
        return fallback;
    const QString value = obj.value(key).toString();
    return allowed.contains(value) ? value : fallback;
}

QString readString(const QJsonObject &obj, const QString &key, const QString &fallback) {
    if (!obj.contains(key) || !obj.value(key).isString())
        return fallback;
    return obj.value(key).toString();
}

bool readBool(const QJsonObject &obj, const QString &key, bool fallback) {
    if (!obj.contains(key) || !obj.value(key).isBool())
        return fallback;
    return obj.value(key).toBool();
}

int readIntClamped(const QJsonObject &obj, const QString &key, int fallback, int minVal, int maxVal) {
    if (!obj.contains(key) || !obj.value(key).isDouble())
        return fallback;
    return std::clamp(obj.value(key).toInt(fallback), minVal, maxVal);
}

double readDoubleClamped(const QJsonObject &obj,
                         const QString &key,
                         double fallback,
                         double minVal,
                         double maxVal) {
    if (!obj.contains(key) || !obj.value(key).isDouble())
        return fallback;
    return std::clamp(obj.value(key).toDouble(fallback), minVal, maxVal);
}

} // namespace

QString AppConfig::defaultOutputDirectory() {
    QString moviesDir = QStandardPaths::writableLocation(QStandardPaths::MoviesLocation);
    if (moviesDir.isEmpty()) {
        moviesDir = QDir::homePath() + QStringLiteral("/Videos");
    }
    return moviesDir;
}

QString AppConfig::defaultConfigFilePath() {
    QString configRoot = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    if (configRoot.isEmpty()) {
        configRoot = QDir::homePath() + QStringLiteral("/.config");
    }
    return configRoot + QStringLiteral("/gsr-qt/config.json");
}

QString AppConfig::resolveLanguageCode(const QString &configuredLanguage,
                                       QLocale::Language systemLanguage) {
    const QString lang = configuredLanguage.trimmed().toLower();
    if (lang == QLatin1String("tr"))
        return QStringLiteral("tr");
    if (lang == QLatin1String("en"))
        return QStringLiteral("en");
    return (systemLanguage == QLocale::Turkish)
        ? QStringLiteral("tr")
        : QStringLiteral("en");
}

bool AppConfig::isAllowedContainer(const QString &container) {
    const QString c = container.trimmed().toLower();
    static const QRegularExpression kStrictAlphaNum(QStringLiteral(R"(^[a-z0-9]+$)"));
    if (!kStrictAlphaNum.match(c).hasMatch()) {
        return false;
    }
    static const QStringList kAllowedContainers = {
        QStringLiteral("mp4"),
        QStringLiteral("mkv"),
        QStringLiteral("matroska"),
        QStringLiteral("webm"),
        QStringLiteral("flv"),
        QStringLiteral("mov"),
        QStringLiteral("ts"),
        QStringLiteral("mpegts"),
        QStringLiteral("m3u8"),
        QStringLiteral("hls"),
    };
    return kAllowedContainers.contains(c);
}

QString AppConfig::sanitizeContainer(const QString &container, const QString &fallback) {
    const QString c = container.trimmed().toLower();
    if (isAllowedContainer(c)) {
        return c;
    }
    return isAllowedContainer(fallback) ? fallback.trimmed().toLower() : QStringLiteral("mkv");
}

AppConfig AppConfig::createDefault() {
    AppConfig config;
    const QString videoDir = defaultOutputDirectory();
    config.recording.outputDir = videoDir;
    config.replay.outputDir = videoDir;

    AudioTrackConfig defaultTrack;
    defaultTrack.title = QStringLiteral("System Audio");
    defaultTrack.sources.append({AudioInputSource::Type::Device, QStringLiteral("default_output")});
    config.audio.tracks.append(defaultTrack);

    return config;
}

QJsonObject AppConfig::toJson() const {
    QJsonObject captureObj;
    captureObj.insert(QStringLiteral("target"), capture.target);
    captureObj.insert(QStringLiteral("regionGeometry"), capture.regionGeometry);
    captureObj.insert(QStringLiteral("scaleResolution"), capture.scaleResolution);
    captureObj.insert(QStringLiteral("scaleWidth"), capture.scaleWidth);
    captureObj.insert(QStringLiteral("scaleHeight"), capture.scaleHeight);
    captureObj.insert(QStringLiteral("recordCursor"), capture.recordCursor);
    captureObj.insert(QStringLiteral("restorePortalSession"), capture.restorePortalSession);
    captureObj.insert(QStringLiteral("portalSessionTokenPath"), capture.portalSessionTokenPath);

    QJsonObject recordingObj;
    recordingObj.insert(QStringLiteral("outputDir"), recording.outputDir);
    recordingObj.insert(QStringLiteral("container"), recording.container);
    recordingObj.insert(QStringLiteral("dateFolders"), recording.dateFolders);

    QJsonObject replayObj;
    replayObj.insert(QStringLiteral("outputDir"), replay.outputDir);
    replayObj.insert(QStringLiteral("container"), replay.container);
    replayObj.insert(QStringLiteral("bufferSeconds"), replay.bufferSeconds);
    replayObj.insert(QStringLiteral("storage"), replay.storage);
    replayObj.insert(QStringLiteral("restartOnSave"), replay.restartOnSave);
    replayObj.insert(QStringLiteral("dateFolders"), replay.dateFolders);
    replayObj.insert(QStringLiteral("parallelRecordDir"), replay.parallelRecordDir);

    QJsonArray tracksArr;
    for (const AudioTrackConfig &track : audio.tracks) {
        QJsonObject trackObj;
        trackObj.insert(QStringLiteral("title"), track.title);
        trackObj.insert(QStringLiteral("invertAppAudio"), track.invertAppAudio);

        QJsonArray sourcesArr;
        for (const AudioInputSource &src : track.sources) {
            QJsonObject srcObj;
            srcObj.insert(QStringLiteral("type"), sourceTypeToString(src.type));
            srcObj.insert(QStringLiteral("value"), src.value);
            sourcesArr.append(srcObj);
        }
        trackObj.insert(QStringLiteral("sources"), sourcesArr);
        tracksArr.append(trackObj);
    }

    QJsonObject audioObj;
    audioObj.insert(QStringLiteral("codec"), audio.codec);
    audioObj.insert(QStringLiteral("bitrateKbps"), audio.bitrateKbps);
    audioObj.insert(QStringLiteral("tracks"), tracksArr);

    QJsonObject advancedObj;
    advancedObj.insert(QStringLiteral("videoCodec"), advanced.videoCodec);
    advancedObj.insert(QStringLiteral("encoder"), advanced.encoder);
    advancedObj.insert(QStringLiteral("fallbackCpuEncoding"), advanced.fallbackCpuEncoding);
    advancedObj.insert(QStringLiteral("fps"), advanced.fps);
    advancedObj.insert(QStringLiteral("framerateMode"), advanced.framerateMode);
    advancedObj.insert(QStringLiteral("bitrateMode"), advanced.bitrateMode);
    advancedObj.insert(QStringLiteral("qualityPreset"), advanced.qualityPreset);
    advancedObj.insert(QStringLiteral("cbrBitrateKbps"), advanced.cbrBitrateKbps);
    advancedObj.insert(QStringLiteral("colorRange"), advanced.colorRange);
    advancedObj.insert(QStringLiteral("pixelFormat"), advanced.pixelFormat);
    advancedObj.insert(QStringLiteral("tune"), advanced.tune);
    advancedObj.insert(QStringLiteral("keyintSeconds"), advanced.keyintSeconds);
    advancedObj.insert(QStringLiteral("lowPower"), advanced.lowPower);
    advancedObj.insert(QStringLiteral("excludeMetadata"), advanced.excludeMetadata);
    advancedObj.insert(QStringLiteral("writeFirstFrameTs"), advanced.writeFirstFrameTs);
    advancedObj.insert(QStringLiteral("postRecordScript"), advanced.postRecordScript);
    advancedObj.insert(QStringLiteral("plugins"), QJsonArray::fromStringList(advanced.plugins));
    advancedObj.insert(QStringLiteral("ffmpegOpts"), advanced.ffmpegOpts);
    advancedObj.insert(QStringLiteral("ffmpegVideoOpts"), advanced.ffmpegVideoOpts);
    advancedObj.insert(QStringLiteral("ffmpegAudioOpts"), advanced.ffmpegAudioOpts);
    advancedObj.insert(QStringLiteral("extraCliArgs"), advanced.extraCliArgs);

    QJsonObject uiObj;
    uiObj.insert(QStringLiteral("hideToTrayOnClose"), ui.hideToTrayOnClose);
    uiObj.insert(QStringLiteral("hideWhenRecordingStarts"), ui.hideWhenRecordingStarts);
    uiObj.insert(QStringLiteral("notifyOnStart"), ui.notifyOnStart);
    uiObj.insert(QStringLiteral("notifyOnStop"), ui.notifyOnStop);
    uiObj.insert(QStringLiteral("notifyOnSaved"), ui.notifyOnSaved);
    uiObj.insert(QStringLiteral("showLogPanel"), ui.showLogPanel);
    uiObj.insert(QStringLiteral("logSplitterRatio"), ui.logSplitterRatio);
    uiObj.insert(QStringLiteral("cliLogSplitterRatio"), ui.cliLogSplitterRatio);
    uiObj.insert(QStringLiteral("windowWidth"), ui.windowWidth);
    uiObj.insert(QStringLiteral("windowHeight"), ui.windowHeight);
    uiObj.insert(QStringLiteral("language"), ui.language);

    QJsonObject root;
    root.insert(QStringLiteral("schemaVersion"), schemaVersion);
    root.insert(QStringLiteral("capture"), captureObj);
    root.insert(QStringLiteral("recording"), recordingObj);
    root.insert(QStringLiteral("replay"), replayObj);
    root.insert(QStringLiteral("audio"), audioObj);
    root.insert(QStringLiteral("advanced"), advancedObj);
    root.insert(QStringLiteral("ui"), uiObj);
    return root;
}

AppConfig AppConfig::fromJson(const QJsonObject &root) {
    AppConfig config = createDefault();

    if (root.contains(QStringLiteral("schemaVersion")) && root.value(QStringLiteral("schemaVersion")).isDouble()) {
        const int version = root.value(QStringLiteral("schemaVersion")).toInt(kCurrentSchemaVersion);
        config.schemaVersion = version > 0 ? version : kCurrentSchemaVersion;
    }

    if (root.value(QStringLiteral("capture")).isObject()) {
        const QJsonObject obj = root.value(QStringLiteral("capture")).toObject();
        config.capture.target = readString(obj, QStringLiteral("target"), config.capture.target);
        config.capture.regionGeometry = readString(obj, QStringLiteral("regionGeometry"), config.capture.regionGeometry);
        config.capture.scaleResolution = readBool(obj, QStringLiteral("scaleResolution"), config.capture.scaleResolution);
        config.capture.scaleWidth = readIntClamped(obj, QStringLiteral("scaleWidth"), config.capture.scaleWidth, 16, 16384);
        config.capture.scaleHeight = readIntClamped(obj, QStringLiteral("scaleHeight"), config.capture.scaleHeight, 16, 16384);
        config.capture.recordCursor = readBool(obj, QStringLiteral("recordCursor"), config.capture.recordCursor);
        config.capture.restorePortalSession = readBool(obj, QStringLiteral("restorePortalSession"), config.capture.restorePortalSession);
        config.capture.portalSessionTokenPath = readString(obj, QStringLiteral("portalSessionTokenPath"), config.capture.portalSessionTokenPath);
    }

    if (root.value(QStringLiteral("recording")).isObject()) {
        const QJsonObject obj = root.value(QStringLiteral("recording")).toObject();
        const QString dir = readString(obj, QStringLiteral("outputDir"), config.recording.outputDir);
        config.recording.outputDir = dir.isEmpty() ? defaultOutputDirectory() : dir;
        config.recording.container = sanitizeContainer(
            readString(obj, QStringLiteral("container"), config.recording.container),
            QStringLiteral("mkv"));
        config.recording.dateFolders = readBool(obj, QStringLiteral("dateFolders"), config.recording.dateFolders);
    }

    if (root.value(QStringLiteral("replay")).isObject()) {
        const QJsonObject obj = root.value(QStringLiteral("replay")).toObject();
        const QString dir = readString(obj, QStringLiteral("outputDir"), config.replay.outputDir);
        config.replay.outputDir = dir.isEmpty() ? defaultOutputDirectory() : dir;
        config.replay.container = sanitizeContainer(
            readString(obj, QStringLiteral("container"), config.replay.container),
            QStringLiteral("mkv"));
        config.replay.bufferSeconds = readIntClamped(obj, QStringLiteral("bufferSeconds"), config.replay.bufferSeconds, 2, 86400);
        config.replay.storage = readChoice(
            obj,
            QStringLiteral("storage"),
            {QStringLiteral("ram"), QStringLiteral("disk")},
            config.replay.storage);
        config.replay.restartOnSave = readBool(obj, QStringLiteral("restartOnSave"), config.replay.restartOnSave);
        config.replay.dateFolders = readBool(obj, QStringLiteral("dateFolders"), config.replay.dateFolders);
        config.replay.parallelRecordDir = readString(obj, QStringLiteral("parallelRecordDir"), config.replay.parallelRecordDir);
    }

    if (root.value(QStringLiteral("audio")).isObject()) {
        const QJsonObject obj = root.value(QStringLiteral("audio")).toObject();
        config.audio.codec = readChoice(
            obj,
            QStringLiteral("codec"),
            {QStringLiteral("opus"), QStringLiteral("aac"), QStringLiteral("flac"), QStringLiteral("mp3")},
            config.audio.codec);
        config.audio.bitrateKbps = readIntClamped(obj, QStringLiteral("bitrateKbps"), config.audio.bitrateKbps, 0, 50000);

        if (obj.contains(QStringLiteral("tracks")) && obj.value(QStringLiteral("tracks")).isArray()) {
            config.audio.tracks.clear();
            const QJsonArray tracksArr = obj.value(QStringLiteral("tracks")).toArray();
            for (const QJsonValue &trackVal : tracksArr) {
                if (!trackVal.isObject())
                    continue;
                const QJsonObject trackObj = trackVal.toObject();
                AudioTrackConfig track;
                track.title = readString(trackObj, QStringLiteral("title"), QString());
                track.invertAppAudio = readBool(trackObj, QStringLiteral("invertAppAudio"), false);

                const QJsonArray sourcesArr = trackObj.value(QStringLiteral("sources")).toArray();
                for (const QJsonValue &srcVal : sourcesArr) {
                    if (!srcVal.isObject())
                        continue;
                    const QJsonObject srcObj = srcVal.toObject();
                    AudioInputSource src;
                    src.type = sourceTypeFromString(readString(srcObj, QStringLiteral("type"), QStringLiteral("device")));
                    src.value = readString(srcObj, QStringLiteral("value"), QString());
                    track.sources.append(src);
                }
                config.audio.tracks.append(track);
            }
        }
    }

    if (root.value(QStringLiteral("advanced")).isObject()) {
        const QJsonObject obj = root.value(QStringLiteral("advanced")).toObject();
        config.advanced.videoCodec = readString(obj, QStringLiteral("videoCodec"), config.advanced.videoCodec);
        if (config.advanced.videoCodec.isEmpty())
            config.advanced.videoCodec = QStringLiteral("auto");
        config.advanced.encoder = readChoice(
            obj,
            QStringLiteral("encoder"),
            {QStringLiteral("gpu"), QStringLiteral("cpu")},
            config.advanced.encoder);
        config.advanced.fallbackCpuEncoding = readBool(obj, QStringLiteral("fallbackCpuEncoding"), config.advanced.fallbackCpuEncoding);
        config.advanced.fps = readIntClamped(obj, QStringLiteral("fps"), config.advanced.fps, 1, 1000);
        config.advanced.framerateMode = readChoice(
            obj,
            QStringLiteral("framerateMode"),
            {QStringLiteral("vfr"), QStringLiteral("cfr"), QStringLiteral("content")},
            config.advanced.framerateMode);
        config.advanced.bitrateMode = readChoice(
            obj,
            QStringLiteral("bitrateMode"),
            {QStringLiteral("auto"), QStringLiteral("qp"), QStringLiteral("vbr"), QStringLiteral("cbr")},
            config.advanced.bitrateMode);
        config.advanced.qualityPreset = readChoice(
            obj,
            QStringLiteral("qualityPreset"),
            {QStringLiteral("medium"), QStringLiteral("high"), QStringLiteral("very_high"), QStringLiteral("ultra")},
            config.advanced.qualityPreset);
        config.advanced.cbrBitrateKbps = readIntClamped(obj, QStringLiteral("cbrBitrateKbps"), config.advanced.cbrBitrateKbps, 1, 500000);
        config.advanced.colorRange = readChoice(
            obj,
            QStringLiteral("colorRange"),
            {QStringLiteral("limited"), QStringLiteral("full")},
            config.advanced.colorRange);
        config.advanced.pixelFormat = readChoice(
            obj,
            QStringLiteral("pixelFormat"),
            {QStringLiteral("yuv420"), QStringLiteral("yuv444")},
            config.advanced.pixelFormat);
        config.advanced.tune = readChoice(
            obj,
            QStringLiteral("tune"),
            {QStringLiteral("performance"), QStringLiteral("quality")},
            config.advanced.tune);
        config.advanced.keyintSeconds = readDoubleClamped(obj, QStringLiteral("keyintSeconds"), config.advanced.keyintSeconds, 0.0, 500.0);
        config.advanced.lowPower = readBool(obj, QStringLiteral("lowPower"), config.advanced.lowPower);
        config.advanced.excludeMetadata = readBool(obj, QStringLiteral("excludeMetadata"), config.advanced.excludeMetadata);
        config.advanced.writeFirstFrameTs = readBool(obj, QStringLiteral("writeFirstFrameTs"), config.advanced.writeFirstFrameTs);
        config.advanced.postRecordScript = readString(obj, QStringLiteral("postRecordScript"), config.advanced.postRecordScript);

        if (obj.contains(QStringLiteral("plugins")) && obj.value(QStringLiteral("plugins")).isArray()) {
            config.advanced.plugins.clear();
            const QJsonArray pluginsArr = obj.value(QStringLiteral("plugins")).toArray();
            for (const QJsonValue &val : pluginsArr) {
                if (val.isString()) {
                    const QString path = val.toString().trimmed();
                    if (!path.isEmpty())
                        config.advanced.plugins.append(path);
                }
            }
        }

        config.advanced.ffmpegOpts = readString(obj, QStringLiteral("ffmpegOpts"), config.advanced.ffmpegOpts);
        config.advanced.ffmpegVideoOpts = readString(obj, QStringLiteral("ffmpegVideoOpts"), config.advanced.ffmpegVideoOpts);
        config.advanced.ffmpegAudioOpts = readString(obj, QStringLiteral("ffmpegAudioOpts"), config.advanced.ffmpegAudioOpts);
        config.advanced.extraCliArgs = readString(obj, QStringLiteral("extraCliArgs"), config.advanced.extraCliArgs);
    }

    if (root.value(QStringLiteral("ui")).isObject()) {
        const QJsonObject obj = root.value(QStringLiteral("ui")).toObject();
        config.ui.hideToTrayOnClose = readBool(obj, QStringLiteral("hideToTrayOnClose"), config.ui.hideToTrayOnClose);
        config.ui.hideWhenRecordingStarts = readBool(obj, QStringLiteral("hideWhenRecordingStarts"), config.ui.hideWhenRecordingStarts);
        config.ui.notifyOnStart = readBool(obj, QStringLiteral("notifyOnStart"), config.ui.notifyOnStart);
        config.ui.notifyOnStop = readBool(obj, QStringLiteral("notifyOnStop"), config.ui.notifyOnStop);
        config.ui.notifyOnSaved = readBool(obj, QStringLiteral("notifyOnSaved"), config.ui.notifyOnSaved);
        config.ui.showLogPanel = readBool(obj, QStringLiteral("showLogPanel"), config.ui.showLogPanel);
        config.ui.logSplitterRatio = readDoubleClamped(obj, QStringLiteral("logSplitterRatio"), config.ui.logSplitterRatio, 0.10, 0.95);
        config.ui.cliLogSplitterRatio = readDoubleClamped(obj, QStringLiteral("cliLogSplitterRatio"), config.ui.cliLogSplitterRatio, 0.10, 0.90);
        config.ui.windowWidth = readIntClamped(obj, QStringLiteral("windowWidth"), config.ui.windowWidth, 480, 7680);
        config.ui.windowHeight = readIntClamped(obj, QStringLiteral("windowHeight"), config.ui.windowHeight, 400, 4320);
        config.ui.language = readChoice(
            obj,
            QStringLiteral("language"),
            {QStringLiteral("system"), QStringLiteral("tr"), QStringLiteral("en")},
            config.ui.language);
    }

    return config;
}

AppConfig AppConfig::load(const QString &filePath, bool *loadedFromDisk) {
    if (loadedFromDisk)
        *loadedFromDisk = false;

    QFile file(filePath);
    if (!file.exists() || !file.open(QIODevice::ReadOnly)) {
        return createDefault();
    }

    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        return createDefault();
    }

    if (loadedFromDisk)
        *loadedFromDisk = true;
    return fromJson(doc.object());
}

bool AppConfig::save(const QString &filePath, QString *errorOut) const {
    const QFileInfo fileInfo(filePath);
    if (!QDir().mkpath(fileInfo.dir().absolutePath())) {
        if (errorOut) {
            *errorOut = QStringLiteral("Failed to create config directory: %1")
                            .arg(fileInfo.dir().absolutePath());
        }
        return false;
    }

    QSaveFile saveFile(filePath);
    if (!saveFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (errorOut) {
            *errorOut = QStringLiteral("Failed to open config file for writing: %1")
                            .arg(saveFile.errorString());
        }
        return false;
    }

    const QByteArray payload = QJsonDocument(toJson()).toJson(QJsonDocument::Indented);
    if (saveFile.write(payload) != payload.size()) {
        if (errorOut) {
            *errorOut = QStringLiteral("Failed to write full config payload: %1")
                            .arg(saveFile.errorString());
        }
        saveFile.cancelWriting();
        return false;
    }

    if (!saveFile.commit()) {
        if (errorOut) {
            *errorOut = QStringLiteral("Failed to commit config file: %1")
                            .arg(saveFile.errorString());
        }
        return false;
    }

    return true;
}

} // namespace gsr
