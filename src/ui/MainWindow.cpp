#include "MainWindow.h"

#include "AdvancedTab.h"
#include "AudioTracksTab.h"
#include "NormalRecordTab.h"
#include "ReplayBufferTab.h"
#include "TrayController.h"
#include "core/FormatUtils.h"
#include "core/GsrInfoParser.h"
#include "desktop/AutostartManager.h"
#include "desktop/DbusControlAdaptor.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QCloseEvent>
#include <QComboBox>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFontDatabase>
#include <QFrame>
#include <QGroupBox>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QIcon>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QSplitter>
#include <QStandardPaths>
#include <QStatusBar>
#include <QTabWidget>
#include <QTextOption>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <optional>

namespace gsr {

namespace {

constexpr const char *kGitHubRepoUrl = "https://github.com/Findowry/gsr-qt";
constexpr int kGracefulQuitTimeoutMs = 12000;

} // namespace

MainWindow::MainWindow(bool startMinimized, QWidget *parent)
    : QMainWindow(parent)
    , m_infoParser(new GsrInfoParser(this))
    , m_recorder(new RecorderController(this))
    , m_tray(new TrayController(this))
    , m_dbusAdaptor(new DbusControlAdaptor(this))
    , m_portalShortcuts(new PortalShortcuts(this))
    , m_startedMinimized(startMinimized) {
    setWindowTitle(tr("GSR Qt"));
    setWindowIcon(QIcon::fromTheme(
        QStringLiteral("gsr-qt"),
        QIcon(QStringLiteral(":/icons/gsr-qt.svg"))));

    m_config = AppConfig::load();
    m_logSplitterRatio = m_config.ui.logSplitterRatio;
    m_cliLogSplitterRatio = m_config.ui.cliLogSplitterRatio;
    resize(m_config.ui.windowWidth, m_config.ui.windowHeight);

    m_quitTimeoutTimer.setSingleShot(true);
    connect(&m_quitTimeoutTimer, &QTimer::timeout, this, [this]() {
        if (m_quitPending) {
            m_quitPending = false;
            qApp->quit();
        }
    });

    m_dbusRegistered = DbusControlAdaptor::registerService(
        this, QDBusConnection::sessionBus(), &m_dbusErrorMessage);

    buildMenuBar();

    auto *central = new QWidget(this);
    auto *rootLayout = new QVBoxLayout(central);
    rootLayout->setContentsMargins(10, 8, 10, 6);
    rootLayout->setSpacing(6);

    m_mainSplitter = new QSplitter(Qt::Vertical, central);
    m_mainSplitter->setChildrenCollapsible(false);

    auto *topScroll = new QScrollArea(m_mainSplitter);
    topScroll->setWidgetResizable(true);
    topScroll->setFrameShape(QFrame::NoFrame);
    topScroll->setMinimumHeight(110);
    topScroll->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Ignored);

    auto *topPane = new QWidget(topScroll);
    auto *topLayout = new QVBoxLayout(topPane);
    topLayout->setContentsMargins(0, 0, 0, 0);
    topLayout->setSpacing(8);

    topLayout->addWidget(buildCaptureBar());

    m_tabs = new QTabWidget(topPane);
    m_normalTab = new NormalRecordTab(m_tabs);
    m_replayTab = new ReplayBufferTab(m_tabs);
    m_audioTab = new AudioTracksTab(m_tabs);
    m_advancedTab = new AdvancedTab(m_tabs);

    m_tabs->addTab(m_normalTab, tr("Normal Recording"));
    m_tabs->addTab(m_replayTab, tr("Replay Buffer"));
    m_tabs->addTab(m_audioTab, tr("Audio Tracks"));
    m_tabs->addTab(m_advancedTab, tr("Advanced"));
    topLayout->addWidget(m_tabs, 1);

    topScroll->setWidget(topPane);

    m_mainSplitter->addWidget(topScroll);
    m_mainSplitter->addWidget(buildBottomLogArea());
    m_mainSplitter->setStretchFactor(0, 3);
    m_mainSplitter->setStretchFactor(1, 1);

    rootLayout->addWidget(m_mainSplitter, 1);
    setCentralWidget(central);

    statusBar()->showMessage(tr("Querying system capabilities..."));

    applyConfigToUi(m_config);
    m_advancedTab->setAutostartChecked(AutostartManager::isEnabled());
    updateCaptureOptionVisibility();
    m_advancedTab->updateBitrateModeVisibility();
    m_advancedTab->updateYuv444Hint();
    updateUiLockForState(RecorderController::State::Idle);
    updateLiveCliPreview();

    if (m_dbusRegistered) {
        m_advancedTab->setDbusStatusText(
            tr("Active: org.findowry.gsrqt (/org/findowry/gsrqt)"));
    } else {
        m_advancedTab->setDbusStatusText(
            tr("Registration failed: %1").arg(m_dbusErrorMessage));
    }

    connect(m_mainSplitter, &QSplitter::splitterMoved, this, [this](int, int) {
        if (!m_bottomLogPane || !m_bottomLogPane->isVisible())
            return;
        const QList<int> sizes = m_mainSplitter->sizes();
        if (sizes.size() == 2) {
            const int total = sizes[0] + sizes[1];
            if (total > 0) {
                m_logSplitterRatio = std::clamp(
                    static_cast<double>(sizes[0]) / static_cast<double>(total),
                    0.10,
                    0.95);
            }
        }
    });

    connect(m_bottomInnerSplitter, &QSplitter::splitterMoved, this, [this](int, int) {
        if (!m_bottomLogPane || !m_bottomLogPane->isVisible() || !m_bottomInnerSplitter)
            return;
        const QList<int> sizes = m_bottomInnerSplitter->sizes();
        if (sizes.size() == 2) {
            const int total = sizes[0] + sizes[1];
            if (total > 0) {
                m_cliLogSplitterRatio = std::clamp(
                    static_cast<double>(sizes[0]) / static_cast<double>(total),
                    0.10,
                    0.90);
            }
        }
    });

    connect(m_infoParser, &GsrInfoParser::infoReady, this, &MainWindow::onInfoReady);
    connect(m_infoParser, &GsrInfoParser::infoFailed, this, &MainWindow::onInfoFailed);
    connect(m_infoParser, &GsrInfoParser::audioDevicesReady, this, &MainWindow::onAudioDevicesReady);
    connect(m_infoParser, &GsrInfoParser::audioDevicesFailed, this, &MainWindow::onLogMessage);
    connect(m_infoParser, &GsrInfoParser::applicationAudioReady, this, &MainWindow::onApplicationAudioReady);
    connect(m_infoParser, &GsrInfoParser::applicationAudioFailed, this, &MainWindow::onLogMessage);

    connect(m_normalTab, &NormalRecordTab::configChanged, this, &MainWindow::updateLiveCliPreview);
    connect(m_normalTab, &NormalRecordTab::startStopRequested, this, &MainWindow::onStartStopRecording);
    connect(m_normalTab, &NormalRecordTab::pauseResumeRequested, this, &MainWindow::onPauseResumeRecording);

    connect(m_replayTab, &ReplayBufferTab::configChanged, this, &MainWindow::updateLiveCliPreview);
    connect(m_replayTab, &ReplayBufferTab::startStopRequested, this, &MainWindow::onStartStopReplay);
    connect(m_replayTab, &ReplayBufferTab::saveReplayRequested, this, &MainWindow::onSaveReplay);
    connect(m_replayTab, &ReplayBufferTab::toggleParallelRecordingRequested,
            this, &MainWindow::onToggleParallelRecording);

