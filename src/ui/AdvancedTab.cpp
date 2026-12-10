#include "AdvancedTab.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QFrame>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QVBoxLayout>

namespace gsr {

AdvancedTab::AdvancedTab(QWidget *parent)
    : QWidget(parent) {
    auto *outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(0, 0, 0, 0);

    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);

    m_content = new QWidget(scroll);
    auto *root = new QVBoxLayout(m_content);

    auto *encGroup = new QGroupBox(tr("Video Encoding && Color"), m_content);
    auto *encForm = new QFormLayout(encGroup);

    m_videoCodecCombo = new QComboBox(encGroup);
    encForm->addRow(tr("Video Codec (-k):"), m_videoCodecCombo);

    m_encoderCombo = new QComboBox(encGroup);
    m_encoderCombo->addItem(tr("GPU (Hardware)"), QStringLiteral("gpu"));
    m_encoderCombo->addItem(tr("CPU (libx264)"), QStringLiteral("cpu"));
    encForm->addRow(tr("Encoder (-encoder):"), m_encoderCombo);

    m_fallbackCpuCheck = new QCheckBox(
        tr("Fall back to CPU encoding if hardware encoder is unavailable (-fallback-cpu-encoding)"),
        encGroup);
    encForm->addRow(QString(), m_fallbackCpuCheck);

    m_fpsSpin = new QSpinBox(encGroup);
    m_fpsSpin->setRange(1, 1000);
    m_fpsSpin->setValue(60);
    encForm->addRow(tr("Frame Rate (-f):"), m_fpsSpin);

    m_framerateModeCombo = new QComboBox(encGroup);
    m_framerateModeCombo->addItem(tr("VFR (Variable)"), QStringLiteral("vfr"));
    m_framerateModeCombo->addItem(tr("CFR (Constant)"), QStringLiteral("cfr"));
    m_framerateModeCombo->addItem(tr("Content (Content-driven)"), QStringLiteral("content"));
    encForm->addRow(tr("Framerate Mode (-fm):"), m_framerateModeCombo);

    m_bitrateModeCombo = new QComboBox(encGroup);
    m_bitrateModeCombo->addItem(tr("Auto"), QStringLiteral("auto"));
    m_bitrateModeCombo->addItem(QStringLiteral("QP"), QStringLiteral("qp"));
    m_bitrateModeCombo->addItem(QStringLiteral("VBR"), QStringLiteral("vbr"));
    m_bitrateModeCombo->addItem(tr("CBR (Constant Bitrate)"), QStringLiteral("cbr"));
    encForm->addRow(tr("Bitrate Mode (-bm):"), m_bitrateModeCombo);

    m_qualityPresetLabel = new QLabel(tr("Quality Preset (-q):"), encGroup);
    m_qualityPresetCombo = new QComboBox(encGroup);
    m_qualityPresetCombo->addItem(tr("Medium"), QStringLiteral("medium"));
    m_qualityPresetCombo->addItem(tr("High"), QStringLiteral("high"));
    m_qualityPresetCombo->addItem(tr("Very High (Recommended)"), QStringLiteral("very_high"));
    m_qualityPresetCombo->addItem(tr("Ultra"), QStringLiteral("ultra"));
    encForm->addRow(m_qualityPresetLabel, m_qualityPresetCombo);

    m_cbrBitrateLabel = new QLabel(tr("CBR Bitrate (-q):"), encGroup);
    m_cbrBitrateSpin = new QSpinBox(encGroup);
    m_cbrBitrateSpin->setRange(1, 500000);
    m_cbrBitrateSpin->setValue(15000);
    m_cbrBitrateSpin->setSuffix(tr(" kbps"));
    encForm->addRow(m_cbrBitrateLabel, m_cbrBitrateSpin);

    m_colorRangeCombo = new QComboBox(encGroup);
    m_colorRangeCombo->addItem(tr("Limited (MPEG)"), QStringLiteral("limited"));
    m_colorRangeCombo->addItem(tr("Full (JPEG)"), QStringLiteral("full"));
    encForm->addRow(tr("Color Range (-cr):"), m_colorRangeCombo);

    auto *pixfmtRow = new QHBoxLayout;
    m_pixelFormatCombo = new QComboBox(encGroup);
    m_pixelFormatCombo->addItem(tr("YUV 4:2:0 (Standard)"), QStringLiteral("yuv420"));
    m_pixelFormatCombo->addItem(tr("YUV 4:4:4 (Sharp Text/Color)"), QStringLiteral("yuv444"));
    m_yuv444HintLabel = new QLabel(encGroup);
    pixfmtRow->addWidget(m_pixelFormatCombo, 1);
    pixfmtRow->addWidget(m_yuv444HintLabel);
    encForm->addRow(tr("Pixel Format (-pixfmt):"), pixfmtRow);

