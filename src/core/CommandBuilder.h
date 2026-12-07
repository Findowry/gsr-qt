#pragma once

#include "AppConfig.h"
#include "GsrInfo.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QString>
#include <QStringList>

namespace gsr {

enum class RecordingMode {
    Normal,
    Replay
};

struct BuildOptions {
    RecordingMode mode = RecordingMode::Normal;
    QString ipcSocketPath;
    QDateTime timestamp = QDateTime::currentDateTime();
};

struct BuildResult {
    bool ok = false;
    QStringList arguments;
    QString resolvedOutputPath;
    QStringList warnings;
    QString error;
};

class CommandBuilder {
    Q_DECLARE_TR_FUNCTIONS(gsr::CommandBuilder)

public:
    [[nodiscard]] static QString containerToMuxer(const QString &container);
    [[nodiscard]] static QString containerToExtension(const QString &container);
    [[nodiscard]] static QString formatAudioTrackArg(const AudioTrackConfig &track, bool supportsAppAudio);
    [[nodiscard]] static bool isValidRegionGeometry(const QString &geometry);
    [[nodiscard]] static bool validateExtraCliArgs(const QString &extraArgs,
                                                   QStringList *parsedArgsOut = nullptr,
                                                   QString *errorOut = nullptr);

    [[nodiscard]] static BuildResult build(const AppConfig &config,
                                           const GsrCapabilities &caps,
                                           const BuildOptions &options = {});
};

} // namespace gsr
