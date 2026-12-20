#include "GsrInfoParser.h"

#include <QRegularExpression>
#include <QSet>
#include <QTimer>

namespace gsr {

namespace {

enum class InfoSection {
    Unknown,
    SystemInfo,
    GpuInfo,
    VideoCodecs,
    VideoYuv444,
    ImageFormats,
    Containers,
    CaptureOptions
};

InfoSection sectionFromName(const QString &name) {
    if (name == QLatin1String("system_info"))
        return InfoSection::SystemInfo;
    if (name == QLatin1String("gpu_info"))
        return InfoSection::GpuInfo;
    if (name == QLatin1String("video_codecs"))
        return InfoSection::VideoCodecs;
    if (name == QLatin1String("video_yuv444"))
        return InfoSection::VideoYuv444;
    if (name == QLatin1String("image_formats"))
        return InfoSection::ImageFormats;
    if (name == QLatin1String("containers"))
        return InfoSection::Containers;
    if (name == QLatin1String("capture_options"))
        return InfoSection::CaptureOptions;
    return InfoSection::Unknown;
}

GpuVendor vendorFromString(const QString &value) {
    if (value == QLatin1String("amd"))
        return GpuVendor::Amd;
    if (value == QLatin1String("intel"))
        return GpuVendor::Intel;
    if (value == QLatin1String("nvidia"))
        return GpuVendor::Nvidia;
    if (value == QLatin1String("broadcom"))
        return GpuVendor::Broadcom;
    if (value == QLatin1String("apple"))
        return GpuVendor::Apple;
    return GpuVendor::Unknown;
}

void appendUnique(QStringList &list, const QString &value) {
    if (!value.isEmpty() && !list.contains(value)) {
        list.append(value);
    }
}

} // namespace

GsrInfoParser::GsrInfoParser(QObject *parent)
    : QObject(parent) {
}

GsrInfoParser::~GsrInfoParser() {
    auto stopOnDestroy = [](QPointer<QProcess> &proc) {
        if (!proc)
            return;
        proc->disconnect();
        if (proc->state() != QProcess::NotRunning) {
            proc->kill();
            proc->waitForFinished(200);
        }
        proc.clear();
    };
    stopOnDestroy(m_infoProcess);
    stopOnDestroy(m_audioDevicesProcess);
    stopOnDestroy(m_appAudioProcess);

    const QList<QPointer<QProcess>> dying = std::move(m_dyingProcesses);
    m_dyingProcesses.clear();
    for (const QPointer<QProcess> &proc : dying) {
        if (!proc)
            continue;
        proc->disconnect();
        if (proc->state() != QProcess::NotRunning) {
            proc->kill();
            proc->waitForFinished(200);
        }
        delete proc.data();
    }
}

void GsrInfoParser::setBinaryPath(const QString &binaryPath) {
    if (!binaryPath.trimmed().isEmpty()) {
        m_binaryPath = binaryPath.trimmed();
    }
}

QString GsrInfoParser::binaryPath() const {
    return m_binaryPath;
}

void GsrInfoParser::setQueryTimeoutMsForTesting(int timeoutMs) {
    m_queryTimeoutMs = qMax(50, timeoutMs);
}

void GsrInfoParser::cancelInFlightProcess(QPointer<QProcess> &processSlot) {
    if (!processSlot)
        return;

    QProcess *oldProc = processSlot.data();
    processSlot.clear();

    oldProc->disconnect(this);
    for (QTimer *childTimer : oldProc->findChildren<QTimer *>()) {
        childTimer->stop();
        childTimer->disconnect();
    }
    oldProc->setParent(nullptr);

    if (oldProc->state() != QProcess::NotRunning) {
        QPointer<GsrInfoParser> self(this);
        QPointer<QProcess> oldPtr(oldProc);
        m_dyingProcesses.append(oldPtr);

        auto cleanupDying = [self, oldPtr]() {
            if (self && oldPtr) {
                self->m_dyingProcesses.removeAll(oldPtr);
            }
            if (oldPtr) {
                oldPtr->deleteLater();
            }
        };

        connect(oldProc, &QProcess::finished, oldProc, [cleanupDying](int, QProcess::ExitStatus) {
            cleanupDying();
        });
        connect(oldProc, &QProcess::errorOccurred, oldProc, [cleanupDying](QProcess::ProcessError err) {
            if (err == QProcess::FailedToStart) {
                cleanupDying();
            }
        });
        QTimer::singleShot(1500, oldProc, [oldPtr]() {
            if (oldPtr && oldPtr->state() != QProcess::NotRunning) {
                oldPtr->kill();
            }
        });
        oldProc->terminate();
    } else {
        oldProc->deleteLater();
    }
}

QProcess *GsrInfoParser::createProcess() {
    auto *proc = new QProcess(this);
    proc->setProcessChannelMode(QProcess::SeparateChannels);
    return proc;
}

void GsrInfoParser::queryInfo() {
    cancelInFlightProcess(m_infoProcess);

    QProcess *proc = createProcess();
    m_infoProcess = proc;

    auto *timeoutTimer = new QTimer(proc);
    timeoutTimer->setSingleShot(true);
    timeoutTimer->setInterval(m_queryTimeoutMs);
    connect(timeoutTimer, &QTimer::timeout, this, [this, proc]() {
        if (m_infoProcess != proc)
            return;
        cancelInFlightProcess(m_infoProcess);
        emit infoFailed(-2, tr("gpu-screen-recorder --info timed out."));
    });

    connect(proc, &QProcess::errorOccurred, this, [this, proc, timeoutTimer](QProcess::ProcessError err) {
        if (err != QProcess::FailedToStart || m_infoProcess != proc)
            return;
        timeoutTimer->stop();
        const QString msg = tr("Failed to execute '%1': %2").arg(m_binaryPath, proc->errorString());
        m_infoProcess.clear();
        proc->deleteLater();
        emit infoFailed(-1, msg);
    });

    connect(proc, &QProcess::finished, this, [this, proc, timeoutTimer](int exitCode, QProcess::ExitStatus exitStatus) {
        if (m_infoProcess != proc)
            return;
        timeoutTimer->stop();
        const QString stdOut = QString::fromUtf8(proc->readAllStandardOutput());
        const QString stdErr = QString::fromUtf8(proc->readAllStandardError()).trimmed();
        m_infoProcess.clear();
        proc->deleteLater();

        if (exitStatus != QProcess::NormalExit || exitCode != 0) {
            QString detail;
            if (exitStatus == QProcess::CrashExit) {
                detail = stdErr.isEmpty()
                    ? tr("gpu-screen-recorder --info crashed unexpectedly (exit code %1).").arg(exitCode)
                    : stdErr;
            } else if (exitCode == 22) {
                detail = tr("OpenGL/EGL initialization failed (exit code 22).");
            } else if (exitCode == 11) {
                detail = tr("Video codec query failed (exit code 11).");
            } else {
                detail = stdErr.isEmpty()
                    ? tr("gpu-screen-recorder --info exited with code %1.").arg(exitCode)
                    : stdErr;
            }
            emit infoFailed(exitCode, detail);
            return;
        }

        emit infoReady(parseInfoOutput(stdOut));
    });

    timeoutTimer->start();
    proc->start(m_binaryPath, {QStringLiteral("--info")});
}

void GsrInfoParser::queryAudioDevices() {
    cancelInFlightProcess(m_audioDevicesProcess);

    QProcess *proc = createProcess();
    m_audioDevicesProcess = proc;

    auto *timeoutTimer = new QTimer(proc);
    timeoutTimer->setSingleShot(true);
    timeoutTimer->setInterval(m_queryTimeoutMs);
    connect(timeoutTimer, &QTimer::timeout, this, [this, proc]() {
        if (m_audioDevicesProcess != proc)
            return;
        cancelInFlightProcess(m_audioDevicesProcess);
        emit audioDevicesFailed(tr("gpu-screen-recorder --list-audio-devices timed out."));
    });

    connect(proc, &QProcess::errorOccurred, this, [this, proc, timeoutTimer](QProcess::ProcessError err) {
        if (err != QProcess::FailedToStart || m_audioDevicesProcess != proc)
            return;
        timeoutTimer->stop();
        const QString msg = tr("Failed to execute '%1': %2").arg(m_binaryPath, proc->errorString());
        m_audioDevicesProcess.clear();
        proc->deleteLater();
        emit audioDevicesFailed(msg);
    });

    connect(proc, &QProcess::finished, this, [this, proc, timeoutTimer](int exitCode, QProcess::ExitStatus exitStatus) {
        if (m_audioDevicesProcess != proc)
            return;
        timeoutTimer->stop();
        const QString stdOut = QString::fromUtf8(proc->readAllStandardOutput());
        const QString stdErr = QString::fromUtf8(proc->readAllStandardError()).trimmed();
        m_audioDevicesProcess.clear();
        proc->deleteLater();

        if (exitStatus != QProcess::NormalExit || exitCode != 0) {
            const QString detail = stdErr.isEmpty()
                ? tr("gpu-screen-recorder --list-audio-devices exited with code %1.").arg(exitCode)
                : stdErr;
            emit audioDevicesFailed(detail);
            return;
        }

        emit audioDevicesReady(parseAudioDevicesOutput(stdOut));
    });

    timeoutTimer->start();
    proc->start(m_binaryPath, {QStringLiteral("--list-audio-devices")});
}

void GsrInfoParser::queryApplicationAudio() {
    cancelInFlightProcess(m_appAudioProcess);

    QProcess *proc = createProcess();
    m_appAudioProcess = proc;

    auto *timeoutTimer = new QTimer(proc);
    timeoutTimer->setSingleShot(true);
    timeoutTimer->setInterval(m_queryTimeoutMs);
    connect(timeoutTimer, &QTimer::timeout, this, [this, proc]() {
        if (m_appAudioProcess != proc)
            return;
        cancelInFlightProcess(m_appAudioProcess);
        emit applicationAudioFailed(tr("gpu-screen-recorder --list-application-audio timed out."));
    });

    connect(proc, &QProcess::errorOccurred, this, [this, proc, timeoutTimer](QProcess::ProcessError err) {
        if (err != QProcess::FailedToStart || m_appAudioProcess != proc)
            return;
        timeoutTimer->stop();
        const QString msg = tr("Failed to execute '%1': %2").arg(m_binaryPath, proc->errorString());
        m_appAudioProcess.clear();
        proc->deleteLater();
        emit applicationAudioFailed(msg);
    });

    connect(proc, &QProcess::finished, this, [this, proc, timeoutTimer](int exitCode, QProcess::ExitStatus exitStatus) {
        if (m_appAudioProcess != proc)
            return;
        timeoutTimer->stop();
        const QString stdOut = QString::fromUtf8(proc->readAllStandardOutput());
        const QString stdErr = QString::fromUtf8(proc->readAllStandardError()).trimmed();
        m_appAudioProcess.clear();
        proc->deleteLater();

        if (exitStatus != QProcess::NormalExit || exitCode != 0) {
            const QString detail = stdErr.isEmpty()
                ? tr("gpu-screen-recorder --list-application-audio exited with code %1.").arg(exitCode)
                : stdErr;
            emit applicationAudioFailed(detail);
            return;
        }

        emit applicationAudioReady(parseApplicationAudioOutput(stdOut));
    });

    timeoutTimer->start();
    proc->start(m_binaryPath, {QStringLiteral("--list-application-audio")});
}

void GsrInfoParser::queryAll() {
    queryInfo();
    queryAudioDevices();
    queryApplicationAudio();
}

GsrCapabilities GsrInfoParser::parseInfoOutput(const QString &stdoutText) {
    GsrCapabilities caps;
    caps.capabilitiesLoaded = true;
    InfoSection section = InfoSection::Unknown;

    static const QRegularExpression v4l2Regex(
        QStringLiteral(R"(^([^|]+)\|(\d+)x(\d+)@(\d+)hz\|([^|]+)$)"),
        QRegularExpression::CaseInsensitiveOption);

    const QStringList lines = stdoutText.split(QLatin1Char('\n'));
    for (const QString &rawLine : lines) {
        const QString line = rawLine.trimmed();
        if (line.isEmpty())
            continue;

        if (line.startsWith(QLatin1String("section="))) {
            section = sectionFromName(line.mid(8));
            continue;
        }

        switch (section) {
        case InfoSection::SystemInfo: {
            const qsizetype sep = line.indexOf(QLatin1Char('|'));
            if (sep <= 0)
                break;
            const QString key = line.left(sep);
            const QString val = line.mid(sep + 1);
            if (key == QLatin1String("display_server")) {
                if (val == QLatin1String("wayland"))
                    caps.displayServer = DisplayServer::Wayland;
                else if (val == QLatin1String("x11"))
                    caps.displayServer = DisplayServer::X11;
            } else if (key == QLatin1String("supports_app_audio")) {
                caps.supportsAppAudio = (val == QLatin1String("yes"));
            } else if (key == QLatin1String("is_steam_deck")) {
                caps.isSteamDeck = (val == QLatin1String("yes"));
            } else if (key == QLatin1String("gsr_version")) {
                caps.gsrVersion = val;
            }
            break;
        }
        case InfoSection::GpuInfo: {
            const qsizetype sep = line.indexOf(QLatin1Char('|'));
            if (sep <= 0)
                break;
            const QString key = line.left(sep);
            const QString val = line.mid(sep + 1);
            if (key == QLatin1String("vendor")) {
                caps.gpuVendor = vendorFromString(val);
            } else if (key == QLatin1String("card_path")) {
                caps.cardPath = val;
            }
            break;
        }
        case InfoSection::VideoCodecs:
            appendUnique(caps.videoCodecs, line);
            break;
        case InfoSection::VideoYuv444:
            appendUnique(caps.yuv444Codecs, line);
            break;
        case InfoSection::ImageFormats:
            appendUnique(caps.imageFormats, line);
            break;
        case InfoSection::Containers:
            appendUnique(caps.containers, line);
            break;
        case InfoSection::CaptureOptions: {
            if (line == QLatin1String("window")) {
                caps.supportsWindow = true;
            } else if (line == QLatin1String("focused")) {
                caps.supportsFocused = true;
            } else if (line == QLatin1String("region")) {
                caps.supportsRegion = true;
            } else if (line == QLatin1String("portal")) {
                caps.supportsPortal = true;
            } else if (line.startsWith(QLatin1Char('/'))) {
                const QRegularExpressionMatch match = v4l2Regex.match(line);
                if (match.hasMatch()) {
                    V4l2DeviceMode mode;
                    mode.devicePath = match.captured(1);
                    mode.width = match.captured(2).toInt();
                    mode.height = match.captured(3).toInt();
                    mode.fps = match.captured(4).toInt();
                    mode.pixelFormat = match.captured(5).toLower();
                    caps.v4l2Modes.append(mode);
                }
            } else {
                MonitorInfo monitor;
                const qsizetype sep = line.indexOf(QLatin1Char('|'));
                if (sep > 0) {
                    monitor.name = line.left(sep);
                    const QString res = line.mid(sep + 1);
                    const qsizetype xPos = res.indexOf(QLatin1Char('x'));
                    if (xPos > 0) {
                        bool okW = false;
                        bool okH = false;
                        const int w = res.left(xPos).toInt(&okW);
                        const int h = res.mid(xPos + 1).toInt(&okH);
                        if (okW && okH) {
                            monitor.width = w;
                            monitor.height = h;
                        }
                    }
                } else {
                    monitor.name = line;
                }
                if (!monitor.name.isEmpty()) {
                    caps.monitors.append(monitor);
                }
            }
            break;
        }
        case InfoSection::Unknown:
            break;
        }
    }

    return caps;
}

QVector<AudioDevice> GsrInfoParser::parseAudioDevicesOutput(const QString &stdoutText) {
    QVector<AudioDevice> devices;
    const QStringList lines = stdoutText.split(QLatin1Char('\n'));
    for (const QString &rawLine : lines) {
        const QString line = rawLine.trimmed();
        if (line.isEmpty())
            continue;
        const qsizetype sep = line.indexOf(QLatin1Char('|'));
        if (sep <= 0)
            continue;

        AudioDevice dev;
        dev.id = line.left(sep);
        dev.description = line.mid(sep + 1);
        if (dev.description.isEmpty()) {
            dev.description = dev.id;
        }
        devices.append(dev);
    }
    return devices;
}

QStringList GsrInfoParser::parseApplicationAudioOutput(const QString &stdoutText) {
    QStringList apps;
    QSet<QString> seenLower;
    const QStringList lines = stdoutText.split(QLatin1Char('\n'));
    for (const QString &rawLine : lines) {
        const QString line = rawLine.trimmed();
        if (line.isEmpty())
            continue;
        const QString lower = line.toLower();
        if (!seenLower.contains(lower)) {
            seenLower.insert(lower);
            apps.append(line);
        }
    }
    return apps;
}

} // namespace gsr
