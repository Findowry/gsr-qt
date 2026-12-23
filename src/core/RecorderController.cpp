#include "RecorderController.h"

#include "FormatUtils.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QLocalSocket>
#include <QProcessEnvironment>
#include <QStandardPaths>

#include <cerrno>
#include <csignal>
#include <cstring>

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

QString errnoString(int errNum) {
    return QString::fromLocal8Bit(std::strerror(errNum));
}

QString normalizePathForPrefix(const QString &path) {
    if (path.isEmpty())
        return {};
    const QFileInfo fi(path);
    const QString canon = fi.canonicalFilePath();
    if (!canon.isEmpty()) {
        return QDir::cleanPath(canon);
    }
    const QFileInfo dirInfo(fi.dir().absolutePath());
    const QString canonDir = dirInfo.canonicalFilePath();
    if (!canonDir.isEmpty()) {
        return QDir::cleanPath(canonDir + QLatin1Char('/') + fi.fileName());
    }
    return QDir::cleanPath(fi.absoluteFilePath());
}

} // namespace

RecorderController::RecorderController(QObject *parent)
    : QObject(parent) {
    m_elapsedTimerTick.setInterval(500);
    connect(&m_elapsedTimerTick, &QTimer::timeout, this, &RecorderController::onElapsedTimerTick);

    m_stopEscalationTimer.setSingleShot(true);
    connect(&m_stopEscalationTimer, &QTimer::timeout, this, [this]() {
        if (!m_process || m_process->state() == QProcess::NotRunning) {
            m_stopEscalationStage = StopEscalationStage::None;
            return;
        }
        if (m_stopEscalationStage == StopEscalationStage::WaitingSigint) {
            emit logMessage(tr("gpu-screen-recorder did not exit after SIGINT; escalating to SIGTERM."));
            m_process->terminate();
            startStopEscalation(StopEscalationStage::WaitingSigterm);
        } else if (m_stopEscalationStage == StopEscalationStage::WaitingSigterm) {
            emit logMessage(tr("gpu-screen-recorder did not exit after SIGTERM; forcing termination with SIGKILL."));
            m_stopEscalationStage = StopEscalationStage::None;
            m_process->kill();
        }
    });
}

