#include "PortalShortcuts.h"

#include <QCoreApplication>
#include <QDBusError>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusPendingCall>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QRandomGenerator>

#include <mutex>

namespace gsr {

namespace {

constexpr const char *kPortalService = "org.freedesktop.portal.Desktop";
constexpr const char *kPortalPath = "/org/freedesktop/portal/desktop";
constexpr const char *kGlobalShortcutsIface = "org.freedesktop.portal.GlobalShortcuts";
constexpr const char *kRequestIface = "org.freedesktop.portal.Request";
constexpr const char *kSessionIface = "org.freedesktop.portal.Session";
constexpr const char *kDbusPropertiesIface = "org.freedesktop.DBus.Properties";

QString randomAlnum(int len) {
    static constexpr char kChars[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789";
    QString out;
    out.resize(len);
    for (int i = 0; i < len; ++i) {
        out[i] = QLatin1Char(kChars[QRandomGenerator::global()->bounded(62)]);
    }
    return out;
}

} // namespace

QDBusArgument &operator<<(QDBusArgument &arg, const PortalShortcutEntry &entry) {
    arg.beginStructure();
    arg << entry.id << entry.properties;
    arg.endStructure();
    return arg;
}

const QDBusArgument &operator>>(const QDBusArgument &arg, PortalShortcutEntry &entry) {
    arg.beginStructure();
    arg >> entry.id >> entry.properties;
    arg.endStructure();
    return arg;
}

void PortalShortcuts::registerMetaTypes() {
    static std::once_flag once;
    std::call_once(once, []() {
        qDBusRegisterMetaType<PortalShortcutEntry>();
        qDBusRegisterMetaType<PortalShortcutList>();
        qRegisterMetaType<PortalShortcutInfo>();
        qRegisterMetaType<QVector<PortalShortcutInfo>>();
    });
}

PortalShortcuts::PortalShortcuts(QObject *parent, const QDBusConnection &bus)
    : QObject(parent)
    , m_bus(bus)
    , m_randomSuffix(randomAlnum(12)) {
    registerMetaTypes();

    m_initTimeoutTimer.setSingleShot(true);
    connect(&m_initTimeoutTimer, &QTimer::timeout, this, [this]() {
        if (!m_initializing)
            return;
        m_initializing = false;
        disconnectRequestResponse(m_createSessionRequestPath, SLOT(onCreateSessionResponse(uint,QVariantMap)));
        m_createSessionRequestPath.clear();
        const bool wasPendingConfigure = m_hasPendingConfigure;
        m_hasPendingConfigure = false;
        m_pendingConfigureSpecs.clear();
        m_pendingConfigureParentWindow.clear();
        const QString err = tr("XDG GlobalShortcuts CreateSession timed out.");
        emit sessionReady(false, err);
        emit portalError(err);
        if (wasPendingConfigure) {
            emit configureFallbackRequested(err);
        }
    });
}

PortalShortcuts::~PortalShortcuts() {
    deinit();
}

QString PortalShortcuts::predictRequestObjectPath(const QString &baseService,
                                                  const QString &handleToken) {
    QString sender = baseService;
    if (sender.startsWith(QLatin1Char(':'))) {
        sender.remove(0, 1);
    }
    sender.replace(QLatin1Char('.'), QLatin1Char('_'));
    return QStringLiteral("/org/freedesktop/portal/desktop/request/%1/%2").arg(sender, handleToken);
}

PortalShortcutList PortalShortcuts::buildBindEntries(const QVector<PortalBindSpec> &specs) {
    PortalShortcutList list;
    list.reserve(specs.size());
    for (const PortalBindSpec &spec : specs) {
        PortalShortcutEntry entry;
        entry.id = spec.id;
        entry.properties.insert(QStringLiteral("description"), spec.description);
        if (!spec.preferredTrigger.isEmpty()) {
            entry.properties.insert(QStringLiteral("preferred_trigger"), spec.preferredTrigger);
        }
        list.append(entry);
    }
    return list;
}

QVector<PortalShortcutInfo> PortalShortcuts::extractShortcutInfos(const PortalShortcutList &entries) {
    QVector<PortalShortcutInfo> infos;
    infos.reserve(entries.size());
    for (const PortalShortcutEntry &entry : entries) {
        PortalShortcutInfo info;
        info.id = entry.id;
        info.description = entry.properties.value(QStringLiteral("description")).toString();
        info.triggerDescription = entry.properties.value(QStringLiteral("trigger_description")).toString();
        infos.append(info);
    }
    return infos;
}

QVector<PortalShortcutInfo> PortalShortcuts::extractShortcutsFromResults(const QVariantMap &results) {
    const QVariant shortcutsVar = results.value(QStringLiteral("shortcuts"));
    if (!shortcutsVar.isValid()) {
        return {};
    }

    PortalShortcutList entries;
    if (shortcutsVar.canConvert<PortalShortcutList>()) {
        entries = shortcutsVar.value<PortalShortcutList>();
    } else if (shortcutsVar.userType() == qMetaTypeId<QDBusArgument>()) {
        const QDBusArgument arg = shortcutsVar.value<QDBusArgument>();
        arg >> entries;
    }
    return extractShortcutInfos(entries);
}

QVector<PortalBindSpec> PortalShortcuts::defaultShortcuts() {
    return {
        {QStringLiteral("toggle_recording"),
         tr("Start or stop GPU Screen Recorder"),
         QStringLiteral("ALT+1")},
        {QStringLiteral("toggle_pause"),
         tr("Pause or resume active recording"),
         QStringLiteral("ALT+2")},
        {QStringLiteral("save_replay"),
         tr("Save full replay buffer"),
         QStringLiteral("ALT+3")},
        {QStringLiteral("save_replay_30s"),
         tr("Save last 30 seconds of replay buffer"),
         QStringLiteral("ALT+4")},
        {QStringLiteral("toggle_parallel_recording"),
         tr("Start or stop parallel recording (-ro) during replay"),
         QString()}
    };
}

bool PortalShortcuts::isSessionActive() const {
    return m_sessionActive;
}

QString PortalShortcuts::sessionHandle() const {
    return m_sessionHandle;
}

quint32 PortalShortcuts::portalVersion() const {
    return m_portalVersion;
}

bool PortalShortcuts::hasBoundShortcuts() const {
    return !m_boundShortcuts.isEmpty();
}

QString PortalShortcuts::sessionTokenForTesting() const {
    return generateSessionToken();
}

void PortalShortcuts::setInitTimeoutMsForTesting(int timeoutMs) {
    m_initTimeoutMs = qMax(50, timeoutMs);
}

void PortalShortcuts::simulatePendingInitForTesting(bool withPendingConfigure) {
    m_initializing = true;
    m_hasPendingConfigure = withPendingConfigure;
    m_initTimeoutTimer.start(m_initTimeoutMs);
}

QString PortalShortcuts::generateHandleToken() {
    return QStringLiteral("org_findowry_gsrqt_handle_%1_%2").arg(m_randomSuffix).arg(m_handleCounter++);
}

QString PortalShortcuts::generateSessionToken() const {
    return QStringLiteral("org_findowry_gsrqt_%1_%2")
        .arg(QCoreApplication::applicationPid())
        .arg(m_randomSuffix);
}

void PortalShortcuts::trackWatcher(QDBusPendingCallWatcher *watcher) {
    if (watcher) {
        m_activeWatchers.append(watcher);
    }
}

void PortalShortcuts::cancelActiveWatchers() {
    const QList<QPointer<QDBusPendingCallWatcher>> watchers = std::move(m_activeWatchers);
    m_activeWatchers.clear();
    for (const QPointer<QDBusPendingCallWatcher> &w : watchers) {
        if (!w)
            continue;
        w->disconnect(this);
        w->deleteLater();
    }
}

void PortalShortcuts::queryPortalVersion() {
    if (!m_bus.isConnected())
        return;

    QDBusMessage msg = QDBusMessage::createMethodCall(
        QLatin1String(kPortalService),
        QLatin1String(kPortalPath),
        QLatin1String(kDbusPropertiesIface),
        QStringLiteral("Get"));
    msg << QString::fromLatin1(kGlobalShortcutsIface) << QStringLiteral("version");

    auto *watcher = new QDBusPendingCallWatcher(m_bus.asyncCall(msg, 3000), this);
    trackWatcher(watcher);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
        m_activeWatchers.removeAll(w);
        w->deleteLater();
        const QDBusPendingReply<QDBusVariant> reply = *w;
        if (!reply.isError()) {
            const uint ver = reply.value().variant().toUInt();
            if (ver > 0) {
                m_portalVersion = ver;
            }
        }
    });
}

