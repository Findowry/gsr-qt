#pragma once

#include "AppConfig.h"
#include "CommandBuilder.h"
#include "GsrInfo.h"

#include <QByteArray>
#include <QElapsedTimer>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QString>
#include <QStringList>
#include <QTemporaryDir>
#include <QTimer>

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>

class QLocalSocket;

namespace gsr {

class RecorderController : public QObject {
    Q_OBJECT

public:
    static constexpr qsizetype kMaxIpcReplyBytes = 64 * 1024;

    enum class State {
        Idle,
        Starting,
        Recording,
        Paused,
        Replaying,
        Stopping
    };
    Q_ENUM(State)

    explicit RecorderController(QObject *parent = nullptr);
    ~RecorderController() override;

    [[nodiscard]] State state() const;
    [[nodiscard]] RecordingMode currentMode() const;
    [[nodiscard]] qint64 elapsedSeconds() const;
    [[nodiscard]] QString ipcSocketPath() const;
    [[nodiscard]] QString binaryPath() const;
    [[nodiscard]] bool isActive() const;
    [[nodiscard]] bool isParallelRecordingActive() const;
    [[nodiscard]] bool hasParallelRecordDir() const;

    void setBinaryPath(const QString &binaryPath);
    void setIpcSocketPathForTesting(const QString &socketPath);
    void setIpcTimeoutMsForTesting(int timeoutMs);
    void setStopEscalationIntervalsForTesting(int sigtermMs, int sigkillMs);

    bool start(const AppConfig &config, const GsrCapabilities &caps, RecordingMode mode);
    void stop();
    void saveReplay(int seconds = 0, std::optional<bool> restartReplay = std::nullopt);
    void setPaused(bool paused);
    void togglePause();
    void toggleParallelRecording();
    void checkStatus();

    [[nodiscard]] static QString decodeExitCode(int exitCode);
    [[nodiscard]] static QString previewIpcSocketPath();

    void sendIpcCommand(const QString &name,
                        const QJsonValue &data,
                        int timeoutMs,
                        std::function<void(bool ok, const QString &replyData, const QString &error)> callback);

signals:
    void stateChanged(gsr::RecorderController::State newState);
    void elapsedSecondsChanged(qint64 seconds);
    void commandPreviewReady(const QString &binaryPath, const QStringList &arguments);
    void replaySaved(const QString &filePath);
    void parallelRecordingChanged(bool active, const QString &savedFilePath);
    void recordingFinished(const QString &filePath, bool success, const QString &message);
    void statusChecked(bool running);
    void logMessage(const QString &line);
    void warningMessage(const QString &message);
    void errorOccurred(const QString &message);

private slots:
    void onProcessStarted();
    void onProcessReadyReadStdout();
    void onProcessReadyReadStderr();
    void onProcessError(QProcess::ProcessError error);
    void onProcessFinished(int exitCode, QProcess::ExitStatus exitStatus);
    void onElapsedTimerTick();

private:
    enum class StopEscalationStage {
        None,
        WaitingSigint,
        WaitingSigterm
    };

    [[nodiscard]] QString generateIpcSocketPath();
    [[nodiscard]] QString activeIpcSocketPath() const;
    [[nodiscard]] bool isInsideParallelDir(const QString &filePath) const;
    bool markPathHandledIfNew(const QString &filePath);
    void resetInFlightFlags();
    void abortActiveIpcSockets();
    void stopEscalationTimers();
    void startStopEscalation(StopEscalationStage stage);
    void setState(State newState);
    void resetTiming();
    void updatePausedTiming(bool paused);
    void cleanupSocketFile();
    void sendStopSignalFallback();
    void sendSaveReplaySignalFallback(int seconds);
    void processOutputLine(const QString &line, bool isStderr);

    QString m_binaryPath = QStringLiteral("gpu-screen-recorder");
    QString m_customTestSocketPath;
    QString m_ipcSocketPath;
    std::unique_ptr<QTemporaryDir> m_privateSocketDir;
    int m_ipcImmediateTimeoutMs = 5000;
    int m_ipcStopTimeoutMs = 4000;
    int m_ipcDeferredTimeoutMs = 30000;
    int m_sigtermEscalationMs = 4000;
    int m_sigkillEscalationMs = 2000;

    QPointer<QProcess> m_process;
    QList<QPointer<QLocalSocket>> m_activeIpcSockets;
    QTimer m_elapsedTimerTick;
    QTimer m_stopEscalationTimer;
    StopEscalationStage m_stopEscalationStage = StopEscalationStage::None;
    QElapsedTimer m_segmentTimer;
    qint64 m_pausedAccumulatedMs = 0;

    quint64 m_sessionGen = 0;
    State m_state = State::Idle;
    RecordingMode m_mode = RecordingMode::Normal;
    QString m_expectedOutputPath;
    QString m_parallelRecordDir;
    QString m_lastSavedFilePath;
    QStringList m_handledSavedPaths;
    QByteArray m_stdoutBuffer;
    QByteArray m_stderrBuffer;
    bool m_parallelRecordingActive = false;
    bool m_hasParallelRecordDir = false;

    bool m_stopInFlight = false;
    bool m_pauseInFlight = false;
    bool m_replaySaveInFlight = false;
    bool m_replayStdoutSeenDuringSave = false;
    bool m_parallelToggleInFlight = false;

    std::int64_t m_nextRequestId = 1;
    std::int64_t m_socketCounter = 0;
};

} // namespace gsr

Q_DECLARE_METATYPE(gsr::RecorderController::State)
