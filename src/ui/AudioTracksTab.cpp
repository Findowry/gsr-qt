#include "AudioTracksTab.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QVBoxLayout>

namespace gsr {

AudioTracksTab::AudioTracksTab(QWidget *parent)
    : QWidget(parent) {
    auto *rootLayout = new QVBoxLayout(this);

    auto *topGroup = new QGroupBox(tr("Genel Ses Ayarları"), this);
    auto *topLayout = new QHBoxLayout(topGroup);

    auto *formLayout = new QFormLayout;
    m_audioCodecCombo = new QComboBox(topGroup);
    m_audioCodecCombo->addItem(QStringLiteral("Opus (Önerilen)"), QStringLiteral("opus"));
    m_audioCodecCombo->addItem(QStringLiteral("AAC"), QStringLiteral("aac"));
    m_audioCodecCombo->addItem(QStringLiteral("FLAC (CLI v6.2.1 şu an Opus'a yönlendirir)"), QStringLiteral("flac"));
    m_audioCodecCombo->addItem(QStringLiteral("MP3 (Yalnızca ses kaydı için)"), QStringLiteral("mp3"));
    formLayout->addRow(tr("Ses Kodeki (-ac):"), m_audioCodecCombo);

    m_bitrateSpin = new QSpinBox(topGroup);
    m_bitrateSpin->setRange(0, 50000);
    m_bitrateSpin->setSpecialValueText(tr("Otomatik (0)"));
    m_bitrateSpin->setSuffix(QStringLiteral(" kbps"));
    m_bitrateSpin->setToolTip(tr("0 seçildiğinde CLI varsayılanı kullanılır (Opus/FLAC: 128, AAC: 160, MP3: 192 kbps)."));
    formLayout->addRow(tr("Ses Bitrate (-ab):"), m_bitrateSpin);

    topLayout->addLayout(formLayout, 1);

    auto *btnCol = new QVBoxLayout;
    m_refreshBtn = new QPushButton(tr("Cihaz / Uygulamaları Yenile"), topGroup);
    m_addTrackBtn = new QPushButton(tr("+ Yeni Ses İzi Ekle"), topGroup);
    btnCol->addWidget(m_refreshBtn);
    btnCol->addWidget(m_addTrackBtn);
    btnCol->addStretch();
    topLayout->addLayout(btnCol);

    rootLayout->addWidget(topGroup);

    auto *scrollArea = new QScrollArea(this);
    scrollArea->setWidgetResizable(true);
    m_tracksContainer = new QWidget(scrollArea);
    m_tracksLayout = new QVBoxLayout(m_tracksContainer);
    m_tracksLayout->setAlignment(Qt::AlignTop);
    m_tracksLayout->setSpacing(10);
    scrollArea->setWidget(m_tracksContainer);

    rootLayout->addWidget(scrollArea, 1);

    connect(m_audioCodecCombo, &QComboBox::currentIndexChanged, this, &AudioTracksTab::configChanged);
    connect(m_bitrateSpin, &QSpinBox::valueChanged, this, &AudioTracksTab::configChanged);
    connect(m_refreshBtn, &QPushButton::clicked, this, &AudioTracksTab::refreshAudioRequested);
    connect(m_addTrackBtn, &QPushButton::clicked, this, [this]() {
        AudioTrackConfig track;
        track.title = tr("İz %1").arg(m_trackCards.size() + 1);
        addTrackCard(track);
        emit configChanged();
    });
}

void AudioTracksTab::setCapabilities(const GsrCapabilities &caps) {
    m_supportsAppAudio = caps.supportsAppAudio;
    updateAppAudioAvailability();
}

void AudioTracksTab::setAudioDevices(const QVector<AudioDevice> &devices) {
    m_audioDevices = devices;
    for (const TrackCard &card : m_trackCards) {
        for (const SourceRow &row : card.sourceRows) {
            if (row.type == AudioInputSource::Type::Device && row.combo) {
                const QString current = row.combo->currentData().toString();
                populateDeviceCombo(row.combo, current);
            }
        }
    }
}

void AudioTracksTab::setApplicationAudio(const QStringList &applications) {
    m_applicationAudio = applications;
    for (const TrackCard &card : m_trackCards) {
        for (const SourceRow &row : card.sourceRows) {
            if (row.type == AudioInputSource::Type::Application && row.combo) {
                const QString current = row.combo->currentData().toString();
                populateAppCombo(row.combo, current);
            }
        }
    }
}

void AudioTracksTab::loadFromConfig(const AudioConfig &config) {
    const int codecIdx = m_audioCodecCombo->findData(config.codec);
    m_audioCodecCombo->setCurrentIndex(codecIdx >= 0 ? codecIdx : 0);
    m_bitrateSpin->setValue(qBound(0, config.bitrateKbps, 50000));

    for (const TrackCard &card : m_trackCards) {
        if (card.groupBox) {
            m_tracksLayout->removeWidget(card.groupBox);
            card.groupBox->deleteLater();
        }
    }
    m_trackCards.clear();

    for (const AudioTrackConfig &track : config.tracks) {
        addTrackCard(track);
    }
}

AudioConfig AudioTracksTab::toConfig() const {
    AudioConfig cfg;
    cfg.codec = m_audioCodecCombo->currentData().toString();
    cfg.bitrateKbps = m_bitrateSpin->value();

    for (const TrackCard &card : m_trackCards) {
        AudioTrackConfig track;
        track.title = card.titleEdit ? card.titleEdit->text().trimmed() : QString();
        track.invertAppAudio = card.invertCheck ? card.invertCheck->isChecked() : false;

        for (const SourceRow &row : card.sourceRows) {
            AudioInputSource src;
            src.type = row.type;
            if (row.combo) {
                src.value = row.combo->currentData().toString();
            } else if (row.edit) {
                src.value = row.edit->text().trimmed();
            }
            if (!src.value.isEmpty()) {
                track.sources.append(src);
            }
        }
        cfg.tracks.append(track);
    }

    return cfg;
}

void AudioTracksTab::addTrackCard(const AudioTrackConfig &trackConfig) {
    TrackCard card;
    card.groupBox = new QGroupBox(m_tracksContainer);
    auto *cardLayout = new QVBoxLayout(card.groupBox);

    auto *headerLayout = new QHBoxLayout;
    headerLayout->addWidget(new QLabel(tr("İz Başlığı (name:):"), card.groupBox));
    card.titleEdit = new QLineEdit(trackConfig.title, card.groupBox);
    card.titleEdit->setPlaceholderText(tr("İsteğe bağlı (ör. Oyun, Mikrofon)"));
    headerLayout->addWidget(card.titleEdit, 1);

    auto *removeTrackBtn = new QPushButton(tr("İzi Sil"), card.groupBox);
    headerLayout->addWidget(removeTrackBtn);
    cardLayout->addLayout(headerLayout);

    card.invertCheck = new QCheckBox(
        tr("Seçili uygulamalar dışındaki tüm uygulamaları kaydet (app-inverse:)"),
        card.groupBox);
    card.invertCheck->setChecked(trackConfig.invertAppAudio);
    cardLayout->addWidget(card.invertCheck);

    card.sourcesLayout = new QVBoxLayout;
    card.sourcesLayout->setSpacing(6);
    cardLayout->addLayout(card.sourcesLayout);

    auto *addBtnsLayout = new QHBoxLayout;
    auto *addDeviceBtn = new QPushButton(tr("+ Cihaz Ekle"), card.groupBox);
    card.addAppBtn = new QPushButton(tr("+ Uygulama Sesi Ekle"), card.groupBox);
    card.addCustomAppBtn = new QPushButton(tr("+ Özel Uygulama Adı"), card.groupBox);
    addBtnsLayout->addWidget(addDeviceBtn);
    addBtnsLayout->addWidget(card.addAppBtn);
    addBtnsLayout->addWidget(card.addCustomAppBtn);
    addBtnsLayout->addStretch();
    cardLayout->addLayout(addBtnsLayout);

    m_tracksLayout->addWidget(card.groupBox);
    m_trackCards.append(card);

    QGroupBox *groupPtr = card.groupBox;
    for (const AudioInputSource &src : trackConfig.sources) {
        addSourceRow(m_trackCards.last(), src);
    }

    connect(card.titleEdit, &QLineEdit::textChanged, this, &AudioTracksTab::configChanged);
    connect(card.invertCheck, &QCheckBox::toggled, this, &AudioTracksTab::configChanged);

    connect(removeTrackBtn, &QPushButton::clicked, this, [this, groupPtr]() {
        removeTrackCard(groupPtr);
        emit configChanged();
    });

    connect(addDeviceBtn, &QPushButton::clicked, this, [this, groupPtr]() {
        for (TrackCard &c : m_trackCards) {
            if (c.groupBox == groupPtr) {
                addSourceRow(c, {AudioInputSource::Type::Device, QStringLiteral("default_output")});
                emit configChanged();
                break;
            }
        }
    });

    connect(card.addAppBtn, &QPushButton::clicked, this, [this, groupPtr]() {
        for (TrackCard &c : m_trackCards) {
            if (c.groupBox == groupPtr) {
                const QString firstApp = m_applicationAudio.isEmpty() ? QString() : m_applicationAudio.first();
                addSourceRow(c, {AudioInputSource::Type::Application, firstApp});
                emit configChanged();
                break;
            }
        }
    });

    connect(card.addCustomAppBtn, &QPushButton::clicked, this, [this, groupPtr]() {
        for (TrackCard &c : m_trackCards) {
            if (c.groupBox == groupPtr) {
                addSourceRow(c, {AudioInputSource::Type::CustomApplication, QString()});
                emit configChanged();
                break;
            }
        }
    });

    updateAppAudioAvailability();
    renumberTrackCards();
}

void AudioTracksTab::removeTrackCard(QGroupBox *groupBox) {
    for (qsizetype i = 0; i < m_trackCards.size(); ++i) {
        if (m_trackCards[i].groupBox == groupBox) {
            m_tracksLayout->removeWidget(groupBox);
            groupBox->deleteLater();
            m_trackCards.removeAt(i);
            break;
        }
    }
    renumberTrackCards();
}

void AudioTracksTab::addSourceRow(TrackCard &card, const AudioInputSource &source) {
    SourceRow row;
    row.type = source.type;
    row.rowWidget = new QWidget(card.groupBox);
    auto *rowLayout = new QHBoxLayout(row.rowWidget);
    rowLayout->setContentsMargins(12, 2, 2, 2);

    if (source.type == AudioInputSource::Type::Device) {
        rowLayout->addWidget(new QLabel(tr("Cihaz:"), row.rowWidget));
        row.combo = new QComboBox(row.rowWidget);
        populateDeviceCombo(row.combo, source.value);
        rowLayout->addWidget(row.combo, 1);
        connect(row.combo, &QComboBox::currentIndexChanged, this, &AudioTracksTab::configChanged);
    } else if (source.type == AudioInputSource::Type::Application) {
        rowLayout->addWidget(new QLabel(tr("Uygulama:"), row.rowWidget));
        row.combo = new QComboBox(row.rowWidget);
        populateAppCombo(row.combo, source.value);
        rowLayout->addWidget(row.combo, 1);
        connect(row.combo, &QComboBox::currentIndexChanged, this, &AudioTracksTab::configChanged);
    } else {
        rowLayout->addWidget(new QLabel(tr("Özel Uygulama:"), row.rowWidget));
        row.edit = new QLineEdit(source.value, row.rowWidget);
        row.edit->setPlaceholderText(tr("PipeWire uygulama adı (ör. firefox, steam)"));
        rowLayout->addWidget(row.edit, 1);
        connect(row.edit, &QLineEdit::textChanged, this, &AudioTracksTab::configChanged);
    }

    auto *removeBtn = new QPushButton(tr("Kaldır"), row.rowWidget);
    rowLayout->addWidget(removeBtn);

    card.sourcesLayout->addWidget(row.rowWidget);
    card.sourceRows.append(row);

    QGroupBox *groupPtr = card.groupBox;
    QWidget *rowPtr = row.rowWidget;
    connect(removeBtn, &QPushButton::clicked, this, [this, groupPtr, rowPtr]() {
        removeSourceRow(groupPtr, rowPtr);
        emit configChanged();
    });
}

void AudioTracksTab::removeSourceRow(QGroupBox *groupBox, QWidget *rowWidget) {
    for (TrackCard &card : m_trackCards) {
        if (card.groupBox != groupBox)
            continue;
        for (qsizetype i = 0; i < card.sourceRows.size(); ++i) {
            if (card.sourceRows[i].rowWidget == rowWidget) {
                card.sourcesLayout->removeWidget(rowWidget);
                rowWidget->deleteLater();
                card.sourceRows.removeAt(i);
                return;
            }
        }
    }
}

void AudioTracksTab::populateDeviceCombo(QComboBox *combo, const QString &selectedId) const {
    const QSignalBlocker blocker(combo);
    combo->clear();

    if (m_audioDevices.isEmpty()) {
        combo->addItem(QStringLiteral("Default output"), QStringLiteral("default_output"));
        combo->addItem(QStringLiteral("Default input"), QStringLiteral("default_input"));
    } else {
        for (const AudioDevice &dev : m_audioDevices) {
            combo->addItem(dev.description, dev.id);
        }
    }

    if (!selectedId.isEmpty()) {
        int idx = combo->findData(selectedId);
        if (idx < 0) {
            combo->addItem(QStringLiteral("%1 (bağlı değil)").arg(selectedId), selectedId);
            idx = combo->count() - 1;
        }
        combo->setCurrentIndex(idx);
    }
}

void AudioTracksTab::populateAppCombo(QComboBox *combo, const QString &selectedApp) const {
    const QSignalBlocker blocker(combo);
    combo->clear();

    for (const QString &app : m_applicationAudio) {
        combo->addItem(app, app);
    }

    if (!selectedApp.isEmpty()) {
        int idx = combo->findData(selectedApp, Qt::UserRole, Qt::MatchFixedString);
        if (idx < 0) {
            combo->addItem(QStringLiteral("%1 (çalışmıyor)").arg(selectedApp), selectedApp);
            idx = combo->count() - 1;
        }
        combo->setCurrentIndex(idx);
    }
}

void AudioTracksTab::updateAppAudioAvailability() {
    for (const TrackCard &card : m_trackCards) {
        if (card.invertCheck) {
            card.invertCheck->setEnabled(m_supportsAppAudio);
            card.invertCheck->setVisible(m_supportsAppAudio);
        }
        if (card.addAppBtn) {
            card.addAppBtn->setEnabled(m_supportsAppAudio);
            card.addAppBtn->setVisible(m_supportsAppAudio);
        }
        if (card.addCustomAppBtn) {
            card.addCustomAppBtn->setEnabled(m_supportsAppAudio);
            card.addCustomAppBtn->setVisible(m_supportsAppAudio);
        }
    }
}

void AudioTracksTab::renumberTrackCards() {
    for (qsizetype i = 0; i < m_trackCards.size(); ++i) {
        if (m_trackCards[i].groupBox) {
            m_trackCards[i].groupBox->setTitle(tr("Ses İzi #%1 (Tek -a argümanı)").arg(i + 1));
        }
    }
}

} // namespace gsr
