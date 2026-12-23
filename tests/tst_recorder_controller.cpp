#include "core/RecorderController.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTimer>
#include <QtTest>

class TestRecorderController : public QObject {
    Q_OBJECT

private slots:
    void checkStatusReflectsServerPresence();
    void idleCommandsAreIgnoredQuietly();
    void ipcSetPausedAndSaveReplayWireFormat();
    void ipcParallelRecordingStartAndStop();
    void ipcOversizedReplyIsRejected();
    void ipcStopDeferredReplyAndProcessExit();
    void signalFallbackStopsChildWhenSocketUnavailable();
    void crossSessionIpcCallbackDoesNotAffectNewSession();
    void stopDuringStartingDoesNotRevertToRecording();
    void stopEscalatesFromSigintToSigtermToSigkill();
    void repeatedStopDuringStoppingDoesNotResetEscalation();
    void replayStdoutDeduplicationAndParallelDirClassification();
    void authTokenMovesToGsrAuthEnvAndIsRedactedInPreview();
    void decodeExitCodesMatchCoreCli();
};

void TestRecorderController::checkStatusReflectsServerPresence() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString sockPath = tempDir.filePath(QStringLiteral("status.sock"));

    gsr::RecorderController controller;
    controller.setIpcSocketPathForTesting(sockPath);

    QSignalSpy spy(&controller, &gsr::RecorderController::statusChecked);
    controller.checkStatus();
    QTRY_COMPARE(spy.count(), 1);
    QCOMPARE(spy.takeFirst().at(0).toBool(), false);

    QLocalServer server;
    QVERIFY(server.listen(sockPath));

    controller.checkStatus();
    QTRY_COMPARE(spy.count(), 1);
    QCOMPARE(spy.takeFirst().at(0).toBool(), true);
}

void TestRecorderController::idleCommandsAreIgnoredQuietly() {
    gsr::RecorderController controller;
    QSignalSpy errSpy(&controller, &gsr::RecorderController::errorOccurred);
    QSignalSpy logSpy(&controller, &gsr::RecorderController::logMessage);

    controller.saveReplay(0);
    controller.setPaused(true);
    controller.togglePause();
    controller.toggleParallelRecording();

    QCOMPARE(errSpy.count(), 0);
    QCOMPARE(logSpy.count(), 0);
}

void TestRecorderController::ipcSetPausedAndSaveReplayWireFormat() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString sockPath = tempDir.filePath(QStringLiteral("ipc.sock"));

    QLocalServer server;
    QVERIFY(server.listen(sockPath));

    QList<QJsonObject> receivedRequests;
    connect(&server, &QLocalServer::newConnection, this, [&]() {
        QLocalSocket *client = server.nextPendingConnection();
        connect(client, &QLocalSocket::readyRead, this, [client, &receivedRequests]() {
            const QByteArray raw = client->readAll().trimmed();
            const QJsonObject req = QJsonDocument::fromJson(raw).object();
            receivedRequests.append(req);

            const qint64 id = req.value(QStringLiteral("id")).toInteger();
            const QString name = req.value(QStringLiteral("name")).toString();

            QJsonObject reply;
            reply.insert(QStringLiteral("id"), id);
            reply.insert(QStringLiteral("result"), QStringLiteral("ok"));

            if (name == QLatin1String("save-replay")) {
                reply.insert(QStringLiteral("data"), QStringLiteral("/tmp/Replay_30s.mkv"));
                QTimer::singleShot(30, client, [client, reply]() {
                    client->write(QJsonDocument(reply).toJson(QJsonDocument::Compact) + '\n');
                    client->flush();
                });
            } else {
                client->write(QJsonDocument(reply).toJson(QJsonDocument::Compact) + '\n');
                client->flush();
            }
        });
    });

    gsr::RecorderController controller;
    controller.setIpcSocketPathForTesting(sockPath);

    QSignalSpy replaySpy(&controller, &gsr::RecorderController::replaySaved);

    controller.setPaused(true);
    QTRY_COMPARE(receivedRequests.size(), 1);
    QCOMPARE(receivedRequests[0].value(QStringLiteral("name")).toString(), QStringLiteral("set-paused"));
    QCOMPARE(receivedRequests[0].value(QStringLiteral("data")).toBool(), true);

    controller.saveReplay(30, true);
    QVERIFY(replaySpy.wait(2000));
    QCOMPARE(replaySpy.takeFirst().at(0).toString(), QStringLiteral("/tmp/Replay_30s.mkv"));
    QCOMPARE(receivedRequests.size(), 2);
    QCOMPARE(receivedRequests[1].value(QStringLiteral("name")).toString(), QStringLiteral("save-replay"));
    const QJsonObject dataObj = receivedRequests[1].value(QStringLiteral("data")).toObject();
    QCOMPARE(dataObj.value(QStringLiteral("seconds")).toInt(), 30);
    QCOMPARE(dataObj.value(QStringLiteral("restart-replay")).toBool(), true);
}