    connect(m_audioTab, &AudioTracksTab::refreshAudioRequested, this, [this]() {
        m_infoParser->queryAudioDevices();
        m_infoParser->queryApplicationAudio();
    });
    connect(m_audioTab, &AudioTracksTab::configChanged, this, &MainWindow::updateLiveCliPreview);

    connect(m_advancedTab, &AdvancedTab::configChanged, this, &MainWindow::updateLiveCliPreview);
    connect(m_advancedTab, &AdvancedTab::bindShortcutsRequested, this, &MainWindow::onBindShortcutsRequested);
    connect(m_advancedTab, &AdvancedTab::autostartToggled, this, &MainWindow::onAutostartToggled);

    connect(m_recorder, &RecorderController::stateChanged, this, &MainWindow::onRecorderStateChanged);
    connect(m_recorder, &RecorderController::elapsedSecondsChanged, this, &MainWindow::onElapsedSecondsChanged);
    connect(m_recorder, &RecorderController::replaySaved, this, &MainWindow::onReplaySaved);
    connect(m_recorder, &RecorderController::parallelRecordingChanged, this, &MainWindow::onParallelRecordingChanged);
    connect(m_recorder, &RecorderController::recordingFinished, this, &MainWindow::onRecordingFinished);
    connect(m_recorder, &RecorderController::statusChecked, this, &MainWindow::onStatusChecked);
    connect(m_recorder, &RecorderController::logMessage, this, &MainWindow::onLogMessage);
    connect(m_recorder, &RecorderController::warningMessage, this, [this](const QString &warn) {
        appendLogLine(tr("Warning: %1").arg(warn));
    });
    connect(m_recorder, &RecorderController::errorOccurred, this, &MainWindow::onErrorOccurred);

    connect(m_tray, &TrayController::toggleWindowRequested, this, &MainWindow::onToggleWindowRequested);
    connect(m_tray, &TrayController::startStopRecordingRequested, this, &MainWindow::onStartStopRecording);
    connect(m_tray, &TrayController::pauseResumeRequested, this, &MainWindow::onPauseResumeRecording);
    connect(m_tray, &TrayController::startStopReplayRequested, this, &MainWindow::onStartStopReplay);
    connect(m_tray, &TrayController::saveReplayRequested, this, [this]() { onSaveReplay(0); });
    connect(m_tray, &TrayController::checkIpcStatusRequested, m_recorder, &RecorderController::checkStatus);
    connect(m_tray, &TrayController::quitRequested, this, &MainWindow::onQuitRequested);
    connect(m_tray, &TrayController::trayUnavailable, this, [this]() {
        if (m_startedMinimized && !isVisible()) {
            onShowWindowRequested();
            statusBar()->showMessage(tr("System tray unavailable; showing main window."), 5000);
        }
    });

    connect(m_dbusAdaptor, &DbusControlAdaptor::showWindowRequested,
            this, &MainWindow::onShowWindowRequested);
    connect(m_dbusAdaptor, &DbusControlAdaptor::toggleRecordingRequested,
            this, &MainWindow::onSmartToggleRecordingOrReplay);
    connect(m_dbusAdaptor, &DbusControlAdaptor::saveReplayRequested,
            this, [this]() { onSaveReplay(0); });
    connect(m_dbusAdaptor, &DbusControlAdaptor::savePartialReplayRequested,
            this, &MainWindow::onSaveReplay);
    connect(m_dbusAdaptor, &DbusControlAdaptor::togglePauseRequested,
            this, &MainWindow::onPauseResumeRecording);
    connect(m_dbusAdaptor, &DbusControlAdaptor::toggleParallelRecordingRequested,
            this, &MainWindow::onToggleParallelRecording);

    connect(m_portalShortcuts, &PortalShortcuts::sessionReady,
            this, &MainWindow::onPortalSessionReady);
    connect(m_portalShortcuts, &PortalShortcuts::shortcutsUpdated,
            this, &MainWindow::onPortalShortcutsUpdated);
    connect(m_portalShortcuts, &PortalShortcuts::shortcutTriggered,
            this, &MainWindow::onPortalShortcutTriggered);
    connect(m_portalShortcuts, &PortalShortcuts::configureFallbackRequested,
            this, &MainWindow::onPortalConfigureFallback);
    connect(m_portalShortcuts, &PortalShortcuts::portalError,
            this, &MainWindow::onPortalError);

    connect(m_tabs, &QTabWidget::currentChanged, this, &MainWindow::updateLiveCliPreview);

    m_tray->show();
    m_tray->setWindowVisible(!startMinimized);

    if (!startMinimized) {
        QTimer::singleShot(0, this, &MainWindow::applySplitterRatio);
    }
    QTimer::singleShot(0, m_infoParser, &GsrInfoParser::queryAll);
}

MainWindow::~MainWindow() = default;

void MainWindow::buildMenuBar() {
    auto *fileMenu = menuBar()->addMenu(tr("&File"));

    auto *openFolderAct = fileMenu->addAction(tr("Open Output Folder"));
    connect(openFolderAct, &QAction::triggered, this, &MainWindow::onOpenOutputFolder);

    auto *exportAct = fileMenu->addAction(tr("Export Settings (.json)..."));
    connect(exportAct, &QAction::triggered, this, &MainWindow::onExportConfig);

    m_importConfigAction = fileMenu->addAction(tr("Import Settings (.json)..."));
    connect(m_importConfigAction, &QAction::triggered, this, &MainWindow::onImportConfig);

    fileMenu->addSeparator();

    auto *quitAct = fileMenu->addAction(tr("Quit"));
    quitAct->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Q));
    connect(quitAct, &QAction::triggered, this, &MainWindow::onQuitRequested);

    auto *editMenu = menuBar()->addMenu(tr("&Edit"));
    m_resetConfigAction = editMenu->addAction(tr("Reset to Default Settings..."));
    connect(m_resetConfigAction, &QAction::triggered, this, &MainWindow::onResetToDefaults);

    auto *viewMenu = menuBar()->addMenu(tr("&View"));
    m_toggleLogPanelAction = viewMenu->addAction(tr("Show CLI Preview && Log Panel"));
    m_toggleLogPanelAction->setCheckable(true);
    m_toggleLogPanelAction->setChecked(m_config.ui.showLogPanel);
    m_toggleLogPanelAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_L));
    connect(m_toggleLogPanelAction, &QAction::toggled, this, &MainWindow::onToggleLogPanel);

    auto *langMenu = viewMenu->addMenu(tr("Language / Dil"));
    auto *langGroup = new QActionGroup(langMenu);
    langGroup->setExclusive(true);

    auto addLangAction = [&](const QString &label, const QString &code) {
        QAction *act = langMenu->addAction(label);
        act->setCheckable(true);
        langGroup->addAction(act);
        connect(act, &QAction::triggered, this, [this, code]() {
            onLanguageSelected(code);
        });
        return act;
    };

    m_langSystemAction = addLangAction(tr("System Default"), QStringLiteral("system"));
    m_langTrAction = addLangAction(QStringLiteral("Türkçe"), QStringLiteral("tr"));
    m_langEnAction = addLangAction(QStringLiteral("English"), QStringLiteral("en"));

    auto *helpMenu = menuBar()->addMenu(tr("&Help"));
    auto *repoAct = helpMenu->addAction(tr("Repository"));
    connect(repoAct, &QAction::triggered, this, []() {
        QDesktopServices::openUrl(QUrl(QLatin1String(kGitHubRepoUrl)));
    });

    auto *aboutAct = helpMenu->addAction(tr("About GSR Qt"));
    connect(aboutAct, &QAction::triggered, this, &MainWindow::onShowAbout);
}

