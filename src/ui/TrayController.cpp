#include "TrayController.h"

#include <QAction>
#include <QImage>
#include <QMenu>
#include <QPainter>
#include <QPixmap>
#include <QSvgRenderer>
#include <QWidget>

namespace gsr {

TrayController::TrayController(QObject *parent)
    : QObject(parent) {
    m_idleIcon = renderSvgIcon(QStringLiteral(":/icons/tray-idle.svg"));
    m_recordingIcon = renderSvgIcon(QStringLiteral(":/icons/tray-recording.svg"));
    m_pausedIcon = renderSvgIcon(QStringLiteral(":/icons/tray-paused.svg"));

    m_trayIcon = new QSystemTrayIcon(m_idleIcon, this);
    buildMenu();
    m_trayIcon->setContextMenu(m_menu);

    connect(m_trayIcon, &QSystemTrayIcon::activated, this, &TrayController::onTrayActivated);
    setState(RecorderController::State::Idle, 0);
}

TrayController::~TrayController() {
    if (m_trayIcon) {
        m_trayIcon->hide();
    }
    delete m_menu;
    m_menu = nullptr;
}

void TrayController::show() {
    if (QSystemTrayIcon::isSystemTrayAvailable() && m_trayIcon) {
        m_trayIcon->show();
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

QString TrayController::formatDuration(qint64 seconds) {
    const qint64 clamped = qMax<qint64>(0, seconds);
    const qint64 hrs = clamped / 3600;
    const qint64 mins = (clamped % 3600) / 60;
    const qint64 secs = clamped % 60;
    return QStringLiteral("%1:%2:%3")
        .arg(hrs, 2, 10, QLatin1Char('0'))
        .arg(mins, 2, 10, QLatin1Char('0'))
        .arg(secs, 2, 10, QLatin1Char('0'));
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
    m_currentState = state;
    const QString timeStr = formatDuration(elapsedSeconds);

    switch (state) {
    case RecorderController::State::Idle:
        m_trayIcon->setIcon(m_idleIcon);
        m_trayIcon->setToolTip(tr("GPU Screen Recorder Qt — Idle"));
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
        m_trayIcon->setToolTip(tr("GPU Screen Recorder Qt — Starting..."));
        m_recordAction->setEnabled(false);
        m_pauseAction->setEnabled(false);
        m_replayAction->setEnabled(false);
        m_saveReplayAction->setEnabled(false);
        break;

    case RecorderController::State::Recording:
        m_trayIcon->setIcon(m_recordingIcon);
        m_trayIcon->setToolTip(tr("GPU Screen Recorder Qt — Recording (%1)").arg(timeStr));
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
        m_trayIcon->setToolTip(tr("GPU Screen Recorder Qt — Paused (%1)").arg(timeStr));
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
        m_trayIcon->setToolTip(tr("GPU Screen Recorder Qt — Replay Buffer (%1)").arg(timeStr));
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
        m_trayIcon->setToolTip(tr("GPU Screen Recorder Qt — Stopping..."));
        m_recordAction->setEnabled(false);
        m_pauseAction->setEnabled(false);
        m_replayAction->setEnabled(false);
        m_saveReplayAction->setEnabled(false);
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