void TestRecorderController::ipcParallelRecordingStartAndStop() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString sockPath = tempDir.filePath(QStringLiteral("parallel.sock"));

    QLocalServer server;
    QVERIFY(server.listen(sockPath));

    QStringList receivedCommands;
    connect(&server, &QLocalServer::newConnection, this, [&]() {
        QLocalSocket *client = server.nextPendingConnection();
        connect(client, &QLocalSocket::readyRead, this, [client, &receivedCommands]() {
            const QJsonObject req = QJsonDocument::fromJson(client->readAll().trimmed()).object();
            const qint64 id = req.value(QStringLiteral("id")).toInteger();
            const QString name = req.value(QStringLiteral("name")).toString();
            receivedCommands.append(name);

            QJsonObject reply;
            reply.insert(QStringLiteral("id"), id);
            reply.insert(QStringLiteral("result"), QStringLiteral("ok"));
            if (name == QLatin1String("stop-replay-recording")) {
                reply.insert(QStringLiteral("data"), QStringLiteral("/tmp/Parallel_Video.mkv"));
            }
            client->write(QJsonDocument(reply).toJson(QJsonDocument::Compact) + '\n');
            client->flush();
        });
    });

    gsr::RecorderController controller;
    controller.setIpcSocketPathForTesting(sockPath);

    QSignalSpy parallelSpy(&controller, &gsr::RecorderController::parallelRecordingChanged);

    controller.toggleParallelRecording();
    QTRY_COMPARE(parallelSpy.count(), 1);
    const QList<QVariant> startedArgs = parallelSpy.takeFirst();
    QCOMPARE(startedArgs.at(0).toBool(), true);
    QCOMPARE(controller.isParallelRecordingActive(), true);

    controller.toggleParallelRecording();
    QTRY_COMPARE(parallelSpy.count(), 1);
    const QList<QVariant> stoppedArgs = parallelSpy.takeFirst();
    QCOMPARE(stoppedArgs.at(0).toBool(), false);
    QCOMPARE(stoppedArgs.at(1).toString(), QStringLiteral("/tmp/Parallel_Video.mkv"));
    QCOMPARE(controller.isParallelRecordingActive(), false);

    QCOMPARE(receivedCommands, (QStringList{
        QStringLiteral("start-replay-recording"),
        QStringLiteral("stop-replay-recording")
    }));
}

