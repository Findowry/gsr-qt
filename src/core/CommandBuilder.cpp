#include "CommandBuilder.h"

#include <QDir>
#include <QFileInfo>
#include <QLocale>
#include <QRegularExpression>

#include <algorithm>

namespace gsr {

namespace {

QString sanitizePipeToken(QString value) {
    value.replace(QLatin1Char('|'), QLatin1Char('_'));
    return value;
}

bool parsePosixShellArgs(const QString &input, QStringList *tokensOut) {
    QStringList tokens;
    QString current;
    bool hasToken = false;
    bool inSingle = false;
    bool inDouble = false;
    bool escaped = false;

    for (qsizetype i = 0; i < input.size(); ++i) {
        const QChar ch = input.at(i);

        if (inSingle) {
            if (ch == QLatin1Char('\'')) {
                inSingle = false;
            } else {
                current.append(ch);
            }
            continue;
        }

        if (escaped) {
            if (inDouble) {
                if (ch == QLatin1Char('"') || ch == QLatin1Char('\\') ||
                    ch == QLatin1Char('$') || ch == QLatin1Char('`')) {
                    current.append(ch);
                } else if (ch != QLatin1Char('\n')) {
                    current.append(QLatin1Char('\\'));
                    current.append(ch);
                }
            } else if (ch != QLatin1Char('\n')) {
                current.append(ch);
            }
            escaped = false;
            hasToken = true;
            continue;
        }

        if (ch == QLatin1Char('\\')) {
            escaped = true;
            continue;
        }

        if (inDouble) {
            if (ch == QLatin1Char('"')) {
                inDouble = false;
            } else {
                current.append(ch);
            }
            continue;
        }

        if (ch == QLatin1Char('\'')) {
            inSingle = true;
            hasToken = true;
        } else if (ch == QLatin1Char('"')) {
            inDouble = true;
            hasToken = true;
        } else if (ch.isSpace()) {
            if (hasToken) {
                tokens.append(current);
                current.clear();
                hasToken = false;
            }
        } else {
            current.append(ch);
            hasToken = true;
        }
    }

    if (inSingle || inDouble || escaped) {
        return false;
    }

    if (hasToken) {
        tokens.append(current);
    }

    if (tokensOut) {
        *tokensOut = std::move(tokens);
    }
    return true;
}

bool isManagedCliFlag(const QString &tok, QString *matchedFlagOut) {
    if (tok.startsWith(QLatin1String("--list-"))) {
        if (matchedFlagOut) {
            *matchedFlagOut = tok;
        }
        return true;
    }

    static const QStringList kManagedFlags = {
        QStringLiteral("-ipc"),
        QStringLiteral("-o"),
        QStringLiteral("-w"),
        QStringLiteral("-r"),
        QStringLiteral("-ro"),
        QStringLiteral("-region"),
        QStringLiteral("-portal-session-token-filepath"),
        QStringLiteral("--info"),
        QStringLiteral("--help"),
        QStringLiteral("-h"),
        QStringLiteral("--version"),
        QStringLiteral("-sc"),
        QStringLiteral("-p"),
    };

    for (const QString &flag : kManagedFlags) {
        if (tok == flag || tok.startsWith(flag + QLatin1Char('='))) {
            if (matchedFlagOut) {
                *matchedFlagOut = flag;
            }
            return true;
        }
    }
    return false;
}

} // namespace

QString CommandBuilder::containerToMuxer(const QString &container) {
    const QString c = container.trimmed().toLower();
    if (c == QLatin1String("mkv"))
        return QStringLiteral("matroska");
    if (c == QLatin1String("ts"))
        return QStringLiteral("mpegts");
    if (c == QLatin1String("m3u8"))
        return QStringLiteral("hls");
    return c;
}

QString CommandBuilder::containerToExtension(const QString &container) {
    const QString c = container.trimmed().toLower();
    if (c == QLatin1String("matroska"))
        return QStringLiteral("mkv");
    if (c == QLatin1String("mpegts"))
        return QStringLiteral("ts");
    if (c == QLatin1String("hls"))
        return QStringLiteral("m3u8");
    return c;
}

bool CommandBuilder::isValidRegionGeometry(const QString &geometry) {
    static const QRegularExpression regionRegex(QStringLiteral(R"(^(\d+)x(\d+)\+-?\d+\+-?\d+$)"));
    const QRegularExpressionMatch match = regionRegex.match(geometry.trimmed());
    if (!match.hasMatch()) {
        return false;
    }
    bool okW = false;
    bool okH = false;
    const int width = match.captured(1).toInt(&okW);
    const int height = match.captured(2).toInt(&okH);
    return okW && okH && width > 0 && height > 0;
}

bool CommandBuilder::validateExtraCliArgs(const QString &extraArgs,
                                          QStringList *parsedArgsOut,
                                          QString *errorOut) {
    const QString trimmed = extraArgs.trimmed();
    if (trimmed.isEmpty()) {
        if (parsedArgsOut)
            parsedArgsOut->clear();
        return true;
    }

    QStringList tokens;
    if (!parsePosixShellArgs(trimmed, &tokens)) {
        if (errorOut) {
            *errorOut = tr("Extra CLI arguments contain an unclosed quote or trailing escape.");
        }
        return false;
    }

    for (const QString &tok : tokens) {
        QString matchedFlag;
        if (isManagedCliFlag(tok, &matchedFlag)) {
            if (errorOut) {
                *errorOut = tr("Extra CLI arguments cannot override managed flag '%1'.").arg(matchedFlag);
            }
            return false;
        }
    }

    if (parsedArgsOut) {
        *parsedArgsOut = tokens;
    }
    return true;
}

QString CommandBuilder::formatAudioTrackArg(const AudioTrackConfig &track, bool supportsAppAudio) {
    QStringList sourceTokens;
    int appSourceCount = 0;

    for (const AudioInputSource &src : track.sources) {
        const QString val = src.value.trimmed();
        switch (src.type) {
        case AudioInputSource::Type::Device: {
            if (val.isEmpty())
                break;
            if (val == QLatin1String("default_output") ||
                val == QLatin1String("default_input")) {
                sourceTokens.append(val);
            } else if (val.startsWith(QLatin1String("device:"))) {
                sourceTokens.append(QStringLiteral("device:") + sanitizePipeToken(val.mid(7)));
            } else {
                sourceTokens.append(QStringLiteral("device:") + sanitizePipeToken(val));
            }
            break;
        }
        case AudioInputSource::Type::Application:
        case AudioInputSource::Type::CustomApplication: {
            if (!supportsAppAudio || val.isEmpty())
                break;
            if (val.startsWith(QLatin1String("app-inverse:"))) {
                sourceTokens.append(QStringLiteral("app-inverse:") + sanitizePipeToken(val.mid(12)));
            } else if (val.startsWith(QLatin1String("app:"))) {
                sourceTokens.append(QStringLiteral("app:") + sanitizePipeToken(val.mid(4)));
            } else {
                sourceTokens.append(
                    (track.invertAppAudio ? QStringLiteral("app-inverse:") : QStringLiteral("app:")) +
                    sanitizePipeToken(val));
            }
            ++appSourceCount;
            break;
        }
        }
    }

    if (supportsAppAudio && track.invertAppAudio && appSourceCount == 0) {
        sourceTokens.append(QStringLiteral("app-inverse:"));
    }

    if (sourceTokens.isEmpty()) {
        return {};
    }

    QStringList finalTokens;
    const QString title = sanitizePipeToken(track.title.trimmed());
    if (!title.isEmpty()) {
        finalTokens.append(QStringLiteral("name:") + title);
    }
    finalTokens.append(sourceTokens);
    return finalTokens.join(QLatin1Char('|'));
}

BuildResult CommandBuilder::build(const AppConfig &config,
                                  const GsrCapabilities &caps,
                                  const BuildOptions &options) {
    BuildResult result;

    const QString target = config.capture.target.trimmed();
    if (target.isEmpty()) {
        result.error = tr("Capture target cannot be empty.");
        return result;
    }

    QStringList args;

    if (target == QLatin1String("region")) {
        const QString geom = config.capture.regionGeometry.trimmed();
        if (!isValidRegionGeometry(geom)) {
            result.error = tr("Region capture requires valid WxH+X+Y geometry.");
            return result;
        }
        args << QStringLiteral("-w") << QStringLiteral("region")
             << QStringLiteral("-region") << geom;
    } else {
        args << QStringLiteral("-w") << target;
    }

    if (config.capture.scaleResolution || target == QLatin1String("focused")) {
        if (config.capture.scaleWidth <= 0 || config.capture.scaleHeight <= 0) {
            result.error = tr("Video resolution dimensions must be greater than zero.");
            return result;
        }
        args << QStringLiteral("-s")
             << QStringLiteral("%1x%2").arg(config.capture.scaleWidth).arg(config.capture.scaleHeight);
    }

    args << QStringLiteral("-cursor")
         << (config.capture.recordCursor ? QStringLiteral("yes") : QStringLiteral("no"));

    if (target == QLatin1String("portal")) {
        args << QStringLiteral("-restore-portal-session")
             << (config.capture.restorePortalSession ? QStringLiteral("yes") : QStringLiteral("no"));
        const QString tokenPath = config.capture.portalSessionTokenPath.trimmed();
        if (!tokenPath.isEmpty()) {
            if (tokenPath.endsWith(QLatin1Char('/'))) {
                result.error = tr("Portal session token path must be a file path, not a directory.");
                return result;
            }
            args << QStringLiteral("-portal-session-token-filepath") << tokenPath;
        }
    }

    const QString rawVideoCodec = config.advanced.videoCodec.trimmed().isEmpty()
        ? QStringLiteral("auto")
        : config.advanced.videoCodec.trimmed();

    QString effectiveVideoCodec = rawVideoCodec;
    QString effectiveEncoder = config.advanced.encoder.trimmed() == QLatin1String("cpu")
        ? QStringLiteral("cpu")
        : QStringLiteral("gpu");

    if (rawVideoCodec == QLatin1String("h264_software")) {
        effectiveVideoCodec = QStringLiteral("h264");
        effectiveEncoder = QStringLiteral("cpu");
    }

    if (target == QLatin1String("portal") && rawVideoCodec.contains(QLatin1String("_hdr"))) {
        result.warnings.append(
            tr("Desktop portal capture does not support HDR; gpu-screen-recorder will downgrade to SDR."));
    }

    const QString rawContainer = (options.mode == RecordingMode::Normal
        ? config.recording.container
        : config.replay.container).trimmed();
    if (!rawContainer.isEmpty() && !AppConfig::isAllowedContainer(rawContainer)) {
        result.error = tr("Unsupported or invalid container format: '%1'.").arg(rawContainer);
        return result;
    }
    QString muxer = containerToMuxer(rawContainer.isEmpty() ? QStringLiteral("mkv") : rawContainer);

    if ((effectiveVideoCodec == QLatin1String("vp8") || effectiveVideoCodec == QLatin1String("vp9")) &&
        muxer != QLatin1String("webm") && muxer != QLatin1String("matroska")) {
        result.warnings.append(
            tr("Container '%1' is incompatible with %2; switching container to webm.")
                .arg(muxer, effectiveVideoCodec));
        muxer = QStringLiteral("webm");
    }

    args << QStringLiteral("-c") << muxer;

    const QDateTime ts = options.timestamp.isValid() ? options.timestamp : QDateTime::currentDateTime();
    const QLocale cLocale = QLocale::c();

    if (options.mode == RecordingMode::Normal) {
        const QString outDirRaw = config.recording.outputDir.trimmed();
        if (outDirRaw.isEmpty()) {
            result.error = tr("Recording output directory cannot be empty.");
            return result;
        }
        const QString cleanDir = QDir::cleanPath(outDirRaw);
        const QString ext = containerToExtension(muxer);

        QString outputPath;
        if (config.recording.dateFolders) {
            const QString dateDir = cLocale.toString(ts.date(), QStringLiteral("yyyy-MM-dd"));
            const QString timePart = cLocale.toString(ts.time(), QStringLiteral("HH-mm-ss"));
            outputPath = QStringLiteral("%1/%2/Video_%3.%4").arg(cleanDir, dateDir, timePart, ext);
        } else {
            const QString dateTimePart = cLocale.toString(ts, QStringLiteral("yyyy-MM-dd_HH-mm-ss"));
            outputPath = QStringLiteral("%1/Video_%2.%3").arg(cleanDir, dateTimePart, ext);
        }

        result.resolvedOutputPath = outputPath;
        args << QStringLiteral("-o") << outputPath;
    } else {
        const QString outDirRaw = config.replay.outputDir.trimmed();
        if (outDirRaw.isEmpty()) {
            result.error = tr("Replay output directory cannot be empty.");
            return result;
        }
        const QString cleanDir = QDir::cleanPath(outDirRaw);
        const int replaySecs = std::clamp(config.replay.bufferSeconds, 2, 86400);
        const QString storage = config.replay.storage == QLatin1String("disk")
            ? QStringLiteral("disk")
            : QStringLiteral("ram");

        result.resolvedOutputPath = cleanDir;
        args << QStringLiteral("-r") << QString::number(replaySecs)
             << QStringLiteral("-replay-storage") << storage
             << QStringLiteral("-restart-replay-on-save")
             << (config.replay.restartOnSave ? QStringLiteral("yes") : QStringLiteral("no"));

        if (config.replay.dateFolders) {
            args << QStringLiteral("-df") << QStringLiteral("yes");
        }

        args << QStringLiteral("-o") << cleanDir;

        const QString parallelDir = config.replay.parallelRecordDir.trimmed();
        if (!parallelDir.isEmpty()) {
            args << QStringLiteral("-ro") << QDir::cleanPath(parallelDir);
        }
    }

    args << QStringLiteral("-k") << effectiveVideoCodec
         << QStringLiteral("-encoder") << effectiveEncoder;

    if (config.advanced.fallbackCpuEncoding) {
        args << QStringLiteral("-fallback-cpu-encoding") << QStringLiteral("yes");
    }

    const int fps = std::clamp(config.advanced.fps, 1, 1000);
    const QString fm = (config.advanced.framerateMode == QLatin1String("cfr") ||
                        config.advanced.framerateMode == QLatin1String("content"))
        ? config.advanced.framerateMode
        : QStringLiteral("vfr");
    args << QStringLiteral("-f") << QString::number(fps)
         << QStringLiteral("-fm") << fm;

    const QString bm = (config.advanced.bitrateMode == QLatin1String("qp") ||
                        config.advanced.bitrateMode == QLatin1String("vbr") ||
                        config.advanced.bitrateMode == QLatin1String("cbr"))
        ? config.advanced.bitrateMode
        : QStringLiteral("auto");
    args << QStringLiteral("-bm") << bm;

    if (bm == QLatin1String("cbr")) {
        const int kbps = std::max(1, config.advanced.cbrBitrateKbps);
        args << QStringLiteral("-q") << QString::number(kbps);
    } else {
        const QString preset = config.advanced.qualityPreset.trimmed().isEmpty()
            ? QStringLiteral("very_high")
            : config.advanced.qualityPreset.trimmed();
        args << QStringLiteral("-q") << preset;
    }

    const QString cr = config.advanced.colorRange == QLatin1String("full")
        ? QStringLiteral("full")
        : QStringLiteral("limited");
    const QString pixfmt = config.advanced.pixelFormat == QLatin1String("yuv444")
        ? QStringLiteral("yuv444")
        : QStringLiteral("yuv420");
    const QString tune = config.advanced.tune == QLatin1String("quality")
        ? QStringLiteral("quality")
        : QStringLiteral("performance");

    if (pixfmt == QLatin1String("yuv444") &&
        rawVideoCodec != QLatin1String("auto") &&
        !caps.yuv444Codecs.isEmpty() &&
        !caps.supportsYuv444(rawVideoCodec) &&
        !caps.supportsYuv444(effectiveVideoCodec)) {
        result.warnings.append(
            tr("Video codec '%1' does not report YUV444 support; gpu-screen-recorder may fall back to yuv420.")
                .arg(rawVideoCodec));
    }

    const double keyint = std::clamp(config.advanced.keyintSeconds, 0.0, 500.0);
    args << QStringLiteral("-cr") << cr
         << QStringLiteral("-pixfmt") << pixfmt
         << QStringLiteral("-tune") << tune
         << QStringLiteral("-keyint") << QString::number(keyint, 'g', 4);

    const bool allowAppAudio = caps.capabilitiesLoaded ? caps.supportsAppAudio : true;
    bool excludedAppAudio = false;
    for (const AudioTrackConfig &track : config.audio.tracks) {
        if (!allowAppAudio) {
            if (track.invertAppAudio) {
                excludedAppAudio = true;
            } else {
                for (const AudioInputSource &src : track.sources) {
                    if ((src.type == AudioInputSource::Type::Application ||
                         src.type == AudioInputSource::Type::CustomApplication) &&
                        !src.value.trimmed().isEmpty()) {
                        excludedAppAudio = true;
                        break;
                    }
                }
            }
        }
        const QString trackArg = formatAudioTrackArg(track, allowAppAudio);
        if (!trackArg.isEmpty()) {
            args << QStringLiteral("-a") << trackArg;
        }
    }
    if (excludedAppAudio) {
        result.warnings.append(
            tr("Application audio capture is not supported on this system; application audio sources were excluded."));
    }

    const QString audioCodec = config.audio.codec.trimmed().isEmpty()
        ? QStringLiteral("opus")
        : config.audio.codec.trimmed();
    if (audioCodec == QLatin1String("flac")) {
        result.warnings.append(
            tr("gpu-screen-recorder v6.2.1 temporarily overrides -ac flac to opus."));
    }
    args << QStringLiteral("-ac") << audioCodec;

    if (config.audio.bitrateKbps > 0) {
        args << QStringLiteral("-ab") << QString::number(std::clamp(config.audio.bitrateKbps, 1, 50000));
    }

    if (config.advanced.lowPower) {
        args << QStringLiteral("-low-power") << QStringLiteral("yes");
    }
    if (config.advanced.excludeMetadata) {
        args << QStringLiteral("-exclude-metadata") << QStringLiteral("yes");
    }
    if (config.advanced.writeFirstFrameTs) {
        args << QStringLiteral("-write-first-frame-ts") << QStringLiteral("yes");
    }

    const QString scriptPath = config.advanced.postRecordScript.trimmed();
    if (!scriptPath.isEmpty()) {
        const QFileInfo scriptInfo(scriptPath);
        if (!scriptInfo.exists() || !scriptInfo.isFile()) {
            result.error = tr("Post-recording script does not exist: %1").arg(scriptPath);
            return result;
        }
        if (!scriptInfo.isExecutable()) {
            result.error = tr("Post-recording script is not executable (+x): %1").arg(scriptPath);
            return result;
        }
        args << QStringLiteral("-sc") << scriptPath;
    }

    for (const QString &plugin : config.advanced.plugins) {
        const QString trimmedPlugin = plugin.trimmed();
        if (!trimmedPlugin.isEmpty()) {
            args << QStringLiteral("-p") << trimmedPlugin;
        }
    }

    if (!config.advanced.ffmpegOpts.trimmed().isEmpty()) {
        args << QStringLiteral("-ffmpeg-opts") << config.advanced.ffmpegOpts.trimmed();
    }
    if (!config.advanced.ffmpegVideoOpts.trimmed().isEmpty()) {
        args << QStringLiteral("-ffmpeg-video-opts") << config.advanced.ffmpegVideoOpts.trimmed();
    }
    if (!config.advanced.ffmpegAudioOpts.trimmed().isEmpty()) {
        args << QStringLiteral("-ffmpeg-audio-opts") << config.advanced.ffmpegAudioOpts.trimmed();
    }

    if (!options.ipcSocketPath.isEmpty()) {
        if (options.ipcSocketPath.toUtf8().size() >= 107) {
            result.error = tr("IPC socket path exceeds 106 bytes (%1).")
                               .arg(options.ipcSocketPath.toUtf8().size());
            return result;
        }
        args << QStringLiteral("-ipc") << options.ipcSocketPath;
    }

    args << QStringLiteral("-v") << QStringLiteral("no");

    QStringList parsedExtra;
    QString extraErr;
    if (!validateExtraCliArgs(config.advanced.extraCliArgs, &parsedExtra, &extraErr)) {
        result.error = extraErr;
        return result;
    }
    args.append(parsedExtra);

    result.ok = true;
    result.arguments = args;
    return result;
}

} // namespace gsr
