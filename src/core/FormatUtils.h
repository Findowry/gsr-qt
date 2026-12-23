#pragma once

#include <QString>
#include <QStringList>
#include <QtGlobal>

#include <cmath>

namespace gsr {

[[nodiscard]] inline QString formatDuration(qint64 seconds) {
    const qint64 clamped = qMax<qint64>(0, seconds);
    const qint64 hrs = clamped / 3600;
    const qint64 mins = (clamped % 3600) / 60;
    const qint64 secs = clamped % 60;
    return QStringLiteral("%1:%2:%3")
        .arg(hrs, 2, 10, QLatin1Char('0'))
        .arg(mins, 2, 10, QLatin1Char('0'))
        .arg(secs, 2, 10, QLatin1Char('0'));
}

[[nodiscard]] inline QString shellQuoteArg(const QString &arg) {
    if (arg.isEmpty()) {
        return QStringLiteral("''");
    }

    bool needsQuote = false;
    for (const QChar ch : arg) {
        const ushort u = ch.unicode();
        const bool safeAscii =
            (u >= 'a' && u <= 'z') ||
            (u >= 'A' && u <= 'Z') ||
            (u >= '0' && u <= '9') ||
            u == '/' || u == '.' || u == '_' || u == '-' || u == '+' || u == ':' || u == ',' || u == '@';
        if (!safeAscii) {
            needsQuote = true;
            break;
        }
    }

    if (!needsQuote) {
        return arg;
    }

    QString escaped = arg;
    escaped.replace(QLatin1Char('\''), QStringLiteral("'\\''"));
    return QLatin1Char('\'') + escaped + QLatin1Char('\'');
}

[[nodiscard]] inline QString formatShellCommand(const QString &program, const QStringList &arguments) {
    QStringList parts;
    parts.reserve(arguments.size() + 1);
    parts.append(shellQuoteArg(program));
    for (const QString &arg : arguments) {
        parts.append(shellQuoteArg(arg));
    }
    return parts.join(QLatin1Char(' '));
}

[[nodiscard]] inline QStringList redactSensitiveArgs(const QStringList &arguments) {
    QStringList redacted;
    redacted.reserve(arguments.size());
    bool maskNext = false;
    for (const QString &arg : arguments) {
        if (maskNext) {
            redacted.append(QStringLiteral("***"));
            maskNext = false;
            continue;
        }
        if (arg == QLatin1String("-auth")) {
            redacted.append(arg);
            maskNext = true;
        } else if (arg.startsWith(QLatin1String("-auth="))) {
            redacted.append(QStringLiteral("-auth=***"));
        } else {
            redacted.append(arg);
        }
    }
    return redacted;
}

[[nodiscard]] inline QStringList extractAuthTokenToEnv(const QStringList &arguments,
                                                       QString *authTokenOut) {
    QStringList sanitized;
    sanitized.reserve(arguments.size());
    if (authTokenOut) {
        authTokenOut->clear();
    }

    for (qsizetype i = 0; i < arguments.size(); ++i) {
        const QString &arg = arguments.at(i);
        if (arg == QLatin1String("-auth") && i + 1 < arguments.size()) {
            if (authTokenOut) {
                *authTokenOut = arguments.at(i + 1);
            }
            ++i;
        } else if (arg.startsWith(QLatin1String("-auth="))) {
            if (authTokenOut) {
                *authTokenOut = arg.mid(6);
            }
        } else {
            sanitized.append(arg);
        }
    }
    return sanitized;
}

[[nodiscard]] inline QString formatRedactedShellCommand(const QString &program, const QStringList &arguments) {
    return formatShellCommand(program, redactSensitiveArgs(arguments));
}

struct ReplayRamEstimate {
    bool usesDisk = false;
    bool exact = false;
    double megabytes = 0.0;
};

[[nodiscard]] inline ReplayRamEstimate estimateReplayRamUsage(
    const QString &storage,
    int bufferSeconds,
    const QString &bitrateMode,
    int cbrBitrateKbps,
    const QString &qualityPreset,
    int width,
    int height,
    int fps,
    int audioTrackCount = 1,
    int audioBitrateKbps = 0) {
    ReplayRamEstimate est;
    if (storage == QLatin1String("disk")) {
        est.usesDisk = true;
        est.exact = false;
        est.megabytes = 0.0;
        return est;
    }

    const int secs = qMax(1, bufferSeconds);
    if (bitrateMode == QLatin1String("cbr")) {
        est.usesDisk = false;
        est.exact = true;
        const double kilobytes = static_cast<double>(qMax(1, cbrBitrateKbps)) * static_cast<double>(secs) / 8.0;
        est.megabytes = kilobytes / 1024.0;
        return est;
    }

    est.usesDisk = false;
    est.exact = false;

    const int effW = width > 0 ? width : 1920;
    const int effH = height > 0 ? height : 1080;
    const int effFps = qMax(1, fps);

    double base1080p60Kbps = 22000.0;
    if (qualityPreset == QLatin1String("medium")) {
        base1080p60Kbps = 8000.0;
    } else if (qualityPreset == QLatin1String("high")) {
        base1080p60Kbps = 14000.0;
    } else if (qualityPreset == QLatin1String("ultra")) {
        base1080p60Kbps = 35000.0;
    }

    const double pixelScale = (static_cast<double>(effW) * static_cast<double>(effH)) / (1920.0 * 1080.0);
    const double fpsScale = std::pow(static_cast<double>(effFps) / 60.0, 0.75);
    const double videoKbps = base1080p60Kbps * pixelScale * fpsScale;

    const double perTrackAudioKbps = audioBitrateKbps > 0 ? static_cast<double>(audioBitrateKbps) : 128.0;
    const double audioKbps = qMax(0, audioTrackCount) * perTrackAudioKbps;

    const double totalKilobytes = (videoKbps + audioKbps) * static_cast<double>(secs) / 8.0;
    est.megabytes = totalKilobytes / 1024.0;
    return est;
}

[[nodiscard]] inline QString formatMegabytes(double megabytes) {
    if (megabytes >= 1024.0) {
        return QStringLiteral("%1 GB").arg(megabytes / 1024.0, 0, 'f', 2);
    }
    return QStringLiteral("%1 MB").arg(megabytes, 0, 'f', megabytes >= 100.0 ? 0 : 1);
}

} // namespace gsr