void TestRecorderController::ipcOversizedReplyIsRejected() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString sockPath = tempDir.filePath(QStringLiteral("oversize.sock"));

    QLocalServer server;
    QVERIFY(server.listen(sockPath));

    connect(&server, &QLocalServer::newConnection, this, [&]() {
        QLocalSocket *client = server.nextPendingConnection();
        connect(client, &QLocalSocket::readyRead, this, [client]() {
            (void)client->readAll();
            client->write(QByteArray(gsr::RecorderController::kMaxIpcReplyBytes + 128, 'A'));
            client->flush();
        });
    });

    gsr::RecorderController controller;
    controller.setIpcSocketPathForTesting(sockPath);

    bool gotCallback = false;
    bool okResult = true;
    QString errMsg;
    controller.sendIpcCommand(QStringLiteral("status"), QJsonValue(), 2000,
                              [&](bool ok, const QString &, const QString &err) {
                                  gotCallback = true;
                                  okResult = ok;
                                  errMsg = err;
                              });

    QTRY_VERIFY(gotCallback);
    QCOMPARE(okResult, false);
    QVERIFY(errMsg.contains(QStringLiteral("64 KB")));
}

void TestRecorderController::ipcStopDeferredReplyAndProcessExit() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString sockPath = tempDir.filePath(QStringLiteral("stop.sock"));
    const QString triggerFile = tempDir.filePath(QStringLiteral("exit.flag"));
    const QString scriptPath = tempDir.filePath(QStringLiteral("mock_gsr.sh"));

    QFile script(scriptPath);
    QVERIFY(script.open(QIODevice::WriteOnly));
    script.write(QStringLiteral(
        "#!/bin/sh\n"
        "trap 'exit 0' INT TERM\n"
        "while [ ! -f \"%1\" ]; do\n"
        "  sleep 0.05\n"
        "done\n"
        "exit 0\n").arg(triggerFile).toUtf8());
    script.close();
    QVERIFY(script.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));

    QLocalServer server;
    QVERIFY(server.listen(sockPath));

    QString receivedCmd;
    connect(&server, &QLocalServer::newConnection, this, [&]() {
        QLocalSocket *client = server.nextPendingConnection();
        connect(client, &QLocalSocket::readyRead, this, [client, &receivedCmd, triggerFile]() {
            const QJsonObject req = QJsonDocument::fromJson(client->readAll().trimmed()).object();
            receivedCmd = req.value(QStringLiteral("name")).toString();
            const qint64 id = req.value(QStringLiteral("id")).toInteger();

            QTimer::singleShot(30, client, [client, id, triggerFile]() {
                QJsonObject reply;
                reply.insert(QStringLiteral("id"), id);
                reply.insert(QStringLiteral("result"), QStringLiteral("ok"));
                reply.insert(QStringLiteral("data"), QStringLiteral("/tmp/saved_video.mkv"));
                client->write(QJsonDocument(reply).toJson(QJsonDocument::Compact) + '\n');
                client->flush();

                QFile f(triggerFile);
                if (f.open(QIODevice::WriteOnly)) {
                    f.write("done");
                    f.close();
                }
            });
        });
    });

    gsr::RecorderController controller;
    controller.setBinaryPath(scriptPath);
    controller.setIpcSocketPathForTesting(sockPath);

    gsr::GsrCapabilities caps;
    gsr::AppConfig cfg = gsr::AppConfig::createDefault();
    cfg.capture.target = QStringLiteral("HDMI-A-1");
    cfg.recording.outputDir = tempDir.filePath(QStringLiteral("videos"));

    QSignalSpy finishedSpy(&controller, &gsr::RecorderController::recordingFinished);
    QVERIFY(controller.start(cfg, caps, gsr::RecordingMode::Normal));
    QTRY_COMPARE(controller.state(), gsr::RecorderController::State::Recording);

    controller.stop();
    QVERIFY(finishedSpy.wait(3000));
    QCOMPARE(receivedCmd, QStringLiteral("stop"));
    const QList<QVariant> args = finishedSpy.takeFirst();
    QCOMPARE(args.at(0).toString(), QStringLiteral("/tmp/saved_video.mkv"));
    QCOMPARE(args.at(1).toBool(), true);
    QCOMPARE(controller.state(), gsr::RecorderController::State::Idle);
}