bool PortalShortcuts::connectRequestResponse(const QString &requestPath, const char *slotName) {
    return m_bus.connect(
        QLatin1String(kPortalService),
        requestPath,
        QLatin1String(kRequestIface),
        QStringLiteral("Response"),
        this,
        slotName);
}

void PortalShortcuts::disconnectRequestResponse(const QString &requestPath, const char *slotName) {
    if (requestPath.isEmpty())
        return;
    m_bus.disconnect(
        QLatin1String(kPortalService),
        requestPath,
        QLatin1String(kRequestIface),
        QStringLiteral("Response"),
        this,
        slotName);
}

bool PortalShortcuts::subscribePortalSignals() {
    if (m_portalSignalsSubscribed)
        return true;

    const bool okDeactivated = m_bus.connect(
        QLatin1String(kPortalService),
        QLatin1String(kPortalPath),
        QLatin1String(kGlobalShortcutsIface),
        QStringLiteral("Deactivated"),
        this,
        SLOT(onPortalDeactivated(QDBusObjectPath,QString,qulonglong,QVariantMap)));

    const bool okChanged = m_bus.connect(
        QLatin1String(kPortalService),
        QLatin1String(kPortalPath),
        QLatin1String(kGlobalShortcutsIface),
        QStringLiteral("ShortcutsChanged"),
        this,
        SLOT(onPortalShortcutsChanged(QDBusObjectPath,gsr::PortalShortcutList)));

    if (!okDeactivated || !okChanged) {
        if (okDeactivated) {
            m_bus.disconnect(
                QLatin1String(kPortalService),
                QLatin1String(kPortalPath),
                QLatin1String(kGlobalShortcutsIface),
                QStringLiteral("Deactivated"),
                this,
                SLOT(onPortalDeactivated(QDBusObjectPath,QString,qulonglong,QVariantMap)));
        }
        if (okChanged) {
            m_bus.disconnect(
                QLatin1String(kPortalService),
                QLatin1String(kPortalPath),
                QLatin1String(kGlobalShortcutsIface),
                QStringLiteral("ShortcutsChanged"),
                this,
                SLOT(onPortalShortcutsChanged(QDBusObjectPath,gsr::PortalShortcutList)));
        }
        m_portalSignalsSubscribed = false;
        return false;
    }

    m_portalSignalsSubscribed = true;
    return true;
}

