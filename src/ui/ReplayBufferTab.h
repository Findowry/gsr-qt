#pragma once

#include "core/AppConfig.h"
#include "core/RecorderController.h"

#include <QStringList>
#include <QVector>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;

namespace gsr {

class ReplayBufferTab : public QWidget {
    Q_OBJECT

public:
    explicit ReplayBufferTab(QWidget *parent = nullptr);

    void setContainers(const QStringList &containers, const QString &preferred);
    void loadFromConfig(const ReplayConfig &config);
    [[nodiscard]] ReplayConfig toConfig() const;
    [[nodiscard]] QString outputDir() const;
    [[nodiscard]] int customPartialSeconds() const;

    void setSettingsEnabled(bool enabled);
    void updateForState(RecorderController::State state, bool hasParallelDir, bool parallelActive);
    void setParallelRecordingActive(bool active);
    void setElapsedText(const QString &text);
    void setRamEstimateText(const QString &text);

signals:
    void configChanged();
    void startStopRequested();
    void saveReplayRequested(int seconds);
    void toggleParallelRecordingRequested();

private:
    QWidget *m_settingsGroup = nullptr;
    QLineEdit *m_outputDirEdit = nullptr;
    QComboBox *m_containerCombo = nullptr;
    QSpinBox *m_bufferSecondsSpin = nullptr;
    QComboBox *m_storageCombo = nullptr;
    QLabel *m_ramEstimateLabel = nullptr;
    QCheckBox *m_restartOnSaveCheck = nullptr;
    QCheckBox *m_dateFoldersCheck = nullptr;
    QLineEdit *m_parallelDirEdit = nullptr;
    QPushButton *m_startStopBtn = nullptr;
    QPushButton *m_saveFullBtn = nullptr;
    QPushButton *m_parallelToggleBtn = nullptr;
    QVector<QPushButton *> m_quickSaveButtons;
    QSpinBox *m_partialSecondsSpin = nullptr;
    QPushButton *m_savePartialBtn = nullptr;
    QLabel *m_timerLabel = nullptr;
};

} // namespace gsr
