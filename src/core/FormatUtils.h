#pragma once

#include <QString>
#include <QStringList>
#include <QtGlobal>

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

} // namespace gsr
