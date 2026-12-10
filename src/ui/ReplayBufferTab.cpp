#include "ReplayBufferTab.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFileDialog>
#include <QFontDatabase>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QVBoxLayout>

namespace gsr {

ReplayBufferTab::ReplayBufferTab(QWidget *parent)
    : QWidget(parent) {
    auto *outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(0, 0, 0, 0);

    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);

    auto *tab = new QWidget(scroll);
    auto *root = new QVBoxLayout(tab);
    root->setSpacing(10);

    m_settingsGroup = new QWidget(tab);
    auto *form = new QFormLayout(m_settingsGroup);

    auto *dirRow = new QHBoxLayout;
    m_outputDirEdit = new QLineEdit(m_settingsGroup);
    auto *browseBtn = new QPushButton(QIcon::fromTheme(QStringLiteral("folder-open")),
                                      tr("Browse..."),
                                      m_settingsGroup);
    dirRow->addWidget(m_outputDirEdit, 1);
    dirRow->addWidget(browseBtn);
    form->addRow(tr("Replay Directory (-o):"), dirRow);

    m_containerCombo = new QComboBox(m_settingsGroup);
    form->addRow(tr("Container (-c):"), m_containerCombo);

    m_bufferSecondsSpin = new QSpinBox(m_settingsGroup);
    m_bufferSecondsSpin->setRange(2, 86400);
    m_bufferSecondsSpin->setValue(60);
    m_bufferSecondsSpin->setSuffix(tr(" sec"));
    form->addRow(tr("Buffer Duration (-r):"), m_bufferSecondsSpin);

    m_storageCombo = new QComboBox(m_settingsGroup);
    m_storageCombo->addItem(tr("RAM (Low disk wear)"), QStringLiteral("ram"));
    m_storageCombo->addItem(tr("Disk (For long buffers)"), QStringLiteral("disk"));
    form->addRow(tr("Storage (-replay-storage):"), m_storageCombo);

    m_ramEstimateLabel = new QLabel(m_settingsGroup);
    m_ramEstimateLabel->setWordWrap(true);
    form->addRow(QString(), m_ramEstimateLabel);

    m_restartOnSaveCheck = new QCheckBox(
        tr("Reset replay buffer after saving (-restart-replay-on-save)"),
        m_settingsGroup);
    form->addRow(QString(), m_restartOnSaveCheck);

    m_dateFoldersCheck = new QCheckBox(
        tr("Save replays in date subfolders (YYYY-MM-DD, -df)"),
        m_settingsGroup);
    form->addRow(QString(), m_dateFoldersCheck);

    auto *roRow = new QHBoxLayout;
    m_parallelDirEdit = new QLineEdit(m_settingsGroup);
    m_parallelDirEdit->setPlaceholderText(tr("Optional parallel recording directory (-ro)"));
    auto *roBrowseBtn = new QPushButton(QIcon::fromTheme(QStringLiteral("folder-open")),
                                        tr("Browse..."),
                                        m_settingsGroup);
    auto *roClearBtn = new QPushButton(QIcon::fromTheme(QStringLiteral("edit-clear")),
                                       tr("Clear"),
                                       m_settingsGroup);
    roRow->addWidget(m_parallelDirEdit, 1);
    roRow->addWidget(roBrowseBtn);
    roRow->addWidget(roClearBtn);
    form->addRow(tr("Parallel Recording (-ro):"), roRow);

    root->addWidget(m_settingsGroup);

    auto *actionRow = new QHBoxLayout;
    m_startStopBtn = new QPushButton(QIcon::fromTheme(QStringLiteral("media-record")),
                                     tr("Start Replay"),
                                     tab);
    m_startStopBtn->setMinimumHeight(38);
    m_saveFullBtn = new QPushButton(QIcon::fromTheme(QStringLiteral("document-save")),
                                    tr("Save Full Replay"),
                                    tab);
    m_saveFullBtn->setMinimumHeight(38);
    m_saveFullBtn->setEnabled(false);
    m_parallelToggleBtn = new QPushButton(QIcon::fromTheme(QStringLiteral("media-record")),
                                          tr("Start Parallel Recording (-ro)"),
                                          tab);
    m_parallelToggleBtn->setMinimumHeight(38);
    m_parallelToggleBtn->setEnabled(false);
    actionRow->addWidget(m_startStopBtn, 2);
    actionRow->addWidget(m_saveFullBtn, 1);
    actionRow->addWidget(m_parallelToggleBtn, 1);
    root->addLayout(actionRow);