bool PortalShortcuts::subscribeSessionClosed() {
    if (m_sessionClosedSubscribed)
        return true;
    if (m_sessionHandle.isEmpty())
        return false;

    m_sessionClosedSubscribed = m_bus.connect(
        QLatin1String(kPortalService),
        m_sessionHandle,
        QLatin1String(kSessionIface),
        QStringLiteral("Closed"),
        this,
        SLOT(onPortalSessionClosed(QVariantMap)));
    return m_sessionClosedSubscribed;
}

void PortalShortcuts::disconnectSessionClosed() {
    if (!m_sessionClosedSubscribed)
        return;
    if (!m_sessionHandle.isEmpty()) {
        m_bus.disconnect(
            QLatin1String(kPortalService),
            m_sessionHandle,
            QLatin1String(kSessionIface),
            QStringLiteral("Closed"),
            this,
            SLOT(onPortalSessionClosed(QVariantMap)));
    }
    m_sessionClosedSubscribed = false;
}

void PortalShortcuts::initialize() {
    if (m_sessionActive) {
        emit sessionReady(true, QString());
        return;
    }
    if (m_initializing) {
        return;
    }
    if (!m_bus.isConnected()) {
        const bool wasPendingConfigure = m_hasPendingConfigure;
        m_hasPendingConfigure = false;
        m_pendingConfigureSpecs.clear();
        m_pendingConfigureParentWindow.clear();
        const QString err = tr("Session D-Bus is not connected.");
        emit sessionReady(false, err);
        emit portalError(err);
        if (wasPendingConfigure) {
            emit configureFallbackRequested(err);
        }
        return;
    }

    m_initializing = true;
    m_randomSuffix = randomAlnum(12);
    m_handleCounter = 0;
    m_initTimeoutTimer.start(m_initTimeoutMs);
    queryPortalVersion();

    const QString handleToken = generateHandleToken();
    const QString predictedPath = predictRequestObjectPath(m_bus.baseService(), handleToken);
    m_createSessionRequestPath = predictedPath;
    if (!connectRequestResponse(predictedPath, SLOT(onCreateSessionResponse(uint,QVariantMap)))) {
        emit portalError(tr("Failed to subscribe to XDG Portal CreateSession response signal."));
    }

    QVariantMap options;
    options.insert(QStringLiteral("handle_token"), handleToken);
    options.insert(QStringLiteral("session_handle_token"), generateSessionToken());

    QDBusMessage msg = QDBusMessage::createMethodCall(
        QLatin1String(kPortalService),
        QLatin1String(kPortalPath),
        QLatin1String(kGlobalShortcutsIface),
        QStringLiteral("CreateSession"));
    msg << options;

    auto *watcher = new QDBusPendingCallWatcher(m_bus.asyncCall(msg, 3000), this);
    trackWatcher(watcher);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, predictedPath](QDBusPendingCallWatcher *w) {
        m_activeWatchers.removeAll(w);
        w->deleteLater();
        const QDBusPendingReply<QDBusObjectPath> reply = *w;
        if (reply.isError()) {
            m_initTimeoutTimer.stop();
            m_initializing = false;
            disconnectRequestResponse(m_createSessionRequestPath, SLOT(onCreateSessionResponse(uint,QVariantMap)));
            m_createSessionRequestPath.clear();
            const bool wasPendingConfigure = m_hasPendingConfigure;
            m_hasPendingConfigure = false;
            m_pendingConfigureSpecs.clear();
            m_pendingConfigureParentWindow.clear();
            const QString err = tr("GlobalShortcuts CreateSession failed: %1").arg(reply.error().message());
            emit sessionReady(false, err);
            emit portalError(err);
            if (wasPendingConfigure) {
                emit configureFallbackRequested(err);
            }
            return;
        }

        const QString actualPath = reply.value().path();
        if (!actualPath.isEmpty() && actualPath != predictedPath) {
            disconnectRequestResponse(predictedPath, SLOT(onCreateSessionResponse(uint,QVariantMap)));
            m_createSessionRequestPath = actualPath;
            if (!connectRequestResponse(actualPath, SLOT(onCreateSessionResponse(uint,QVariantMap)))) {
                emit portalError(tr("Failed to subscribe to XDG Portal CreateSession response signal."));
            }
        }
    });
}

