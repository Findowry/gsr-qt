#include "RecorderController.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QLocalSocket>
#include <QStandardPaths>

#include <csignal>

namespace gsr {

namespace {

int signalForReplaySeconds(int seconds) {
    if (seconds == 10)
        return SIGRTMIN + 1;
    if (seconds == 30)
        return SIGRTMIN + 2;
    if (seconds == 60)
        return SIGRTMIN + 3;
    if (seconds == 300)
        return SIGRTMIN + 4;
    if (seconds == 600)
        return SIGRTMIN + 5;
    if (seconds == 1800)
        return SIGRTMIN + 6;
    return SIGUSR1;
}

} // namespace

RecorderController::RecorderController(QObject *parent)
    : QObject(parent) {
    m_elapsedTimerTick.setInterval(500);
    connect(&m_elapsedTimerTick, &QTimer::timeout, this, &RecorderController::onElapsedTimerTick);

    m_stopEscalationTimer.setSingleShot(true);
    m_stopEscalationTimer.setInterval(5000);
    connect(&m_stopEscalationTimer, &QTimer::timeout, this, [this]() {
        if (m_process && m_process->state() != QProcess::NotRunning) {
            emit logMessage(QStringLiteral("gpu-screen-recorder did not exit after SIGINT; escalating to SIGTERM."));
            m_process->terminate();
        }
    });
}

RecorderController::~RecorderController() {
    m_elapsedTimerTick.stop();
    m_stopEscalationTimer.stop();

    if (m_process) {
        m_process->disconnect(this);
        if (m_process->state() != QProcess::NotRunning) {
            const qint64 pid = m_process->processId();
            if (pid > 0) {
                ::kill(static_cast<pid_t>(pid), SIGINT);
            }
            if (!m_process->waitForFinished(2000)) {
                m_process->terminate();
                m_process->waitForFinished(500);
            }
        }
        m_process.clear();
    }

    cleanupSocketFile();
}

RecorderController::State RecorderController::state() const {
    return m_state;
}

RecordingMode RecorderController::currentMode() const {
    return m_mode;
}

qint64 RecorderController::elapsedSeconds() const {
    if (m_state == State::Idle || m_state == State::Starting)
        return 0;
    qint64 totalMs = m_pausedAccumulatedMs;
    if (m_state != State::Paused && m_segmentTimer.isValid()) {
        totalMs += m_segmentTimer.elapsed();
    }
    return totalMs / 1000;
}

QString RecorderController::ipcSocketPath() const {
    return activeIpcSocketPath();
}

QString RecorderController::binaryPath() const {
    return m_binaryPath;
}

bool RecorderController::isActive() const {
    return m_state != State::Idle;
}

bool RecorderController::isParallelRecordingActive() const {
    return m_parallelRecordingActive;
}

bool RecorderController::hasParallelRecordDir() const {
    return m_hasParallelRecordDir;
}

void RecorderController::setBinaryPath(const QString &binaryPath) {
    if (!binaryPath.trimmed().isEmpty()) {
        m_binaryPath = binaryPath.trimmed();
    }
}

void RecorderController::setIpcSocketPathForTesting(const QString &socketPath) {
    m_customTestSocketPath = socketPath;
}

void RecorderController::setIpcTimeoutMsForTesting(int timeoutMs) {
    const int clamped = qMax(50, timeoutMs);
    m_ipcImmediateTimeoutMs = clamped;
    m_ipcDeferredTimeoutMs = clamped;
}

QString RecorderController::generateIpcSocketPath() {
    ++m_socketCounter;
    const qint64 pid = QCoreApplication::applicationPid();
    const QString suffix = QStringLiteral("gsr-qt-%1-%2.sock").arg(pid).arg(m_socketCounter);

    QString runtimeDir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (!runtimeDir.isEmpty()) {
        const QString candidate = QDir::cleanPath(runtimeDir) + QLatin1Char('/') + suffix;
        if (candidate.toUtf8().size() < 107) {
            return candidate;
        }
    }

    const QString tempCandidate = QDir::cleanPath(QDir::tempPath()) + QLatin1Char('/') + suffix;
    if (tempCandidate.toUtf8().size() < 107) {
        return tempCandidate;
    }

    return QStringLiteral("/tmp/") + suffix;
}

QString RecorderController::activeIpcSocketPath() const {
    if (!m_customTestSocketPath.isEmpty())
        return m_customTestSocketPath;
    return m_ipcSocketPath;
}

void RecorderController::cleanupSocketFile() {
    if (m_customTestSocketPath.isEmpty() && !m_ipcSocketPath.isEmpty()) {
        QFile::remove(m_ipcSocketPath);
        m_ipcSocketPath.clear();
    }
}

void RecorderController::setState(State newState) {
    if (m_state == newState)
        return;
    m_state = newState;
    emit stateChanged(m_state);
}

void RecorderController::resetTiming() {
    m_pausedAccumulatedMs = 0;
    m_segmentTimer.invalidate();
    m_elapsedTimerTick.stop();
    emit elapsedSecondsChanged(0);
}

void RecorderController::updatePausedTiming(bool paused) {
    if (paused) {
        if (m_segmentTimer.isValid()) {
            m_pausedAccumulatedMs += m_segmentTimer.elapsed();
            m_segmentTimer.invalidate();
        }
        setState(State::Paused);
    } else {
        m_segmentTimer.restart();
        setState(State::Recording);
    }
    emit elapsedSecondsChanged(elapsedSeconds());
}

bool RecorderController::start(const AppConfig &config, const GsrCapabilities &caps, RecordingMode mode) {
    if (isActive()) {
        emit errorOccurred(QStringLiteral("A recording or replay session is already running."));
        return false;
    }

    cleanupSocketFile();
    if (m_customTestSocketPath.isEmpty()) {
        m_ipcSocketPath = generateIpcSocketPath();
    }
    const QString sockPath = activeIpcSocketPath();
    if (m_customTestSocketPath.isEmpty() && QFile::exists(sockPath)) {
        QFile::remove(sockPath);
    }

    BuildOptions opts;
    opts.mode = mode;
    opts.ipcSocketPath = sockPath;
    opts.timestamp = QDateTime::currentDateTime();

    const BuildResult built = CommandBuilder::build(config, caps, opts);
    if (!built.ok) {
        cleanupSocketFile();
        emit errorOccurred(built.error);
        return false;
    }

    for (const QString &warn : built.warnings) {
        emit warningMessage(warn);
        emit logMessage(QStringLiteral("Warning: ") + warn);
    }

    if (mode == RecordingMode::Normal) {
        const QFileInfo outInfo(built.resolvedOutputPath);
        if (!QDir().mkpath(outInfo.dir().absolutePath())) {
            cleanupSocketFile();
            emit errorOccurred(QStringLiteral("Failed to create output directory: %1").arg(outInfo.dir().absolutePath()));
            return false;
        }
    } else {
        if (!QDir().mkpath(built.resolvedOutputPath)) {
            cleanupSocketFile();
            emit errorOccurred(QStringLiteral("Failed to create replay directory: %1").arg(built.resolvedOutputPath));
            return false;
        }
        const QString parallelDir = config.replay.parallelRecordDir.trimmed();
        if (!parallelDir.isEmpty() && !QDir().mkpath(parallelDir)) {
            cleanupSocketFile();
            emit errorOccurred(QStringLiteral("Failed to create parallel recording directory: %1").arg(parallelDir));
            return false;
        }
    }

    m_mode = mode;
    m_expectedOutputPath = built.resolvedOutputPath;
    m_lastSavedFilePath.clear();
    m_lastIpcReplayPath.clear();
    m_lastIpcParallelPath.clear();
    m_stdoutBuffer.clear();
    m_stderrBuffer.clear();
    m_stopRequestedByUser = false;
    m_parallelRecordingActive = false;
    m_hasParallelRecordDir = (mode == RecordingMode::Replay && !config.replay.parallelRecordDir.trimmed().isEmpty());

    auto *proc = new QProcess(this);
    proc->setProcessChannelMode(QProcess::SeparateChannels);
    m_process = proc;

    connect(proc, &QProcess::started, this, &RecorderController::onProcessStarted);
    connect(proc, &QProcess::readyReadStandardOutput, this, &RecorderController::onProcessReadyReadStdout);
    connect(proc, &QProcess::readyReadStandardError, this, &RecorderController::onProcessReadyReadStderr);
    connect(proc, &QProcess::errorOccurred, this, &RecorderController::onProcessError);
    connect(proc, &QProcess::finished, this, &RecorderController::onProcessFinished);

    emit commandPreviewReady(m_binaryPath, built.arguments);
    emit logMessage(QStringLiteral("Starting: %1 %2").arg(m_binaryPath, built.arguments.join(QLatin1Char(' '))));

    setState(State::Starting);
    proc->start(m_binaryPath, built.arguments);
    return true;
}

void RecorderController::stop() {
    if (!m_process || m_process->state() == QProcess::NotRunning) {
        return;
    }

    m_stopRequestedByUser = true;
    setState(State::Stopping);

    sendIpcCommand(
        QStringLiteral("stop"),
        QJsonValue(),
        m_ipcDeferredTimeoutMs,
        [this](bool ok, const QString &replyData, const QString &error) {
            if (ok) {
                if (!replyData.isEmpty()) {
                    m_lastSavedFilePath = replyData;
                }
                if (m_process && m_process->state() != QProcess::NotRunning) {
                    m_stopEscalationTimer.start();
                }
                return;
            }

            emit logMessage(QStringLiteral("IPC stop failed (%1); falling back to SIGINT.").arg(error));
            sendStopSignalFallback();
        });
}

void RecorderController::saveReplay(int seconds, std::optional<bool> restartReplay) {
    if (m_process && m_mode != RecordingMode::Replay) {
        emit errorOccurred(QStringLiteral("Replay save is only available in Replay mode."));
        return;
    }

    QJsonValue data;
    if (seconds > 0 || restartReplay.has_value()) {
        QJsonObject obj;
        if (seconds > 0) {
            obj.insert(QStringLiteral("seconds"), seconds);
        }
        if (restartReplay.has_value()) {
            obj.insert(QStringLiteral("restart-replay"), *restartReplay);
        }
        data = obj;
    }

    sendIpcCommand(
        QStringLiteral("save-replay"),
        data,
        m_ipcDeferredTimeoutMs,
        [this, seconds](bool ok, const QString &replyData, const QString &error) {
            if (ok) {
                if (!replyData.isEmpty()) {
                    m_lastIpcReplayPath = replyData;
                    emit replaySaved(replyData);
                } else {
                    emit replaySaved(m_expectedOutputPath);
                }
                return;
            }

            emit logMessage(QStringLiteral("IPC save-replay failed (%1); falling back to signal.").arg(error));
            sendSaveReplaySignalFallback(seconds);
        });
}

void RecorderController::setPaused(bool paused) {
    if (m_process && m_mode != RecordingMode::Normal) {
        emit errorOccurred(QStringLiteral("Pause is only supported in Normal recording mode."));
        return;
    }

    sendIpcCommand(
        QStringLiteral("set-paused"),
        QJsonValue(paused),
        m_ipcImmediateTimeoutMs,
        [this, paused](bool ok, const QString &, const QString &error) {
            if (ok) {
                if (m_process) {
                    updatePausedTiming(paused);
                }
                return;
            }

            emit logMessage(QStringLiteral("IPC set-paused failed (%1); falling back to SIGUSR2.").arg(error));
            if (m_process && m_process->state() != QProcess::NotRunning) {
                const bool currentlyPaused = (m_state == State::Paused);
                if (currentlyPaused != paused) {
                    const qint64 pid = m_process->processId();
                    if (pid > 0) {
                        ::kill(static_cast<pid_t>(pid), SIGUSR2);
                    }
                    updatePausedTiming(paused);
                }
            }
        });
}

void RecorderController::togglePause() {
    setPaused(m_state != State::Paused);
}

void RecorderController::toggleParallelRecording() {
    if (m_process && (m_state != State::Replaying || !m_hasParallelRecordDir)) {
        emit errorOccurred(
            QStringLiteral("Parallel recording (-ro) requires active Replay mode with a configured -ro directory."));
        return;
    }

    if (!m_parallelRecordingActive) {
        sendIpcCommand(
            QStringLiteral("start-replay-recording"),
            QJsonValue(),
            m_ipcImmediateTimeoutMs,
            [this](bool ok, const QString &, const QString &error) {
                if (ok) {
                    m_parallelRecordingActive = true;
                    emit parallelRecordingChanged(true, QString());
                    return;
                }

                emit logMessage(QStringLiteral("IPC start-replay-recording failed (%1); falling back to SIGRTMIN.").arg(error));
                if (m_process && m_process->state() != QProcess::NotRunning) {
                    const qint64 pid = m_process->processId();
                    if (pid > 0) {
                        ::kill(static_cast<pid_t>(pid), SIGRTMIN);
                    }
                    m_parallelRecordingActive = true;
                    emit parallelRecordingChanged(true, QString());
                }
            });
    } else {
        sendIpcCommand(
            QStringLiteral("stop-replay-recording"),
            QJsonValue(),
            m_ipcDeferredTimeoutMs,
            [this](bool ok, const QString &replyData, const QString &error) {
                if (ok) {
                    m_parallelRecordingActive = false;
                    m_lastIpcParallelPath = replyData;
                    emit parallelRecordingChanged(false, replyData);
                    return;
                }

                emit logMessage(QStringLiteral("IPC stop-replay-recording failed (%1); falling back to SIGRTMIN.").arg(error));
                if (m_process && m_process->state() != QProcess::NotRunning) {
                    const qint64 pid = m_process->processId();
                    if (pid > 0) {
                        ::kill(static_cast<pid_t>(pid), SIGRTMIN);
                    }
                    m_parallelRecordingActive = false;
                    emit parallelRecordingChanged(false, QString());
                }
            });
    }
}

void RecorderController::checkStatus() {
    const QString sockPath = activeIpcSocketPath();
    if (sockPath.isEmpty()) {
        emit statusChecked(false);
        return;
    }

    auto *socket = new QLocalSocket(this);
    auto *timeout = new QTimer(socket);
    timeout->setSingleShot(true);
    timeout->setInterval(1500);

    auto finish = [this, socket, timeout](bool running) {
        timeout->stop();
        socket->disconnect(this);
        if (socket->state() != QLocalSocket::UnconnectedState) {
            socket->abort();
        }
        socket->deleteLater();
        emit statusChecked(running);
    };

    connect(timeout, &QTimer::timeout, this, [finish]() {
        finish(false);
    });

    connect(socket, &QLocalSocket::connected, this, [finish]() {
        finish(true);
    });

    connect(socket, &QLocalSocket::errorOccurred, this, [finish](QLocalSocket::LocalSocketError) {
        finish(false);
    });

    timeout->start();
    socket->connectToServer(sockPath);
}

void RecorderController::sendIpcCommand(
    const QString &name,
    const QJsonValue &data,
    int timeoutMs,
    std::function<void(bool ok, const QString &replyData, const QString &error)> callback) {
    const QString sockPath = activeIpcSocketPath();
    if (sockPath.isEmpty()) {
        if (callback) {
            callback(false, QString(), QStringLiteral("No IPC socket path configured"));
        }
        return;
    }

    const std::int64_t reqId = m_nextRequestId++;
    QJsonObject reqObj;
    reqObj.insert(QStringLiteral("id"), static_cast<qint64>(reqId));
    reqObj.insert(QStringLiteral("name"), name);
    if (!data.isUndefined() && !data.isNull()) {
        reqObj.insert(QStringLiteral("data"), data);
    }

    const QByteArray payload = QJsonDocument(reqObj).toJson(QJsonDocument::Compact) + '\n';

    auto *socket = new QLocalSocket(this);
    auto *timer = new QTimer(socket);
    timer->setSingleShot(true);
    timer->setInterval(qMax(50, timeoutMs));

    struct SharedState {
        QByteArray recvBuffer;
        bool finished = false;
    };
    auto shared = std::make_shared<SharedState>();

    auto complete = [socket, timer, shared, cb = std::move(callback)](bool ok, const QString &replyData, const QString &error) mutable {
        if (shared->finished)
            return;
        shared->finished = true;
        timer->stop();
        socket->disconnect();
        if (socket->state() != QLocalSocket::UnconnectedState) {
            socket->abort();
        }
        socket->deleteLater();
        if (cb) {
            cb(ok, replyData, error);
        }
    };

    connect(timer, &QTimer::timeout, this, [complete]() mutable {
        complete(false, QString(), QStringLiteral("IPC request timed out"));
    });

    connect(socket, &QLocalSocket::errorOccurred, this, [socket, complete](QLocalSocket::LocalSocketError) mutable {
        complete(false, QString(), socket->errorString());
    });

    connect(socket, &QLocalSocket::connected, this, [socket, payload, complete]() mutable {
        if (socket->write(payload) == -1) {
            complete(false, QString(), socket->errorString());
            return;
        }
        socket->flush();
    });

    connect(socket, &QLocalSocket::readyRead, this, [socket, reqId, shared, complete]() mutable {
        shared->recvBuffer.append(socket->readAll());
        const qsizetype nlPos = shared->recvBuffer.indexOf('\n');
        if (nlPos < 0)
            return;

        const QByteArray line = shared->recvBuffer.left(nlPos).trimmed();
        QJsonParseError parseError;
        const QJsonDocument doc = QJsonDocument::fromJson(line, &parseError);
        if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
            complete(false, QString(), QStringLiteral("Invalid JSON reply from IPC server"));
            return;
        }

        const QJsonObject obj = doc.object();
        const std::int64_t replyId = static_cast<std::int64_t>(obj.value(QStringLiteral("id")).toInteger(-1));
        if (replyId != reqId) {
            complete(false, QString(), QStringLiteral("Mismatched IPC reply id"));
            return;
        }

        const QString resultStr = obj.value(QStringLiteral("result")).toString();
        const QString dataStr = obj.value(QStringLiteral("data")).toString();
        if (resultStr == QLatin1String("ok")) {
            complete(true, dataStr, QString());
        } else {
            complete(false, QString(), dataStr.isEmpty() ? QStringLiteral("IPC command returned error") : dataStr);
        }
    });