    auto *quickGroup = new QGroupBox(tr("Quick Partial Replay Save (-ipc / SIGRTMIN+1..6)"), tab);
    auto *quickLayout = new QVBoxLayout(quickGroup);

    auto *presetGrid = new QGridLayout;
    presetGrid->setSpacing(6);
    m_quickSaveButtons.clear();
    struct QuickReplayPreset {
        QString label;
        int seconds;
    };
    const QuickReplayPreset quickPresets[] = {
        {tr("Last 10s"), 10},
        {tr("Last 30s"), 30},
        {tr("Last 1m"), 60},
        {tr("Last 5m"), 300},
        {tr("Last 10m"), 600},
        {tr("Last 30m"), 1800}
    };
    int col = 0;
    int row = 0;
    for (const QuickReplayPreset &preset : quickPresets) {
        auto *btn = new QPushButton(preset.label, quickGroup);
        btn->setEnabled(false);
        const int secs = preset.seconds;
        connect(btn, &QPushButton::clicked, this, [this, secs]() {
            emit saveReplayRequested(secs);
        });
        presetGrid->addWidget(btn, row, col);
        m_quickSaveButtons.append(btn);
        if (++col == 3) {
            col = 0;
            ++row;
        }
    }
    quickLayout->addLayout(presetGrid);

    auto *partialRow = new QHBoxLayout;
    partialRow->addWidget(new QLabel(tr("Custom Duration:"), quickGroup));
    m_partialSecondsSpin = new QSpinBox(quickGroup);
    m_partialSecondsSpin->setRange(1, 86400);
    m_partialSecondsSpin->setValue(30);
    m_partialSecondsSpin->setSuffix(tr(" sec"));
    m_savePartialBtn = new QPushButton(QIcon::fromTheme(QStringLiteral("document-save")),
                                       tr("Save Last N Seconds"),
                                       quickGroup);
    m_savePartialBtn->setEnabled(false);
    partialRow->addWidget(m_partialSecondsSpin);
    partialRow->addWidget(m_savePartialBtn, 1);
    quickLayout->addLayout(partialRow);

    root->addWidget(quickGroup);

    m_timerLabel = new QLabel(QStringLiteral("00:00:00"), tab);
    QFont timerFont = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    timerFont.setPointSize(20);
    timerFont.setBold(true);
    m_timerLabel->setFont(timerFont);
    m_timerLabel->setAlignment(Qt::AlignCenter);
    root->addWidget(m_timerLabel);
    root->addStretch();

    scroll->setWidget(tab);
    outerLayout->addWidget(scroll);

    connect(browseBtn, &QPushButton::clicked, this, [this]() {
        const QString dir = QFileDialog::getExistingDirectory(
            this, tr("Select Replay Directory"), m_outputDirEdit->text());
        if (!dir.isEmpty()) {
            m_outputDirEdit->setText(dir);
        }
    });
    connect(roBrowseBtn, &QPushButton::clicked, this, [this]() {
        const QString dir = QFileDialog::getExistingDirectory(
            this, tr("Select Parallel Recording Directory"), m_parallelDirEdit->text());
        if (!dir.isEmpty()) {
            m_parallelDirEdit->setText(dir);
        }
    });
    connect(roClearBtn, &QPushButton::clicked, m_parallelDirEdit, &QLineEdit::clear);

    connect(m_outputDirEdit, &QLineEdit::textChanged, this, &ReplayBufferTab::configChanged);
    connect(m_containerCombo, &QComboBox::currentIndexChanged, this, &ReplayBufferTab::configChanged);
    connect(m_bufferSecondsSpin, &QSpinBox::valueChanged, this, &ReplayBufferTab::configChanged);
    connect(m_storageCombo, &QComboBox::currentIndexChanged, this, &ReplayBufferTab::configChanged);
    connect(m_restartOnSaveCheck, &QCheckBox::toggled, this, &ReplayBufferTab::configChanged);
    connect(m_dateFoldersCheck, &QCheckBox::toggled, this, &ReplayBufferTab::configChanged);
    connect(m_parallelDirEdit, &QLineEdit::textChanged, this, &ReplayBufferTab::configChanged);

    connect(m_startStopBtn, &QPushButton::clicked, this, &ReplayBufferTab::startStopRequested);
    connect(m_saveFullBtn, &QPushButton::clicked, this, [this]() {
        emit saveReplayRequested(0);
    });
    connect(m_parallelToggleBtn, &QPushButton::clicked,
            this, &ReplayBufferTab::toggleParallelRecordingRequested);
    connect(m_savePartialBtn, &QPushButton::clicked, this, [this]() {
        emit saveReplayRequested(m_partialSecondsSpin->value());
    });
}