void PortalShortcuts::onCreateSessionResponse(uint response, const QVariantMap &results) {
    m_initTimeoutTimer.stop();
    m_initializing = false;
    disconnectRequestResponse(m_createSessionRequestPath, SLOT(onCreateSessionResponse(uint,QVariantMap)));
    m_createSessionRequestPath.clear();

    if (response != 0) {
        const bool wasPendingConfigure = m_hasPendingConfigure;
        m_hasPendingConfigure = false;
        m_pendingConfigureSpecs.clear();
        m_pendingConfigureParentWindow.clear();
        const QString err = tr("GlobalShortcuts CreateSession declined (code %1).").arg(response);
        emit sessionReady(false, err);
        emit portalError(err);
        if (wasPendingConfigure) {
            emit configureFallbackRequested(err);
        }
        return;
    }

    QString handle;
    const QVariant handleVar = results.value(QStringLiteral("session_handle"));
    if (handleVar.canConvert<QDBusObjectPath>()) {
        handle = handleVar.value<QDBusObjectPath>().path();
    }
    if (handle.isEmpty()) {
        handle = handleVar.toString();
    }

    if (handle.isEmpty()) {
        const bool wasPendingConfigure = m_hasPendingConfigure;
        m_hasPendingConfigure = false;
        m_pendingConfigureSpecs.clear();
        m_pendingConfigureParentWindow.clear();
        const QString err = tr("GlobalShortcuts CreateSession returned empty session_handle.");
        emit sessionReady(false, err);
        emit portalError(err);
        if (wasPendingConfigure) {
            emit configureFallbackRequested(err);
        }
        return;
    }

    m_sessionHandle = handle;
    m_sessionActive = true;
    m_shortcutsListed = false;
    if (!subscribePortalSignals()) {
        emit portalError(tr("Failed to subscribe to XDG GlobalShortcuts D-Bus signals."));
    }
    subscribeSessionClosed();

    emit sessionReady(true, QString());
    listShortcuts();
}