void TestRecorderController::signalFallbackStopsChildWhenSocketUnavailable() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString scriptPath = tempDir.filePath(QStringLiteral("mock_gsr_sig.sh"));

    QFile script(scriptPath);
    QVERIFY(script.open(QIODevice::WriteOnly));
    script.write(
        "#!/bin/sh\n"
        "trap 'exit 0' INT TERM\n"
        "printf 'READY\\n'\n"
        "while true; do sleep 0.05; done\n");
    script.close();
    QVERIFY(script.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));

    gsr::RecorderController controller;
    controller.setBinaryPath(scriptPath);
    controller.setIpcSocketPathForTesting(tempDir.filePath(QStringLiteral("missing.sock")));
    controller.setIpcTimeoutMsForTesting(100);

    gsr::GsrCapabilities caps;
    gsr::AppConfig cfg = gsr::AppConfig::createDefault();
    cfg.capture.target = QStringLiteral("HDMI-A-1");
    cfg.recording.outputDir = tempDir.filePath(QStringLiteral("videos"));

    QSignalSpy logSpy(&controller, &gsr::RecorderController::logMessage);
    QSignalSpy finishedSpy(&controller, &gsr::RecorderController::recordingFinished);
    QVERIFY(controller.start(cfg, caps, gsr::RecordingMode::Normal));
    QTRY_COMPARE(controller.state(), gsr::RecorderController::State::Recording);
    QTRY_VERIFY([&]() {
        for (const QList<QVariant> &entry : logSpy) {
            if (entry.at(0).toString() == QLatin1String("READY"))
                return true;
        }
        return false;
    }());

    controller.stop();
    QTRY_COMPARE(finishedSpy.count(), 1);
    const QList<QVariant> result = finishedSpy.takeFirst();
    QVERIFY2(result.at(1).toBool(), qPrintable(result.at(2).toString()));
    QCOMPARE(controller.state(), gsr::RecorderController::State::Idle);
}

void TestRecorderController::crossSessionIpcCallbackDoesNotAffectNewSession() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString sockPath = tempDir.filePath(QStringLiteral("stall.sock"));
    const QString exitFlag1 = tempDir.filePath(QStringLiteral("exit1.flag"));
    const QString exitFlag2 = tempDir.filePath(QStringLiteral("exit2.flag"));
    const QString script1Path = tempDir.filePath(QStringLiteral("mock_s1.sh"));
    const QString script2Path = tempDir.filePath(QStringLiteral("mock_s2.sh"));

    auto writeMockScript = [](const QString &path, const QString &flagFile) {
        QFile f(path);
        if (!f.open(QIODevice::WriteOnly))
            return false;
        f.write(QStringLiteral(
            "#!/bin/sh\n"
            "trap 'exit 0' INT TERM\n"
            "while [ ! -f \"%1\" ]; do sleep 0.03; done\n"
            "exit 0\n").arg(flagFile).toUtf8());
        f.close();
        return f.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    };
    QVERIFY(writeMockScript(script1Path, exitFlag1));
    QVERIFY(writeMockScript(script2Path, exitFlag2));

    // Mock IPC server accepts connections but never replies (forces IPC timeout)
    QLocalServer server;
    QVERIFY(server.listen(sockPath));
    QList<QLocalSocket *> serverClients;
    connect(&server, &QLocalServer::newConnection, this, [&]() {
        while (server.hasPendingConnections()) {
            serverClients.append(server.nextPendingConnection());
        }
    });

    gsr::RecorderController controller;
    controller.setBinaryPath(script1Path);
    controller.setIpcSocketPathForTesting(sockPath);
    controller.setIpcTimeoutMsForTesting(250);

    gsr::GsrCapabilities caps;
    gsr::AppConfig cfg = gsr::AppConfig::createDefault();
    cfg.capture.target = QStringLiteral("HDMI-A-1");
    cfg.recording.outputDir = tempDir.filePath(QStringLiteral("videos"));

    QSignalSpy finishedSpy(&controller, &gsr::RecorderController::recordingFinished);
    QVERIFY(controller.start(cfg, caps, gsr::RecordingMode::Normal));
    QTRY_COMPARE(controller.state(), gsr::RecorderController::State::Recording);

    // Issue stop on session 1 (IPC hangs), then let session 1 exit before IPC timeout
    controller.stop();
    QCOMPARE(controller.state(), gsr::RecorderController::State::Stopping);
    {
        QFile f(exitFlag1);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("done");
        f.close();
    }
    QTRY_COMPARE(finishedSpy.count(), 1);
    QCOMPARE(controller.state(), gsr::RecorderController::State::Idle);

    // Immediately start session 2 and ensure stale session 1 IPC timeout cannot kill it
    controller.setBinaryPath(script2Path);
    QVERIFY(controller.start(cfg, caps, gsr::RecordingMode::Normal));
    QTRY_COMPARE(controller.state(), gsr::RecorderController::State::Recording);

    QTest::qWait(400);
    QCOMPARE(controller.state(), gsr::RecorderController::State::Recording);
    QCOMPARE(finishedSpy.count(), 1);

    // Cleanly terminate session 2
    {
        QFile f(exitFlag2);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("done");
        f.close();
    }
    QTRY_COMPARE(finishedSpy.count(), 2);
    QCOMPARE(controller.state(), gsr::RecorderController::State::Idle);
}