QWidget *MainWindow::buildCaptureBar() {
    m_captureGroup = new QGroupBox(tr("Capture Target && General Source"), this);
    auto *layout = new QVBoxLayout(m_captureGroup);
    layout->setSpacing(6);

    auto *row1 = new QHBoxLayout;
    row1->addWidget(new QLabel(tr("Target (-w):"), m_captureGroup));
    m_targetCombo = new QComboBox(m_captureGroup);
    row1->addWidget(m_targetCombo, 1);

    m_refreshInfoBtn = new QPushButton(QIcon::fromTheme(QStringLiteral("view-refresh")),
                                       tr("Refresh"), m_captureGroup);
    row1->addWidget(m_refreshInfoBtn);

    m_systemBadgeLabel = new QLabel(tr("Detecting..."), m_captureGroup);
    m_systemBadgeLabel->setFrameShape(QFrame::StyledPanel);
    m_systemBadgeLabel->setMargin(3);
    row1->addWidget(m_systemBadgeLabel);
    layout->addLayout(row1);

    auto *row2 = new QHBoxLayout;
    m_regionLabel = new QLabel(tr("Region (WxH+X+Y):"), m_captureGroup);
    m_regionEdit = new QLineEdit(m_captureGroup);
    m_regionEdit->setPlaceholderText(QStringLiteral("1920x1080+0+0"));
    row2->addWidget(m_regionLabel);
    row2->addWidget(m_regionEdit);

    m_scaleResCheck = new QCheckBox(tr("Scale (-s):"), m_captureGroup);
    m_scaleWidthSpin = new QSpinBox(m_captureGroup);
    m_scaleWidthSpin->setRange(16, 16384);
    m_scaleWidthSpin->setValue(1920);
    m_scaleHeightSpin = new QSpinBox(m_captureGroup);
    m_scaleHeightSpin->setRange(16, 16384);
    m_scaleHeightSpin->setValue(1080);

    row2->addWidget(m_scaleResCheck);
    row2->addWidget(m_scaleWidthSpin);
    row2->addWidget(new QLabel(QStringLiteral("×"), m_captureGroup));
    row2->addWidget(m_scaleHeightSpin);

    m_cursorCheck = new QCheckBox(tr("Record cursor"), m_captureGroup);
    m_restorePortalCheck = new QCheckBox(tr("Restore portal session"), m_captureGroup);
    row2->addWidget(m_cursorCheck);
    row2->addWidget(m_restorePortalCheck);
    row2->addStretch();
    layout->addLayout(row2);

    m_portalTokenRow = new QWidget(m_captureGroup);
    auto *tokenRowLayout = new QHBoxLayout(m_portalTokenRow);
    tokenRowLayout->setContentsMargins(0, 0, 0, 0);
    tokenRowLayout->addWidget(new QLabel(tr("Portal Token File:"), m_portalTokenRow));
    m_portalTokenEdit = new QLineEdit(m_portalTokenRow);
    m_portalTokenEdit->setObjectName(QStringLiteral("portalTokenEdit"));
    m_portalTokenEdit->setReadOnly(true);
    m_portalTokenEdit->setToolTip(
        tr("Custom -portal-session-token-filepath loaded from configuration."));
    m_portalTokenClearBtn = new QPushButton(QIcon::fromTheme(QStringLiteral("edit-clear")),
                                            tr("Clear"), m_portalTokenRow);
    m_portalTokenClearBtn->setObjectName(QStringLiteral("portalTokenClearButton"));
    tokenRowLayout->addWidget(m_portalTokenEdit, 1);
    tokenRowLayout->addWidget(m_portalTokenClearBtn);
    layout->addWidget(m_portalTokenRow);

    connect(m_portalTokenClearBtn, &QPushButton::clicked, this, [this]() {
        m_portalTokenEdit->clear();
        m_config.capture.portalSessionTokenPath.clear();
        updateCaptureOptionVisibility();
        updateLiveCliPreview();
        saveCurrentConfig();
    });

    connect(m_refreshInfoBtn, &QPushButton::clicked, m_infoParser, &GsrInfoParser::queryAll);
    connect(m_targetCombo, &QComboBox::currentIndexChanged, this, [this]() {
        updateCaptureOptionVisibility();
        updateLiveCliPreview();
    });
    connect(m_regionEdit, &QLineEdit::textChanged, this, &MainWindow::updateLiveCliPreview);
    connect(m_scaleResCheck, &QCheckBox::toggled, this, [this]() {
        updateCaptureOptionVisibility();
        updateLiveCliPreview();
    });
    connect(m_scaleWidthSpin, &QSpinBox::valueChanged, this, &MainWindow::updateLiveCliPreview);
    connect(m_scaleHeightSpin, &QSpinBox::valueChanged, this, &MainWindow::updateLiveCliPreview);
    connect(m_cursorCheck, &QCheckBox::toggled, this, &MainWindow::updateLiveCliPreview);
    connect(m_restorePortalCheck, &QCheckBox::toggled, this, &MainWindow::updateLiveCliPreview);

    return m_captureGroup;
}

QWidget *MainWindow::buildBottomLogArea() {
    m_bottomLogPane = new QWidget(m_mainSplitter);
    m_bottomLogPane->setMinimumHeight(80);
    m_bottomLogPane->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

    auto *layout = new QVBoxLayout(m_bottomLogPane);
    layout->setContentsMargins(0, 2, 0, 0);
    layout->setSpacing(4);

    auto *headerRow = new QHBoxLayout;
    headerRow->setContentsMargins(0, 0, 0, 0);
    auto *headerLabel = new QLabel(tr("Live CLI Preview & Process Log"), m_bottomLogPane);
    QFont headerFont = headerLabel->font();
    headerFont.setBold(true);
    headerLabel->setFont(headerFont);
    headerRow->addWidget(headerLabel);
    headerRow->addStretch();

    m_copyCliBtn = new QPushButton(QIcon::fromTheme(QStringLiteral("edit-copy")),
                                   tr("Copy Command"), m_bottomLogPane);
    connect(m_copyCliBtn, &QPushButton::clicked, this, [this]() {
        if (!m_cliPreviewEdit)
            return;
        if (QClipboard *clipboard = QGuiApplication::clipboard()) {
            clipboard->setText(m_cliPreviewEdit->toPlainText());
            statusBar()->showMessage(tr("CLI command copied to clipboard."), 3000);
        }
    });
    headerRow->addWidget(m_copyCliBtn);
    layout->addLayout(headerRow);

    m_bottomInnerSplitter = new QSplitter(Qt::Vertical, m_bottomLogPane);
    m_bottomInnerSplitter->setChildrenCollapsible(false);

    m_cliPreviewEdit = new QPlainTextEdit(m_bottomInnerSplitter);
    m_cliPreviewEdit->setReadOnly(true);
    m_cliPreviewEdit->setLineWrapMode(QPlainTextEdit::WidgetWidth);
    m_cliPreviewEdit->setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    m_cliPreviewEdit->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_cliPreviewEdit->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    m_cliPreviewEdit->setMinimumHeight(30);
    m_cliPreviewEdit->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));

    m_logView = new QPlainTextEdit(m_bottomInnerSplitter);
    m_logView->setReadOnly(true);
    m_logView->setMaximumBlockCount(400);
    m_logView->setMinimumHeight(30);
    m_logView->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));

    m_bottomInnerSplitter->addWidget(m_cliPreviewEdit);
    m_bottomInnerSplitter->addWidget(m_logView);
    m_bottomInnerSplitter->setStretchFactor(0, 1);
    m_bottomInnerSplitter->setStretchFactor(1, 3);
    layout->addWidget(m_bottomInnerSplitter, 1);

    return m_bottomLogPane;
}

