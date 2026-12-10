#pragma once

#include "core/AppConfig.h"
#include "core/GsrInfo.h"

#include <QWidget>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QSpinBox;

namespace gsr {

class AdvancedTab : public QWidget {
    Q_OBJECT

public:
    explicit AdvancedTab(QWidget *parent = nullptr);

    void setCapabilities(const GsrCapabilities &caps);
    void populateVideoCodecs(const QString &preferredCodec);

    void loadFromConfig(const AdvancedConfig &advanced, const UiConfig &ui);
    void collectConfig(AdvancedConfig &advancedOut, UiConfig &uiOut) const;

    [[nodiscard]] bool hideToTrayOnClose() const;
    [[nodiscard]] bool hideWhenRecordingStarts() const;
    [[nodiscard]] bool notifyOnStart() const;
    [[nodiscard]] bool notifyOnStop() const;
    [[nodiscard]] bool notifyOnSaved() const;

    void setAutostartChecked(bool enabled);
    void setSettingsEnabled(bool enabled);
    void setDbusStatusText(const QString &text);
    void setPortalStatusText(const QString &text);
    void updateBitrateModeVisibility();
    void updateYuv444Hint();

signals:
    void configChanged();
    void bindShortcutsRequested();
    void autostartToggled(bool enabled);

private:
    GsrCapabilities m_caps;

    QWidget *m_content = nullptr;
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

    QCheckBox *m_autostartCheck = nullptr;
    QCheckBox *m_hideToTrayCheck = nullptr;
    QCheckBox *m_hideOnStartCheck = nullptr;
    QCheckBox *m_notifyStartCheck = nullptr;
    QCheckBox *m_notifyStopCheck = nullptr;
    QCheckBox *m_notifySavedCheck = nullptr;

    QLabel *m_dbusStatusLabel = nullptr;
    QLabel *m_portalStatusLabel = nullptr;
    QPushButton *m_bindShortcutsBtn = nullptr;
};

} // namespace gsr