void TestRecorderController::stopDuringStartingDoesNotRevertToRecording() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString scriptPath = tempDir.filePath(QStringLiteral("mock_start_stop.sh"));

    QFile script(scriptPath);
    QVERIFY(script.open(QIODevice::WriteOnly));
    script.write(
        "#!/bin/sh\n"
        "trap 'exit 0' INT TERM\n"
        "while true; do sleep 0.05; done\n");
    script.close();
    QVERIFY(script.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));

    gsr::RecorderController controller;
    controller.setBinaryPath(scriptPath);
    controller.setIpcSocketPathForTesting(tempDir.filePath(QStringLiteral("missing.sock")));
    controller.setIpcTimeoutMsForTesting(60);
    controller.setStopEscalationIntervalsForTesting(120, 120);

    gsr::GsrCapabilities caps;
    gsr::AppConfig cfg = gsr::AppConfig::createDefault();
    cfg.capture.target = QStringLiteral("HDMI-A-1");
    cfg.recording.outputDir = tempDir.filePath(QStringLiteral("videos"));

    QList<gsr::RecorderController::State> observedStates;
    connect(&controller, &gsr::RecorderController::stateChanged, this,
            [&observedStates](gsr::RecorderController::State st) {
                observedStates.append(st);
            });
    QSignalSpy finishedSpy(&controller, &gsr::RecorderController::recordingFinished);

    QVERIFY(controller.start(cfg, caps, gsr::RecordingMode::Normal));
    QCOMPARE(controller.state(), gsr::RecorderController::State::Starting);
    controller.stop();
    QCOMPARE(controller.state(), gsr::RecorderController::State::Stopping);

    QTRY_COMPARE_WITH_TIMEOUT(finishedSpy.count(), 1, 3000);
    QCOMPARE(controller.state(), gsr::RecorderController::State::Idle);
    QVERIFY(!observedStates.contains(gsr::RecorderController::State::Recording));
}