void MainWindow::closeEvent(QCloseEvent *event) {
    saveCurrentConfig();
    if (!m_explicitQuit && m_advancedTab->hideToTrayOnClose() && m_tray->isAvailable()) {
        event->ignore();
        hide();
        m_tray->setWindowVisible(false);
        return;
    }
    if (m_quitPending) {
        event->ignore();
        return;
    }
    if (!m_explicitQuit && m_recorder->isActive()) {
        event->ignore();
        confirmAndBeginQuit();
        return;
    }
    event->accept();
    if (!m_explicitQuit) {
        m_explicitQuit = true;
        qApp->quit();
    }
}

void MainWindow::confirmAndBeginQuit() {
    if (m_quitPending)
        return;

    if (m_recorder->isActive()) {
        const auto answer = QMessageBox::question(
            this,
            tr("Quit GSR Qt"),
            tr("A recording or replay session is currently active. Stop and finalize it before quitting?"),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No);
        if (answer != QMessageBox::Yes) {
            return;
        }

        m_explicitQuit = true;
        m_quitPending = true;
        saveCurrentConfig();
        statusBar()->showMessage(tr("Finalizing active recording before quitting..."));
        m_quitTimeoutTimer.start(kGracefulQuitTimeoutMs);
        m_recorder->stop();
        return;
    }

    m_explicitQuit = true;
    saveCurrentConfig();
    qApp->quit();
}

QString MainWindow::resolvePortalParentWindow() const {
    const QString platform = QGuiApplication::platformName();
    if (platform == QLatin1String("xcb")) {
        return QStringLiteral("x11:%1").arg(static_cast<qulonglong>(winId()), 0, 16);
    }
    return {};
}

void MainWindow::onInfoReady(const GsrCapabilities &caps) {
    m_caps = caps;
    m_capsLoaded = true;
    m_suppressPreviewUpdate = true;

    const AppConfig current = collectConfigFromUi();
    populateCaptureTargets(current.capture.target);
    populateContainers(current.recording.container, current.replay.container);
    m_advancedTab->setCapabilities(caps);
    m_advancedTab->populateVideoCodecs(current.advanced.videoCodec);
    m_audioTab->setCapabilities(caps);

    m_systemBadgeLabel->setText(QStringLiteral("%1 • %2 • CLI %3")
                                    .arg(caps.vendorDisplayName(),
                                         caps.displayServerName(),
                                         caps.gsrVersion.isEmpty() ? QStringLiteral("?") : caps.gsrVersion));

    m_suppressPreviewUpdate = false;
    updateCaptureOptionVisibility();
    m_advancedTab->updateYuv444Hint();
    updateLiveCliPreview();

    if (caps.displayServer == DisplayServer::Wayland && !m_portalShortcuts->isSessionActive()) {
        m_portalShortcuts->initialize();
    } else if (caps.displayServer == DisplayServer::X11 && !m_portalShortcuts->isSessionActive()) {
        m_advancedTab->setPortalStatusText(
            tr("X11 session detected. For global shortcuts, bind org.findowry.gsrqt D-Bus methods "
               "via KDE Custom Shortcuts."));
    }

    statusBar()->showMessage(tr("Ready (%1, %2)").arg(caps.vendorDisplayName(), caps.displayServerName()), 4000);
}

void MainWindow::onInfoFailed(int exitCode, const QString &error) {
    m_systemBadgeLabel->setText(tr("CLI Error (%1)").arg(exitCode));
    appendLogLine(tr("Info error (%1): %2").arg(exitCode).arg(error));
    if (!m_capsLoaded) {
        appendLogLine(tr("Warning: System capability query failed; using fallback defaults until refresh succeeds."));
    }
    statusBar()->showMessage(error, 6000);
}

void MainWindow::onAudioDevicesReady(const QVector<AudioDevice> &devices) {
    m_audioTab->setAudioDevices(devices);
}

void MainWindow::onApplicationAudioReady(const QStringList &apps) {
    m_audioTab->setApplicationAudio(apps);
}

void MainWindow::onStartStopRecording() {
    const auto st = m_recorder->state();
    if (st == RecorderController::State::Recording || st == RecorderController::State::Paused) {
        m_recorder->stop();
        return;
    }
    if (st != RecorderController::State::Idle) {
        return;
    }

    m_lastFinishedErrorNotified.clear();
    const AppConfig cfg = collectConfigFromUi();
    if (m_recorder->start(cfg, m_caps, RecordingMode::Normal)) {
        m_config = cfg;
        saveCurrentConfig();
        if (cfg.ui.hideWhenRecordingStarts && m_tray->isAvailable()) {
            hide();
            m_tray->setWindowVisible(false);
        }
        if (cfg.ui.notifyOnStart) {
            m_tray->showNotification(tr("GSR Qt"), tr("Recording started."));
        }
    }
}

void MainWindow::onPauseResumeRecording() {
    m_recorder->togglePause();
}

void MainWindow::onStartStopReplay() {
    const auto st = m_recorder->state();
    if (st == RecorderController::State::Replaying) {
        m_recorder->stop();
        return;
    }
    if (st != RecorderController::State::Idle) {
        return;
    }

    m_lastFinishedErrorNotified.clear();
    const AppConfig cfg = collectConfigFromUi();
    if (m_recorder->start(cfg, m_caps, RecordingMode::Replay)) {
        m_config = cfg;
        saveCurrentConfig();
        if (cfg.ui.hideWhenRecordingStarts && m_tray->isAvailable()) {
            hide();
            m_tray->setWindowVisible(false);
        }
        if (cfg.ui.notifyOnStart) {
            m_tray->showNotification(tr("GSR Qt"), tr("Replay buffer started."));
        }
    }
}

void MainWindow::onSaveReplay(int seconds) {
    m_recorder->saveReplay(seconds, std::nullopt);
}

void MainWindow::onToggleParallelRecording() {
    m_recorder->toggleParallelRecording();
}

void MainWindow::onSmartToggleRecordingOrReplay() {
    const auto st = m_recorder->state();
    if (st == RecorderController::State::Replaying) {
        onStartStopReplay();
    } else if (st == RecorderController::State::Recording || st == RecorderController::State::Paused) {
        onStartStopRecording();
    } else if (m_tabs && m_tabs->currentIndex() == 1) {
        onStartStopReplay();
    } else {
        onStartStopRecording();
    }
}