    m_tuneCombo = new QComboBox(encGroup);
    m_tuneCombo->addItem(tr("Performance"), QStringLiteral("performance"));
    m_tuneCombo->addItem(tr("Quality"), QStringLiteral("quality"));
    encForm->addRow(tr("Tune (-tune):"), m_tuneCombo);

    m_keyintSpin = new QDoubleSpinBox(encGroup);
    m_keyintSpin->setRange(0.0, 500.0);
    m_keyintSpin->setSingleStep(0.5);
    m_keyintSpin->setDecimals(2);
    m_keyintSpin->setValue(2.0);
    m_keyintSpin->setSuffix(tr(" sec"));
    encForm->addRow(tr("Keyframe Interval (-keyint):"), m_keyintSpin);

    m_lowPowerCheck = new QCheckBox(
        tr("Low-power encoding (-low-power, allows AMD GPUs to downclock)"),
        encGroup);
    encForm->addRow(QString(), m_lowPowerCheck);

    m_excludeMetadataCheck = new QCheckBox(tr("Exclude container metadata (-exclude-metadata)"), encGroup);
    encForm->addRow(QString(), m_excludeMetadataCheck);

    m_writeFirstFrameTsCheck = new QCheckBox(
        tr("Write first frame timestamp to .ts sidecar file (-write-first-frame-ts)"),
        encGroup);
    encForm->addRow(QString(), m_writeFirstFrameTsCheck);

    root->addWidget(encGroup);

    auto *extGroup = new QGroupBox(tr("Post-Processing Script, Plugins && FFmpeg Options"), m_content);
    auto *extForm = new QFormLayout(extGroup);

    auto *scRow = new QHBoxLayout;
    m_postScriptEdit = new QLineEdit(extGroup);
    m_postScriptEdit->setPlaceholderText(tr("Executable script path (-sc)"));
    auto *scBrowseBtn = new QPushButton(QIcon::fromTheme(QStringLiteral("folder-open")),
                                        tr("Browse..."),
                                        extGroup);
    scRow->addWidget(m_postScriptEdit, 1);
    scRow->addWidget(scBrowseBtn);
    extForm->addRow(tr("Post-Recording Script (-sc):"), scRow);

    auto *pluginsBox = new QVBoxLayout;
    m_pluginsList = new QListWidget(extGroup);
    m_pluginsList->setMaximumHeight(90);
    auto *pluginBtns = new QHBoxLayout;
    auto *addPluginBtn = new QPushButton(QIcon::fromTheme(QStringLiteral("list-add")),
                                         tr("Add Plugin (.so)"),
                                         extGroup);
    auto *removePluginBtn = new QPushButton(QIcon::fromTheme(QStringLiteral("list-remove")),
                                            tr("Remove Selected"),
                                            extGroup);
    pluginBtns->addWidget(addPluginBtn);
    pluginBtns->addWidget(removePluginBtn);
    pluginBtns->addStretch();
    pluginsBox->addWidget(m_pluginsList);
    pluginsBox->addLayout(pluginBtns);
    extForm->addRow(tr("Plugins (-p):"), pluginsBox);

    m_ffmpegOptsEdit = new QLineEdit(extGroup);
    m_ffmpegOptsEdit->setPlaceholderText(QStringLiteral("k=v;k2=v2"));
    extForm->addRow(tr("FFmpeg Muxer (-ffmpeg-opts):"), m_ffmpegOptsEdit);

    m_ffmpegVideoOptsEdit = new QLineEdit(extGroup);
    m_ffmpegVideoOptsEdit->setPlaceholderText(QStringLiteral("k=v;k2=v2"));
    extForm->addRow(tr("FFmpeg Video (-ffmpeg-video-opts):"), m_ffmpegVideoOptsEdit);

    m_ffmpegAudioOptsEdit = new QLineEdit(extGroup);
    m_ffmpegAudioOptsEdit->setPlaceholderText(QStringLiteral("k=v;k2=v2"));
    extForm->addRow(tr("FFmpeg Audio (-ffmpeg-audio-opts):"), m_ffmpegAudioOptsEdit);

    m_extraArgsEdit = new QLineEdit(extGroup);
    m_extraArgsEdit->setPlaceholderText(tr("e.g., -gl-debug yes"));
    extForm->addRow(tr("Extra CLI Arguments:"), m_extraArgsEdit);