void TestRecorderController::stopEscalatesFromSigintToSigtermToSigkill() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString scriptPath = tempDir.filePath(QStringLiteral("mock_stubborn.sh"));

    QFile script(scriptPath);
    QVERIFY(script.open(QIODevice::WriteOnly));
    script.write(
        "#!/bin/sh\n"
        "trap '' INT TERM\n"
        "printf 'READY\\n'\n"
        "while true; do sleep 0.05; done\n");
    script.close();
    QVERIFY(script.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));

    gsr::RecorderController controller;
    controller.setBinaryPath(scriptPath);
    controller.setIpcSocketPathForTesting(tempDir.filePath(QStringLiteral("missing.sock")));
    controller.setIpcTimeoutMsForTesting(60);
    controller.setStopEscalationIntervalsForTesting(120, 120);

    gsr::GsrCapabilities caps;
    gsr::AppConfig cfg = gsr::AppConfig::createDefault();
    cfg.capture.target = QStringLiteral("HDMI-A-1");
    cfg.recording.outputDir = tempDir.filePath(QStringLiteral("videos"));

    QSignalSpy logSpy(&controller, &gsr::RecorderController::logMessage);
    QSignalSpy finishedSpy(&controller, &gsr::RecorderController::recordingFinished);

    QVERIFY(controller.start(cfg, caps, gsr::RecordingMode::Normal));
    QTRY_COMPARE(controller.state(), gsr::RecorderController::State::Recording);
    QTRY_VERIFY([&]() {
        for (const QList<QVariant> &entry : logSpy) {
            if (entry.at(0).toString() == QLatin1String("READY"))
                return true;
        }
        return false;
    }());

    controller.stop();
    QTRY_COMPARE_WITH_TIMEOUT(finishedSpy.count(), 1, 3000);
    QCOMPARE(controller.state(), gsr::RecorderController::State::Idle);

    bool sawSigtermLog = false;
    bool sawSigkillLog = false;
    for (const QList<QVariant> &entry : logSpy) {
        const QString line = entry.at(0).toString();
        if (line.contains(QStringLiteral("SIGTERM")))
            sawSigtermLog = true;
        if (line.contains(QStringLiteral("SIGKILL")))
            sawSigkillLog = true;
    }
    QVERIFY(sawSigtermLog);
    QVERIFY(sawSigkillLog);
}

void TestRecorderController::repeatedStopDuringStoppingDoesNotResetEscalation() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString scriptPath = tempDir.filePath(QStringLiteral("mock_stubborn_repeat.sh"));

    QFile script(scriptPath);
    QVERIFY(script.open(QIODevice::WriteOnly));
    script.write(
        "#!/bin/sh\n"
        "trap '' INT TERM\n"
        "printf 'READY\\n'\n"
        "while true; do sleep 0.05; done\n");
    script.close();
    QVERIFY(script.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));

    gsr::RecorderController controller;
    controller.setBinaryPath(scriptPath);
    controller.setIpcSocketPathForTesting(tempDir.filePath(QStringLiteral("missing.sock")));
    controller.setIpcTimeoutMsForTesting(60);
    controller.setStopEscalationIntervalsForTesting(120, 250);

    gsr::GsrCapabilities caps;
    gsr::AppConfig cfg = gsr::AppConfig::createDefault();
    cfg.capture.target = QStringLiteral("HDMI-A-1");
    cfg.recording.outputDir = tempDir.filePath(QStringLiteral("videos"));

    QSignalSpy logSpy(&controller, &gsr::RecorderController::logMessage);
    QSignalSpy finishedSpy(&controller, &gsr::RecorderController::recordingFinished);

    QVERIFY(controller.start(cfg, caps, gsr::RecordingMode::Normal));
    QTRY_COMPARE(controller.state(), gsr::RecorderController::State::Recording);
    QTRY_VERIFY([&]() {
        for (const QList<QVariant> &entry : logSpy) {
            if (entry.at(0).toString() == QLatin1String("READY"))
                return true;
        }
        return false;
    }());

    controller.stop();
    QTRY_VERIFY_WITH_TIMEOUT([&]() {
        for (const QList<QVariant> &entry : logSpy) {
            if (entry.at(0).toString().contains(QStringLiteral("SIGTERM")))
                return true;
        }
        return false;
    }(), 2000);

    QCOMPARE(controller.state(), gsr::RecorderController::State::Stopping);
    // Second stop() while in WaitingSigterm must be a no-op and never reset to WaitingSigint
    controller.stop();

    QTRY_COMPARE_WITH_TIMEOUT(finishedSpy.count(), 1, 3000);
    QCOMPARE(controller.state(), gsr::RecorderController::State::Idle);

    int ipcFailCount = 0;
    int sigtermCount = 0;
    int sigkillCount = 0;
    for (const QList<QVariant> &entry : logSpy) {
        const QString line = entry.at(0).toString();
        if (line.contains(QStringLiteral("IPC stop failed")))
            ++ipcFailCount;
        if (line.contains(QStringLiteral("escalating to SIGTERM")))
            ++sigtermCount;
        if (line.contains(QStringLiteral("SIGKILL")))
            ++sigkillCount;
    }
    QCOMPARE(ipcFailCount, 1);
    QCOMPARE(sigtermCount, 1);
    QCOMPARE(sigkillCount, 1);
}