    timer->start();
    socket->connectToServer(sockPath);
}

void RecorderController::sendStopSignalFallback() {
    if (!m_process || m_process->state() == QProcess::NotRunning)
        return;

    const qint64 pid = m_process->processId();
    if (pid > 0) {
        ::kill(static_cast<pid_t>(pid), SIGINT);
        m_stopEscalationTimer.start();
    } else {
        m_process->terminate();
    }
}

void RecorderController::sendSaveReplaySignalFallback(int seconds) {
    if (!m_process || m_process->state() == QProcess::NotRunning)
        return;

    const qint64 pid = m_process->processId();
    if (pid <= 0)
        return;

    const int sig = signalForReplaySeconds(seconds);
    if (seconds > 0 && sig == SIGUSR1) {
        emit warningMessage(
            QStringLiteral("Requested %1s replay duration has no dedicated POSIX signal; saving full buffer via SIGUSR1.")
                .arg(seconds));
    }
    ::kill(static_cast<pid_t>(pid), sig);
}

void RecorderController::onProcessStarted() {
    m_pausedAccumulatedMs = 0;
    m_segmentTimer.restart();
    m_elapsedTimerTick.start();
    setState(m_mode == RecordingMode::Replay ? State::Replaying : State::Recording);
    emit elapsedSecondsChanged(0);
}

