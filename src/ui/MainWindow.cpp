#include "MainWindow.h"

#include "AudioTracksTab.h"
#include "TrayController.h"
#include "core/GsrInfoParser.h"
#include "desktop/DbusControlAdaptor.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFontDatabase>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QSplitter>
#include <QStatusBar>
#include <QTabWidget>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>

namespace gsr {

namespace {

constexpr const char *kGitHubRepoUrl = "https://github.com/Findowry/gsr-qt";

struct QuickReplayPreset {
    const char *label;
    int seconds;
};

constexpr QuickReplayPreset kQuickReplayPresets[] = {
    {"Tam Tampon", 0},
    {"Son 10 sn", 10},
    {"Son 30 sn", 30},
    {"Son 1 dk", 60},
    {"Son 5 dk", 300},
    {"Son 10 dk", 600},
    {"Son 30 dk", 1800}
};

} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , m_infoParser(new GsrInfoParser(this))
    , m_recorder(new RecorderController(this))
    , m_tray(new TrayController(this))
    , m_dbusAdaptor(new DbusControlAdaptor(this))
    , m_portalShortcuts(new PortalShortcuts(this)) {
    setWindowTitle(tr("GPU Screen Recorder Qt"));
    setWindowIcon(QIcon::fromTheme(
        QStringLiteral("media-record"),
        QIcon::fromTheme(QStringLiteral("camera-video"))));
    resize(800, 760);

    m_config = AppConfig::load();
    m_logSplitterRatio = m_config.ui.logSplitterRatio;

    m_dbusRegistered = DbusControlAdaptor::registerService(
        this, QDBusConnection::sessionBus(), &m_dbusErrorMessage);

    buildMenuBar();

    auto *central = new QWidget(this);
    auto *rootLayout = new QVBoxLayout(central);
    rootLayout->setContentsMargins(10, 8, 10, 6);
    rootLayout->setSpacing(6);

    m_mainSplitter = new QSplitter(Qt::Vertical, central);
    m_mainSplitter->setChildrenCollapsible(false);

    auto *topPane = new QWidget(m_mainSplitter);
    auto *topLayout = new QVBoxLayout(topPane);
    topLayout->setContentsMargins(0, 0, 0, 0);
    topLayout->setSpacing(8);

    topLayout->addWidget(buildCaptureBar());

    m_tabs = new QTabWidget(topPane);
    m_tabs->addTab(buildNormalRecordTab(), tr("1. Normal Kayıt"));
    m_tabs->addTab(buildReplayTab(), tr("2. Replay Buffer"));
    m_audioTab = new AudioTracksTab(m_tabs);
    m_tabs->addTab(m_audioTab, tr("3. Ses İzleri"));
    m_tabs->addTab(buildAdvancedTab(), tr("4. Gelişmiş"));
    topLayout->addWidget(m_tabs, 1);

    m_mainSplitter->addWidget(topPane);
    m_mainSplitter->addWidget(buildBottomLogArea());
    m_mainSplitter->setStretchFactor(0, 3);
    m_mainSplitter->setStretchFactor(1, 1);

    rootLayout->addWidget(m_mainSplitter, 1);
    setCentralWidget(central);

    statusBar()->showMessage(tr("Sistem yetenekleri sorgulanıyor..."));

    applyConfigToUi(m_config);
    updateCaptureOptionVisibility();
    updateBitrateModeVisibility();
    updateYuv444Hint();
    updateUiLockForState(RecorderController::State::Idle);
    updateLiveCliPreview();

    if (m_dbusRegistered) {
        m_dbusStatusLabel->setText(
            tr("Aktif: org.findowry.gsrqt (/org/findowry/gsrqt)"));
    } else {
        m_dbusStatusLabel->setText(
            tr("Kayıt başarısız: %1").arg(m_dbusErrorMessage));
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
                    0.20,
                    0.95);
            }
        }
    });

    connect(m_infoParser, &GsrInfoParser::infoReady, this, &MainWindow::onInfoReady);
    connect(m_infoParser, &GsrInfoParser::infoFailed, this, &MainWindow::onInfoFailed);
    connect(m_infoParser, &GsrInfoParser::audioDevicesReady, this, &MainWindow::onAudioDevicesReady);
    connect(m_infoParser, &GsrInfoParser::audioDevicesFailed, this, &MainWindow::onLogMessage);
    connect(m_infoParser, &GsrInfoParser::applicationAudioReady, this, &MainWindow::onApplicationAudioReady);
    connect(m_infoParser, &GsrInfoParser::applicationAudioFailed, this, &MainWindow::onLogMessage);

    connect(m_audioTab, &AudioTracksTab::refreshAudioRequested, this, [this]() {
        m_infoParser->queryAudioDevices();
        m_infoParser->queryApplicationAudio();
    });
    connect(m_audioTab, &AudioTracksTab::configChanged, this, &MainWindow::updateLiveCliPreview);

    connect(m_recorder, &RecorderController::stateChanged, this, &MainWindow::onRecorderStateChanged);
    connect(m_recorder, &RecorderController::elapsedSecondsChanged, this, &MainWindow::onElapsedSecondsChanged);
    connect(m_recorder, &RecorderController::replaySaved, this, &MainWindow::onReplaySaved);
    connect(m_recorder, &RecorderController::parallelRecordingChanged, this, &MainWindow::onParallelRecordingChanged);
    connect(m_recorder, &RecorderController::recordingFinished, this, &MainWindow::onRecordingFinished);
    connect(m_recorder, &RecorderController::statusChecked, this, &MainWindow::onStatusChecked);
    connect(m_recorder, &RecorderController::logMessage, this, &MainWindow::onLogMessage);
    connect(m_recorder, &RecorderController::warningMessage, this, &MainWindow::onLogMessage);
    connect(m_recorder, &RecorderController::errorOccurred, this, &MainWindow::onErrorOccurred);

    connect(m_tray, &TrayController::toggleWindowRequested, this, &MainWindow::onToggleWindowRequested);
    connect(m_tray, &TrayController::startStopRecordingRequested, this, &MainWindow::onStartStopRecording);
    connect(m_tray, &TrayController::pauseResumeRequested, this, &MainWindow::onPauseResumeRecording);
    connect(m_tray, &TrayController::startStopReplayRequested, this, &MainWindow::onStartStopReplay);
    connect(m_tray, &TrayController::saveReplayRequested, this, &MainWindow::onSaveFullReplay);
    connect(m_tray, &TrayController::checkIpcStatusRequested, m_recorder, &RecorderController::checkStatus);
    connect(m_tray, &TrayController::quitRequested, this, &MainWindow::onQuitRequested);

    connect(m_dbusAdaptor, &DbusControlAdaptor::toggleRecordingRequested,
            this, &MainWindow::onSmartToggleRecordingOrReplay);
    connect(m_dbusAdaptor, &DbusControlAdaptor::saveReplayRequested,
            this, &MainWindow::onSaveFullReplay);
    connect(m_dbusAdaptor, &DbusControlAdaptor::savePartialReplayRequested,
            this, [this](int seconds) { m_recorder->saveReplay(seconds, std::nullopt); });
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
    connect(m_portalShortcuts, &PortalShortcuts::portalError,
            this, &MainWindow::onPortalError);

    connect(m_tabs, &QTabWidget::currentChanged, this, &MainWindow::updateLiveCliPreview);

    m_tray->show();
    m_tray->setWindowVisible(true);

    QTimer::singleShot(0, this, &MainWindow::applySplitterRatio);
    QTimer::singleShot(0, m_infoParser, &GsrInfoParser::queryAll);
}

MainWindow::~MainWindow() = default;

void MainWindow::buildMenuBar() {
    auto *fileMenu = menuBar()->addMenu(tr("&Dosya"));

    auto *openFolderAct = fileMenu->addAction(tr("Kayıt Klasörünü Aç"));
    connect(openFolderAct, &QAction::triggered, this, &MainWindow::onOpenOutputFolder);

    auto *exportAct = fileMenu->addAction(tr("Ayarları Dışa Aktar (.json)..."));
    connect(exportAct, &QAction::triggered, this, &MainWindow::onExportConfig);

    m_importConfigAction = fileMenu->addAction(tr("Ayarları İçe Aktar (.json)..."));
    connect(m_importConfigAction, &QAction::triggered, this, &MainWindow::onImportConfig);

    fileMenu->addSeparator();

    auto *quitAct = fileMenu->addAction(tr("Çıkış"));
    quitAct->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Q));
    connect(quitAct, &QAction::triggered, this, &MainWindow::onQuitRequested);

    auto *editMenu = menuBar()->addMenu(tr("Dü&zenle"));
    m_resetConfigAction = editMenu->addAction(tr("Varsayılan Ayarlara Sıfırla..."));
    connect(m_resetConfigAction, &QAction::triggered, this, &MainWindow::onResetToDefaults);

    auto *viewMenu = menuBar()->addMenu(tr("&Görünüm"));
    m_toggleLogPanelAction = viewMenu->addAction(tr("CLI Önizleme ve Günlük Panelini Göster"));
    m_toggleLogPanelAction->setCheckable(true);
    m_toggleLogPanelAction->setChecked(m_config.ui.showLogPanel);
    m_toggleLogPanelAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_L));
    connect(m_toggleLogPanelAction, &QAction::toggled, this, &MainWindow::onToggleLogPanel);

    auto *helpMenu = menuBar()->addMenu(tr("&Yardım"));
    auto *repoAct = helpMenu->addAction(tr("GitHub Deposu"));
    connect(repoAct, &QAction::triggered, this, []() {
        QDesktopServices::openUrl(QUrl(QLatin1String(kGitHubRepoUrl)));
    });

    auto *aboutAct = helpMenu->addAction(tr("Hakkında"));
    connect(aboutAct, &QAction::triggered, this, &MainWindow::onShowAbout);
}