    root->addWidget(extGroup);

    auto *shortcutsGroup = new QGroupBox(
        tr("Global Shortcuts (Dual Safety: D-Bus && XDG Portal)"),
        m_content);
    auto *shortcutsLayout = new QFormLayout(shortcutsGroup);

    m_dbusStatusLabel = new QLabel(tr("Starting..."), shortcutsGroup);
    m_dbusStatusLabel->setWordWrap(true);
    shortcutsLayout->addRow(tr("D-Bus Service:"), m_dbusStatusLabel);

    m_portalStatusLabel = new QLabel(tr("Waiting for XDG Portal session..."), shortcutsGroup);
    m_portalStatusLabel->setWordWrap(true);
    shortcutsLayout->addRow(tr("Portal Status:"), m_portalStatusLabel);

    m_bindShortcutsBtn = new QPushButton(
        QIcon::fromTheme(QStringLiteral("configure-shortcuts")),
        tr("Configure System Shortcuts"),
        shortcutsGroup);
    connect(m_bindShortcutsBtn, &QPushButton::clicked, this, &AdvancedTab::bindShortcutsRequested);
    shortcutsLayout->addRow(QString(), m_bindShortcutsBtn);

    root->addWidget(shortcutsGroup);

    auto *uiGroup = new QGroupBox(tr("System Tray && Notifications"), m_content);
    auto *uiLayout = new QVBoxLayout(uiGroup);
    m_autostartCheck = new QCheckBox(tr("Start minimized to system tray at login"), uiGroup);
    m_hideToTrayCheck = new QCheckBox(tr("Hide to system tray when window is closed"), uiGroup);
    m_hideOnStartCheck = new QCheckBox(tr("Hide window when recording/replay starts"), uiGroup);
    m_notifyStartCheck = new QCheckBox(tr("Show notification when recording starts"), uiGroup);
    m_notifyStopCheck = new QCheckBox(tr("Show notification when replay stops"), uiGroup);
    m_notifySavedCheck = new QCheckBox(tr("Show notification when video/replay is saved"), uiGroup);
    uiLayout->addWidget(m_autostartCheck);
    uiLayout->addWidget(m_hideToTrayCheck);
    uiLayout->addWidget(m_hideOnStartCheck);
    uiLayout->addWidget(m_notifyStartCheck);
    uiLayout->addWidget(m_notifyStopCheck);
    uiLayout->addWidget(m_notifySavedCheck);
    root->addWidget(uiGroup);
    root->addStretch();

    scroll->setWidget(m_content);
    outerLayout->addWidget(scroll);

    connect(m_autostartCheck, &QCheckBox::toggled, this, &AdvancedTab::autostartToggled);

    connect(scBrowseBtn, &QPushButton::clicked, this, [this]() {
        const QString file = QFileDialog::getOpenFileName(
            this, tr("Select Post-Recording Script"), m_postScriptEdit->text());
        if (!file.isEmpty()) {
            m_postScriptEdit->setText(file);
        }
    });
    connect(addPluginBtn, &QPushButton::clicked, this, [this]() {
        const QString file = QFileDialog::getOpenFileName(
            this, tr("Select GSR Plugin (.so)"), QString(), tr("Shared Libraries (*.so);;All Files (*)"));
        if (!file.isEmpty()) {
            m_pluginsList->addItem(file);
            emit configChanged();
        }
    });
    connect(removePluginBtn, &QPushButton::clicked, this, [this]() {
        delete m_pluginsList->takeItem(m_pluginsList->currentRow());
        emit configChanged();
    });

    connect(m_videoCodecCombo, &QComboBox::currentIndexChanged, this, [this]() {
        updateYuv444Hint();
        emit configChanged();
    });
    connect(m_pixelFormatCombo, &QComboBox::currentIndexChanged, this, [this]() {
        updateYuv444Hint();
        emit configChanged();
    });
    connect(m_bitrateModeCombo, &QComboBox::currentIndexChanged, this, [this]() {
        updateBitrateModeVisibility();
        emit configChanged();
    });