void MainWindow::onRecorderStateChanged(RecorderController::State state) {
    m_tray->setState(state, m_recorder->elapsedSeconds());
    updateUiLockForState(state);

    switch (state) {
    case RecorderController::State::Idle:
        m_normalTab->setElapsedText(QStringLiteral("00:00:00"));
        m_replayTab->setElapsedText(QStringLiteral("00:00:00"));
        statusBar()->showMessage(tr("Idle"), 3000);
        break;
    case RecorderController::State::Starting:
        statusBar()->showMessage(tr("Starting..."));
        break;
    case RecorderController::State::Recording:
        statusBar()->showMessage(tr("Recording in progress"));
        break;
    case RecorderController::State::Paused:
        statusBar()->showMessage(tr("Recording paused"));
        break;
    case RecorderController::State::Replaying:
        statusBar()->showMessage(tr("Replay buffer active"));
        break;
    case RecorderController::State::Stopping:
        statusBar()->showMessage(tr("Stopping and finalizing output..."));
        break;
    }
}

void MainWindow::onElapsedSecondsChanged(qint64 seconds) {
    const QString formatted = formatDuration(seconds);
    const auto st = m_recorder->state();
    if (st == RecorderController::State::Recording || st == RecorderController::State::Paused) {
        m_normalTab->setElapsedText(formatted);
    } else if (st == RecorderController::State::Replaying) {
        m_replayTab->setElapsedText(formatted);
    }
    m_tray->setElapsedSeconds(seconds);
}

void MainWindow::onReplaySaved(const QString &filePath) {
    appendLogLine(tr("Replay saved: %1").arg(filePath));
    statusBar()->showMessage(tr("Replay saved: %1").arg(filePath), 5000);
    if (m_advancedTab->notifyOnSaved()) {
        m_tray->showNotification(tr("GSR Qt"), tr("Replay saved: %1").arg(filePath));
    }
}

void MainWindow::onParallelRecordingChanged(bool active, const QString &savedFilePath) {
    m_replayTab->setParallelRecordingActive(active);
    if (active) {
        appendLogLine(tr("Parallel recording started (-ro)."));
        statusBar()->showMessage(tr("Parallel recording in progress (-ro)"), 4000);
    } else if (!savedFilePath.isEmpty()) {
        const QString msg = tr("Parallel recording saved: %1").arg(savedFilePath);
        appendLogLine(msg);
        statusBar()->showMessage(msg, 5000);
        if (m_advancedTab->notifyOnSaved()) {
            m_tray->showNotification(tr("GSR Qt"), msg);
        }
    }
}

void MainWindow::onRecordingFinished(const QString &filePath, bool success, const QString &message) {
    appendLogLine(message);
    statusBar()->showMessage(message, 6000);

    if (!success) {
        m_lastFinishedErrorNotified = message;
        m_tray->showNotification(tr("GSR Qt"), message, true);
    } else if (m_recorder->currentMode() == RecordingMode::Normal) {
        if (m_advancedTab->notifyOnSaved()) {
            const QString body = filePath.isEmpty()
                ? tr("Recording saved.")
                : tr("Recording saved: %1").arg(filePath);
            m_tray->showNotification(tr("GSR Qt"), body);
        }
    } else if (m_advancedTab->notifyOnStop()) {
        m_tray->showNotification(tr("GSR Qt"), tr("Replay buffer stopped."));
    }

    if (m_quitPending) {
        m_quitTimeoutTimer.stop();
        m_quitPending = false;
        qApp->quit();
    }
}

void MainWindow::onStatusChecked(bool running) {
    const QString msg = running
        ? tr("IPC status: gpu-screen-recorder is running (%1)").arg(m_recorder->ipcSocketPath())
        : tr("IPC status: no active socket responding.");
    appendLogLine(msg);
    statusBar()->showMessage(msg, 4000);
}

void MainWindow::onLogMessage(const QString &line) {
    appendLogLine(line);
}

void MainWindow::onErrorOccurred(const QString &message) {
    appendLogLine(tr("ERROR: %1").arg(message));
    statusBar()->showMessage(message, 6000);
    QTimer::singleShot(0, this, [this, message]() {
        const bool alreadyNotified = (!m_lastFinishedErrorNotified.isEmpty() &&
                                      m_lastFinishedErrorNotified == message);
        if (alreadyNotified) {
            m_lastFinishedErrorNotified.clear();
        }
        if (m_recorder->state() != RecorderController::State::Idle || m_quitPending) {
            return;
        }
        if (isVisible()) {
            QMessageBox::warning(this, tr("GSR Qt"), message);
        } else if (m_tray->isAvailable()) {
            if (!alreadyNotified) {
                m_tray->showNotification(tr("GSR Qt"), message, true);
            }
        } else {
            onShowWindowRequested();
            QMessageBox::warning(this, tr("GSR Qt"), message);
        }
    });
}

void MainWindow::onPortalSessionReady(bool ok, const QString &error) {
    if (ok) {
        m_advancedTab->setPortalStatusText(tr("Portal session open; querying bound shortcuts..."));
    } else {
        m_advancedTab->setPortalStatusText(tr("Portal unavailable: %1").arg(error));
        appendLogLine(tr("PortalShortcuts: %1").arg(error));
    }
}

void MainWindow::onPortalShortcutsUpdated(const QVector<PortalShortcutInfo> &shortcuts) {
    if (shortcuts.isEmpty()) {
        m_advancedTab->setPortalStatusText(
            tr("Portal session active. No shortcuts bound yet; click 'Configure System Shortcuts'."));
        return;
    }

    QStringList parts;
    for (const PortalShortcutInfo &info : shortcuts) {
        const QString trig = info.triggerDescription.isEmpty()
            ? tr("Unassigned")
            : info.triggerDescription;
        parts.append(QStringLiteral("%1 (%2)").arg(info.id, trig));
    }
    m_advancedTab->setPortalStatusText(
        tr("Active portal shortcuts: %1").arg(parts.join(QStringLiteral(" | "))));
}

void MainWindow::onPortalShortcutTriggered(const QString &shortcutId) {
    appendLogLine(tr("Portal shortcut triggered: %1").arg(shortcutId));
    if (shortcutId == QLatin1String("toggle_recording")) {
        onSmartToggleRecordingOrReplay();
    } else if (shortcutId == QLatin1String("toggle_pause")) {
        onPauseResumeRecording();
    } else if (shortcutId == QLatin1String("save_replay")) {
        onSaveReplay(0);
    } else if (shortcutId == QLatin1String("save_replay_30s")) {
        onSaveReplay(30);
    } else if (shortcutId == QLatin1String("toggle_parallel_recording")) {
        onToggleParallelRecording();
    }
}

void MainWindow::onPortalConfigureFallback(const QString &reason) {
    appendLogLine(tr("Portal ConfigureShortcuts fallback: %1").arg(reason));

    const QString kcmshell6 = QStandardPaths::findExecutable(QStringLiteral("kcmshell6"));
    if (!kcmshell6.isEmpty() && QProcess::startDetached(kcmshell6, {QStringLiteral("kcm_keys")})) {
        statusBar()->showMessage(tr("Opened KDE Shortcuts settings."), 4000);
        return;
    }

    const QString systemSettings = QStandardPaths::findExecutable(QStringLiteral("systemsettings"));
    if (!systemSettings.isEmpty() && QProcess::startDetached(systemSettings, {QStringLiteral("kcm_keys")})) {
        statusBar()->showMessage(tr("Opened KDE Shortcuts settings."), 4000);
        return;
    }

    QMessageBox::information(
        this,
        tr("Configure System Shortcuts"),
        tr("Global shortcuts configuration dialog could not be opened automatically (%1).\n\n"
           "You can edit GSR Qt shortcuts directly in your desktop environment's System Settings.")
            .arg(reason));
}

