#include "DbusControlAdaptor.h"

#include <QDBusError>

namespace gsr {

DbusControlAdaptor::DbusControlAdaptor(QObject *owner)
    : QDBusAbstractAdaptor(owner) {
}

bool DbusControlAdaptor::registerService(QObject *owner,
                                         const QDBusConnection &bus,
                                         QString *errorOut) {
    if (!owner) {
        if (errorOut)
            *errorOut = QStringLiteral("Owner QObject cannot be null.");
        return false;
    }
    if (!bus.isConnected()) {
        if (errorOut)
            *errorOut = QStringLiteral("Session D-Bus is not connected.");
        return false;
    }

    QDBusConnection conn = bus;
    if (!conn.registerObject(QLatin1String(kObjectPath), owner)) {
        if (errorOut) {
            *errorOut = QStringLiteral("Failed to register D-Bus object '%1': %2")
                            .arg(QLatin1String(kObjectPath), conn.lastError().message());
        }
        return false;
    }

    if (!conn.registerService(QLatin1String(kServiceName))) {
        if (errorOut) {
            *errorOut = QStringLiteral("Failed to register D-Bus service '%1': %2")
                            .arg(QLatin1String(kServiceName), conn.lastError().message());
        }
        return false;
    }

    return true;
}

void DbusControlAdaptor::ToggleRecording() {
    emit toggleRecordingRequested();
}

void DbusControlAdaptor::SaveReplay() {
    emit saveReplayRequested();
}

void DbusControlAdaptor::SavePartialReplay(int seconds) {
    emit savePartialReplayRequested(seconds);
}

void DbusControlAdaptor::TogglePause() {
    emit togglePauseRequested();
}

void DbusControlAdaptor::ToggleParallelRecording() {
    emit toggleParallelRecordingRequested();
}

} // namespace gsr
