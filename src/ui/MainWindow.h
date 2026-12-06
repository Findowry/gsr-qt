#pragma once

#include "core/AppConfig.h"
#include "core/CommandBuilder.h"
#include "core/GsrInfo.h"
#include "core/RecorderController.h"
#include "desktop/PortalShortcuts.h"

#include <QMainWindow>
#include <QVector>

class QAction;
class QCheckBox;
class QCloseEvent;
class QComboBox;
class QDoubleSpinBox;
class QGroupBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QScrollArea;
class QSpinBox;
class QSplitter;
class QTabWidget;

namespace gsr {

class AudioTracksTab;
class DbusControlAdaptor;
class GsrInfoParser;
class TrayController;

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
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
    void onSaveFullReplay();
    void onSavePartialReplay();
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
    void onPortalError(const QString &error);

    void onOpenOutputFolder();
    void onExportConfig();
    void onImportConfig();
    void onResetToDefaults();
    void onToggleLogPanel(bool visible);
    void onLanguageSelected(const QString &langCode);
    void onShowAbout();

    void onToggleWindowRequested();
    void onQuitRequested();
    void updateLiveCliPreview();

private:
    void buildMenuBar();
    QWidget *buildCaptureBar();
    QWidget *buildNormalRecordTab();
    QWidget *buildReplayTab();
    QWidget *buildAdvancedTab();
    QWidget *buildBottomLogArea();

    void applyConfigToUi(const AppConfig &config);
    [[nodiscard]] AppConfig collectConfigFromUi() const;
    void saveCurrentConfig();
    void applySplitterRatio();

    void populateCaptureTargets(const QString &preferredTarget);
    void populateContainers(const QString &preferredNormal, const QString &preferredReplay);
    void populateVideoCodecs(const QString &preferredCodec);
    void updateCaptureOptionVisibility();
    void updateBitrateModeVisibility();
    void updateYuv444Hint();
    void updateUiLockForState(RecorderController::State state);
    void appendLogLine(const QString &line);
    [[nodiscard]] static QString formatDuration(qint64 seconds);

    GsrInfoParser *m_infoParser = nullptr;
    RecorderController *m_recorder = nullptr;
    TrayController *m_tray = nullptr;
    DbusControlAdaptor *m_dbusAdaptor = nullptr;
    PortalShortcuts *m_portalShortcuts = nullptr;

    GsrCapabilities m_caps;
    AppConfig m_config;
    bool m_explicitQuit = false;
    bool m_suppressPreviewUpdate = false;
    bool m_dbusRegistered = false;
    QString m_dbusErrorMessage;
    double m_logSplitterRatio = 0.78;

    // Menu Actions
    QAction *m_importConfigAction = nullptr;
    QAction *m_resetConfigAction = nullptr;
    QAction *m_toggleLogPanelAction = nullptr;
    QAction *m_langSystemAction = nullptr;
    QAction *m_langTrAction = nullptr;
    QAction *m_langEnAction = nullptr;

    // Layout Splitter
    QSplitter *m_mainSplitter = nullptr;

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
    QLabel *m_systemBadgeLabel = nullptr;

    // Main Tabs
    QTabWidget *m_tabs = nullptr;

    // Tab 1: Normal Recording
    QWidget *m_normalSettingsGroup = nullptr;
    QLineEdit *m_recordDirEdit = nullptr;
    QComboBox *m_recordContainerCombo = nullptr;
    QCheckBox *m_recordDateFoldersCheck = nullptr;
    QPushButton *m_recordStartStopBtn = nullptr;
    QPushButton *m_recordPauseBtn = nullptr;
    QLabel *m_recordTimerLabel = nullptr;

    // Tab 2: Replay Buffer
    QWidget *m_replaySettingsGroup = nullptr;
    QLineEdit *m_replayDirEdit = nullptr;
    QComboBox *m_replayContainerCombo = nullptr;
    QSpinBox *m_replaySecondsSpin = nullptr;
    QComboBox *m_replayStorageCombo = nullptr;
    QCheckBox *m_replayRestartOnSaveCheck = nullptr;
    QCheckBox *m_replayDateFoldersCheck = nullptr;
    QLineEdit *m_replayParallelDirEdit = nullptr;
    QPushButton *m_replayStartStopBtn = nullptr;
    QPushButton *m_replaySaveFullBtn = nullptr;
    QPushButton *m_replayParallelToggleBtn = nullptr;
    QVector<QPushButton *> m_replayQuickSaveButtons;
    QSpinBox *m_replayPartialSecondsSpin = nullptr;
    QPushButton *m_replaySavePartialBtn = nullptr;
    QLabel *m_replayTimerLabel = nullptr;

    // Tab 3: Audio Tracks
    AudioTracksTab *m_audioTab = nullptr;

    // Tab 4: Advanced
    QScrollArea *m_advancedScroll = nullptr;
    QWidget *m_advancedContent = nullptr;
    QComboBox *m_videoCodecCombo = nullptr;
    QComboBox *m_encoderCombo = nullptr;
    QCheckBox *m_fallbackCpuCheck = nullptr;
    QSpinBox *m_fpsSpin = nullptr;
    QComboBox *m_framerateModeCombo = nullptr;
    QComboBox *m_bitrateModeCombo = nullptr;
    QLabel *m_qualityPresetLabel = nullptr;
    QComboBox *m_qualityPresetCombo = nullptr;
    QLabel *m_cbrBitrateLabel = nullptr;
    QSpinBox *m_cbrBitrateSpin = nullptr;
    QComboBox *m_colorRangeCombo = nullptr;
    QComboBox *m_pixelFormatCombo = nullptr;
    QLabel *m_yuv444HintLabel = nullptr;
    QComboBox *m_tuneCombo = nullptr;
    QDoubleSpinBox *m_keyintSpin = nullptr;
    QCheckBox *m_lowPowerCheck = nullptr;
    QCheckBox *m_excludeMetadataCheck = nullptr;
    QCheckBox *m_writeFirstFrameTsCheck = nullptr;
    QLineEdit *m_postScriptEdit = nullptr;
    QListWidget *m_pluginsList = nullptr;
    QLineEdit *m_ffmpegOptsEdit = nullptr;
    QLineEdit *m_ffmpegVideoOptsEdit = nullptr;
    QLineEdit *m_ffmpegAudioOptsEdit = nullptr;
    QLineEdit *m_extraArgsEdit = nullptr;

    QCheckBox *m_hideToTrayCheck = nullptr;
    QCheckBox *m_hideOnStartCheck = nullptr;
    QCheckBox *m_notifyStartCheck = nullptr;
    QCheckBox *m_notifyStopCheck = nullptr;
    QCheckBox *m_notifySavedCheck = nullptr;

    QLabel *m_dbusStatusLabel = nullptr;
    QLabel *m_portalStatusLabel = nullptr;
    QPushButton *m_bindShortcutsBtn = nullptr;

    // Bottom Preview & Logs
    QWidget *m_bottomLogPane = nullptr;
    QLineEdit *m_cliPreviewEdit = nullptr;
    QPlainTextEdit *m_logView = nullptr;
};

} // namespace gsr