RecorderController::~RecorderController() {
    ++m_sessionGen;
    m_elapsedTimerTick.stop();
    stopEscalationTimers();
    abortActiveIpcSockets();

    if (m_process) {
        m_process->disconnect(this);
        if (m_process->state() != QProcess::NotRunning) {
            const qint64 pid = m_process->processId();
            if (pid > 0) {
                ::kill(static_cast<pid_t>(pid), SIGINT);
            }
            if (!m_process->waitForFinished(2000)) {
                m_process->terminate();
                if (!m_process->waitForFinished(500)) {
                    m_process->kill();
                    m_process->waitForFinished(500);
                }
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
    m_ipcStopTimeoutMs = clamped;
    m_ipcDeferredTimeoutMs = clamped;
}

void RecorderController::setStopEscalationIntervalsForTesting(int sigtermMs, int sigkillMs) {
    m_sigtermEscalationMs = qMax(50, sigtermMs);
    m_sigkillEscalationMs = qMax(50, sigkillMs);
}

QString RecorderController::previewIpcSocketPath() {
    const QString suffix = QStringLiteral("gsr-qt.sock");
    const QString runtimeDir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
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

QString RecorderController::generateIpcSocketPath() {
    ++m_socketCounter;
    const qint64 pid = QCoreApplication::applicationPid();
    const QString suffix = QStringLiteral("gsr-qt-%1-%2.sock").arg(pid).arg(m_socketCounter);

    const QString runtimeDir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (!runtimeDir.isEmpty()) {
        const QString candidate = QDir::cleanPath(runtimeDir) + QLatin1Char('/') + suffix;
        if (candidate.toUtf8().size() < 107) {
            return candidate;
        }
    }

    auto ensurePrivateDir = [&](const QString &baseDir) -> QString {
        if (!m_privateSocketDir || !m_privateSocketDir->isValid()) {
            m_privateSocketDir = std::make_unique<QTemporaryDir>(
                QDir::cleanPath(baseDir) + QStringLiteral("/gsr-qt-XXXXXX"));
            if (m_privateSocketDir->isValid()) {
                QFile::setPermissions(
                    m_privateSocketDir->path(),
                    QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
            }
        }
        return (m_privateSocketDir && m_privateSocketDir->isValid())
            ? m_privateSocketDir->path()
            : QString();
    };

    const QString privateTempDir = ensurePrivateDir(QDir::tempPath());
    if (!privateTempDir.isEmpty()) {
        const QString tempCandidate = QDir::cleanPath(privateTempDir) + QLatin1Char('/') + suffix;
        if (tempCandidate.toUtf8().size() < 107) {
            return tempCandidate;
        }
    }

    m_privateSocketDir.reset();
    const QString fallbackPrivateDir = ensurePrivateDir(QStringLiteral("/tmp"));
    if (!fallbackPrivateDir.isEmpty()) {
        return QDir::cleanPath(fallbackPrivateDir) + QLatin1Char('/') + suffix;
    }

    return QStringLiteral("/tmp/") + suffix;
}

QString RecorderController::activeIpcSocketPath() const {
    if (!m_customTestSocketPath.isEmpty())
        return m_customTestSocketPath;
    return m_ipcSocketPath;
}

bool RecorderController::isInsideParallelDir(const QString &filePath) const {
    if (m_parallelRecordDir.isEmpty() || filePath.isEmpty())
        return false;
    const QString cleanFile = normalizePathForPrefix(filePath);
    const QString cleanDir = normalizePathForPrefix(m_parallelRecordDir);
    if (cleanFile.isEmpty() || cleanDir.isEmpty())
        return false;
    const QString prefix = cleanDir.endsWith(QLatin1Char('/'))
        ? cleanDir
        : (cleanDir + QLatin1Char('/'));
    return cleanFile.startsWith(prefix);
}

bool RecorderController::markPathHandledIfNew(const QString &filePath) {
    if (filePath.isEmpty())
        return false;
    if (m_handledSavedPaths.contains(filePath))
        return false;
    m_handledSavedPaths.append(filePath);
    if (m_handledSavedPaths.size() > 32) {
        m_handledSavedPaths.removeFirst();
    }
    return true;
}

void RecorderController::resetInFlightFlags() {
    m_stopInFlight = false;
    m_pauseInFlight = false;
    m_replaySaveInFlight = false;
    m_replayStdoutSeenDuringSave = false;
    m_parallelToggleInFlight = false;
}

void RecorderController::abortActiveIpcSockets() {
    const QList<QPointer<QLocalSocket>> sockets = std::move(m_activeIpcSockets);
    m_activeIpcSockets.clear();
    for (const QPointer<QLocalSocket> &sock : sockets) {
        if (!sock)
            continue;
        for (QTimer *childTimer : sock->findChildren<QTimer *>()) {
            childTimer->stop();
            childTimer->disconnect();
        }
        sock->disconnect();
        if (sock->state() != QLocalSocket::UnconnectedState) {
            sock->abort();
        }
        sock->deleteLater();
    }
}

void RecorderController::stopEscalationTimers() {
    m_stopEscalationTimer.stop();
    m_stopEscalationStage = StopEscalationStage::None;
}

void RecorderController::startStopEscalation(StopEscalationStage stage) {
    m_stopEscalationStage = stage;
    if (stage == StopEscalationStage::WaitingSigint) {
        m_stopEscalationTimer.start(m_sigtermEscalationMs);
    } else if (stage == StopEscalationStage::WaitingSigterm) {
        m_stopEscalationTimer.start(m_sigkillEscalationMs);
    } else {
        m_stopEscalationTimer.stop();
    }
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
        emit errorOccurred(tr("A recording or replay session is already running."));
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
    }

    if (mode == RecordingMode::Normal) {
        const QFileInfo outInfo(built.resolvedOutputPath);
        if (!QDir().mkpath(outInfo.dir().absolutePath())) {
            cleanupSocketFile();
            emit errorOccurred(tr("Failed to create output directory: %1").arg(outInfo.dir().absolutePath()));
            return false;
        }
    } else {
        if (!QDir().mkpath(built.resolvedOutputPath)) {
            cleanupSocketFile();
            emit errorOccurred(tr("Failed to create replay directory: %1").arg(built.resolvedOutputPath));
            return false;
        }
        const QString parallelDir = config.replay.parallelRecordDir.trimmed();
        if (!parallelDir.isEmpty() && !QDir().mkpath(parallelDir)) {
            cleanupSocketFile();
            emit errorOccurred(tr("Failed to create parallel recording directory: %1").arg(parallelDir));
            return false;
        }
    }

    ++m_sessionGen;
    abortActiveIpcSockets();
    stopEscalationTimers();

    m_mode = mode;
    m_expectedOutputPath = built.resolvedOutputPath;
    m_parallelRecordDir = (mode == RecordingMode::Replay && !config.replay.parallelRecordDir.trimmed().isEmpty())
        ? QDir::cleanPath(config.replay.parallelRecordDir.trimmed())
        : QString();
    m_lastSavedFilePath.clear();
    m_handledSavedPaths.clear();
    m_stdoutBuffer.clear();
    m_stderrBuffer.clear();
    m_parallelRecordingActive = false;
    m_hasParallelRecordDir = !m_parallelRecordDir.isEmpty();
    resetInFlightFlags();

    auto *proc = new QProcess(this);
    proc->setProcessChannelMode(QProcess::SeparateChannels);
    m_process = proc;

    connect(proc, &QProcess::started, this, &RecorderController::onProcessStarted);
    connect(proc, &QProcess::readyReadStandardOutput, this, &RecorderController::onProcessReadyReadStdout);
    connect(proc, &QProcess::readyReadStandardError, this, &RecorderController::onProcessReadyReadStderr);
    connect(proc, &QProcess::errorOccurred, this, &RecorderController::onProcessError);
    connect(proc, &QProcess::finished, this, &RecorderController::onProcessFinished);

    QString authToken;
    const QStringList launchArgs = extractAuthTokenToEnv(built.arguments, &authToken);
    if (!authToken.isEmpty()) {
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert(QStringLiteral("GSR_AUTH"), authToken);
        proc->setProcessEnvironment(env);
    }

    emit commandPreviewReady(m_binaryPath, redactSensitiveArgs(built.arguments));
    emit logMessage(tr("Starting: %1").arg(formatRedactedShellCommand(m_binaryPath, built.arguments)));

    setState(State::Starting);
    proc->start(m_binaryPath, launchArgs);
    return true;
}

void RecorderController::stop() {
    if (!m_process || m_process->state() == QProcess::NotRunning ||
        m_stopInFlight || m_state == State::Stopping) {
        return;
    }

    m_stopInFlight = true;
    setState(State::Stopping);
    const quint64 gen = m_sessionGen;

    sendIpcCommand(
        QStringLiteral("stop"),
        QJsonValue(),
        m_ipcStopTimeoutMs,
        [this, gen](bool ok, const QString &replyData, const QString &error) {
            if (gen != m_sessionGen)
                return;
            m_stopInFlight = false;
            if (ok) {
                if (!replyData.isEmpty()) {
                    m_lastSavedFilePath = replyData;
                }
                if (m_process && m_process->state() != QProcess::NotRunning) {
                    startStopEscalation(StopEscalationStage::WaitingSigint);
                }
                return;
            }

            emit logMessage(tr("IPC stop failed (%1); falling back to SIGINT.").arg(error));
            sendStopSignalFallback();
        });
}

void RecorderController::saveReplay(int seconds, std::optional<bool> restartReplay) {
    const bool hasTestSocketOnly = !m_process && !m_customTestSocketPath.isEmpty();
    if (!m_process && !hasTestSocketOnly) {
        return;
    }
    if (m_process && (m_mode != RecordingMode::Replay || m_state != State::Replaying)) {
        emit errorOccurred(tr("Replay save is only available in Replay mode."));
        return;
    }
    if (m_replaySaveInFlight) {
        return;
    }

    m_replaySaveInFlight = true;
    m_replayStdoutSeenDuringSave = false;
    const quint64 gen = m_sessionGen;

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
        [this, gen, seconds](bool ok, const QString &replyData, const QString &error) {
            if (gen != m_sessionGen)
                return;
            const bool alreadySeenOnStdout = m_replayStdoutSeenDuringSave;
            m_replayStdoutSeenDuringSave = false;
            m_replaySaveInFlight = false;
            if (ok) {
                if (!replyData.isEmpty()) {
                    if (markPathHandledIfNew(replyData)) {
                        emit replaySaved(replyData);
                    }
                } else if (!alreadySeenOnStdout) {
                    emit replaySaved(m_expectedOutputPath);
                }
                return;
            }

            emit logMessage(tr("IPC save-replay failed (%1); falling back to signal.").arg(error));
            sendSaveReplaySignalFallback(seconds);
        });
}

void RecorderController::setPaused(bool paused) {
    const bool hasTestSocketOnly = !m_process && !m_customTestSocketPath.isEmpty();
    if (!m_process && !hasTestSocketOnly) {
        return;
    }
    if (m_process && (m_mode != RecordingMode::Normal ||
                      (m_state != State::Recording && m_state != State::Paused))) {
        emit errorOccurred(tr("Pause is only supported in Normal recording mode."));
        return;
    }
    if (m_pauseInFlight) {
        return;
    }

    m_pauseInFlight = true;
    const quint64 gen = m_sessionGen;

    sendIpcCommand(
        QStringLiteral("set-paused"),
        QJsonValue(paused),
        m_ipcImmediateTimeoutMs,
        [this, gen, paused](bool ok, const QString &, const QString &error) {
            if (gen != m_sessionGen)
                return;
            m_pauseInFlight = false;
            if (ok) {
                if (m_process) {
                    updatePausedTiming(paused);
                }
                return;
            }

            emit logMessage(tr("IPC set-paused failed (%1); falling back to SIGUSR2.").arg(error));
            if (m_process && m_process->state() != QProcess::NotRunning) {
                const bool currentlyPaused = (m_state == State::Paused);
                if (currentlyPaused != paused) {
                    const qint64 pid = m_process->processId();
                    if (pid > 0 && ::kill(static_cast<pid_t>(pid), SIGUSR2) == 0) {
                        updatePausedTiming(paused);
                    } else {
                        emit errorOccurred(tr("Failed to send SIGUSR2 to gpu-screen-recorder: %1")
                                               .arg(pid > 0 ? errnoString(errno) : tr("invalid PID")));
                    }
                }
            }
        });
}

void RecorderController::togglePause() {
    if (!m_process && m_customTestSocketPath.isEmpty()) {
        return;
    }
    setPaused(m_state != State::Paused);
}

void RecorderController::toggleParallelRecording() {
    const bool hasTestSocketOnly = !m_process && !m_customTestSocketPath.isEmpty();
    if (!m_process && !hasTestSocketOnly) {
        return;
    }
    if (m_process && (m_state != State::Replaying || !m_hasParallelRecordDir)) {
        emit errorOccurred(
            tr("Parallel recording (-ro) requires active Replay mode with a configured -ro directory."));
        return;
    }
    if (m_parallelToggleInFlight) {
        return;
    }

    m_parallelToggleInFlight = true;
    const quint64 gen = m_sessionGen;

    if (!m_parallelRecordingActive) {
        sendIpcCommand(
            QStringLiteral("start-replay-recording"),
            QJsonValue(),
            m_ipcImmediateTimeoutMs,
            [this, gen](bool ok, const QString &, const QString &error) {
                if (gen != m_sessionGen)
                    return;
                m_parallelToggleInFlight = false;
                if (ok) {
                    m_parallelRecordingActive = true;
                    emit parallelRecordingChanged(true, QString());
                    return;
                }

                emit logMessage(tr("IPC start-replay-recording failed (%1); falling back to SIGRTMIN.").arg(error));
                if (m_process && m_process->state() != QProcess::NotRunning) {
                    const qint64 pid = m_process->processId();
                    if (pid > 0 && ::kill(static_cast<pid_t>(pid), SIGRTMIN) == 0) {
                        m_parallelRecordingActive = true;
                        emit parallelRecordingChanged(true, QString());
                    } else {
                        emit errorOccurred(tr("Failed to send SIGRTMIN to gpu-screen-recorder: %1")
                                               .arg(pid > 0 ? errnoString(errno) : tr("invalid PID")));
                    }
                }
            });
    } else {
        sendIpcCommand(
            QStringLiteral("stop-replay-recording"),
            QJsonValue(),
            m_ipcDeferredTimeoutMs,
            [this, gen](bool ok, const QString &replyData, const QString &error) {
                if (gen != m_sessionGen)
                    return;
                m_parallelToggleInFlight = false;
                if (ok) {
                    m_parallelRecordingActive = false;
                    if (!replyData.isEmpty()) {
                        markPathHandledIfNew(replyData);
                    }
                    emit parallelRecordingChanged(false, replyData);
                    return;
                }

                emit logMessage(tr("IPC stop-replay-recording failed (%1); falling back to SIGRTMIN.").arg(error));
                if (m_process && m_process->state() != QProcess::NotRunning) {
                    const qint64 pid = m_process->processId();
                    if (pid > 0 && ::kill(static_cast<pid_t>(pid), SIGRTMIN) == 0) {
                        m_parallelRecordingActive = false;
                        emit parallelRecordingChanged(false, QString());
                    } else {
                        emit errorOccurred(tr("Failed to send SIGRTMIN to gpu-screen-recorder: %1")
                                               .arg(pid > 0 ? errnoString(errno) : tr("invalid PID")));
                    }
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
            callback(false, QString(), tr("No IPC socket path configured"));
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
    m_activeIpcSockets.append(socket);
    auto *timer = new QTimer(socket);
    timer->setSingleShot(true);
    timer->setInterval(qMax(50, timeoutMs));

    struct SharedState {
        QByteArray recvBuffer;
        bool finished = false;
        std::function<void(bool, const QString &, const QString &)> cb;
    };
    auto shared = std::make_shared<SharedState>();
    shared->cb = std::move(callback);

    QPointer<RecorderController> self(this);
    QPointer<QLocalSocket> sockPtr(socket);
    QPointer<QTimer> timerPtr(timer);
    auto complete = [self, sockPtr, timerPtr, shared](bool ok, const QString &replyData, const QString &error) {
        if (shared->finished)
            return;
        shared->finished = true;
        if (self && sockPtr) {
            self->m_activeIpcSockets.removeAll(sockPtr);
        }
        if (timerPtr) {
            timerPtr->stop();
        }
        if (sockPtr) {
            sockPtr->disconnect();
            if (sockPtr->state() != QLocalSocket::UnconnectedState) {
                sockPtr->abort();
            }
            sockPtr->deleteLater();
        }
        auto cb = std::move(shared->cb);
        if (cb) {
            cb(ok, replyData, error);
        }
    };

    connect(timer, &QTimer::timeout, this, [complete]() {
        complete(false, QString(), tr("IPC request timed out"));
    });

    connect(socket, &QLocalSocket::errorOccurred, this, [socket, complete](QLocalSocket::LocalSocketError) {
        complete(false, QString(), socket->errorString());
    });

    connect(socket, &QLocalSocket::connected, this, [socket, payload, complete]() {
        if (socket->write(payload) == -1) {
            complete(false, QString(), socket->errorString());
            return;
        }
        socket->flush();
    });

    connect(socket, &QLocalSocket::readyRead, this, [socket, reqId, shared, complete]() {
        shared->recvBuffer.append(socket->readAll());
        if (shared->recvBuffer.size() > kMaxIpcReplyBytes) {
            complete(false, QString(), tr("IPC reply exceeded 64 KB size limit"));
            return;
        }

        const qsizetype nlPos = shared->recvBuffer.indexOf('\n');
        if (nlPos < 0)
            return;

        const QByteArray line = shared->recvBuffer.left(nlPos).trimmed();
        QJsonParseError parseError;
        const QJsonDocument doc = QJsonDocument::fromJson(line, &parseError);
        if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
            complete(false, QString(), tr("Invalid JSON reply from IPC server"));
            return;
        }

        const QJsonObject obj = doc.object();
        const std::int64_t replyId = static_cast<std::int64_t>(obj.value(QStringLiteral("id")).toInteger(-1));
        if (replyId != reqId) {
            complete(false, QString(), tr("Mismatched IPC reply id"));
            return;
        }

        const QString resultStr = obj.value(QStringLiteral("result")).toString();
        const QString dataStr = obj.value(QStringLiteral("data")).toString();
        if (resultStr == QLatin1String("ok")) {
            complete(true, dataStr, QString());
        } else {
            complete(false, QString(), dataStr.isEmpty() ? tr("IPC command returned error") : dataStr);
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
        if (::kill(static_cast<pid_t>(pid), SIGINT) == 0) {
            startStopEscalation(StopEscalationStage::WaitingSigint);
        } else {
            emit logMessage(tr("Failed to send SIGINT (%1); escalating to SIGTERM.").arg(errnoString(errno)));
            m_process->terminate();
            startStopEscalation(StopEscalationStage::WaitingSigterm);
        }
    } else if (m_process->state() == QProcess::Running) {
        m_process->terminate();
        startStopEscalation(StopEscalationStage::WaitingSigterm);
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
            tr("Requested %1s replay duration has no dedicated POSIX signal; saving full buffer via SIGUSR1.")
                .arg(seconds));
    }
    if (::kill(static_cast<pid_t>(pid), sig) != 0) {
        emit errorOccurred(tr("Failed to send replay save signal to gpu-screen-recorder: %1")
                               .arg(errnoString(errno)));
    }
}

void RecorderController::onProcessStarted() {
    if (m_state == State::Stopping) {
        if (!m_stopInFlight && m_stopEscalationStage == StopEscalationStage::None) {
            sendStopSignalFallback();
        }
        return;
    }

    m_pausedAccumulatedMs = 0;
    m_segmentTimer.restart();
    m_elapsedTimerTick.start();
    setState(m_mode == RecordingMode::Replay ? State::Replaying : State::Recording);
    emit elapsedSecondsChanged(0);
}

void RecorderController::onProcessReadyReadStdout() {
    if (!m_process)
        return;
    m_stdoutBuffer.append(m_process->readAllStandardOutput());
    qsizetype idx = -1;
    while ((idx = m_stdoutBuffer.indexOf('\n')) >= 0) {
        const QByteArray rawLine = m_stdoutBuffer.left(idx);
        m_stdoutBuffer.remove(0, idx + 1);
        const QString line = QString::fromUtf8(rawLine).trimmed();
        if (!line.isEmpty()) {
            processOutputLine(line, false);
        }
    }
}

void RecorderController::onProcessReadyReadStderr() {
    if (!m_process)
        return;
    m_stderrBuffer.append(m_process->readAllStandardError());
    qsizetype idx = -1;
    while ((idx = m_stderrBuffer.indexOf('\n')) >= 0) {
        const QByteArray rawLine = m_stderrBuffer.left(idx);
        m_stderrBuffer.remove(0, idx + 1);
        const QString line = QString::fromUtf8(rawLine).trimmed();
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
        if (m_mode == RecordingMode::Replay) {
            if (isInsideParallelDir(line)) {
                if (!m_parallelToggleInFlight && markPathHandledIfNew(line)) {
                    m_parallelRecordingActive = false;
                    emit parallelRecordingChanged(false, line);
                }
                return;
            }
            if (markPathHandledIfNew(line)) {
                if (m_replaySaveInFlight) {
                    m_replayStdoutSeenDuringSave = true;
                }
                emit replaySaved(line);
            }
        }
    }
}

void RecorderController::onProcessError(QProcess::ProcessError error) {
    if (error == QProcess::FailedToStart) {
        ++m_sessionGen;
        abortActiveIpcSockets();
        stopEscalationTimers();
        resetInFlightFlags();
        resetTiming();
        const QString msg = m_process
            ? tr("Failed to launch '%1': %2").arg(m_binaryPath, m_process->errorString())
            : tr("Failed to launch '%1'.").arg(m_binaryPath);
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
        emit recordingFinished(QString(), false, msg);
        emit errorOccurred(msg);
    }
}

void RecorderController::onProcessFinished(int exitCode, QProcess::ExitStatus exitStatus) {
    ++m_sessionGen;
    abortActiveIpcSockets();
    stopEscalationTimers();
    resetInFlightFlags();

    const QString remainingStdout = QString::fromUtf8(m_stdoutBuffer).trimmed();
    m_stdoutBuffer.clear();
    if (!remainingStdout.isEmpty()) {
        processOutputLine(remainingStdout, false);
    }
    const QString remainingStderr = QString::fromUtf8(m_stderrBuffer).trimmed();
    m_stderrBuffer.clear();
    if (!remainingStderr.isEmpty()) {
        processOutputLine(remainingStderr, true);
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
            ? tr("Recording saved to %1").arg(savedPath)
            : tr("Replay buffer stopped.");
        emit recordingFinished(savedPath, true, msg);
        return;
    }

    if (exitStatus == QProcess::NormalExit && exitCode == 60) {
        emit recordingFinished(QString(), false, tr("Desktop portal capture was canceled by the user."));
        return;
    }

    const QString errMsg = (exitStatus == QProcess::CrashExit)
        ? tr("gpu-screen-recorder crashed unexpectedly.")
        : decodeExitCode(exitCode);

    emit recordingFinished(QString(), false, errMsg);
    emit errorOccurred(errMsg);
}

void RecorderController::onElapsedTimerTick() {
    emit elapsedSecondsChanged(elapsedSeconds());
}

QString RecorderController::decodeExitCode(int exitCode) {
    switch (exitCode) {
    case 0:
        return tr("Success");
    case 1:
        return tr("Invalid arguments or generic error (exit code 1).");
    case 2:
        return tr("Feature unsupported on this system (exit code 2).");
    case 3:
        return tr("Screen capture failed (exit code 3).");
    case 10:
        return tr("pkexec / polkit authentication failed or is unavailable (exit code 10).");
    case 11:
        return tr("Video codec query failed (exit code 11).");
    case 22:
        return tr("OpenGL / EGL initialization failed (exit code 22).");
    case 50:
        return tr("Selected audio device was not found (exit code 50).");
    case 51:
        return tr("Selected monitor or capture region was not found (exit code 51).");
    case 52:
        return tr("No supported video codec is available (exit code 52).");
    case 53:
        return tr("Video resolution exceeds the maximum supported by the codec (exit code 53).");
    case 54:
        return tr("Selected video codec is unsupported (exit code 54).");
    case 60:
        return tr("Desktop portal capture was canceled by the user (exit code 60).");
    default:
        return tr("gpu-screen-recorder exited with code %1.").arg(exitCode);
    }
}

} // namespace gsr
