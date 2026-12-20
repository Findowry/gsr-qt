#include "TrayController.h"

#include "core/FormatUtils.h"

#include <QAction>
#include <QImage>
#include <QMenu>
#include <QPainter>
#include <QPixmap>
#include <QSvgRenderer>
#include <QWidget>

namespace gsr {

namespace {
constexpr int kTrayRetryIntervalMs = 2000;
constexpr int kMaxTrayRetries = 30;
} // namespace

TrayController::TrayController(QObject *parent)
    : QObject(parent) {
    m_idleIcon = renderSvgIcon(QStringLiteral(":/icons/tray-idle.svg"));
    m_recordingIcon = renderSvgIcon(QStringLiteral(":/icons/tray-recording.svg"));
    m_pausedIcon = renderSvgIcon(QStringLiteral(":/icons/tray-paused.svg"));

    m_trayIcon = new QSystemTrayIcon(m_idleIcon, this);
    buildMenu();
    m_trayIcon->setContextMenu(m_menu);

    m_trayRetryTimer.setInterval(kTrayRetryIntervalMs);
    connect(&m_trayRetryTimer, &QTimer::timeout, this, &TrayController::tryShowTrayIcon);

    connect(m_trayIcon, &QSystemTrayIcon::activated, this, &TrayController::onTrayActivated);
    setState(RecorderController::State::Idle, 0);
}

TrayController::~TrayController() {
    m_trayRetryTimer.stop();
    if (m_trayIcon) {
        m_trayIcon->hide();
    }
    delete m_menu;
    m_menu = nullptr;
}

void TrayController::show() {
    m_trayRetryCount = 0;
    tryShowTrayIcon();
    if (m_trayIcon && !m_trayIcon->isVisible() && !m_trayRetryTimer.isActive()) {
        m_trayRetryTimer.start();
    }
}

void TrayController::tryShowTrayIcon() {
    if (!m_trayIcon) {
        m_trayRetryTimer.stop();
        return;
    }
    if (QSystemTrayIcon::isSystemTrayAvailable()) {
        m_trayIcon->show();
        m_trayRetryTimer.stop();
        return;
    }
    if (++m_trayRetryCount >= kMaxTrayRetries) {
        m_trayRetryTimer.stop();
        emit trayUnavailable();
    }
}

bool TrayController::isAvailable() const {
    return QSystemTrayIcon::isSystemTrayAvailable();
}

void TrayController::bringWindowToFront(QWidget *window) {
    if (!window)
        return;

    window->setWindowState((window->windowState() & ~Qt::WindowMinimized) | Qt::WindowActive);
    window->show();
    window->raise();
    window->activateWindow();
}

QIcon TrayController::renderSvgIcon(const QString &resourcePath) {
    QIcon icon;
    QSvgRenderer renderer(resourcePath);
    if (!renderer.isValid()) {
        return QIcon(resourcePath);
    }

    constexpr int kSizes[] = {16, 22, 24, 32, 48, 64};
    for (const int sz : kSizes) {
        QImage image(sz, sz, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter painter(&image);
        renderer.render(&painter);
        painter.end();
        icon.addPixmap(QPixmap::fromImage(image));
    }
    return icon;
}

void TrayController::buildMenu() {
    m_menu = new QMenu();

    m_showHideAction = m_menu->addAction(tr("Hide Window"));
    connect(m_showHideAction, &QAction::triggered, this, &TrayController::toggleWindowRequested);

    m_menu->addSeparator();

    m_recordAction = m_menu->addAction(tr("Start Recording"));
    connect(m_recordAction, &QAction::triggered, this, &TrayController::startStopRecordingRequested);

    m_pauseAction = m_menu->addAction(tr("Pause Recording"));
    connect(m_pauseAction, &QAction::triggered, this, &TrayController::pauseResumeRequested);

    m_replayAction = m_menu->addAction(tr("Start Replay"));
    connect(m_replayAction, &QAction::triggered, this, &TrayController::startStopReplayRequested);

    m_saveReplayAction = m_menu->addAction(tr("Save Replay"));
    connect(m_saveReplayAction, &QAction::triggered, this, &TrayController::saveReplayRequested);

    m_menu->addSeparator();

    m_statusAction = m_menu->addAction(tr("Check IPC Status"));
    connect(m_statusAction, &QAction::triggered, this, &TrayController::checkIpcStatusRequested);

    m_menu->addSeparator();

    m_quitAction = m_menu->addAction(tr("Quit"));
    connect(m_quitAction, &QAction::triggered, this, &TrayController::quitRequested);
}

void TrayController::setState(RecorderController::State state, qint64 elapsedSeconds) {
    m_elapsedSeconds = elapsedSeconds;
    if (m_stateInitialized && m_currentState == state) {
        updateTooltip();
        return;
    }

    m_stateInitialized = true;
    m_currentState = state;

    switch (state) {
    case RecorderController::State::Idle:
        m_trayIcon->setIcon(m_idleIcon);
        m_recordAction->setText(tr("Start Recording"));
        m_recordAction->setEnabled(true);
        m_pauseAction->setText(tr("Pause Recording"));
        m_pauseAction->setEnabled(false);
        m_replayAction->setText(tr("Start Replay"));
        m_replayAction->setEnabled(true);
        m_saveReplayAction->setEnabled(false);
        break;

    case RecorderController::State::Starting:
        m_trayIcon->setIcon(m_recordingIcon);
        m_recordAction->setEnabled(false);
        m_pauseAction->setEnabled(false);
        m_replayAction->setEnabled(false);
        m_saveReplayAction->setEnabled(false);
        break;

    case RecorderController::State::Recording:
        m_trayIcon->setIcon(m_recordingIcon);
        m_recordAction->setText(tr("Stop Recording"));
        m_recordAction->setEnabled(true);
        m_pauseAction->setText(tr("Pause Recording"));
        m_pauseAction->setEnabled(true);
        m_replayAction->setText(tr("Start Replay"));
        m_replayAction->setEnabled(false);
        m_saveReplayAction->setEnabled(false);
        break;

    case RecorderController::State::Paused:
        m_trayIcon->setIcon(m_pausedIcon);
        m_recordAction->setText(tr("Stop Recording"));
        m_recordAction->setEnabled(true);
        m_pauseAction->setText(tr("Resume Recording"));
        m_pauseAction->setEnabled(true);
        m_replayAction->setText(tr("Start Replay"));
        m_replayAction->setEnabled(false);
        m_saveReplayAction->setEnabled(false);
        break;

    case RecorderController::State::Replaying:
        m_trayIcon->setIcon(m_recordingIcon);
        m_recordAction->setText(tr("Start Recording"));
        m_recordAction->setEnabled(false);
        m_pauseAction->setText(tr("Pause Recording"));
        m_pauseAction->setEnabled(false);
        m_replayAction->setText(tr("Stop Replay"));
        m_replayAction->setEnabled(true);
        m_saveReplayAction->setEnabled(true);
        break;

    case RecorderController::State::Stopping:
        m_trayIcon->setIcon(m_pausedIcon);
        m_recordAction->setEnabled(false);
        m_pauseAction->setEnabled(false);
        m_replayAction->setEnabled(false);
        m_saveReplayAction->setEnabled(false);
        break;
    }

    updateTooltip();
}

void TrayController::setElapsedSeconds(qint64 elapsedSeconds) {
    if (m_elapsedSeconds == elapsedSeconds) {
        return;
    }
    m_elapsedSeconds = elapsedSeconds;
    updateTooltip();
}

void TrayController::updateTooltip() {
    if (!m_trayIcon)
        return;

    const QString timeStr = formatDuration(m_elapsedSeconds);
    switch (m_currentState) {
    case RecorderController::State::Idle:
        m_trayIcon->setToolTip(tr("GPU Screen Recorder Qt — Idle"));
        break;
    case RecorderController::State::Starting:
        m_trayIcon->setToolTip(tr("GPU Screen Recorder Qt — Starting..."));
        break;
    case RecorderController::State::Recording:
        m_trayIcon->setToolTip(tr("GPU Screen Recorder Qt — Recording (%1)").arg(timeStr));
        break;
    case RecorderController::State::Paused:
        m_trayIcon->setToolTip(tr("GPU Screen Recorder Qt — Paused (%1)").arg(timeStr));
        break;
    case RecorderController::State::Replaying:
        m_trayIcon->setToolTip(tr("GPU Screen Recorder Qt — Replay Buffer (%1)").arg(timeStr));
        break;
    case RecorderController::State::Stopping:
        m_trayIcon->setToolTip(tr("GPU Screen Recorder Qt — Stopping..."));
        break;
    }
}

void TrayController::setWindowVisible(bool visible) {
    if (m_showHideAction) {
        m_showHideAction->setText(visible ? tr("Hide Window") : tr("Show Window"));
    }
}

void TrayController::showNotification(const QString &title, const QString &body, bool isError) {
    if (!m_trayIcon || !QSystemTrayIcon::isSystemTrayAvailable() || !QSystemTrayIcon::supportsMessages()) {
        return;
    }
    const auto iconType = isError ? QSystemTrayIcon::Warning : QSystemTrayIcon::Information;
    m_trayIcon->showMessage(title, body, iconType, isError ? 8000 : 4000);
}

void TrayController::onTrayActivated(QSystemTrayIcon::ActivationReason reason) {
    if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick) {
        emit toggleWindowRequested();
    }
}

} // namespace gsr