void PortalShortcuts::listShortcuts() {
    if (!m_sessionActive || m_sessionHandle.isEmpty())
        return;

    disconnectRequestResponse(m_listShortcutsRequestPath, SLOT(onListShortcutsResponse(uint,QVariantMap)));
    const QString handleToken = generateHandleToken();
    const QString predictedPath = predictRequestObjectPath(m_bus.baseService(), handleToken);
    m_listShortcutsRequestPath = predictedPath;
    connectRequestResponse(predictedPath, SLOT(onListShortcutsResponse(uint,QVariantMap)));

    QVariantMap options;
    options.insert(QStringLiteral("handle_token"), handleToken);

    QDBusMessage msg = QDBusMessage::createMethodCall(
        QLatin1String(kPortalService),
        QLatin1String(kPortalPath),
        QLatin1String(kGlobalShortcutsIface),
        QStringLiteral("ListShortcuts"));
    msg << QVariant::fromValue(QDBusObjectPath(m_sessionHandle)) << options;

    auto *watcher = new QDBusPendingCallWatcher(m_bus.asyncCall(msg, 3000), this);
    trackWatcher(watcher);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, predictedPath](QDBusPendingCallWatcher *w) {
        m_activeWatchers.removeAll(w);
        w->deleteLater();
        const QDBusPendingReply<QDBusObjectPath> reply = *w;
        if (reply.isError()) {
            disconnectRequestResponse(m_listShortcutsRequestPath, SLOT(onListShortcutsResponse(uint,QVariantMap)));
            m_listShortcutsRequestPath.clear();
            const bool wasPendingConfigure = m_hasPendingConfigure;
            m_hasPendingConfigure = false;
            m_pendingConfigureSpecs.clear();
            m_pendingConfigureParentWindow.clear();
            const QString err = tr("ListShortcuts failed: %1").arg(reply.error().message());
            emit portalError(err);
            if (wasPendingConfigure) {
                emit configureFallbackRequested(err);
            }
            return;
        }

        const QString actualPath = reply.value().path();
        if (!actualPath.isEmpty() && actualPath != predictedPath) {
            disconnectRequestResponse(predictedPath, SLOT(onListShortcutsResponse(uint,QVariantMap)));
            m_listShortcutsRequestPath = actualPath;
            connectRequestResponse(actualPath, SLOT(onListShortcutsResponse(uint,QVariantMap)));
        }
    });
}

void PortalShortcuts::onListShortcutsResponse(uint response, const QVariantMap &results) {
    disconnectRequestResponse(m_listShortcutsRequestPath, SLOT(onListShortcutsResponse(uint,QVariantMap)));
    m_listShortcutsRequestPath.clear();

    if (response != 0) {
        const bool wasPendingConfigure = m_hasPendingConfigure;
        m_hasPendingConfigure = false;
        m_pendingConfigureSpecs.clear();
        m_pendingConfigureParentWindow.clear();
        const QString err = tr("ListShortcuts failed (code %1).").arg(response);
        emit portalError(err);
        if (wasPendingConfigure) {
            emit configureFallbackRequested(err);
        }
        return;
    }

    m_shortcutsListed = true;
    m_boundShortcuts = extractShortcutsFromResults(results);
    emit shortcutsUpdated(m_boundShortcuts);

    if (m_hasPendingConfigure) {
        const auto specs = m_pendingConfigureSpecs;
        const QString parentWin = m_pendingConfigureParentWindow;
        m_hasPendingConfigure = false;
        m_pendingConfigureSpecs.clear();
        m_pendingConfigureParentWindow.clear();
        openShortcutConfiguration(specs, parentWin);
        return;
    }

    if (m_boundShortcuts.isEmpty() && !m_autoBindAttempted) {
        m_autoBindAttempted = true;
        m_autoBindInFlight = true;
        bindShortcuts(defaultShortcuts());
    }
}