    auto connectChanged = [this](auto *widget, auto signal) {
        connect(widget, signal, this, &AdvancedTab::configChanged);
    };
    connectChanged(m_encoderCombo, &QComboBox::currentIndexChanged);
    connectChanged(m_fallbackCpuCheck, &QCheckBox::toggled);
    connectChanged(m_fpsSpin, &QSpinBox::valueChanged);
    connectChanged(m_framerateModeCombo, &QComboBox::currentIndexChanged);
    connectChanged(m_qualityPresetCombo, &QComboBox::currentIndexChanged);
    connectChanged(m_cbrBitrateSpin, &QSpinBox::valueChanged);
    connectChanged(m_colorRangeCombo, &QComboBox::currentIndexChanged);
    connectChanged(m_tuneCombo, &QComboBox::currentIndexChanged);
    connectChanged(m_keyintSpin, &QDoubleSpinBox::valueChanged);
    connectChanged(m_lowPowerCheck, &QCheckBox::toggled);
    connectChanged(m_excludeMetadataCheck, &QCheckBox::toggled);
    connectChanged(m_writeFirstFrameTsCheck, &QCheckBox::toggled);
    connectChanged(m_postScriptEdit, &QLineEdit::textChanged);
    connectChanged(m_ffmpegOptsEdit, &QLineEdit::textChanged);
    connectChanged(m_ffmpegVideoOptsEdit, &QLineEdit::textChanged);
    connectChanged(m_ffmpegAudioOptsEdit, &QLineEdit::textChanged);
    connectChanged(m_extraArgsEdit, &QLineEdit::textChanged);
}

void AdvancedTab::setCapabilities(const GsrCapabilities &caps) {
    m_caps = caps;
}

void AdvancedTab::populateVideoCodecs(const QString &preferredCodec) {
    const QSignalBlocker blocker(m_videoCodecCombo);
    m_videoCodecCombo->clear();
    m_videoCodecCombo->addItem(tr("Auto (Recommended)"), QStringLiteral("auto"));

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
            m_videoCodecCombo->addItem(tr("%1 (not reported on system)").arg(preferredCodec), preferredCodec);
            idx = m_videoCodecCombo->count() - 1;
        }
        m_videoCodecCombo->setCurrentIndex(idx);
    }
}

void AdvancedTab::loadFromConfig(const AdvancedConfig &advanced, const UiConfig &ui) {
    populateVideoCodecs(advanced.videoCodec);

    auto setCombo = [](QComboBox *combo, const QString &val) {
        const int idx = combo->findData(val);
        combo->setCurrentIndex(idx >= 0 ? idx : 0);
    };

    setCombo(m_encoderCombo, advanced.encoder);
    m_fallbackCpuCheck->setChecked(advanced.fallbackCpuEncoding);
    m_fpsSpin->setValue(advanced.fps);
    setCombo(m_framerateModeCombo, advanced.framerateMode);
    setCombo(m_bitrateModeCombo, advanced.bitrateMode);
    setCombo(m_qualityPresetCombo, advanced.qualityPreset);
    m_cbrBitrateSpin->setValue(advanced.cbrBitrateKbps);
    setCombo(m_colorRangeCombo, advanced.colorRange);
    setCombo(m_pixelFormatCombo, advanced.pixelFormat);
    setCombo(m_tuneCombo, advanced.tune);
    m_keyintSpin->setValue(advanced.keyintSeconds);
    m_lowPowerCheck->setChecked(advanced.lowPower);
    m_excludeMetadataCheck->setChecked(advanced.excludeMetadata);
    m_writeFirstFrameTsCheck->setChecked(advanced.writeFirstFrameTs);
    m_postScriptEdit->setText(advanced.postRecordScript);

    m_pluginsList->clear();
    m_pluginsList->addItems(advanced.plugins);

    m_ffmpegOptsEdit->setText(advanced.ffmpegOpts);
    m_ffmpegVideoOptsEdit->setText(advanced.ffmpegVideoOpts);
    m_ffmpegAudioOptsEdit->setText(advanced.ffmpegAudioOpts);
    m_extraArgsEdit->setText(advanced.extraCliArgs);

    m_hideToTrayCheck->setChecked(ui.hideToTrayOnClose);
    m_hideOnStartCheck->setChecked(ui.hideWhenRecordingStarts);
    m_notifyStartCheck->setChecked(ui.notifyOnStart);
    m_notifyStopCheck->setChecked(ui.notifyOnStop);
    m_notifySavedCheck->setChecked(ui.notifyOnSaved);
}

