#include "NormalRecordTab.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFileDialog>
#include <QFontDatabase>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QVBoxLayout>

namespace gsr {

NormalRecordTab::NormalRecordTab(QWidget *parent)
    : QWidget(parent) {
    auto *outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(0, 0, 0, 0);

    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);

    auto *tab = new QWidget(scroll);
    auto *root = new QVBoxLayout(tab);
    root->setSpacing(12);

    m_settingsGroup = new QWidget(tab);
    auto *form = new QFormLayout(m_settingsGroup);

    auto *dirRow = new QHBoxLayout;
    m_outputDirEdit = new QLineEdit(m_settingsGroup);
    auto *browseBtn = new QPushButton(QIcon::fromTheme(QStringLiteral("folder-open")),
                                      tr("Browse..."),
                                      m_settingsGroup);
    dirRow->addWidget(m_outputDirEdit, 1);
    dirRow->addWidget(browseBtn);
    form->addRow(tr("Output Directory (-o):"), dirRow);

    m_containerCombo = new QComboBox(m_settingsGroup);
    form->addRow(tr("Container (-c):"), m_containerCombo);

    m_dateFoldersCheck = new QCheckBox(
        tr("Save recordings in date subfolders (YYYY-MM-DD)"),
        m_settingsGroup);
    form->addRow(QString(), m_dateFoldersCheck);

    root->addWidget(m_settingsGroup);

    auto *btnRow = new QHBoxLayout;
    m_startStopBtn = new QPushButton(QIcon::fromTheme(QStringLiteral("media-record")),
                                     tr("Start Recording"),
                                     tab);
    m_startStopBtn->setMinimumHeight(40);
    m_pauseBtn = new QPushButton(QIcon::fromTheme(QStringLiteral("media-playback-pause")),
                                 tr("Pause"),
                                 tab);
    m_pauseBtn->setMinimumHeight(40);
    m_pauseBtn->setEnabled(false);
    btnRow->addWidget(m_startStopBtn, 2);
    btnRow->addWidget(m_pauseBtn, 1);
    root->addLayout(btnRow);

    m_timerLabel = new QLabel(QStringLiteral("00:00:00"), tab);
    QFont timerFont = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    timerFont.setPointSize(22);
    timerFont.setBold(true);
    m_timerLabel->setFont(timerFont);
    m_timerLabel->setAlignment(Qt::AlignCenter);
    root->addWidget(m_timerLabel);
    root->addStretch();

    scroll->setWidget(tab);
    outerLayout->addWidget(scroll);

    connect(browseBtn, &QPushButton::clicked, this, [this]() {
        const QString dir = QFileDialog::getExistingDirectory(
            this, tr("Select Video Output Directory"), m_outputDirEdit->text());
        if (!dir.isEmpty()) {
            m_outputDirEdit->setText(dir);
        }
    });
    connect(m_outputDirEdit, &QLineEdit::textChanged, this, &NormalRecordTab::configChanged);
    connect(m_containerCombo, &QComboBox::currentIndexChanged, this, &NormalRecordTab::configChanged);
    connect(m_dateFoldersCheck, &QCheckBox::toggled, this, &NormalRecordTab::configChanged);
    connect(m_startStopBtn, &QPushButton::clicked, this, &NormalRecordTab::startStopRequested);
    connect(m_pauseBtn, &QPushButton::clicked, this, &NormalRecordTab::pauseResumeRequested);
}

void NormalRecordTab::setContainers(const QStringList &containers, const QString &preferred) {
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

void NormalRecordTab::loadFromConfig(const RecordingConfig &config) {
    m_outputDirEdit->setText(config.outputDir);
    m_dateFoldersCheck->setChecked(config.dateFolders);
    const int idx = m_containerCombo->findData(config.container);
    if (idx >= 0) {
        m_containerCombo->setCurrentIndex(idx);
    }
}

RecordingConfig NormalRecordTab::toConfig() const {
    RecordingConfig cfg;
    cfg.outputDir = m_outputDirEdit->text().trimmed();
    cfg.container = m_containerCombo->currentData().toString();
    cfg.dateFolders = m_dateFoldersCheck->isChecked();
    return cfg;
}

QString NormalRecordTab::outputDir() const {
    return m_outputDirEdit->text().trimmed();
}

void NormalRecordTab::setSettingsEnabled(bool enabled) {
    m_settingsGroup->setEnabled(enabled);
}

void NormalRecordTab::updateForState(RecorderController::State state) {
    const bool idle = (state == RecorderController::State::Idle);
    const bool recActive = (state == RecorderController::State::Recording ||
                            state == RecorderController::State::Paused);

    setSettingsEnabled(idle);

    if (idle) {
        m_startStopBtn->setIcon(QIcon::fromTheme(QStringLiteral("media-record")));
        m_startStopBtn->setText(tr("Start Recording"));
        m_startStopBtn->setEnabled(true);
        m_pauseBtn->setIcon(QIcon::fromTheme(QStringLiteral("media-playback-pause")));
        m_pauseBtn->setText(tr("Pause"));
        m_pauseBtn->setEnabled(false);
    } else if (recActive) {
        const bool paused = (state == RecorderController::State::Paused);
        m_startStopBtn->setIcon(QIcon::fromTheme(QStringLiteral("media-playback-stop")));
        m_startStopBtn->setText(tr("Stop Recording"));
        m_startStopBtn->setEnabled(true);
        m_pauseBtn->setIcon(QIcon::fromTheme(paused
            ? QStringLiteral("media-playback-start")
            : QStringLiteral("media-playback-pause")));
        m_pauseBtn->setText(paused ? tr("Resume") : tr("Pause"));
        m_pauseBtn->setEnabled(true);
    } else {
        m_startStopBtn->setEnabled(false);
        m_pauseBtn->setEnabled(false);
    }
}

void NormalRecordTab::setElapsedText(const QString &text) {
    m_timerLabel->setText(text);
}

} // namespace gsr