void RecorderController::onProcessReadyReadStdout() {
    if (!m_process)
        return;
    m_stdoutBuffer.append(QString::fromUtf8(m_process->readAllStandardOutput()));
    qsizetype idx = -1;
    while ((idx = m_stdoutBuffer.indexOf(QLatin1Char('\n'))) >= 0) {
        const QString line = m_stdoutBuffer.left(idx).trimmed();
        m_stdoutBuffer.remove(0, idx + 1);
        if (!line.isEmpty()) {
            processOutputLine(line, false);
        }
    }
}

void RecorderController::onProcessReadyReadStderr() {
    if (!m_process)
        return;
    m_stderrBuffer.append(QString::fromUtf8(m_process->readAllStandardError()));
    qsizetype idx = -1;
    while ((idx = m_stderrBuffer.indexOf(QLatin1Char('\n'))) >= 0) {
        const QString line = m_stderrBuffer.left(idx).trimmed();
        m_stderrBuffer.remove(0, idx + 1);
        if (!line.isEmpty()) {
            processOutputLine(line, true);
        }
    }
}

void RecorderController::processOutputLine(const QString &line, bool isStderr) {
    emit logMessage(line);

    if (line.startsWith(QLatin1String("gsr error:"))) {
        emit errorOccurred(line.mid(10).trimmed());
        return;
    }

    if (!isStderr && line.startsWith(QLatin1Char('/'))) {
        m_lastSavedFilePath = line;
        if (m_mode == RecordingMode::Replay &&
            line != m_lastIpcReplayPath &&
            line != m_lastIpcParallelPath) {
            emit replaySaved(line);
        }
    }
}