void MainWindow::onPortalError(const QString &error) {
    m_advancedTab->setPortalStatusText(error);
    appendLogLine(tr("PortalShortcuts error: %1").arg(error));
    statusBar()->showMessage(error, 5000);
}

void MainWindow::onBindShortcutsRequested() {
    m_portalShortcuts->openShortcutConfiguration(
        PortalShortcuts::defaultShortcuts(),
        resolvePortalParentWindow());
}

void MainWindow::onAutostartToggled(bool enabled) {
    QString err;
    if (!AutostartManager::setEnabled(enabled, &err)) {
        m_advancedTab->setAutostartChecked(AutostartManager::isEnabled());
        appendLogLine(tr("Autostart error: %1").arg(err));
        QMessageBox::warning(this, tr("Autostart Error"), err);
        return;
    }

    statusBar()->showMessage(
        enabled
            ? tr("Autostart enabled (minimized to system tray at login).")
            : tr("Autostart disabled."),
        4000);
}

void MainWindow::onOpenOutputFolder() {
    QString dirPath = (m_tabs && m_tabs->currentIndex() == 1)
        ? m_replayTab->outputDir()
        : m_normalTab->outputDir();
    if (dirPath.isEmpty()) {
        dirPath = AppConfig::defaultOutputDirectory();
    }
    QDir().mkpath(dirPath);
    if (!QDesktopServices::openUrl(QUrl::fromLocalFile(dirPath))) {
        statusBar()->showMessage(tr("Could not open folder: %1").arg(dirPath), 4000);
    }
}

void MainWindow::onExportConfig() {
    const QString filePath = QFileDialog::getSaveFileName(
        this,
        tr("Export Settings"),
        AppConfig::defaultOutputDirectory() + QStringLiteral("/gsr-qt-config.json"),
        tr("JSON Files (*.json);;All Files (*)"));
    if (filePath.isEmpty())
        return;

    const AppConfig cfg = collectConfigFromUi();
    QString err;
    if (!cfg.save(filePath, &err)) {
        QMessageBox::warning(this, tr("Export Error"), err);
        return;
    }
    statusBar()->showMessage(tr("Settings exported to: %1").arg(filePath), 4000);
}

void MainWindow::onImportConfig() {
    if (m_recorder->isActive()) {
        QMessageBox::information(this, tr("Import Settings"),
                                 tr("Settings cannot be imported while recording or replay is active."));
        return;
    }

    const QString filePath = QFileDialog::getOpenFileName(
        this,
        tr("Import Settings"),
        QDir::homePath(),
        tr("JSON Files (*.json);;All Files (*)"));
    if (filePath.isEmpty())
        return;

    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(this, tr("Import Error"),
                             tr("Could not open file: %1").arg(file.errorString()));
        return;
    }

    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        QMessageBox::warning(this, tr("Import Error"),
                             tr("Invalid JSON file: %1").arg(parseError.errorString()));
        return;
    }

    const AppConfig imported = AppConfig::fromJson(doc.object());
    QStringList securityItems;
    if (!imported.capture.portalSessionTokenPath.trimmed().isEmpty()) {
        securityItems.append(tr("• Portal session token path (-portal-session-token-filepath): %1")
                                 .arg(imported.capture.portalSessionTokenPath.trimmed()));
    }
    if (!imported.advanced.postRecordScript.trimmed().isEmpty()) {
        securityItems.append(tr("• Post-recording script (-sc): %1")
                                 .arg(imported.advanced.postRecordScript.trimmed()));
    }
    if (!imported.advanced.plugins.isEmpty()) {
        securityItems.append(tr("• Plugins (-p): %1")
                                 .arg(imported.advanced.plugins.join(QStringLiteral(", "))));
    }
    if (!imported.advanced.extraCliArgs.trimmed().isEmpty()) {
        securityItems.append(tr("• Extra CLI arguments: %1")
                                 .arg(imported.advanced.extraCliArgs.trimmed()));
    }
    if (!securityItems.isEmpty()) {
        const auto confirm = QMessageBox::warning(
            this,
            tr("Confirm Imported Settings"),
            tr("This configuration file contains executable or custom command options:\n\n%1\n\n"
               "Only import files from sources you trust. Continue importing?")
                .arg(securityItems.join(QLatin1Char('\n'))),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No);
        if (confirm != QMessageBox::Yes) {
            statusBar()->showMessage(tr("Settings import canceled."), 3000);
            return;
        }
    }

    m_config = imported;
    m_logSplitterRatio = m_config.ui.logSplitterRatio;
    m_cliLogSplitterRatio = m_config.ui.cliLogSplitterRatio;
    applyConfigToUi(m_config);
    updateCaptureOptionVisibility();
    m_advancedTab->updateBitrateModeVisibility();
    m_advancedTab->updateYuv444Hint();
    updateLiveCliPreview();
    saveCurrentConfig();
    applySplitterRatio();

    statusBar()->showMessage(tr("Settings imported from: %1").arg(filePath), 4000);
}

void MainWindow::onResetToDefaults() {
    if (m_recorder->isActive()) {
        QMessageBox::information(this, tr("Reset to Default Settings"),
                                 tr("Settings cannot be reset while recording or replay is active."));
        return;
    }

    const auto answer = QMessageBox::question(
        this,
        tr("Reset to Default Settings"),
        tr("Reset all recording, audio, advanced, and UI settings to their defaults?"),
        QMessageBox::Yes | QMessageBox::No,
        QMessageBox::No);

    if (answer != QMessageBox::Yes)
        return;

    m_config = AppConfig::createDefault();
    if (!m_caps.monitors.isEmpty()) {
        m_config.capture.target = m_caps.monitors.first().name;
    } else if (m_caps.supportsPortal) {
        m_config.capture.target = QStringLiteral("portal");
    }

    m_logSplitterRatio = m_config.ui.logSplitterRatio;
    m_cliLogSplitterRatio = m_config.ui.cliLogSplitterRatio;
    applyConfigToUi(m_config);
    updateCaptureOptionVisibility();
    m_advancedTab->updateBitrateModeVisibility();
    m_advancedTab->updateYuv444Hint();
    updateLiveCliPreview();
    saveCurrentConfig();
    applySplitterRatio();

    statusBar()->showMessage(tr("Settings reset to defaults."), 4000);
}

void MainWindow::onToggleLogPanel(bool visible) {
    if (!m_bottomLogPane)
        return;
    m_bottomLogPane->setVisible(visible);
    if (visible) {
        QTimer::singleShot(0, this, &MainWindow::applySplitterRatio);
    }
}

void MainWindow::onLanguageSelected(const QString &langCode) {
    m_config.ui.language = langCode;
    saveCurrentConfig();
    QMessageBox::information(
        this,
        tr("Language Changed"),
        tr("Language preference has been saved. Please restart GSR Qt for the change to take full effect."));
}

