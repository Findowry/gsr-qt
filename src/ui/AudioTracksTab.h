#pragma once

#include "core/AppConfig.h"
#include "core/GsrInfo.h"

#include <QStringList>
#include <QVector>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QGroupBox;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QVBoxLayout;

namespace gsr {

class AudioTracksTab : public QWidget {
    Q_OBJECT

public:
    explicit AudioTracksTab(QWidget *parent = nullptr);

    void setCapabilities(const GsrCapabilities &caps);
    void setAudioDevices(const QVector<AudioDevice> &devices);
    void setApplicationAudio(const QStringList &applications);

    void loadFromConfig(const AudioConfig &config);
    [[nodiscard]] AudioConfig toConfig() const;

signals:
    void refreshAudioRequested();
    void configChanged();

private:
    struct SourceRow {
        QWidget *rowWidget = nullptr;
        AudioInputSource::Type type = AudioInputSource::Type::Device;
        QComboBox *combo = nullptr;
        QLineEdit *edit = nullptr;
    };

    struct TrackCard {
        QGroupBox *groupBox = nullptr;
        QLineEdit *titleEdit = nullptr;
        QCheckBox *invertCheck = nullptr;
        QPushButton *addAppBtn = nullptr;
        QPushButton *addCustomAppBtn = nullptr;
        QVBoxLayout *sourcesLayout = nullptr;
        QVector<SourceRow> sourceRows;
    };

    void addTrackCard(const AudioTrackConfig &trackConfig);
    void removeTrackCard(QGroupBox *groupBox);
    void addSourceRow(TrackCard &card, const AudioInputSource &source);
    void removeSourceRow(QGroupBox *groupBox, QWidget *rowWidget);
    void populateDeviceCombo(QComboBox *combo, const QString &selectedId) const;
    void populateAppCombo(QComboBox *combo, const QString &selectedApp) const;
    void updateAppAudioAvailability();
    void renumberTrackCards();

    QComboBox *m_audioCodecCombo = nullptr;
    QSpinBox *m_bitrateSpin = nullptr;
    QPushButton *m_refreshBtn = nullptr;
    QPushButton *m_addTrackBtn = nullptr;
    QWidget *m_tracksContainer = nullptr;
    QVBoxLayout *m_tracksLayout = nullptr;

    QVector<AudioDevice> m_audioDevices;
    QStringList m_applicationAudio;
    bool m_supportsAppAudio = true;
    QVector<TrackCard> m_trackCards;
};

} // namespace gsr