void PortalShortcuts::bindShortcuts(const QVector<PortalBindSpec> &specs, const QString &parentWindow) {
    if (!m_sessionActive || m_sessionHandle.isEmpty()) {
        m_autoBindInFlight = false;
        m_hasPendingConfigure = true;
        m_pendingConfigureSpecs = specs;
        m_pendingConfigureParentWindow = parentWindow;
        initialize();
        return;
    }

    disconnectRequestResponse(m_bindShortcutsRequestPath, SLOT(onBindShortcutsResponse(uint,QVariantMap)));
    const QString handleToken = generateHandleToken();
    const QString predictedPath = predictRequestObjectPath(m_bus.baseService(), handleToken);
    m_bindShortcutsRequestPath = predictedPath;
    connectRequestResponse(predictedPath, SLOT(onBindShortcutsResponse(uint,QVariantMap)));

    QVariantMap options;
    options.insert(QStringLiteral("handle_token"), handleToken);

    QDBusMessage msg = QDBusMessage::createMethodCall(
        QLatin1String(kPortalService),
        QLatin1String(kPortalPath),
        QLatin1String(kGlobalShortcutsIface),
        QStringLiteral("BindShortcuts"));
    msg << QVariant::fromValue(QDBusObjectPath(m_sessionHandle))
        << QVariant::fromValue(buildBindEntries(specs))
        << parentWindow
        << options;

    auto *watcher = new QDBusPendingCallWatcher(m_bus.asyncCall(msg, 30000), this);
    trackWatcher(watcher);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, predictedPath](QDBusPendingCallWatcher *w) {
        m_activeWatchers.removeAll(w);
        w->deleteLater();
        const QDBusPendingReply<QDBusObjectPath> reply = *w;
        if (reply.isError()) {
            disconnectRequestResponse(m_bindShortcutsRequestPath, SLOT(onBindShortcutsResponse(uint,QVariantMap)));
            m_bindShortcutsRequestPath.clear();
            const bool wasAutoBind = m_autoBindInFlight;
            m_autoBindInFlight = false;
            m_hasPendingConfigure = false;
            m_pendingConfigureSpecs.clear();
            m_pendingConfigureParentWindow.clear();
            const QString err = tr("BindShortcuts failed: %1").arg(reply.error().message());
            emit portalError(err);
            if (!wasAutoBind) {
                emit configureFallbackRequested(err);
            }
            return;
        }

        const QString actualPath = reply.value().path();
        if (!actualPath.isEmpty() && actualPath != predictedPath) {
            disconnectRequestResponse(predictedPath, SLOT(onBindShortcutsResponse(uint,QVariantMap)));
            m_bindShortcutsRequestPath = actualPath;
            connectRequestResponse(actualPath, SLOT(onBindShortcutsResponse(uint,QVariantMap)));
        }
    });
}

void PortalShortcuts::configureShortcuts(const QString &parentWindow) {
    if (!m_sessionActive || m_sessionHandle.isEmpty()) {
        emit configureFallbackRequested(tr("XDG GlobalShortcuts session is not active."));
        return;
    }

    if (m_portalVersion > 0 && m_portalVersion < 2) {
        emit configureFallbackRequested(
            tr("XDG GlobalShortcuts Portal v%1 does not support ConfigureShortcuts (v2 required).")
                .arg(m_portalVersion));
        return;
    }

    QVariantMap options;
    QDBusMessage msg = QDBusMessage::createMethodCall(
        QLatin1String(kPortalService),
        QLatin1String(kPortalPath),
        QLatin1String(kGlobalShortcutsIface),
        QStringLiteral("ConfigureShortcuts"));
    msg << QVariant::fromValue(QDBusObjectPath(m_sessionHandle))
        << parentWindow
        << options;

    auto *watcher = new QDBusPendingCallWatcher(m_bus.asyncCall(msg, 5000), this);
    trackWatcher(watcher);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
        m_activeWatchers.removeAll(w);
        w->deleteLater();
        const QDBusPendingReply<> reply = *w;
        if (reply.isError()) {
            emit configureFallbackRequested(
                tr("ConfigureShortcuts failed: %1").arg(reply.error().message()));
        }
    });
}

void PortalShortcuts::openShortcutConfiguration(const QVector<PortalBindSpec> &specs,
                                                const QString &parentWindow) {
    m_autoBindInFlight = false;
    if (!m_sessionActive || m_sessionHandle.isEmpty()) {
        m_hasPendingConfigure = true;
        m_pendingConfigureSpecs = specs;
        m_pendingConfigureParentWindow = parentWindow;
        initialize();
        return;
    }

    if (!m_shortcutsListed) {
        m_hasPendingConfigure = true;
        m_pendingConfigureSpecs = specs;
        m_pendingConfigureParentWindow = parentWindow;
        listShortcuts();
        return;
    }

    if (m_boundShortcuts.isEmpty()) {
        bindShortcuts(specs, parentWindow);
    } else {
        configureShortcuts(parentWindow);
    }
}

