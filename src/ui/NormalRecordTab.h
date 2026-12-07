#pragma once

#include "core/AppConfig.h"
#include "core/RecorderController.h"

#include <QStringList>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;

namespace gsr {

class NormalRecordTab : public QWidget {
    Q_OBJECT

public:
    explicit NormalRecordTab(QWidget *parent = nullptr);

    void setContainers(const QStringList &containers, const QString &preferred);
    void loadFromConfig(const RecordingConfig &config);
    [[nodiscard]] RecordingConfig toConfig() const;
    [[nodiscard]] QString outputDir() const;

    void setSettingsEnabled(bool enabled);
    void updateForState(RecorderController::State state);
    void setElapsedText(const QString &text);

signals:
    void configChanged();
    void startStopRequested();
    void pauseResumeRequested();

private:
    QWidget *m_settingsGroup = nullptr;
    QLineEdit *m_outputDirEdit = nullptr;
    QComboBox *m_containerCombo = nullptr;
    QCheckBox *m_dateFoldersCheck = nullptr;
    QPushButton *m_startStopBtn = nullptr;
    QPushButton *m_pauseBtn = nullptr;
    QLabel *m_timerLabel = nullptr;
};

} // namespace gsr
