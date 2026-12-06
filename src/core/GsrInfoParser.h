#pragma once

#include "GsrInfo.h"

#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QString>
#include <QStringList>
#include <QVector>

namespace gsr {

class GsrInfoParser : public QObject {
    Q_OBJECT

public:
    explicit GsrInfoParser(QObject *parent = nullptr);
    ~GsrInfoParser() override;

    void setBinaryPath(const QString &binaryPath);
    [[nodiscard]] QString binaryPath() const;

    void queryInfo();
    void queryAudioDevices();
    void queryApplicationAudio();
    void queryAll();

    [[nodiscard]] static GsrCapabilities parseInfoOutput(const QString &stdoutText);
    [[nodiscard]] static QVector<AudioDevice> parseAudioDevicesOutput(const QString &stdoutText);
    [[nodiscard]] static QStringList parseApplicationAudioOutput(const QString &stdoutText);

signals:
    void infoReady(const gsr::GsrCapabilities &capabilities);
    void infoFailed(int exitCode, const QString &error);

    void audioDevicesReady(const QVector<gsr::AudioDevice> &devices);
    void audioDevicesFailed(const QString &error);

    void applicationAudioReady(const QStringList &applications);
    void applicationAudioFailed(const QString &error);

private:
    void cancelInFlightProcess(QPointer<QProcess> &processSlot);
    QProcess *createProcess();

    QString m_binaryPath = QStringLiteral("gpu-screen-recorder");
    QPointer<QProcess> m_infoProcess;
    QPointer<QProcess> m_audioDevicesProcess;
    QPointer<QProcess> m_appAudioProcess;
};

} // namespace gsr