void MainWindow::onShowAbout() {
    const QString cliVer = m_caps.gsrVersion.isEmpty()
        ? tr("Unknown (--info unavailable)")
        : m_caps.gsrVersion;

    const QString text = tr(
        "<h3>GSR Qt (gsr-qt)</h3>"
        "<p>Version: <b>%1</b></p>"
        "<p><i>The good old desktop window for GPU Screen Recorder.</i></p>"
        "<p>Modern C++20 / Qt6 Widgets frontend for <code>gpu-screen-recorder</code>.</p>"
        "<p><b>Detected CLI Version:</b> %2 (%3, %4)</p>"
        "<p><b>Repository:</b> <a href=\"%5\">%5</a></p>")
        .arg(QCoreApplication::applicationVersion(),
             cliVer,
             m_caps.vendorDisplayName(),
             m_caps.displayServerName(),
             QLatin1String(kGitHubRepoUrl));

    QMessageBox::about(this, tr("About GSR Qt"), text);
}

void MainWindow::onShowWindowRequested() {
    TrayController::bringWindowToFront(this);
    m_tray->setWindowVisible(true);
    if (!m_splitterApplied) {
        QTimer::singleShot(0, this, &MainWindow::applySplitterRatio);
    }
}

void MainWindow::onToggleWindowRequested() {
    if (isVisible() && !isMinimized()) {
        hide();
        m_tray->setWindowVisible(false);
    } else {
        onShowWindowRequested();
    }
}

void MainWindow::onQuitRequested() {
    confirmAndBeginQuit();
}

void MainWindow::applyConfigToUi(const AppConfig &config) {
    m_suppressPreviewUpdate = true;

    populateCaptureTargets(config.capture.target);
    m_regionEdit->setText(config.capture.regionGeometry);
    m_scaleResCheck->setChecked(config.capture.scaleResolution);
    m_scaleWidthSpin->setValue(config.capture.scaleWidth);
    m_scaleHeightSpin->setValue(config.capture.scaleHeight);
    m_cursorCheck->setChecked(config.capture.recordCursor);
    m_restorePortalCheck->setChecked(config.capture.restorePortalSession);
    if (m_portalTokenEdit) {
        m_portalTokenEdit->setText(config.capture.portalSessionTokenPath.trimmed());
    }

    populateContainers(config.recording.container, config.replay.container);
    m_normalTab->loadFromConfig(config.recording);
    m_replayTab->loadFromConfig(config.replay);
    m_audioTab->loadFromConfig(config.audio);
    m_advancedTab->loadFromConfig(config.advanced, config.ui);

    if (m_toggleLogPanelAction) {
        const QSignalBlocker blocker(m_toggleLogPanelAction);
        m_toggleLogPanelAction->setChecked(config.ui.showLogPanel);
    }
    if (m_bottomLogPane) {
        m_bottomLogPane->setVisible(config.ui.showLogPanel);
    }

    if (m_langSystemAction && m_langTrAction && m_langEnAction) {
        if (config.ui.language == QLatin1String("tr")) {
            m_langTrAction->setChecked(true);
        } else if (config.ui.language == QLatin1String("en")) {
            m_langEnAction->setChecked(true);
        } else {
            m_langSystemAction->setChecked(true);
        }
    }

    m_suppressPreviewUpdate = false;
}

AppConfig MainWindow::collectConfigFromUi() const {
    AppConfig cfg = m_config;

    cfg.capture.target = m_targetCombo->currentData().toString();
    cfg.capture.regionGeometry = m_regionEdit->text().trimmed();
    cfg.capture.scaleResolution = m_scaleResCheck->isChecked();
    cfg.capture.scaleWidth = m_scaleWidthSpin->value();
    cfg.capture.scaleHeight = m_scaleHeightSpin->value();
    cfg.capture.recordCursor = m_cursorCheck->isChecked();
    cfg.capture.restorePortalSession = m_restorePortalCheck->isChecked();
    cfg.capture.portalSessionTokenPath = m_portalTokenEdit
        ? m_portalTokenEdit->text().trimmed()
        : QString();

    cfg.recording = m_normalTab->toConfig();
    cfg.replay = m_replayTab->toConfig();
    cfg.audio = m_audioTab->toConfig();
    m_advancedTab->collectConfig(cfg.advanced, cfg.ui);

    cfg.ui.showLogPanel = m_toggleLogPanelAction ? m_toggleLogPanelAction->isChecked() : true;
    cfg.ui.logSplitterRatio = std::clamp(m_logSplitterRatio, 0.10, 0.95);
    cfg.ui.cliLogSplitterRatio = std::clamp(m_cliLogSplitterRatio, 0.10, 0.90);

    const QSize winSize = isMaximized() ? normalGeometry().size() : size();
    if (winSize.isValid() && winSize.width() >= 480 && winSize.height() >= 400) {
        cfg.ui.windowWidth = std::clamp(winSize.width(), 480, 7680);
        cfg.ui.windowHeight = std::clamp(winSize.height(), 400, 4320);
    }

    if (m_langTrAction && m_langTrAction->isChecked()) {
        cfg.ui.language = QStringLiteral("tr");
    } else if (m_langEnAction && m_langEnAction->isChecked()) {
        cfg.ui.language = QStringLiteral("en");
    } else {
        cfg.ui.language = QStringLiteral("system");
    }

    return cfg;
}

void MainWindow::saveCurrentConfig() {
    m_config = collectConfigFromUi();
    QString err;
    if (!m_config.save(AppConfig::defaultConfigFilePath(), &err)) {
        appendLogLine(err);
    }
}

void MainWindow::applySplitterRatio() {
    if (!m_mainSplitter || !m_bottomLogPane || !m_bottomLogPane->isVisible())
        return;

    m_splitterApplied = true;

    const int total = qMax(190, m_mainSplitter->height());
    const int topHeight = qMax(110, qRound(static_cast<double>(total) * std::clamp(m_logSplitterRatio, 0.10, 0.95)));
    const int bottomHeight = qMax(80, total - topHeight);
    m_mainSplitter->setSizes({topHeight, bottomHeight});

    if (m_bottomInnerSplitter) {
        const int innerTotal = qMax(60, m_bottomInnerSplitter->height() > 0
                                            ? m_bottomInnerSplitter->height()
                                            : qMax(60, bottomHeight - 24));
        const int cliHeight = qMax(30, qRound(static_cast<double>(innerTotal) *
                                              std::clamp(m_cliLogSplitterRatio, 0.10, 0.90)));
        const int logHeight = qMax(30, innerTotal - cliHeight);
        m_bottomInnerSplitter->setSizes({cliHeight, logHeight});
    }
}