void RecorderController::onProcessError(QProcess::ProcessError error) {
    if (error == QProcess::FailedToStart) {
        m_stopEscalationTimer.stop();
        resetTiming();
        const QString msg = m_process
            ? QStringLiteral("Failed to launch '%1': %2").arg(m_binaryPath, m_process->errorString())
            : QStringLiteral("Failed to launch '%1'.").arg(m_binaryPath);
        if (m_process) {
            m_process->deleteLater();
            m_process.clear();
        }
        cleanupSocketFile();
        if (m_parallelRecordingActive) {
        m_parallelRecordingActive = false;
        emit parallelRecordingChanged(false, QString());
    }

    setState(State::Idle);
        emit errorOccurred(msg);
        emit recordingFinished(QString(), false, msg);
    }
}

void RecorderController::onProcessFinished(int exitCode, QProcess::ExitStatus exitStatus) {
    m_stopEscalationTimer.stop();

    if (!m_stdoutBuffer.trimmed().isEmpty()) {
        processOutputLine(m_stdoutBuffer.trimmed(), false);
        m_stdoutBuffer.clear();
    }
    if (!m_stderrBuffer.trimmed().isEmpty()) {
        processOutputLine(m_stderrBuffer.trimmed(), true);
        m_stderrBuffer.clear();
    }

    resetTiming();

    if (m_process) {
        m_process->deleteLater();
        m_process.clear();
    }
    cleanupSocketFile();

    const RecordingMode finishedMode = m_mode;
    const QString savedPath = !m_lastSavedFilePath.isEmpty()
        ? m_lastSavedFilePath
        : (finishedMode == RecordingMode::Normal ? m_expectedOutputPath : QString());

    if (m_parallelRecordingActive) {
        m_parallelRecordingActive = false;
        emit parallelRecordingChanged(false, QString());
    }

    setState(State::Idle);

    if (exitStatus == QProcess::NormalExit && exitCode == 0) {
        const QString msg = (finishedMode == RecordingMode::Normal)
            ? QStringLiteral("Recording saved to %1").arg(savedPath)
            : QStringLiteral("Replay buffer stopped.");
        emit recordingFinished(savedPath, true, msg);
        return;
    }

    if (exitStatus == QProcess::NormalExit && exitCode == 60) {
        emit recordingFinished(QString(), false, QStringLiteral("Desktop portal capture was canceled by the user."));
        return;
    }

    const QString errMsg = (exitStatus == QProcess::CrashExit)
        ? QStringLiteral("gpu-screen-recorder crashed unexpectedly.")
        : decodeExitCode(exitCode);

    emit errorOccurred(errMsg);
    emit recordingFinished(QString(), false, errMsg);
}