void AdvancedTab::collectConfig(AdvancedConfig &advancedOut, UiConfig &uiOut) const {
    advancedOut.videoCodec = m_videoCodecCombo->currentData().toString();
    advancedOut.encoder = m_encoderCombo->currentData().toString();
    advancedOut.fallbackCpuEncoding = m_fallbackCpuCheck->isChecked();
    advancedOut.fps = m_fpsSpin->value();
    advancedOut.framerateMode = m_framerateModeCombo->currentData().toString();
    advancedOut.bitrateMode = m_bitrateModeCombo->currentData().toString();
    advancedOut.qualityPreset = m_qualityPresetCombo->currentData().toString();
    advancedOut.cbrBitrateKbps = m_cbrBitrateSpin->value();
    advancedOut.colorRange = m_colorRangeCombo->currentData().toString();
    advancedOut.pixelFormat = m_pixelFormatCombo->currentData().toString();
    advancedOut.tune = m_tuneCombo->currentData().toString();
    advancedOut.keyintSeconds = m_keyintSpin->value();
    advancedOut.lowPower = m_lowPowerCheck->isChecked();
    advancedOut.excludeMetadata = m_excludeMetadataCheck->isChecked();
    advancedOut.writeFirstFrameTs = m_writeFirstFrameTsCheck->isChecked();
    advancedOut.postRecordScript = m_postScriptEdit->text().trimmed();

    advancedOut.plugins.clear();
    for (int i = 0; i < m_pluginsList->count(); ++i) {
        const QString item = m_pluginsList->item(i)->text().trimmed();
        if (!item.isEmpty()) {
            advancedOut.plugins.append(item);
        }
    }

    advancedOut.ffmpegOpts = m_ffmpegOptsEdit->text().trimmed();
    advancedOut.ffmpegVideoOpts = m_ffmpegVideoOptsEdit->text().trimmed();
    advancedOut.ffmpegAudioOpts = m_ffmpegAudioOptsEdit->text().trimmed();
    advancedOut.extraCliArgs = m_extraArgsEdit->text().trimmed();

    uiOut.hideToTrayOnClose = m_hideToTrayCheck->isChecked();
    uiOut.hideWhenRecordingStarts = m_hideOnStartCheck->isChecked();
    uiOut.notifyOnStart = m_notifyStartCheck->isChecked();
    uiOut.notifyOnStop = m_notifyStopCheck->isChecked();
    uiOut.notifyOnSaved = m_notifySavedCheck->isChecked();
}

bool AdvancedTab::hideToTrayOnClose() const {
    return m_hideToTrayCheck->isChecked();
}

bool AdvancedTab::hideWhenRecordingStarts() const {
    return m_hideOnStartCheck->isChecked();
}

bool AdvancedTab::notifyOnStart() const {
    return m_notifyStartCheck->isChecked();
}

bool AdvancedTab::notifyOnStop() const {
    return m_notifyStopCheck->isChecked();
}

bool AdvancedTab::notifyOnSaved() const {
    return m_notifySavedCheck->isChecked();
}

void AdvancedTab::setAutostartChecked(bool enabled) {
    const QSignalBlocker blocker(m_autostartCheck);
    m_autostartCheck->setChecked(enabled);
}

void AdvancedTab::setSettingsEnabled(bool enabled) {
    m_content->setEnabled(enabled);
}

void AdvancedTab::setDbusStatusText(const QString &text) {
    m_dbusStatusLabel->setText(text);
}

void AdvancedTab::setPortalStatusText(const QString &text) {
    m_portalStatusLabel->setText(text);
}

void AdvancedTab::updateBitrateModeVisibility() {
    const bool isCbr = (m_bitrateModeCombo->currentData().toString() == QLatin1String("cbr"));
    m_qualityPresetLabel->setVisible(!isCbr);
    m_qualityPresetCombo->setVisible(!isCbr);
    m_cbrBitrateLabel->setVisible(isCbr);
    m_cbrBitrateSpin->setVisible(isCbr);
}

void AdvancedTab::updateYuv444Hint() {
    const QString codec = m_videoCodecCombo->currentData().toString();
    const bool yuv444Selected = (m_pixelFormatCombo->currentData().toString() == QLatin1String("yuv444"));

    if (m_caps.yuv444Codecs.isEmpty() || codec == QLatin1String("auto")) {
        m_yuv444HintLabel->setText(QString());
        return;
    }

    if (m_caps.supportsYuv444(codec)) {
        m_yuv444HintLabel->setText(tr("✓ %1 supports YUV444").arg(codec));
    } else if (yuv444Selected) {
        m_yuv444HintLabel->setText(tr("⚠ %1 does not support YUV444 (may fall back to yuv420)").arg(codec));
    } else {
        m_yuv444HintLabel->setText(tr("(%1 YUV420 only)").arg(codec));
    }
}

} // namespace gsr
