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
    void replayStdoutDeduplicationAndParallelDirClassification();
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

void TestRecorderController::decodeExitCodesMatchCoreCli() {
    QCOMPARE(gsr::RecorderController::decodeExitCode(0), QStringLiteral("Success"));
    QVERIFY(gsr::RecorderController::decodeExitCode(22).contains(QStringLiteral("EGL")));
    QVERIFY(gsr::RecorderController::decodeExitCode(50).contains(QStringLiteral("audio device")));
    QVERIFY(gsr::RecorderController::decodeExitCode(60).contains(QStringLiteral("canceled")));
}

QTEST_MAIN(TestRecorderController)
#include "tst_recorder_controller.moc"