void RecorderController::onElapsedTimerTick() {
    emit elapsedSecondsChanged(elapsedSeconds());
}

QString RecorderController::decodeExitCode(int exitCode) {
    switch (exitCode) {
    case 0:
        return QStringLiteral("Success");
    case 1:
        return QStringLiteral("Invalid arguments or generic error (exit code 1).");
    case 2:
        return QStringLiteral("Feature unsupported on this system (exit code 2).");
    case 3:
        return QStringLiteral("Screen capture failed (exit code 3).");
    case 10:
        return QStringLiteral("pkexec / polkit authentication failed or is unavailable (exit code 10).");
    case 11:
        return QStringLiteral("Video codec query failed (exit code 11).");
    case 22:
        return QStringLiteral("OpenGL / EGL initialization failed (exit code 22).");
    case 50:
        return QStringLiteral("Selected audio device was not found (exit code 50).");
    case 51:
        return QStringLiteral("Selected monitor or capture region was not found (exit code 51).");
    case 52:
        return QStringLiteral("No supported video codec is available (exit code 52).");
    case 53:
        return QStringLiteral("Video resolution exceeds the maximum supported by the codec (exit code 53).");
    case 54:
        return QStringLiteral("Selected video codec is unsupported (exit code 54).");
    case 60:
        return QStringLiteral("Desktop portal capture was canceled by the user (exit code 60).");
    default:
        return QStringLiteral("gpu-screen-recorder exited with code %1.").arg(exitCode);
    }
}

} // namespace gsr