void MainWindow::populateCaptureTargets(const QString &preferredTarget) {
    const QSignalBlocker blocker(m_targetCombo);
    m_targetCombo->clear();

    if (!m_capsLoaded) {
        if (!preferredTarget.isEmpty()) {
            m_targetCombo->addItem(preferredTarget, preferredTarget);
        } else {
            m_targetCombo->addItem(tr("Detecting capture targets..."), QString());
        }
        m_targetCombo->setCurrentIndex(0);
        return;
    }

    for (const MonitorInfo &mon : m_caps.monitors) {
        const QString label = (mon.width > 0 && mon.height > 0)
            ? tr("Monitor %1 (%2×%3)").arg(mon.name).arg(mon.width).arg(mon.height)
            : tr("Monitor %1").arg(mon.name);
        m_targetCombo->addItem(label, mon.name);
    }

    if (m_caps.supportsPortal) {
        m_targetCombo->addItem(tr("Desktop Portal (Wayland)"), QStringLiteral("portal"));
    }
    if (m_caps.supportsRegion) {
        m_targetCombo->addItem(tr("Region Capture (WxH+X+Y)"), QStringLiteral("region"));
    }
    if (m_caps.supportsWindow) {
        m_targetCombo->addItem(tr("Window (X11 Window ID / window)"), QStringLiteral("window"));
    }
    if (m_caps.supportsFocused) {
        m_targetCombo->addItem(tr("Focused Window (X11)"), QStringLiteral("focused"));
    }

    for (const QString &v4l2 : m_caps.uniqueV4l2Devices()) {
        m_targetCombo->addItem(tr("Camera (%1)").arg(v4l2), v4l2);
    }

    if (!preferredTarget.isEmpty()) {
        int idx = m_targetCombo->findData(preferredTarget);
        if (idx < 0) {
            if (preferredTarget == QLatin1String("portal") &&
                !m_caps.supportsPortal &&
                m_targetCombo->count() > 0) {
                idx = 0;
            } else {
                m_targetCombo->addItem(preferredTarget, preferredTarget);
                idx = m_targetCombo->count() - 1;
            }
        }
        m_targetCombo->setCurrentIndex(idx);
    } else if (m_targetCombo->count() > 0) {
        m_targetCombo->setCurrentIndex(0);
    } else {
        m_targetCombo->addItem(QStringLiteral("screen"), QStringLiteral("screen"));
        m_targetCombo->setCurrentIndex(0);
    }
}

void MainWindow::populateContainers(const QString &preferredNormal, const QString &preferredReplay) {
    QStringList fileContainers;
    for (const QString &c : m_caps.containers) {
        if (c != QLatin1String("whip")) {
            fileContainers.append(c);
        }
    }
    if (fileContainers.isEmpty()) {
        fileContainers = {
            QStringLiteral("mp4"),
            QStringLiteral("mkv"),
            QStringLiteral("webm"),
            QStringLiteral("flv"),
            QStringLiteral("mov"),
            QStringLiteral("ts"),
            QStringLiteral("m3u8")
        };
    }

    m_normalTab->setContainers(fileContainers, preferredNormal);
    m_replayTab->setContainers(fileContainers, preferredReplay);
}

void MainWindow::updateCaptureOptionVisibility() {
    const QString target = m_targetCombo->currentData().toString();
    const bool isRegion = (target == QLatin1String("region"));
    const bool isPortal = (target == QLatin1String("portal"));
    const bool isFocused = (target == QLatin1String("focused"));

    m_regionLabel->setVisible(isRegion);
    m_regionEdit->setVisible(isRegion);
    m_restorePortalCheck->setVisible(isPortal);
    if (m_portalTokenRow) {
        m_portalTokenRow->setVisible(m_portalTokenEdit && !m_portalTokenEdit->text().trimmed().isEmpty());
    }

    const bool dimsEnabled = isFocused || m_scaleResCheck->isChecked();
    m_scaleResCheck->setEnabled(!isFocused);
    m_scaleWidthSpin->setEnabled(dimsEnabled);
    m_scaleHeightSpin->setEnabled(dimsEnabled);
}

void MainWindow::updateUiLockForState(RecorderController::State state) {
    const bool idle = (state == RecorderController::State::Idle);

    m_captureGroup->setEnabled(idle);
    m_audioTab->setEnabled(idle);
    m_advancedTab->setSettingsEnabled(idle);
    if (m_importConfigAction)
        m_importConfigAction->setEnabled(idle);
    if (m_resetConfigAction)
        m_resetConfigAction->setEnabled(idle);

    m_normalTab->updateForState(state);
    m_replayTab->updateForState(
        state,
        m_recorder->hasParallelRecordDir(),
        m_recorder->isParallelRecordingActive());
}

void MainWindow::updateReplayRamEstimate(const AppConfig &cfg) {
    if (!m_replayTab)
        return;

    int width = 1920;
    int height = 1080;

    if (cfg.capture.scaleResolution && cfg.capture.scaleWidth > 0 && cfg.capture.scaleHeight > 0) {
        width = cfg.capture.scaleWidth;
        height = cfg.capture.scaleHeight;
    } else if (cfg.capture.target == QLatin1String("region")) {
        static const QRegularExpression kRegionRe(QStringLiteral("^(\\d+)x(\\d+)\\+\\d+\\+\\d+$"));
        const QRegularExpressionMatch m = kRegionRe.match(cfg.capture.regionGeometry.trimmed());
        if (m.hasMatch()) {
            width = m.captured(1).toInt();
            height = m.captured(2).toInt();
        }
    } else {
        for (const MonitorInfo &mon : m_caps.monitors) {
            if (mon.name == cfg.capture.target && mon.width > 0 && mon.height > 0) {
                width = mon.width;
                height = mon.height;
                break;
            }
        }
    }

    int activeTracks = 0;
    for (const AudioTrackConfig &track : cfg.audio.tracks) {
        if (!track.sources.isEmpty() || track.invertAppAudio) {
            ++activeTracks;
        }
    }

    const ReplayRamEstimate est = estimateReplayRamUsage(
        cfg.replay.storage,
        cfg.replay.bufferSeconds,
        cfg.advanced.bitrateMode,
        cfg.advanced.cbrBitrateKbps,
        cfg.advanced.qualityPreset,
        width,
        height,
        cfg.advanced.fps,
        activeTracks,
        cfg.audio.bitrateKbps);

    if (est.usesDisk) {
        m_replayTab->setRamEstimateText(tr("Estimated RAM usage: minimal (using Disk storage)"));
    } else if (est.exact) {
        m_replayTab->setRamEstimateText(
            tr("Estimated RAM usage: %1 (CBR %2 kbps)")
                .arg(formatMegabytes(est.megabytes))
                .arg(cfg.advanced.cbrBitrateKbps));
    } else {
        m_replayTab->setRamEstimateText(
            tr("Estimated RAM usage: ~%1 (varies with scene complexity)")
                .arg(formatMegabytes(est.megabytes)));
    }
}

void MainWindow::updateLiveCliPreview() {
    if (m_suppressPreviewUpdate || !m_cliPreviewEdit)
        return;

    const AppConfig cfg = collectConfigFromUi();
    updateReplayRamEstimate(cfg);

    if (!m_capsLoaded && cfg.capture.target.isEmpty()) {
        m_cliPreviewEdit->setPlainText(tr("Querying system capabilities..."));
        return;
    }

    BuildOptions opts;
    opts.mode = (m_tabs->currentIndex() == 1) ? RecordingMode::Replay : RecordingMode::Normal;
    opts.ipcSocketPath = RecorderController::previewIpcSocketPath();

    const BuildResult res = CommandBuilder::build(cfg, m_caps, opts);
    if (res.ok) {
        m_cliPreviewEdit->setPlainText(formatRedactedShellCommand(QStringLiteral("gpu-screen-recorder"), res.arguments));
    } else {
        m_cliPreviewEdit->setPlainText(tr("[Invalid setting] %1").arg(res.error));
    }
}

void MainWindow::appendLogLine(const QString &line) {
    if (m_logView && !line.isEmpty()) {
        m_logView->appendPlainText(line);
    }
}

} // namespace gsr