QWidget *MainWindow::buildCaptureBar() {
    m_captureGroup = new QGroupBox(tr("Yakalama Hedefi ve Genel Kaynak"), this);
    auto *layout = new QVBoxLayout(m_captureGroup);
    layout->setSpacing(6);

    auto *row1 = new QHBoxLayout;
    row1->addWidget(new QLabel(tr("Hedef (-w):"), m_captureGroup));
    m_targetCombo = new QComboBox(m_captureGroup);
    row1->addWidget(m_targetCombo, 1);

    m_refreshInfoBtn = new QPushButton(tr("Yenile"), m_captureGroup);
    row1->addWidget(m_refreshInfoBtn);

    m_systemBadgeLabel = new QLabel(tr("Algılanıyor..."), m_captureGroup);
    m_systemBadgeLabel->setStyleSheet(
        QStringLiteral("QLabel { padding: 3px 8px; border-radius: 4px; background: palette(alternate-base); }"));
    row1->addWidget(m_systemBadgeLabel);
    layout->addLayout(row1);

    auto *row2 = new QHBoxLayout;
    m_regionLabel = new QLabel(tr("Bölge (WxH+X+Y):"), m_captureGroup);
    m_regionEdit = new QLineEdit(m_captureGroup);
    m_regionEdit->setPlaceholderText(QStringLiteral("1920x1080+0+0"));
    row2->addWidget(m_regionLabel);
    row2->addWidget(m_regionEdit);

    m_scaleResCheck = new QCheckBox(tr("Ölçekle (-s):"), m_captureGroup);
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

    m_cursorCheck = new QCheckBox(tr("İmleci kaydet"), m_captureGroup);
    m_restorePortalCheck = new QCheckBox(tr("Portal oturumunu geri yükle"), m_captureGroup);
    row2->addWidget(m_cursorCheck);
    row2->addWidget(m_restorePortalCheck);
    row2->addStretch();
    layout->addLayout(row2);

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

QWidget *MainWindow::buildNormalRecordTab() {
    auto *tab = new QWidget(m_tabs);
    auto *root = new QVBoxLayout(tab);
    root->setSpacing(12);

    m_normalSettingsGroup = new QWidget(tab);
    auto *form = new QFormLayout(m_normalSettingsGroup);

    auto *dirRow = new QHBoxLayout;
    m_recordDirEdit = new QLineEdit(m_normalSettingsGroup);
    auto *browseBtn = new QPushButton(tr("Gözat..."), m_normalSettingsGroup);
    dirRow->addWidget(m_recordDirEdit, 1);
    dirRow->addWidget(browseBtn);
    form->addRow(tr("Kayıt Dizini:"), dirRow);

    m_recordContainerCombo = new QComboBox(m_normalSettingsGroup);
    form->addRow(tr("Kapsayıcı (-c):"), m_recordContainerCombo);

    m_recordDateFoldersCheck = new QCheckBox(
        tr("Kayıtları tarih alt klasörlerine yerleştir (YYYY-MM-DD)"),
        m_normalSettingsGroup);
    form->addRow(QString(), m_recordDateFoldersCheck);

    root->addWidget(m_normalSettingsGroup);

    auto *btnRow = new QHBoxLayout;
    m_recordStartStopBtn = new QPushButton(tr("Kaydı Başlat"), tab);
    m_recordStartStopBtn->setMinimumHeight(40);
    m_recordPauseBtn = new QPushButton(tr("Duraklat"), tab);
    m_recordPauseBtn->setMinimumHeight(40);
    m_recordPauseBtn->setEnabled(false);
    btnRow->addWidget(m_recordStartStopBtn, 2);
    btnRow->addWidget(m_recordPauseBtn, 1);
    root->addLayout(btnRow);

    m_recordTimerLabel = new QLabel(QStringLiteral("00:00:00"), tab);
    QFont timerFont = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    timerFont.setPointSize(22);
    timerFont.setBold(true);
    m_recordTimerLabel->setFont(timerFont);
    m_recordTimerLabel->setAlignment(Qt::AlignCenter);
    root->addWidget(m_recordTimerLabel);
    root->addStretch();

    connect(browseBtn, &QPushButton::clicked, this, [this]() {
        const QString dir = QFileDialog::getExistingDirectory(
            this, tr("Video Kayıt Dizini Seç"), m_recordDirEdit->text());
        if (!dir.isEmpty()) {
            m_recordDirEdit->setText(dir);
        }
    });
    connect(m_recordDirEdit, &QLineEdit::textChanged, this, &MainWindow::updateLiveCliPreview);
    connect(m_recordContainerCombo, &QComboBox::currentIndexChanged, this, &MainWindow::updateLiveCliPreview);
    connect(m_recordDateFoldersCheck, &QCheckBox::toggled, this, &MainWindow::updateLiveCliPreview);
    connect(m_recordStartStopBtn, &QPushButton::clicked, this, &MainWindow::onStartStopRecording);
    connect(m_recordPauseBtn, &QPushButton::clicked, this, &MainWindow::onPauseResumeRecording);

    return tab;
}

QWidget *MainWindow::buildReplayTab() {
    auto *tab = new QWidget(m_tabs);
    auto *root = new QVBoxLayout(tab);
    root->setSpacing(10);

    m_replaySettingsGroup = new QWidget(tab);
    auto *form = new QFormLayout(m_replaySettingsGroup);

    auto *dirRow = new QHBoxLayout;
    m_replayDirEdit = new QLineEdit(m_replaySettingsGroup);
    auto *browseBtn = new QPushButton(tr("Gözat..."), m_replaySettingsGroup);
    dirRow->addWidget(m_replayDirEdit, 1);
    dirRow->addWidget(browseBtn);
    form->addRow(tr("Replay Dizini (-o):"), dirRow);

    m_replayContainerCombo = new QComboBox(m_replaySettingsGroup);
    form->addRow(tr("Kapsayıcı (-c):"), m_replayContainerCombo);

    m_replaySecondsSpin = new QSpinBox(m_replaySettingsGroup);
    m_replaySecondsSpin->setRange(2, 86400);
    m_replaySecondsSpin->setValue(60);
    m_replaySecondsSpin->setSuffix(tr(" sn"));
    form->addRow(tr("Arabellek Süresi (-r):"), m_replaySecondsSpin);

    m_replayStorageCombo = new QComboBox(m_replaySettingsGroup);
    m_replayStorageCombo->addItem(tr("RAM (Düşük disk yıpranması)"), QStringLiteral("ram"));
    m_replayStorageCombo->addItem(tr("Disk (Uzun arabellek için)"), QStringLiteral("disk"));
    form->addRow(tr("Depolama (-replay-storage):"), m_replayStorageCombo);

    m_replayRestartOnSaveCheck = new QCheckBox(
        tr("Replay kaydedildikten sonra arabelleği sıfırla (-restart-replay-on-save)"),
        m_replaySettingsGroup);
    form->addRow(QString(), m_replayRestartOnSaveCheck);

    m_replayDateFoldersCheck = new QCheckBox(
        tr("Replay dosyalarını tarih klasörüne yaz (-df)"),
        m_replaySettingsGroup);
    form->addRow(QString(), m_replayDateFoldersCheck);

    auto *roRow = new QHBoxLayout;
    m_replayParallelDirEdit = new QLineEdit(m_replaySettingsGroup);
    m_replayParallelDirEdit->setPlaceholderText(tr("İsteğe bağlı paralel kayıt dizini (-ro)"));
    auto *roBrowseBtn = new QPushButton(tr("Gözat..."), m_replaySettingsGroup);
    auto *roClearBtn = new QPushButton(tr("Temizle"), m_replaySettingsGroup);
    roRow->addWidget(m_replayParallelDirEdit, 1);
    roRow->addWidget(roBrowseBtn);
    roRow->addWidget(roClearBtn);
    form->addRow(tr("Paralel Kayıt (-ro):"), roRow);

    root->addWidget(m_replaySettingsGroup);

    auto *actionRow = new QHBoxLayout;
    m_replayStartStopBtn = new QPushButton(tr("Replay Başlat"), tab);
    m_replayStartStopBtn->setMinimumHeight(38);
    m_replaySaveFullBtn = new QPushButton(tr("Tam Replay Kaydet"), tab);
    m_replaySaveFullBtn->setMinimumHeight(38);
    m_replaySaveFullBtn->setEnabled(false);
    m_replayParallelToggleBtn = new QPushButton(tr("Paralel Kaydı Başlat (-ro)"), tab);
    m_replayParallelToggleBtn->setMinimumHeight(38);
    m_replayParallelToggleBtn->setEnabled(false);
    actionRow->addWidget(m_replayStartStopBtn, 2);
    actionRow->addWidget(m_replaySaveFullBtn, 1);
    actionRow->addWidget(m_replayParallelToggleBtn, 1);
    root->addLayout(actionRow);

    auto *quickGroup = new QGroupBox(tr("Hızlı Kısmi Replay Kaydet (-ipc / SIGRTMIN+1..6)"), tab);
    auto *quickLayout = new QVBoxLayout(quickGroup);

    auto *presetGrid = new QGridLayout;
    presetGrid->setSpacing(6);
    m_replayQuickSaveButtons.clear();
    int col = 0;
    int row = 0;
    for (const QuickReplayPreset &preset : kQuickReplayPresets) {
        auto *btn = new QPushButton(tr(preset.label), quickGroup);
        btn->setEnabled(false);
        const int secs = preset.seconds;
        connect(btn, &QPushButton::clicked, this, [this, secs]() {
            m_recorder->saveReplay(secs, std::nullopt);
        });
        presetGrid->addWidget(btn, row, col);
        m_replayQuickSaveButtons.append(btn);
        if (++col == 4) {
            col = 0;
            ++row;
        }
    }
    quickLayout->addLayout(presetGrid);

    auto *partialRow = new QHBoxLayout;
    partialRow->addWidget(new QLabel(tr("Özel Süre:"), quickGroup));
    m_replayPartialSecondsSpin = new QSpinBox(quickGroup);
    m_replayPartialSecondsSpin->setRange(1, 86400);
    m_replayPartialSecondsSpin->setValue(30);
    m_replayPartialSecondsSpin->setSuffix(tr(" sn"));
    m_replaySavePartialBtn = new QPushButton(tr("Son N Saniyeyi Kaydet"), quickGroup);
    m_replaySavePartialBtn->setEnabled(false);
    partialRow->addWidget(m_replayPartialSecondsSpin);
    partialRow->addWidget(m_replaySavePartialBtn, 1);
    quickLayout->addLayout(partialRow);

    root->addWidget(quickGroup);

    m_replayTimerLabel = new QLabel(QStringLiteral("00:00:00"), tab);
    QFont timerFont = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    timerFont.setPointSize(20);
    timerFont.setBold(true);
    m_replayTimerLabel->setFont(timerFont);
    m_replayTimerLabel->setAlignment(Qt::AlignCenter);
    root->addWidget(m_replayTimerLabel);
    root->addStretch();

    connect(browseBtn, &QPushButton::clicked, this, [this]() {
        const QString dir = QFileDialog::getExistingDirectory(
            this, tr("Replay Dizini Seç"), m_replayDirEdit->text());
        if (!dir.isEmpty()) {
            m_replayDirEdit->setText(dir);
        }
    });
    connect(roBrowseBtn, &QPushButton::clicked, this, [this]() {
        const QString dir = QFileDialog::getExistingDirectory(
            this, tr("Paralel Kayıt Dizini Seç"), m_replayParallelDirEdit->text());
        if (!dir.isEmpty()) {
            m_replayParallelDirEdit->setText(dir);
        }
    });
    connect(roClearBtn, &QPushButton::clicked, m_replayParallelDirEdit, &QLineEdit::clear);

    connect(m_replayDirEdit, &QLineEdit::textChanged, this, &MainWindow::updateLiveCliPreview);
    connect(m_replayContainerCombo, &QComboBox::currentIndexChanged, this, &MainWindow::updateLiveCliPreview);
    connect(m_replaySecondsSpin, &QSpinBox::valueChanged, this, &MainWindow::updateLiveCliPreview);
    connect(m_replayStorageCombo, &QComboBox::currentIndexChanged, this, &MainWindow::updateLiveCliPreview);
    connect(m_replayRestartOnSaveCheck, &QCheckBox::toggled, this, &MainWindow::updateLiveCliPreview);
    connect(m_replayDateFoldersCheck, &QCheckBox::toggled, this, &MainWindow::updateLiveCliPreview);
    connect(m_replayParallelDirEdit, &QLineEdit::textChanged, this, &MainWindow::updateLiveCliPreview);

    connect(m_replayStartStopBtn, &QPushButton::clicked, this, &MainWindow::onStartStopReplay);
    connect(m_replaySaveFullBtn, &QPushButton::clicked, this, &MainWindow::onSaveFullReplay);
    connect(m_replayParallelToggleBtn, &QPushButton::clicked, this, &MainWindow::onToggleParallelRecording);
    connect(m_replaySavePartialBtn, &QPushButton::clicked, this, &MainWindow::onSavePartialReplay);

    return tab;
}

QWidget *MainWindow::buildAdvancedTab() {
    m_advancedScroll = new QScrollArea(m_tabs);
    m_advancedScroll->setWidgetResizable(true);

    m_advancedContent = new QWidget(m_advancedScroll);
    auto *root = new QVBoxLayout(m_advancedContent);

    auto *encGroup = new QGroupBox(tr("Video Kodlama ve Renk"), m_advancedContent);
    auto *encForm = new QFormLayout(encGroup);

    m_videoCodecCombo = new QComboBox(encGroup);
    encForm->addRow(tr("Video Kodeki (-k):"), m_videoCodecCombo);

    m_encoderCombo = new QComboBox(encGroup);
    m_encoderCombo->addItem(QStringLiteral("GPU (Donanım)"), QStringLiteral("gpu"));
    m_encoderCombo->addItem(QStringLiteral("CPU (libx264)"), QStringLiteral("cpu"));
    encForm->addRow(tr("Kodlayıcı (-encoder):"), m_encoderCombo);

    m_fallbackCpuCheck = new QCheckBox(
        tr("Donanım kodlayıcı yoksa CPU kodlamaya düş (-fallback-cpu-encoding)"),
        encGroup);
    encForm->addRow(QString(), m_fallbackCpuCheck);

    m_fpsSpin = new QSpinBox(encGroup);
    m_fpsSpin->setRange(1, 1000);
    m_fpsSpin->setValue(60);
    encForm->addRow(tr("Kare Hızı (-f):"), m_fpsSpin);

    m_framerateModeCombo = new QComboBox(encGroup);
    m_framerateModeCombo->addItem(QStringLiteral("VFR (Değişken)"), QStringLiteral("vfr"));
    m_framerateModeCombo->addItem(QStringLiteral("CFR (Sabit)"), QStringLiteral("cfr"));
    m_framerateModeCombo->addItem(QStringLiteral("Content (İçerik Odaklı)"), QStringLiteral("content"));
    encForm->addRow(tr("Kare Hızı Modu (-fm):"), m_framerateModeCombo);

    m_bitrateModeCombo = new QComboBox(encGroup);
    m_bitrateModeCombo->addItem(QStringLiteral("Auto"), QStringLiteral("auto"));
    m_bitrateModeCombo->addItem(QStringLiteral("QP"), QStringLiteral("qp"));
    m_bitrateModeCombo->addItem(QStringLiteral("VBR"), QStringLiteral("vbr"));
    m_bitrateModeCombo->addItem(QStringLiteral("CBR (Sabit Bitrate)"), QStringLiteral("cbr"));
    encForm->addRow(tr("Bitrate Modu (-bm):"), m_bitrateModeCombo);

    m_qualityPresetLabel = new QLabel(tr("Kalite Önayar (-q):"), encGroup);
    m_qualityPresetCombo = new QComboBox(encGroup);
    m_qualityPresetCombo->addItem(QStringLiteral("Medium"), QStringLiteral("medium"));
    m_qualityPresetCombo->addItem(QStringLiteral("High"), QStringLiteral("high"));
    m_qualityPresetCombo->addItem(QStringLiteral("Very High (Önerilen)"), QStringLiteral("very_high"));
    m_qualityPresetCombo->addItem(QStringLiteral("Ultra"), QStringLiteral("ultra"));
    encForm->addRow(m_qualityPresetLabel, m_qualityPresetCombo);

    m_cbrBitrateLabel = new QLabel(tr("CBR Bitrate (-q):"), encGroup);
    m_cbrBitrateSpin = new QSpinBox(encGroup);
    m_cbrBitrateSpin->setRange(1, 500000);
    m_cbrBitrateSpin->setValue(15000);
    m_cbrBitrateSpin->setSuffix(QStringLiteral(" kbps"));
    encForm->addRow(m_cbrBitrateLabel, m_cbrBitrateSpin);

    m_colorRangeCombo = new QComboBox(encGroup);
    m_colorRangeCombo->addItem(QStringLiteral("Limited (MPEG)"), QStringLiteral("limited"));
    m_colorRangeCombo->addItem(QStringLiteral("Full (JPEG)"), QStringLiteral("full"));
    encForm->addRow(tr("Renk Aralığı (-cr):"), m_colorRangeCombo);

    auto *pixfmtRow = new QHBoxLayout;
    m_pixelFormatCombo = new QComboBox(encGroup);
    m_pixelFormatCombo->addItem(QStringLiteral("YUV 4:2:0 (Standart)"), QStringLiteral("yuv420"));
    m_pixelFormatCombo->addItem(QStringLiteral("YUV 4:4:4 (Keskin Metin/Renk)"), QStringLiteral("yuv444"));
    m_yuv444HintLabel = new QLabel(encGroup);
    pixfmtRow->addWidget(m_pixelFormatCombo, 1);
    pixfmtRow->addWidget(m_yuv444HintLabel);
    encForm->addRow(tr("Piksel Biçimi (-pixfmt):"), pixfmtRow);

    m_tuneCombo = new QComboBox(encGroup);
    m_tuneCombo->addItem(QStringLiteral("Performance"), QStringLiteral("performance"));
    m_tuneCombo->addItem(QStringLiteral("Quality"), QStringLiteral("quality"));
    encForm->addRow(tr("Ayar (-tune):"), m_tuneCombo);

    m_keyintSpin = new QDoubleSpinBox(encGroup);
    m_keyintSpin->setRange(0.0, 500.0);
    m_keyintSpin->setSingleStep(0.5);
    m_keyintSpin->setDecimals(2);
    m_keyintSpin->setValue(2.0);
    m_keyintSpin->setSuffix(tr(" sn"));
    encForm->addRow(tr("Anahtar Kare Aralığı (-keyint):"), m_keyintSpin);

    m_lowPowerCheck = new QCheckBox(
        tr("Düşük güç kodlama (-low-power, AMD GPU'ların saat düşürmesine izin verir)"),
        encGroup);
    encForm->addRow(QString(), m_lowPowerCheck);

    m_excludeMetadataCheck = new QCheckBox(tr("Kapsayıcı meta verilerini hariç tut (-exclude-metadata)"), encGroup);
    encForm->addRow(QString(), m_excludeMetadataCheck);

    m_writeFirstFrameTsCheck = new QCheckBox(
        tr("İlk kare zaman damgasını .ts yan dosyasına yaz (-write-first-frame-ts)"),
        encGroup);
    encForm->addRow(QString(), m_writeFirstFrameTsCheck);

    root->addWidget(encGroup);

    auto *extGroup = new QGroupBox(tr("Betik, Eklentiler ve FFmpeg Seçenekleri"), m_advancedContent);
    auto *extForm = new QFormLayout(extGroup);

    auto *scRow = new QHBoxLayout;
    m_postScriptEdit = new QLineEdit(extGroup);
    m_postScriptEdit->setPlaceholderText(tr("Çalıştırılabilir betik yolu (-sc)"));
    auto *scBrowseBtn = new QPushButton(tr("Gözat..."), extGroup);
    scRow->addWidget(m_postScriptEdit, 1);
    scRow->addWidget(scBrowseBtn);
    extForm->addRow(tr("Kayıt Sonrası Betik (-sc):"), scRow);

    auto *pluginsBox = new QVBoxLayout;
    m_pluginsList = new QListWidget(extGroup);
    m_pluginsList->setMaximumHeight(90);
    auto *pluginBtns = new QHBoxLayout;
    auto *addPluginBtn = new QPushButton(tr("Eklenti Ekle (.so)"), extGroup);
    auto *removePluginBtn = new QPushButton(tr("Seçileni Kaldır"), extGroup);
    pluginBtns->addWidget(addPluginBtn);
    pluginBtns->addWidget(removePluginBtn);
    pluginBtns->addStretch();
    pluginsBox->addWidget(m_pluginsList);
    pluginsBox->addLayout(pluginBtns);
    extForm->addRow(tr("Eklentiler (-p):"), pluginsBox);

    m_ffmpegOptsEdit = new QLineEdit(extGroup);
    m_ffmpegOptsEdit->setPlaceholderText(QStringLiteral("k=v;k2=v2"));
    extForm->addRow(tr("FFmpeg Muxer (-ffmpeg-opts):"), m_ffmpegOptsEdit);

    m_ffmpegVideoOptsEdit = new QLineEdit(extGroup);
    m_ffmpegVideoOptsEdit->setPlaceholderText(QStringLiteral("k=v;k2=v2"));
    extForm->addRow(tr("FFmpeg Video (-ffmpeg-video-opts):"), m_ffmpegVideoOptsEdit);

    m_ffmpegAudioOptsEdit = new QLineEdit(extGroup);
    m_ffmpegAudioOptsEdit->setPlaceholderText(QStringLiteral("k=v;k2=v2"));
    extForm->addRow(tr("FFmpeg Ses (-ffmpeg-audio-opts):"), m_ffmpegAudioOptsEdit);

    m_extraArgsEdit = new QLineEdit(extGroup);
    m_extraArgsEdit->setPlaceholderText(tr("Ör: -gl-debug yes"));
    extForm->addRow(tr("Ek CLI Argümanları:"), m_extraArgsEdit);

    root->addWidget(extGroup);

    auto *shortcutsGroup = new QGroupBox(
        tr("Global Kısayollar (Çift Sigorta: D-Bus & XDG Portal)"),
        m_advancedContent);
    auto *shortcutsLayout = new QFormLayout(shortcutsGroup);

    m_dbusStatusLabel = new QLabel(tr("Başlatılıyor..."), shortcutsGroup);
    m_dbusStatusLabel->setWordWrap(true);
    shortcutsLayout->addRow(tr("D-Bus Servisi:"), m_dbusStatusLabel);

    m_portalStatusLabel = new QLabel(tr("XDG Portal oturumu bekleniyor..."), shortcutsGroup);
    m_portalStatusLabel->setWordWrap(true);
    shortcutsLayout->addRow(tr("Portal Durumu:"), m_portalStatusLabel);

    m_bindShortcutsBtn = new QPushButton(
        tr("Sistem Kısayollarını Yapılandır (BindShortcuts)"),
        shortcutsGroup);
    connect(m_bindShortcutsBtn, &QPushButton::clicked, this, [this]() {
        m_portalShortcuts->bindShortcuts(PortalShortcuts::defaultShortcuts());
    });
    shortcutsLayout->addRow(QString(), m_bindShortcutsBtn);

    root->addWidget(shortcutsGroup);

    auto *uiGroup = new QGroupBox(tr("Sistem Tepsisi ve Bildirimler"), m_advancedContent);
    auto *uiLayout = new QVBoxLayout(uiGroup);
    m_hideToTrayCheck = new QCheckBox(tr("Pencere kapatıldığında sistem tepsisine gizle"), uiGroup);
    m_hideOnStartCheck = new QCheckBox(tr("Kayıt/Replay başladığında pencereyi gizle"), uiGroup);
    m_notifyStartCheck = new QCheckBox(tr("Kayıt başladığında bildirim göster"), uiGroup);
    m_notifyStopCheck = new QCheckBox(tr("Replay durdurulduğunda bildirim göster"), uiGroup);
    m_notifySavedCheck = new QCheckBox(tr("Video / Replay kaydedildiğinde bildirim göster"), uiGroup);
    uiLayout->addWidget(m_hideToTrayCheck);
    uiLayout->addWidget(m_hideOnStartCheck);
    uiLayout->addWidget(m_notifyStartCheck);
    uiLayout->addWidget(m_notifyStopCheck);
    uiLayout->addWidget(m_notifySavedCheck);
    root->addWidget(uiGroup);
    root->addStretch();

    m_advancedScroll->setWidget(m_advancedContent);

    connect(scBrowseBtn, &QPushButton::clicked, this, [this]() {
        const QString file = QFileDialog::getOpenFileName(
            this, tr("Kayıt Sonrası Betik Seç"), m_postScriptEdit->text());
        if (!file.isEmpty()) {
            m_postScriptEdit->setText(file);
        }
    });
    connect(addPluginBtn, &QPushButton::clicked, this, [this]() {
        const QString file = QFileDialog::getOpenFileName(
            this, tr("GSR Eklentisi Seç (.so)"), QString(), tr("Paylaşımlı Kütüphane (*.so);;Tümü (*)"));
        if (!file.isEmpty()) {
            m_pluginsList->addItem(file);
            updateLiveCliPreview();
        }
    });
    connect(removePluginBtn, &QPushButton::clicked, this, [this]() {
        delete m_pluginsList->takeItem(m_pluginsList->currentRow());
        updateLiveCliPreview();
    });

    connect(m_videoCodecCombo, &QComboBox::currentIndexChanged, this, [this]() {
        updateYuv444Hint();
        updateLiveCliPreview();
    });
    connect(m_pixelFormatCombo, &QComboBox::currentIndexChanged, this, [this]() {
        updateYuv444Hint();
        updateLiveCliPreview();
    });
    connect(m_bitrateModeCombo, &QComboBox::currentIndexChanged, this, [this]() {
        updateBitrateModeVisibility();
        updateLiveCliPreview();
    });

    auto connectPreview = [this](auto *widget, auto signal) {
        connect(widget, signal, this, &MainWindow::updateLiveCliPreview);
    };
    connectPreview(m_encoderCombo, &QComboBox::currentIndexChanged);
    connectPreview(m_fallbackCpuCheck, &QCheckBox::toggled);
    connectPreview(m_fpsSpin, &QSpinBox::valueChanged);
    connectPreview(m_framerateModeCombo, &QComboBox::currentIndexChanged);
    connectPreview(m_qualityPresetCombo, &QComboBox::currentIndexChanged);
    connectPreview(m_cbrBitrateSpin, &QSpinBox::valueChanged);
    connectPreview(m_colorRangeCombo, &QComboBox::currentIndexChanged);
    connectPreview(m_tuneCombo, &QComboBox::currentIndexChanged);
    connectPreview(m_keyintSpin, &QDoubleSpinBox::valueChanged);
    connectPreview(m_lowPowerCheck, &QCheckBox::toggled);
    connectPreview(m_excludeMetadataCheck, &QCheckBox::toggled);
    connectPreview(m_writeFirstFrameTsCheck, &QCheckBox::toggled);
    connectPreview(m_postScriptEdit, &QLineEdit::textChanged);
    connectPreview(m_ffmpegOptsEdit, &QLineEdit::textChanged);
    connectPreview(m_ffmpegVideoOptsEdit, &QLineEdit::textChanged);
    connectPreview(m_ffmpegAudioOptsEdit, &QLineEdit::textChanged);
    connectPreview(m_extraArgsEdit, &QLineEdit::textChanged);

    return m_advancedScroll;
}

QWidget *MainWindow::buildBottomLogArea() {
    m_bottomLogPane = new QWidget(m_mainSplitter);
    auto *layout = new QVBoxLayout(m_bottomLogPane);
    layout->setContentsMargins(0, 2, 0, 0);
    layout->setSpacing(4);

    auto *headerLabel = new QLabel(tr("Canlı CLI Önizleme ve Süreç Günlüğü"), m_bottomLogPane);
    QFont headerFont = headerLabel->font();
    headerFont.setBold(true);
    headerLabel->setFont(headerFont);
    layout->addWidget(headerLabel);

    m_cliPreviewEdit = new QLineEdit(m_bottomLogPane);
    m_cliPreviewEdit->setReadOnly(true);
    m_cliPreviewEdit->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    layout->addWidget(m_cliPreviewEdit);

    m_logView = new QPlainTextEdit(m_bottomLogPane);
    m_logView->setReadOnly(true);
    m_logView->setMaximumBlockCount(400);
    m_logView->setMinimumHeight(48);
    m_logView->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    layout->addWidget(m_logView, 1);

    return m_bottomLogPane;
}

void MainWindow::closeEvent(QCloseEvent *event) {
    saveCurrentConfig();
    if (!m_explicitQuit && m_hideToTrayCheck->isChecked() && m_tray->isAvailable()) {
        event->ignore();
        hide();
        m_tray->setWindowVisible(false);
        return;
    }
    event->accept();
}

void MainWindow::onInfoReady(const GsrCapabilities &caps) {
    m_caps = caps;
    m_suppressPreviewUpdate = true;

    const AppConfig current = collectConfigFromUi();
    populateCaptureTargets(current.capture.target);
    populateContainers(current.recording.container, current.replay.container);
    populateVideoCodecs(current.advanced.videoCodec);
    m_audioTab->setCapabilities(caps);

    m_systemBadgeLabel->setText(QStringLiteral("%1 • %2 • CLI %3")
                                    .arg(caps.vendorDisplayName(),
                                         caps.displayServerName(),
                                         caps.gsrVersion.isEmpty() ? QStringLiteral("?") : caps.gsrVersion));

    m_suppressPreviewUpdate = false;
    updateCaptureOptionVisibility();
    updateYuv444Hint();
    updateLiveCliPreview();

    if (caps.displayServer == DisplayServer::Wayland && !m_portalShortcuts->isSessionActive()) {
        m_portalShortcuts->initialize();
    } else if (caps.displayServer == DisplayServer::X11 && !m_portalShortcuts->isSessionActive()) {
        m_portalStatusLabel->setText(
            tr("X11 oturumu algılandı. Global kısayollar için KDE Özel Kısayollar üzerinden "
               "org.findowry.gsrqt D-Bus metodlarını kullanabilirsiniz."));
    }

    statusBar()->showMessage(tr("Hazır (%1, %2)").arg(caps.vendorDisplayName(), caps.displayServerName()), 4000);
}

void MainWindow::onInfoFailed(int exitCode, const QString &error) {
    m_systemBadgeLabel->setText(tr("CLI Hatası (%1)").arg(exitCode));
    appendLogLine(tr("Info error (%1): %2").arg(exitCode).arg(error));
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

    const AppConfig cfg = collectConfigFromUi();
    m_config = cfg;
    saveCurrentConfig();

    if (m_recorder->start(cfg, m_caps, RecordingMode::Normal)) {
        if (cfg.ui.hideWhenRecordingStarts && m_tray->isAvailable()) {
            hide();
            m_tray->setWindowVisible(false);
        }
        if (cfg.ui.notifyOnStart) {
            m_tray->showNotification(tr("GPU Screen Recorder Qt"), tr("Kayıt başlatıldı."));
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

    const AppConfig cfg = collectConfigFromUi();
    m_config = cfg;
    saveCurrentConfig();

    if (m_recorder->start(cfg, m_caps, RecordingMode::Replay)) {
        if (cfg.ui.hideWhenRecordingStarts && m_tray->isAvailable()) {
            hide();
            m_tray->setWindowVisible(false);
        }
        if (cfg.ui.notifyOnStart) {
            m_tray->showNotification(tr("GPU Screen Recorder Qt"), tr("Replay buffer başlatıldı."));
        }
    }
}

void MainWindow::onSaveFullReplay() {
    m_recorder->saveReplay(0, std::nullopt);
}

void MainWindow::onSavePartialReplay() {
    m_recorder->saveReplay(m_replayPartialSecondsSpin->value(), std::nullopt);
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
        m_recordTimerLabel->setText(QStringLiteral("00:00:00"));
        m_replayTimerLabel->setText(QStringLiteral("00:00:00"));
        statusBar()->showMessage(tr("Boşta"), 3000);
        break;
    case RecorderController::State::Starting:
        statusBar()->showMessage(tr("Başlatılıyor..."));
        break;
    case RecorderController::State::Recording:
        statusBar()->showMessage(tr("Kayıt devam ediyor"));
        break;
    case RecorderController::State::Paused:
        statusBar()->showMessage(tr("Kayıt duraklatıldı"));
        break;
    case RecorderController::State::Replaying:
        statusBar()->showMessage(tr("Replay arabelleği aktif"));
        break;
    case RecorderController::State::Stopping:
        statusBar()->showMessage(tr("Durduruluyor ve dosya sonlandırılıyor..."));
        break;
    }
}

void MainWindow::onElapsedSecondsChanged(qint64 seconds) {
    const QString formatted = formatDuration(seconds);
    const auto st = m_recorder->state();
    if (st == RecorderController::State::Recording || st == RecorderController::State::Paused) {
        m_recordTimerLabel->setText(formatted);
    } else if (st == RecorderController::State::Replaying) {
        m_replayTimerLabel->setText(formatted);
    }
    m_tray->setState(st, seconds);
}

void MainWindow::onReplaySaved(const QString &filePath) {
    appendLogLine(tr("Replay saved: %1").arg(filePath));
    statusBar()->showMessage(tr("Replay kaydedildi: %1").arg(filePath), 5000);
    if (m_notifySavedCheck->isChecked()) {
        m_tray->showNotification(tr("GPU Screen Recorder Qt"),
                                 tr("Replay kaydedildi: %1").arg(filePath));
    }
}

void MainWindow::onParallelRecordingChanged(bool active, const QString &savedFilePath) {
    if (active) {
        m_replayParallelToggleBtn->setText(tr("Paralel Kaydı Durdur (-ro)"));
        appendLogLine(tr("Parallel recording started (-ro)."));
        statusBar()->showMessage(tr("Replay içi paralel kayıt devam ediyor (-ro)"), 4000);
    } else {
        m_replayParallelToggleBtn->setText(tr("Paralel Kaydı Başlat (-ro)"));
        if (!savedFilePath.isEmpty()) {
            const QString msg = tr("Paralel kayıt kaydedildi: %1").arg(savedFilePath);
            appendLogLine(msg);
            statusBar()->showMessage(msg, 5000);
            if (m_notifySavedCheck->isChecked()) {
                m_tray->showNotification(tr("GPU Screen Recorder Qt"), msg);
            }
        }
    }
}

void MainWindow::onRecordingFinished(const QString &filePath, bool success, const QString &message) {
    appendLogLine(message);
    statusBar()->showMessage(message, 6000);

    if (!success) {
        m_tray->showNotification(tr("GPU Screen Recorder Qt"), message, true);
        return;
    }

    if (m_recorder->currentMode() == RecordingMode::Normal) {
        if (m_notifySavedCheck->isChecked()) {
            const QString body = filePath.isEmpty()
                ? tr("Kayıt kaydedildi.")
                : tr("Kayıt kaydedildi: %1").arg(filePath);
            m_tray->showNotification(tr("GPU Screen Recorder Qt"), body);
        }
    } else {
        if (m_notifyStopCheck->isChecked()) {
            m_tray->showNotification(tr("GPU Screen Recorder Qt"), tr("Replay buffer durduruldu."));
        }
    }
}

void MainWindow::onStatusChecked(bool running) {
    const QString msg = running
        ? tr("IPC durumu: gpu-screen-recorder çalışıyor (%1)").arg(m_recorder->ipcSocketPath())
        : tr("IPC durumu: aktif soket yanıt vermiyor.");
    appendLogLine(msg);
    statusBar()->showMessage(msg, 4000);
}

void MainWindow::onLogMessage(const QString &line) {
    appendLogLine(line);
}

void MainWindow::onErrorOccurred(const QString &message) {
    appendLogLine(tr("ERROR: %1").arg(message));
    statusBar()->showMessage(message, 6000);
    if (m_recorder->state() == RecorderController::State::Idle) {
        QMessageBox::warning(this, tr("GPU Screen Recorder Qt"), message);
    }
}

void MainWindow::onPortalSessionReady(bool ok, const QString &error) {
    if (ok) {
        m_portalStatusLabel->setText(tr("Portal oturumu açık; tanımlı kısayollar sorgulanıyor..."));
    } else {
        m_portalStatusLabel->setText(tr("Portal kullanılamıyor: %1").arg(error));
        appendLogLine(tr("PortalShortcuts: %1").arg(error));
    }
}

void MainWindow::onPortalShortcutsUpdated(const QVector<PortalShortcutInfo> &shortcuts) {
    if (shortcuts.isEmpty()) {
        m_portalStatusLabel->setText(
            tr("Portal oturumu aktif. Henüz atanmış kısayol yok; 'Sistem Kısayollarını Yapılandır' butonunu kullanın."));
        return;
    }

    QStringList parts;
    for (const PortalShortcutInfo &info : shortcuts) {
        const QString trig = info.triggerDescription.isEmpty()
            ? tr("Atanmamış")
            : info.triggerDescription;
        parts.append(QStringLiteral("%1 (%2)").arg(info.id, trig));
    }
    m_portalStatusLabel->setText(tr("Aktif portal kısayolları: %1").arg(parts.join(QStringLiteral(" | "))));
}

void MainWindow::onPortalShortcutTriggered(const QString &shortcutId) {
    appendLogLine(tr("Portal kısayolu tetiklendi: %1").arg(shortcutId));
    if (shortcutId == QLatin1String("toggle_recording")) {
        onSmartToggleRecordingOrReplay();
    } else if (shortcutId == QLatin1String("toggle_pause")) {
        onPauseResumeRecording();
    } else if (shortcutId == QLatin1String("save_replay")) {
        onSaveFullReplay();
    } else if (shortcutId == QLatin1String("save_replay_30s")) {
        m_recorder->saveReplay(30, std::nullopt);
    } else if (shortcutId == QLatin1String("toggle_parallel_recording")) {
        onToggleParallelRecording();
    }
}

void MainWindow::onPortalError(const QString &error) {
    m_portalStatusLabel->setText(error);
    appendLogLine(tr("PortalShortcuts error: %1").arg(error));
    statusBar()->showMessage(error, 5000);
}

void MainWindow::onOpenOutputFolder() {
    QString dirPath = (m_tabs && m_tabs->currentIndex() == 1)
        ? m_replayDirEdit->text().trimmed()
        : m_recordDirEdit->text().trimmed();
    if (dirPath.isEmpty()) {
        dirPath = AppConfig::defaultOutputDirectory();
    }
    QDir().mkpath(dirPath);
    if (!QDesktopServices::openUrl(QUrl::fromLocalFile(dirPath))) {
        statusBar()->showMessage(tr("Klasör açılamadı: %1").arg(dirPath), 4000);
    }
}

void MainWindow::onExportConfig() {
    const QString filePath = QFileDialog::getSaveFileName(
        this,
        tr("Ayarları Dışa Aktar"),
        AppConfig::defaultOutputDirectory() + QStringLiteral("/gsr-qt-config.json"),
        tr("JSON Dosyaları (*.json);;Tümü (*)"));
    if (filePath.isEmpty())
        return;

    const AppConfig cfg = collectConfigFromUi();
    QString err;
    if (!cfg.save(filePath, &err)) {
        QMessageBox::warning(this, tr("Dışa Aktarma Hatası"), err);
        return;
    }
    statusBar()->showMessage(tr("Ayarlar dışa aktarıldı: %1").arg(filePath), 4000);
}

void MainWindow::onImportConfig() {
    if (m_recorder->isActive()) {
        QMessageBox::information(this, tr("Ayarları İçe Aktar"),
                                 tr("Kayıt veya replay aktifken ayarlar içe aktarılamaz."));
        return;
    }

    const QString filePath = QFileDialog::getOpenFileName(
        this,
        tr("Ayarları İçe Aktar"),
        QDir::homePath(),
        tr("JSON Dosyaları (*.json);;Tümü (*)"));
    if (filePath.isEmpty())
        return;

    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(this, tr("İçe Aktarma Hatası"),
                             tr("Dosya açılamadı: %1").arg(file.errorString()));
        return;
    }

    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        QMessageBox::warning(this, tr("İçe Aktarma Hatası"),
                             tr("Geçersiz JSON dosyası: %1").arg(parseError.errorString()));
        return;
    }

    m_config = AppConfig::fromJson(doc.object());
    m_logSplitterRatio = m_config.ui.logSplitterRatio;
    applyConfigToUi(m_config);
    updateCaptureOptionVisibility();
    updateBitrateModeVisibility();
    updateYuv444Hint();
    updateLiveCliPreview();
    saveCurrentConfig();
    applySplitterRatio();

    statusBar()->showMessage(tr("Ayarlar içe aktarıldı: %1").arg(filePath), 4000);
}