void TestRecorderController::replayStdoutDeduplicationAndParallelDirClassification() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString replayDir = tempDir.filePath(QStringLiteral("replays"));
    const QString parallelDir = tempDir.filePath(QStringLiteral("parallel"));
    const QString replayFile = replayDir + QStringLiteral("/Replay_1.mkv");
    const QString parallelFile = parallelDir + QStringLiteral("/Video_1.mkv");
    const QString sockPath = tempDir.filePath(QStringLiteral("dedup.sock"));
    const QString scriptPath = tempDir.filePath(QStringLiteral("mock_replay.sh"));

    QFile script(scriptPath);
    QVERIFY(script.open(QIODevice::WriteOnly));
    script.write(QStringLiteral(
        "#!/bin/sh\n"
        "trap 'exit 0' INT TERM\n"
        "printf '%1\\n'\n"
        "printf '%2\\n'\n"
        "while true; do sleep 0.05; done\n").arg(replayFile, parallelFile).toUtf8());
    script.close();
    QVERIFY(script.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));

    QLocalServer server;
    QVERIFY(server.listen(sockPath));
    connect(&server, &QLocalServer::newConnection, this, [&]() {
        QLocalSocket *client = server.nextPendingConnection();
        connect(client, &QLocalSocket::readyRead, this, [client, replayFile]() {
            const QJsonObject req = QJsonDocument::fromJson(client->readAll().trimmed()).object();
            const qint64 id = req.value(QStringLiteral("id")).toInteger();
            QJsonObject reply;
            reply.insert(QStringLiteral("id"), id);
            reply.insert(QStringLiteral("result"), QStringLiteral("ok"));
            reply.insert(QStringLiteral("data"), replayFile);
            client->write(QJsonDocument(reply).toJson(QJsonDocument::Compact) + '\n');
            client->flush();
        });
    });

    gsr::RecorderController controller;
    controller.setBinaryPath(scriptPath);
    controller.setIpcSocketPathForTesting(sockPath);

    gsr::GsrCapabilities caps;
    gsr::AppConfig cfg = gsr::AppConfig::createDefault();
    cfg.capture.target = QStringLiteral("HDMI-A-1");
    cfg.replay.outputDir = replayDir;
    cfg.replay.parallelRecordDir = parallelDir;

    QSignalSpy replaySpy(&controller, &gsr::RecorderController::replaySaved);
    QSignalSpy parallelSpy(&controller, &gsr::RecorderController::parallelRecordingChanged);

    QVERIFY(controller.start(cfg, caps, gsr::RecordingMode::Replay));
    QTRY_COMPARE(replaySpy.count(), 1);
    QCOMPARE(replaySpy.first().at(0).toString(), replayFile);
    QTRY_COMPARE(parallelSpy.count(), 1);
    QCOMPARE(parallelSpy.first().at(0).toBool(), false);
    QCOMPARE(parallelSpy.first().at(1).toString(), parallelFile);

    // Calling saveReplay returning the exact same path must not emit a duplicate replaySaved
    controller.saveReplay(0);
    QTest::qWait(150);
    QCOMPARE(replaySpy.count(), 1);
}