void ReplayBufferTab::setContainers(const QStringList &containers, const QString &preferred) {
    const QSignalBlocker blocker(m_containerCombo);
    m_containerCombo->clear();
    for (const QString &c : containers) {
        m_containerCombo->addItem(c, c);
    }
    int idx = m_containerCombo->findData(preferred);
    if (idx < 0) {
        idx = m_containerCombo->findData(QStringLiteral("mkv"));
    }
    m_containerCombo->setCurrentIndex(idx >= 0 ? idx : 0);
}

void ReplayBufferTab::loadFromConfig(const ReplayConfig &config) {
    m_outputDirEdit->setText(config.outputDir);
    m_bufferSecondsSpin->setValue(config.bufferSeconds);
    const int storageIdx = m_storageCombo->findData(config.storage);
    m_storageCombo->setCurrentIndex(storageIdx >= 0 ? storageIdx : 0);
    m_restartOnSaveCheck->setChecked(config.restartOnSave);
    m_dateFoldersCheck->setChecked(config.dateFolders);
    m_parallelDirEdit->setText(config.parallelRecordDir);
    const int cIdx = m_containerCombo->findData(config.container);
    if (cIdx >= 0) {
        m_containerCombo->setCurrentIndex(cIdx);
    }
}

ReplayConfig ReplayBufferTab::toConfig() const {
    ReplayConfig cfg;
    cfg.outputDir = m_outputDirEdit->text().trimmed();
    cfg.container = m_containerCombo->currentData().toString();
    cfg.bufferSeconds = m_bufferSecondsSpin->value();
    cfg.storage = m_storageCombo->currentData().toString();
    cfg.restartOnSave = m_restartOnSaveCheck->isChecked();
    cfg.dateFolders = m_dateFoldersCheck->isChecked();
    cfg.parallelRecordDir = m_parallelDirEdit->text().trimmed();
    return cfg;
}

QString ReplayBufferTab::outputDir() const {
    return m_outputDirEdit->text().trimmed();
}

int ReplayBufferTab::customPartialSeconds() const {
    return m_partialSecondsSpin->value();
}

void ReplayBufferTab::setSettingsEnabled(bool enabled) {
    m_settingsGroup->setEnabled(enabled);
}

void ReplayBufferTab::updateForState(RecorderController::State state,
                                     bool hasParallelDir,
                                     bool parallelActive) {
    const bool idle = (state == RecorderController::State::Idle);
    const bool replayActive = (state == RecorderController::State::Replaying);

    setSettingsEnabled(idle);

    auto setReplaySaveEnabled = [this](bool enabled) {
        m_saveFullBtn->setEnabled(enabled);
        m_savePartialBtn->setEnabled(enabled);
        for (QPushButton *btn : m_quickSaveButtons) {
            btn->setEnabled(enabled);
        }
    };

    if (idle) {
        m_startStopBtn->setIcon(QIcon::fromTheme(QStringLiteral("media-record")));
        m_startStopBtn->setText(tr("Start Replay"));
        m_startStopBtn->setEnabled(true);
        setReplaySaveEnabled(false);
        setParallelRecordingActive(false);
        m_parallelToggleBtn->setEnabled(false);
    } else if (replayActive) {
        m_startStopBtn->setIcon(QIcon::fromTheme(QStringLiteral("media-playback-stop")));
        m_startStopBtn->setText(tr("Stop Replay"));
        m_startStopBtn->setEnabled(true);
        setReplaySaveEnabled(true);
        m_parallelToggleBtn->setEnabled(hasParallelDir);
        setParallelRecordingActive(parallelActive);
    } else {
        m_startStopBtn->setEnabled(false);
        setReplaySaveEnabled(false);
        m_parallelToggleBtn->setEnabled(false);
    }
}

void ReplayBufferTab::setParallelRecordingActive(bool active) {
    m_parallelToggleBtn->setIcon(QIcon::fromTheme(active
        ? QStringLiteral("media-playback-stop")
        : QStringLiteral("media-record")));
    m_parallelToggleBtn->setText(active
        ? tr("Stop Parallel Recording (-ro)")
        : tr("Start Parallel Recording (-ro)"));
}

void ReplayBufferTab::setElapsedText(const QString &text) {
    m_timerLabel->setText(text);
}

void ReplayBufferTab::setRamEstimateText(const QString &text) {
    m_ramEstimateLabel->setText(text);
}

} // namespace gsr