void MainWindow::onResetToDefaults() {
    if (m_recorder->isActive()) {
        QMessageBox::information(this, tr("Varsayılan Ayarlara Sıfırla"),
                                 tr("Kayıt veya replay aktifken ayarlar sıfırlanamaz."));
        return;
    }

    const auto answer = QMessageBox::question(
        this,
        tr("Varsayılan Ayarlara Sıfırla"),
        tr("Tüm kayıt, ses, gelişmiş ve arayüz ayarları varsayılanlara sıfırlansın mı?"),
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
    applyConfigToUi(m_config);
    updateCaptureOptionVisibility();
    updateBitrateModeVisibility();
    updateYuv444Hint();
    updateLiveCliPreview();
    saveCurrentConfig();
    applySplitterRatio();

    statusBar()->showMessage(tr("Ayarlar varsayılanlara sıfırlandı."), 4000);
}

void MainWindow::onToggleLogPanel(bool visible) {
    if (!m_bottomLogPane)
        return;
    m_bottomLogPane->setVisible(visible);
    if (visible) {
        QTimer::singleShot(0, this, &MainWindow::applySplitterRatio);
    }
}

void MainWindow::onShowAbout() {
    const QString cliVer = m_caps.gsrVersion.isEmpty()
        ? tr("Bilinmiyor (--info alınamadı)")
        : m_caps.gsrVersion;

    const QString text = tr(
        "<h3>GPU Screen Recorder Qt (gsr-qt)</h3>"
        "<p>Sürüm: <b>%1</b></p>"
        "<p><code>gpu-screen-recorder</code> çekirdek CLI için modern C++20 / Qt6 Widgets arayüzü.</p>"
        "<p><b>Çekirdek CLI Sürümü:</b> %2 (%3, %4)</p>"
        "<p><b>GitHub Deposu:</b> <a href=\"%5\">%5</a></p>")
        .arg(QCoreApplication::applicationVersion(),
             cliVer,
             m_caps.vendorDisplayName(),
             m_caps.displayServerName(),
             QLatin1String(kGitHubRepoUrl));

    QMessageBox::about(this, tr("gsr-qt Hakkında"), text);
}

void MainWindow::onToggleWindowRequested() {
    if (isVisible() && !isMinimized()) {
        hide();
        m_tray->setWindowVisible(false);
    } else {
        TrayController::bringWindowToFront(this);
        m_tray->setWindowVisible(true);
    }
}

void MainWindow::onQuitRequested() {
    m_explicitQuit = true;
    saveCurrentConfig();
    if (m_recorder->isActive()) {
        m_recorder->stop();
    }
    qApp->quit();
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

    m_recordDirEdit->setText(config.recording.outputDir);
    m_recordDateFoldersCheck->setChecked(config.recording.dateFolders);

    m_replayDirEdit->setText(config.replay.outputDir);
    m_replaySecondsSpin->setValue(config.replay.bufferSeconds);
    const int storageIdx = m_replayStorageCombo->findData(config.replay.storage);
    m_replayStorageCombo->setCurrentIndex(storageIdx >= 0 ? storageIdx : 0);
    m_replayRestartOnSaveCheck->setChecked(config.replay.restartOnSave);
    m_replayDateFoldersCheck->setChecked(config.replay.dateFolders);
    m_replayParallelDirEdit->setText(config.replay.parallelRecordDir);

    populateContainers(config.recording.container, config.replay.container);

    m_audioTab->loadFromConfig(config.audio);

    populateVideoCodecs(config.advanced.videoCodec);
    const int encIdx = m_encoderCombo->findData(config.advanced.encoder);
    m_encoderCombo->setCurrentIndex(encIdx >= 0 ? encIdx : 0);
    m_fallbackCpuCheck->setChecked(config.advanced.fallbackCpuEncoding);
    m_fpsSpin->setValue(config.advanced.fps);

    auto setCombo = [](QComboBox *combo, const QString &val) {
        const int idx = combo->findData(val);
        combo->setCurrentIndex(idx >= 0 ? idx : 0);
    };
    setCombo(m_framerateModeCombo, config.advanced.framerateMode);
    setCombo(m_bitrateModeCombo, config.advanced.bitrateMode);
    setCombo(m_qualityPresetCombo, config.advanced.qualityPreset);
    m_cbrBitrateSpin->setValue(config.advanced.cbrBitrateKbps);
    setCombo(m_colorRangeCombo, config.advanced.colorRange);
    setCombo(m_pixelFormatCombo, config.advanced.pixelFormat);
    setCombo(m_tuneCombo, config.advanced.tune);
    m_keyintSpin->setValue(config.advanced.keyintSeconds);
    m_lowPowerCheck->setChecked(config.advanced.lowPower);
    m_excludeMetadataCheck->setChecked(config.advanced.excludeMetadata);
    m_writeFirstFrameTsCheck->setChecked(config.advanced.writeFirstFrameTs);
    m_postScriptEdit->setText(config.advanced.postRecordScript);

    m_pluginsList->clear();
    m_pluginsList->addItems(config.advanced.plugins);

    m_ffmpegOptsEdit->setText(config.advanced.ffmpegOpts);
    m_ffmpegVideoOptsEdit->setText(config.advanced.ffmpegVideoOpts);
    m_ffmpegAudioOptsEdit->setText(config.advanced.ffmpegAudioOpts);
    m_extraArgsEdit->setText(config.advanced.extraCliArgs);

    m_hideToTrayCheck->setChecked(config.ui.hideToTrayOnClose);
    m_hideOnStartCheck->setChecked(config.ui.hideWhenRecordingStarts);
    m_notifyStartCheck->setChecked(config.ui.notifyOnStart);
    m_notifyStopCheck->setChecked(config.ui.notifyOnStop);
    m_notifySavedCheck->setChecked(config.ui.notifyOnSaved);

    if (m_toggleLogPanelAction) {
        const QSignalBlocker blocker(m_toggleLogPanelAction);
        m_toggleLogPanelAction->setChecked(config.ui.showLogPanel);
    }
    if (m_bottomLogPane) {
        m_bottomLogPane->setVisible(config.ui.showLogPanel);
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

    cfg.recording.outputDir = m_recordDirEdit->text().trimmed();
    cfg.recording.container = m_recordContainerCombo->currentData().toString();
    cfg.recording.dateFolders = m_recordDateFoldersCheck->isChecked();

    cfg.replay.outputDir = m_replayDirEdit->text().trimmed();
    cfg.replay.container = m_replayContainerCombo->currentData().toString();
    cfg.replay.bufferSeconds = m_replaySecondsSpin->value();
    cfg.replay.storage = m_replayStorageCombo->currentData().toString();
    cfg.replay.restartOnSave = m_replayRestartOnSaveCheck->isChecked();
    cfg.replay.dateFolders = m_replayDateFoldersCheck->isChecked();
    cfg.replay.parallelRecordDir = m_replayParallelDirEdit->text().trimmed();

    cfg.audio = m_audioTab->toConfig();

    cfg.advanced.videoCodec = m_videoCodecCombo->currentData().toString();
    cfg.advanced.encoder = m_encoderCombo->currentData().toString();
    cfg.advanced.fallbackCpuEncoding = m_fallbackCpuCheck->isChecked();
    cfg.advanced.fps = m_fpsSpin->value();
    cfg.advanced.framerateMode = m_framerateModeCombo->currentData().toString();
    cfg.advanced.bitrateMode = m_bitrateModeCombo->currentData().toString();
    cfg.advanced.qualityPreset = m_qualityPresetCombo->currentData().toString();
    cfg.advanced.cbrBitrateKbps = m_cbrBitrateSpin->value();
    cfg.advanced.colorRange = m_colorRangeCombo->currentData().toString();
    cfg.advanced.pixelFormat = m_pixelFormatCombo->currentData().toString();
    cfg.advanced.tune = m_tuneCombo->currentData().toString();
    cfg.advanced.keyintSeconds = m_keyintSpin->value();
    cfg.advanced.lowPower = m_lowPowerCheck->isChecked();
    cfg.advanced.excludeMetadata = m_excludeMetadataCheck->isChecked();
    cfg.advanced.writeFirstFrameTs = m_writeFirstFrameTsCheck->isChecked();
    cfg.advanced.postRecordScript = m_postScriptEdit->text().trimmed();

    cfg.advanced.plugins.clear();
    for (int i = 0; i < m_pluginsList->count(); ++i) {
        const QString item = m_pluginsList->item(i)->text().trimmed();
        if (!item.isEmpty()) {
            cfg.advanced.plugins.append(item);
        }
    }

    cfg.advanced.ffmpegOpts = m_ffmpegOptsEdit->text().trimmed();
    cfg.advanced.ffmpegVideoOpts = m_ffmpegVideoOptsEdit->text().trimmed();
    cfg.advanced.ffmpegAudioOpts = m_ffmpegAudioOptsEdit->text().trimmed();
    cfg.advanced.extraCliArgs = m_extraArgsEdit->text().trimmed();

    cfg.ui.hideToTrayOnClose = m_hideToTrayCheck->isChecked();
    cfg.ui.hideWhenRecordingStarts = m_hideOnStartCheck->isChecked();
    cfg.ui.notifyOnStart = m_notifyStartCheck->isChecked();
    cfg.ui.notifyOnStop = m_notifyStopCheck->isChecked();
    cfg.ui.notifyOnSaved = m_notifySavedCheck->isChecked();
    cfg.ui.showLogPanel = m_toggleLogPanelAction ? m_toggleLogPanelAction->isChecked() : true;
    cfg.ui.logSplitterRatio = std::clamp(m_logSplitterRatio, 0.20, 0.95);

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

    const int total = qMax(240, m_mainSplitter->height());
    const int topHeight = qRound(static_cast<double>(total) * std::clamp(m_logSplitterRatio, 0.20, 0.95));
    const int bottomHeight = qMax(60, total - topHeight);
    m_mainSplitter->setSizes({topHeight, bottomHeight});
}

void MainWindow::populateCaptureTargets(const QString &preferredTarget) {
    const QSignalBlocker blocker(m_targetCombo);
    m_targetCombo->clear();

    for (const MonitorInfo &mon : m_caps.monitors) {
        const QString label = (mon.width > 0 && mon.height > 0)
            ? tr("Monitör %1 (%2×%3)").arg(mon.name).arg(mon.width).arg(mon.height)
            : tr("Monitör %1").arg(mon.name);
        m_targetCombo->addItem(label, mon.name);
    }

    if (m_caps.supportsPortal) {
        m_targetCombo->addItem(tr("Desktop Portal (Wayland)"), QStringLiteral("portal"));
    }
    if (m_caps.supportsRegion) {
        m_targetCombo->addItem(tr("Bölge Yakalama (WxH+X+Y)"), QStringLiteral("region"));
    }
    if (m_caps.supportsWindow) {
        m_targetCombo->addItem(tr("Pencere (X11 Pencere ID / window)"), QStringLiteral("window"));
    }
    if (m_caps.supportsFocused) {
        m_targetCombo->addItem(tr("Odaklı Pencere (X11)"), QStringLiteral("focused"));
    }

    for (const QString &v4l2 : m_caps.uniqueV4l2Devices()) {
        m_targetCombo->addItem(tr("Kamera (%1)").arg(v4l2), v4l2);
    }

    if (!preferredTarget.isEmpty()) {
        int idx = m_targetCombo->findData(preferredTarget);
        if (idx < 0) {
            m_targetCombo->addItem(preferredTarget, preferredTarget);
            idx = m_targetCombo->count() - 1;
        }
        m_targetCombo->setCurrentIndex(idx);
    } else if (m_targetCombo->count() == 0) {
        m_targetCombo->addItem(tr("Desktop Portal (Wayland)"), QStringLiteral("portal"));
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

    auto fillCombo = [&](QComboBox *combo, const QString &preferred) {
        const QSignalBlocker blocker(combo);
        combo->clear();
        for (const QString &c : fileContainers) {
            combo->addItem(c, c);
        }
        int idx = combo->findData(preferred);
        if (idx < 0) {
            idx = combo->findData(QStringLiteral("mkv"));
        }
        combo->setCurrentIndex(idx >= 0 ? idx : 0);
    };

    fillCombo(m_recordContainerCombo, preferredNormal);
    fillCombo(m_replayContainerCombo, preferredReplay);
}

void MainWindow::populateVideoCodecs(const QString &preferredCodec) {
    const QSignalBlocker blocker(m_videoCodecCombo);
    m_videoCodecCombo->clear();
    m_videoCodecCombo->addItem(tr("Otomatik (Önerilen)"), QStringLiteral("auto"));

    QStringList codecs = m_caps.videoCodecs;
    if (codecs.isEmpty()) {
        codecs = {QStringLiteral("h264"), QStringLiteral("hevc"), QStringLiteral("av1"), QStringLiteral("h264_software")};
    }
    for (const QString &c : codecs) {
        m_videoCodecCombo->addItem(c, c);
    }

    if (!preferredCodec.isEmpty()) {
        int idx = m_videoCodecCombo->findData(preferredCodec);
        if (idx < 0) {
            m_videoCodecCombo->addItem(tr("%1 (sistemde raporlanmadı)").arg(preferredCodec), preferredCodec);
            idx = m_videoCodecCombo->count() - 1;
        }
        m_videoCodecCombo->setCurrentIndex(idx);
    }
}

void MainWindow::updateCaptureOptionVisibility() {
    const QString target = m_targetCombo->currentData().toString();
    const bool isRegion = (target == QLatin1String("region"));
    const bool isPortal = (target == QLatin1String("portal"));
    const bool isFocused = (target == QLatin1String("focused"));

    m_regionLabel->setVisible(isRegion);
    m_regionEdit->setVisible(isRegion);
    m_restorePortalCheck->setVisible(isPortal);

    const bool dimsEnabled = isFocused || m_scaleResCheck->isChecked();
    m_scaleResCheck->setEnabled(!isFocused);
    m_scaleWidthSpin->setEnabled(dimsEnabled);
    m_scaleHeightSpin->setEnabled(dimsEnabled);
}

void MainWindow::updateBitrateModeVisibility() {
    const bool isCbr = (m_bitrateModeCombo->currentData().toString() == QLatin1String("cbr"));
    m_qualityPresetLabel->setVisible(!isCbr);
    m_qualityPresetCombo->setVisible(!isCbr);
    m_cbrBitrateLabel->setVisible(isCbr);
    m_cbrBitrateSpin->setVisible(isCbr);
}

void MainWindow::updateYuv444Hint() {
    const QString codec = m_videoCodecCombo->currentData().toString();
    const bool yuv444Selected = (m_pixelFormatCombo->currentData().toString() == QLatin1String("yuv444"));

    if (m_caps.yuv444Codecs.isEmpty() || codec == QLatin1String("auto")) {
        m_yuv444HintLabel->setText(QString());
        return;
    }

    if (m_caps.supportsYuv444(codec)) {
        m_yuv444HintLabel->setText(tr("✓ %1 YUV444 destekli").arg(codec));
    } else if (yuv444Selected) {
        m_yuv444HintLabel->setText(tr("⚠ %1 YUV444 desteklemiyor (yuv420'ye düşebilir)").arg(codec));
    } else {
        m_yuv444HintLabel->setText(tr("(%1 yalnızca YUV420)").arg(codec));
    }
}

void MainWindow::updateUiLockForState(RecorderController::State state) {
    const bool idle = (state == RecorderController::State::Idle);
    const bool transitioning = (state == RecorderController::State::Starting || state == RecorderController::State::Stopping);
    const bool recActive = (state == RecorderController::State::Recording || state == RecorderController::State::Paused);
    const bool replayActive = (state == RecorderController::State::Replaying);

    m_captureGroup->setEnabled(idle);
    m_normalSettingsGroup->setEnabled(idle);
    m_replaySettingsGroup->setEnabled(idle);
    m_audioTab->setEnabled(idle);
    m_advancedContent->setEnabled(idle);
    if (m_importConfigAction)
        m_importConfigAction->setEnabled(idle);
    if (m_resetConfigAction)
        m_resetConfigAction->setEnabled(idle);

    auto setReplaySaveEnabled = [this](bool enabled) {
        m_replaySaveFullBtn->setEnabled(enabled);
        m_replaySavePartialBtn->setEnabled(enabled);
        for (QPushButton *btn : m_replayQuickSaveButtons) {
            btn->setEnabled(enabled);
        }
    };

    if (idle) {
        m_recordStartStopBtn->setText(tr("Kaydı Başlat"));
        m_recordStartStopBtn->setEnabled(true);
        m_recordPauseBtn->setText(tr("Duraklat"));
        m_recordPauseBtn->setEnabled(false);

        m_replayStartStopBtn->setText(tr("Replay Başlat"));
        m_replayStartStopBtn->setEnabled(true);
        setReplaySaveEnabled(false);
        m_replayParallelToggleBtn->setText(tr("Paralel Kaydı Başlat (-ro)"));
        m_replayParallelToggleBtn->setEnabled(false);
    } else if (transitioning) {
        m_recordStartStopBtn->setEnabled(false);
        m_recordPauseBtn->setEnabled(false);
        m_replayStartStopBtn->setEnabled(false);
        setReplaySaveEnabled(false);
        m_replayParallelToggleBtn->setEnabled(false);
    } else if (recActive) {
        m_recordStartStopBtn->setText(tr("Kaydı Durdur"));
        m_recordStartStopBtn->setEnabled(true);
        m_recordPauseBtn->setText(state == RecorderController::State::Paused ? tr("Devam Et") : tr("Duraklat"));
        m_recordPauseBtn->setEnabled(true);

        m_replayStartStopBtn->setEnabled(false);
        setReplaySaveEnabled(false);
        m_replayParallelToggleBtn->setEnabled(false);
    } else if (replayActive) {
        m_recordStartStopBtn->setEnabled(false);
        m_recordPauseBtn->setEnabled(false);

        m_replayStartStopBtn->setText(tr("Replay Durdur"));
        m_replayStartStopBtn->setEnabled(true);
        setReplaySaveEnabled(true);
        m_replayParallelToggleBtn->setEnabled(m_recorder->hasParallelRecordDir());
        m_replayParallelToggleBtn->setText(m_recorder->isParallelRecordingActive()
            ? tr("Paralel Kaydı Durdur (-ro)")
            : tr("Paralel Kaydı Başlat (-ro)"));
    }
}

void MainWindow::updateLiveCliPreview() {
    if (m_suppressPreviewUpdate || !m_cliPreviewEdit)
        return;

    const AppConfig cfg = collectConfigFromUi();
    BuildOptions opts;
    opts.mode = (m_tabs->currentIndex() == 1) ? RecordingMode::Replay : RecordingMode::Normal;
    opts.ipcSocketPath = QStringLiteral("$XDG_RUNTIME_DIR/gsr-qt.sock");

    const BuildResult res = CommandBuilder::build(cfg, m_caps, opts);
    if (res.ok) {
        m_cliPreviewEdit->setText(QStringLiteral("gpu-screen-recorder ") + res.arguments.join(QLatin1Char(' ')));
    } else {
        m_cliPreviewEdit->setText(tr("[Geçersiz ayar] %1").arg(res.error));
    }
}

void MainWindow::appendLogLine(const QString &line) {
    if (m_logView && !line.isEmpty()) {
        m_logView->appendPlainText(line);
    }
}

QString MainWindow::formatDuration(qint64 seconds) {
    const qint64 clamped = qMax<qint64>(0, seconds);
    const qint64 hrs = clamped / 3600;
    const qint64 mins = (clamped % 3600) / 60;
    const qint64 secs = clamped % 60;
    return QStringLiteral("%1:%2:%3")
        .arg(hrs, 2, 10, QLatin1Char('0'))
        .arg(mins, 2, 10, QLatin1Char('0'))
        .arg(secs, 2, 10, QLatin1Char('0'));
}

} // namespace gsr
