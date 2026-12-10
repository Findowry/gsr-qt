#pragma once

#include <QDBusAbstractAdaptor>
#include <QDBusConnection>
#include <QString>

namespace gsr {

class DbusControlAdaptor : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.findowry.gsrqt")

public:
    static constexpr const char *kServiceName = "org.findowry.gsrqt";
    static constexpr const char *kObjectPath = "/org/findowry/gsrqt";
    static constexpr const char *kInterfaceName = "org.findowry.gsrqt";

    explicit DbusControlAdaptor(QObject *owner);

    static bool registerService(QObject *owner,
                                const QDBusConnection &bus = QDBusConnection::sessionBus(),
                                QString *errorOut = nullptr);

    static bool activateExistingInstance(bool showWindow = true,
                                         const QDBusConnection &bus = QDBusConnection::sessionBus());

public slots:
    void ShowWindow();
    void ToggleRecording();
    void SaveReplay();
    void SavePartialReplay(int seconds);
    void TogglePause();
    void ToggleParallelRecording();

signals:
    void showWindowRequested();
    void toggleRecordingRequested();
    void saveReplayRequested();
    void savePartialReplayRequested(int seconds);
    void togglePauseRequested();
    void toggleParallelRecordingRequested();
};

} // namespace gsr