void PortalShortcuts::onBindShortcutsResponse(uint response, const QVariantMap &results) {
    disconnectRequestResponse(m_bindShortcutsRequestPath, SLOT(onBindShortcutsResponse(uint,QVariantMap)));
    m_bindShortcutsRequestPath.clear();
    const bool wasAutoBind = m_autoBindInFlight;
    m_autoBindInFlight = false;

    if (response != 0) {
        if (response == 1) {
            emit portalError(tr("System shortcut configuration was canceled by the user."));
        } else {
            const QString err = tr("BindShortcuts failed (code %1).").arg(response);
            emit portalError(err);
            if (!wasAutoBind) {
                emit configureFallbackRequested(err);
            }
        }
        return;
    }

    m_shortcutsListed = true;
    m_boundShortcuts = extractShortcutsFromResults(results);
    emit shortcutsUpdated(m_boundShortcuts);
}

void PortalShortcuts::onPortalDeactivated(const QDBusObjectPath &sessionHandle,
                                          const QString &shortcutId,
                                          qulonglong timestamp,
                                          const QVariantMap &options) {
    Q_UNUSED(timestamp);
    Q_UNUSED(options);
    if (m_sessionActive && sessionHandle.path() == m_sessionHandle) {
        emit shortcutTriggered(shortcutId);
    }
}

void PortalShortcuts::onPortalShortcutsChanged(const QDBusObjectPath &sessionHandle,
                                               const PortalShortcutList &shortcuts) {
    if (m_sessionActive && sessionHandle.path() == m_sessionHandle) {
        m_shortcutsListed = true;
        m_boundShortcuts = extractShortcutInfos(shortcuts);
        emit shortcutsUpdated(m_boundShortcuts);
    }
}

void PortalShortcuts::onPortalSessionClosed(const QVariantMap &details) {
    Q_UNUSED(details);
    if (!m_sessionActive)
        return;

    m_sessionActive = false;
    deinit();
    emit sessionReady(false, tr("XDG GlobalShortcuts session was closed by the portal."));
}

void PortalShortcuts::deinit() {
    m_initTimeoutTimer.stop();
    cancelActiveWatchers();
    disconnectRequestResponse(m_createSessionRequestPath, SLOT(onCreateSessionResponse(uint,QVariantMap)));
    disconnectRequestResponse(m_listShortcutsRequestPath, SLOT(onListShortcutsResponse(uint,QVariantMap)));
    disconnectRequestResponse(m_bindShortcutsRequestPath, SLOT(onBindShortcutsResponse(uint,QVariantMap)));
    m_createSessionRequestPath.clear();
    m_listShortcutsRequestPath.clear();
    m_bindShortcutsRequestPath.clear();
    disconnectSessionClosed();

    if (m_portalSignalsSubscribed) {
        m_bus.disconnect(
            QLatin1String(kPortalService),
            QLatin1String(kPortalPath),
            QLatin1String(kGlobalShortcutsIface),
            QStringLiteral("Deactivated"),
            this,
            SLOT(onPortalDeactivated(QDBusObjectPath,QString,qulonglong,QVariantMap)));
        m_bus.disconnect(
            QLatin1String(kPortalService),
            QLatin1String(kPortalPath),
            QLatin1String(kGlobalShortcutsIface),
            QStringLiteral("ShortcutsChanged"),
            this,
            SLOT(onPortalShortcutsChanged(QDBusObjectPath,gsr::PortalShortcutList)));
        m_portalSignalsSubscribed = false;
    }

    if (m_sessionActive && !m_sessionHandle.isEmpty() && m_bus.isConnected()) {
        QDBusMessage closeMsg = QDBusMessage::createMethodCall(
            QLatin1String(kPortalService),
            m_sessionHandle,
            QLatin1String(kSessionIface),
            QStringLiteral("Close"));
        m_bus.send(closeMsg);
    }

    m_initializing = false;
    m_sessionActive = false;
    m_shortcutsListed = false;
    m_autoBindAttempted = false;
    m_autoBindInFlight = false;
    m_portalVersion = 0;
    m_sessionHandle.clear();
    m_boundShortcuts.clear();
    m_hasPendingConfigure = false;
    m_pendingConfigureSpecs.clear();
    m_pendingConfigureParentWindow.clear();
    m_randomSuffix = randomAlnum(12);
    m_handleCounter = 0;
}

} // namespace gsr
