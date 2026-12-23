#pragma once

#include "core/AppConfig.h"
#include "core/CommandBuilder.h"
#include "core/GsrInfo.h"
#include "core/RecorderController.h"
#include "desktop/PortalShortcuts.h"

#include <QMainWindow>
#include <QTimer>
#include <QVector>

class QAction;
class QCheckBox;
class QCloseEvent;
class QComboBox;
class QGroupBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QSplitter;
class QTabWidget;

namespace gsr {

class AdvancedTab;
class AudioTracksTab;
class DbusControlAdaptor;
class GsrInfoParser;
class NormalRecordTab;
class ReplayBufferTab;
class TrayController;

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(bool startMinimized = false, QWidget *parent = nullptr);
    ~MainWindow() override;

protected:
    void closeEvent(QCloseEvent *event) override;

private slots:
    void onInfoReady(const gsr::GsrCapabilities &caps);
    void onInfoFailed(int exitCode, const QString &error);
    void onAudioDevicesReady(const QVector<gsr::AudioDevice> &devices);
    void onApplicationAudioReady(const QStringList &apps);

    void onStartStopRecording();
    void onPauseResumeRecording();
    void onStartStopReplay();
    void onSaveReplay(int seconds);
    void onToggleParallelRecording();
    void onSmartToggleRecordingOrReplay();

    void onRecorderStateChanged(gsr::RecorderController::State state);
    void onElapsedSecondsChanged(qint64 seconds);
    void onReplaySaved(const QString &filePath);
    void onParallelRecordingChanged(bool active, const QString &savedFilePath);
    void onRecordingFinished(const QString &filePath, bool success, const QString &message);
    void onStatusChecked(bool running);
    void onLogMessage(const QString &line);
    void onErrorOccurred(const QString &message);

    void onPortalSessionReady(bool ok, const QString &error);
    void onPortalShortcutsUpdated(const QVector<gsr::PortalShortcutInfo> &shortcuts);
    void onPortalShortcutTriggered(const QString &shortcutId);
    void onPortalConfigureFallback(const QString &reason);
    void onPortalError(const QString &error);
    void onBindShortcutsRequested();
    void onAutostartToggled(bool enabled);

    void onOpenOutputFolder();
    void onExportConfig();
    void onImportConfig();
    void onResetToDefaults();
    void onToggleLogPanel(bool visible);
    void onLanguageSelected(const QString &langCode);
    void onShowAbout();

    void onShowWindowRequested();
    void onToggleWindowRequested();
    void onQuitRequested();
    void updateLiveCliPreview();

private:
    void buildMenuBar();
    QWidget *buildCaptureBar();
    QWidget *buildBottomLogArea();

    void confirmAndBeginQuit();
    [[nodiscard]] QString resolvePortalParentWindow() const;

    void applyConfigToUi(const AppConfig &config);
    [[nodiscard]] AppConfig collectConfigFromUi() const;
    void saveCurrentConfig();
    void applySplitterRatio();

    void populateCaptureTargets(const QString &preferredTarget);
    void populateContainers(const QString &preferredNormal, const QString &preferredReplay);
    void updateCaptureOptionVisibility();
    void updateReplayRamEstimate(const AppConfig &cfg);
    void updateUiLockForState(RecorderController::State state);
    void appendLogLine(const QString &line);

    GsrInfoParser *m_infoParser = nullptr;
    RecorderController *m_recorder = nullptr;
    TrayController *m_tray = nullptr;
    DbusControlAdaptor *m_dbusAdaptor = nullptr;
    PortalShortcuts *m_portalShortcuts = nullptr;

    GsrCapabilities m_caps;
    AppConfig m_config;
    bool m_explicitQuit = false;
    bool m_quitPending = false;
    bool m_suppressPreviewUpdate = false;
    bool m_splitterApplied = false;
    bool m_capsLoaded = false;
    bool m_startedMinimized = false;
    bool m_dbusRegistered = false;
    QString m_dbusErrorMessage;
    QString m_lastFinishedErrorNotified;
    double m_logSplitterRatio = 0.78;
    double m_cliLogSplitterRatio = 0.28;
    QTimer m_quitTimeoutTimer;

    // Menu Actions
    QAction *m_importConfigAction = nullptr;
    QAction *m_resetConfigAction = nullptr;
    QAction *m_toggleLogPanelAction = nullptr;
    QAction *m_langSystemAction = nullptr;
    QAction *m_langTrAction = nullptr;
    QAction *m_langEnAction = nullptr;

    // Layout Splitters
    QSplitter *m_mainSplitter = nullptr;
    QSplitter *m_bottomInnerSplitter = nullptr;

    // Top Capture Bar
    QGroupBox *m_captureGroup = nullptr;
    QComboBox *m_targetCombo = nullptr;
    QPushButton *m_refreshInfoBtn = nullptr;
    QLabel *m_regionLabel = nullptr;
    QLineEdit *m_regionEdit = nullptr;
    QCheckBox *m_scaleResCheck = nullptr;
    QSpinBox *m_scaleWidthSpin = nullptr;
    QSpinBox *m_scaleHeightSpin = nullptr;
    QCheckBox *m_cursorCheck = nullptr;
    QCheckBox *m_restorePortalCheck = nullptr;
    QWidget *m_portalTokenRow = nullptr;
    QLineEdit *m_portalTokenEdit = nullptr;
    QPushButton *m_portalTokenClearBtn = nullptr;
    QLabel *m_systemBadgeLabel = nullptr;

    // Main Tabs
    QTabWidget *m_tabs = nullptr;
    NormalRecordTab *m_normalTab = nullptr;
    ReplayBufferTab *m_replayTab = nullptr;
    AudioTracksTab *m_audioTab = nullptr;
    AdvancedTab *m_advancedTab = nullptr;

    // Bottom Preview & Logs
    QWidget *m_bottomLogPane = nullptr;
    QPushButton *m_copyCliBtn = nullptr;
    QPlainTextEdit *m_cliPreviewEdit = nullptr;
    QPlainTextEdit *m_logView = nullptr;
};

} // namespace gsr
