#pragma once

#include "core/RecorderController.h"

#include <QIcon>
#include <QObject>
#include <QSystemTrayIcon>
#include <QTimer>

class QAction;
class QMenu;
class QWidget;

namespace gsr {

class TrayController : public QObject {
    Q_OBJECT

public:
    explicit TrayController(QObject *parent = nullptr);
    ~TrayController() override;

    void show();
    void setState(RecorderController::State state, qint64 elapsedSeconds = 0);
    void setElapsedSeconds(qint64 elapsedSeconds);
    void setWindowVisible(bool visible);
    void showNotification(const QString &title, const QString &body, bool isError = false);

    [[nodiscard]] bool isAvailable() const;
    static void bringWindowToFront(QWidget *window);

signals:
    void toggleWindowRequested();
    void startStopRecordingRequested();
    void pauseResumeRequested();
    void startStopReplayRequested();
    void saveReplayRequested();
    void checkIpcStatusRequested();
    void quitRequested();
    void trayUnavailable();

private slots:
    void onTrayActivated(QSystemTrayIcon::ActivationReason reason);
    void tryShowTrayIcon();

private:
    [[nodiscard]] static QIcon renderSvgIcon(const QString &resourcePath);
    void buildMenu();
    void updateTooltip();

    QSystemTrayIcon *m_trayIcon = nullptr;
    QMenu *m_menu = nullptr;
    QTimer m_trayRetryTimer;
    int m_trayRetryCount = 0;

    QAction *m_showHideAction = nullptr;
    QAction *m_recordAction = nullptr;
    QAction *m_pauseAction = nullptr;
    QAction *m_replayAction = nullptr;
    QAction *m_saveReplayAction = nullptr;
    QAction *m_statusAction = nullptr;
    QAction *m_quitAction = nullptr;

    QIcon m_idleIcon;
    QIcon m_recordingIcon;
    QIcon m_pausedIcon;

    RecorderController::State m_currentState = RecorderController::State::Idle;
    qint64 m_elapsedSeconds = 0;
    bool m_stateInitialized = false;
};

} // namespace gsr
