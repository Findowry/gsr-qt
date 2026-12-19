#pragma once

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusObjectPath>
#include <QList>
#include <QMetaType>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QTimer>
#include <QVariantMap>
#include <QVector>

class QDBusPendingCallWatcher;

namespace gsr {

struct PortalShortcutEntry {
    QString id;
    QVariantMap properties;

    bool operator==(const PortalShortcutEntry &other) const = default;
};

using PortalShortcutList = QList<PortalShortcutEntry>;

struct PortalShortcutInfo {
    QString id;
    QString description;
    QString triggerDescription;

    bool operator==(const PortalShortcutInfo &other) const = default;
};

struct PortalBindSpec {
    QString id;
    QString description;
    QString preferredTrigger;

    bool operator==(const PortalBindSpec &other) const = default;
};

QDBusArgument &operator<<(QDBusArgument &arg, const PortalShortcutEntry &entry);
const QDBusArgument &operator>>(const QDBusArgument &arg, PortalShortcutEntry &entry);

class PortalShortcuts : public QObject {
    Q_OBJECT

public:
    explicit PortalShortcuts(QObject *parent = nullptr,
                             const QDBusConnection &bus = QDBusConnection::sessionBus());
    ~PortalShortcuts() override;

    static void registerMetaTypes();

    [[nodiscard]] static QString predictRequestObjectPath(const QString &baseService,
                                                          const QString &handleToken);
    [[nodiscard]] static PortalShortcutList buildBindEntries(const QVector<PortalBindSpec> &specs);
    [[nodiscard]] static QVector<PortalShortcutInfo> extractShortcutInfos(const PortalShortcutList &entries);
    [[nodiscard]] static QVector<PortalShortcutInfo> extractShortcutsFromResults(const QVariantMap &results);
    [[nodiscard]] static QVector<PortalBindSpec> defaultShortcuts();

    [[nodiscard]] bool isSessionActive() const;
    [[nodiscard]] QString sessionHandle() const;
    [[nodiscard]] quint32 portalVersion() const;
    [[nodiscard]] bool hasBoundShortcuts() const;
    [[nodiscard]] QString sessionTokenForTesting() const;
    void setInitTimeoutMsForTesting(int timeoutMs);
    void simulatePendingInitForTesting(bool withPendingConfigure = false);

    void initialize();
    void listShortcuts();
    void bindShortcuts(const QVector<PortalBindSpec> &specs, const QString &parentWindow = {});
    void configureShortcuts(const QString &parentWindow = {});
    void openShortcutConfiguration(const QVector<PortalBindSpec> &specs, const QString &parentWindow = {});
    void deinit();

signals:
    void sessionReady(bool ok, const QString &error);
    void shortcutsUpdated(const QVector<gsr::PortalShortcutInfo> &shortcuts);
    void shortcutTriggered(const QString &shortcutId);
    void configureFallbackRequested(const QString &reason);
    void portalError(const QString &error);

private slots:
    void onCreateSessionResponse(uint response, const QVariantMap &results);
    void onListShortcutsResponse(uint response, const QVariantMap &results);
    void onBindShortcutsResponse(uint response, const QVariantMap &results);

    void onPortalDeactivated(const QDBusObjectPath &sessionHandle,
                             const QString &shortcutId,
                             qulonglong timestamp,
                             const QVariantMap &options);
    void onPortalShortcutsChanged(const QDBusObjectPath &sessionHandle,
                                  const gsr::PortalShortcutList &shortcuts);
    void onPortalSessionClosed(const QVariantMap &details);

private:
    [[nodiscard]] QString generateHandleToken();
    [[nodiscard]] QString generateSessionToken() const;
    void queryPortalVersion();
    void trackWatcher(QDBusPendingCallWatcher *watcher);
    void cancelActiveWatchers();
    bool connectRequestResponse(const QString &requestPath, const char *slotName);
    void disconnectRequestResponse(const QString &requestPath, const char *slotName);
    bool subscribePortalSignals();
    bool subscribeSessionClosed();
    void disconnectSessionClosed();

    QDBusConnection m_bus;
    QString m_randomSuffix;
    unsigned int m_handleCounter = 0;

    QTimer m_initTimeoutTimer;
    int m_initTimeoutMs = 10000;

    bool m_initializing = false;
    bool m_sessionActive = false;
    bool m_portalSignalsSubscribed = false;
    bool m_sessionClosedSubscribed = false;
    bool m_shortcutsListed = false;
    bool m_autoBindAttempted = false;
    bool m_autoBindInFlight = false;
    quint32 m_portalVersion = 0;
    QString m_sessionHandle;
    QVector<PortalShortcutInfo> m_boundShortcuts;
    QList<QPointer<QDBusPendingCallWatcher>> m_activeWatchers;

    QString m_createSessionRequestPath;
    QString m_listShortcutsRequestPath;
    QString m_bindShortcutsRequestPath;

    bool m_hasPendingConfigure = false;
    QVector<PortalBindSpec> m_pendingConfigureSpecs;
    QString m_pendingConfigureParentWindow;
};

} // namespace gsr

Q_DECLARE_METATYPE(gsr::PortalShortcutEntry)
Q_DECLARE_METATYPE(gsr::PortalShortcutList)
Q_DECLARE_METATYPE(gsr::PortalShortcutInfo)
