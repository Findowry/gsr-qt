#include "DbusControlAdaptor.h"

#include <QDBusConnectionInterface>
#include <QDBusError>
#include <QDBusMessage>

namespace gsr {

DbusControlAdaptor::DbusControlAdaptor(QObject *owner)
    : QDBusAbstractAdaptor(owner) {
}

bool DbusControlAdaptor::registerService(QObject *owner,
                                         const QDBusConnection &bus,
                                         QString *errorOut) {
    if (!owner) {
        if (errorOut)
            *errorOut = tr("Owner QObject cannot be null.");
        return false;
    }
    if (!bus.isConnected()) {
        if (errorOut)
            *errorOut = tr("Session D-Bus is not connected.");
        return false;
    }

    QDBusConnection conn = bus;
    if (!conn.registerObject(QLatin1String(kObjectPath), owner)) {
        if (errorOut) {
            *errorOut = tr("Failed to register D-Bus object '%1': %2")
                            .arg(QLatin1String(kObjectPath), conn.lastError().message());
        }
        return false;
    }

    if (!conn.registerService(QLatin1String(kServiceName))) {
        if (errorOut) {
            *errorOut = tr("Failed to register D-Bus service '%1': %2")
                            .arg(QLatin1String(kServiceName), conn.lastError().message());
        }
        return false;
    }

    return true;
}

bool DbusControlAdaptor::activateExistingInstance(bool showWindow, const QDBusConnection &bus) {
    if (!bus.isConnected())
        return false;

    QDBusConnectionInterface *iface = bus.interface();
    if (!iface || !iface->isServiceRegistered(QLatin1String(kServiceName))) {
        return false;
    }

    if (!showWindow) {
        return true;
    }

    QDBusMessage msg = QDBusMessage::createMethodCall(
        QLatin1String(kServiceName),
        QLatin1String(kObjectPath),
        QLatin1String(kInterfaceName),
        QStringLiteral("ShowWindow"));
    const QDBusMessage reply = bus.call(msg, QDBus::Block, 2000);
    return reply.type() != QDBusMessage::ErrorMessage;
}

void DbusControlAdaptor::ShowWindow() {
    emit showWindowRequested();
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