void TestRecorderController::authTokenMovesToGsrAuthEnvAndIsRedactedInPreview() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString scriptPath = tempDir.filePath(QStringLiteral("mock_auth.sh"));

    QFile script(scriptPath);
    QVERIFY(script.open(QIODevice::WriteOnly));
    script.write(
        "#!/bin/sh\n"
        "printf 'ARGV:%s\\n' \"$*\"\n"
        "printf 'ENV_GSR_AUTH:%s\\n' \"${GSR_AUTH:-<unset>}\"\n"
        "exit 0\n");
    script.close();
    QVERIFY(script.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));

    auto runCase = [&](const QString &extraArgs, const QString &secret) {
        gsr::RecorderController controller;
        controller.setBinaryPath(scriptPath);
        controller.setIpcSocketPathForTesting(tempDir.filePath(QStringLiteral("auth.sock")));

        gsr::GsrCapabilities caps;
        gsr::AppConfig cfg = gsr::AppConfig::createDefault();
        cfg.capture.target = QStringLiteral("HDMI-A-1");
        cfg.recording.outputDir = tempDir.filePath(QStringLiteral("videos"));
        cfg.advanced.extraCliArgs = extraArgs;

        QSignalSpy previewSpy(&controller, &gsr::RecorderController::commandPreviewReady);
        QSignalSpy logSpy(&controller, &gsr::RecorderController::logMessage);
        QSignalSpy finishedSpy(&controller, &gsr::RecorderController::recordingFinished);

        QVERIFY(controller.start(cfg, caps, gsr::RecordingMode::Normal));
        QTRY_COMPARE_WITH_TIMEOUT(finishedSpy.count(), 1, 3000);

        QCOMPARE(previewSpy.count(), 1);
        const QStringList previewArgs = previewSpy.takeFirst().at(1).toStringList();
        QVERIFY2(!previewArgs.join(QLatin1Char(' ')).contains(secret),
                 "commandPreviewReady must redact -auth token");

        QString argvLine;
        QString envLine;
        for (const QList<QVariant> &entry : logSpy) {
            const QString line = entry.at(0).toString();
            if (line.startsWith(QLatin1String("ARGV:")))
                argvLine = line;
            else if (line.startsWith(QLatin1String("ENV_GSR_AUTH:")))
                envLine = line;
            else
                QVERIFY2(!line.contains(secret), qPrintable("Unredacted secret in log: " + line));
        }

        QCOMPARE(envLine, QStringLiteral("ENV_GSR_AUTH:") + secret);
        QVERIFY2(!argvLine.contains(secret), qPrintable("Secret leaked in argv: " + argvLine));
        QVERIFY2(!argvLine.contains(QStringLiteral("-auth")), qPrintable("-auth leaked in argv: " + argvLine));
    };

    runCase(QStringLiteral("-auth super_secret_token_42"), QStringLiteral("super_secret_token_42"));
    runCase(QStringLiteral("-auth=inline_secret_99"), QStringLiteral("inline_secret_99"));
}

void TestRecorderController::decodeExitCodesMatchCoreCli() {
    QCOMPARE(gsr::RecorderController::decodeExitCode(0), QStringLiteral("Success"));
    QVERIFY(gsr::RecorderController::decodeExitCode(22).contains(QStringLiteral("EGL")));
    QVERIFY(gsr::RecorderController::decodeExitCode(50).contains(QStringLiteral("audio device")));
    QVERIFY(gsr::RecorderController::decodeExitCode(60).contains(QStringLiteral("canceled")));
}

QTEST_MAIN(TestRecorderController)
#include "tst_recorder_controller.moc"
