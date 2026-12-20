#pragma once

#include <QMetaType>
#include <QString>
#include <QStringList>
#include <QVector>

namespace gsr {

enum class DisplayServer {
    Unknown,
    X11,
    Wayland
};

enum class GpuVendor {
    Unknown,
    Amd,
    Intel,
    Nvidia,
    Broadcom,
    Apple
};

struct MonitorInfo {
    QString name;
    int width = 0;
    int height = 0;

    bool operator==(const MonitorInfo &other) const = default;
};

struct V4l2DeviceMode {
    QString devicePath;
    int width = 0;
    int height = 0;
    int fps = 0;
    QString pixelFormat;

    bool operator==(const V4l2DeviceMode &other) const = default;
};

struct AudioDevice {
    QString id;
    QString description;

    bool operator==(const AudioDevice &other) const = default;
};

struct GsrCapabilities {
    bool capabilitiesLoaded = false;
    DisplayServer displayServer = DisplayServer::Unknown;
    bool supportsAppAudio = false;
    bool isSteamDeck = false;
    QString gsrVersion;

    GpuVendor gpuVendor = GpuVendor::Unknown;
    QString cardPath;

    QStringList videoCodecs;
    QStringList yuv444Codecs;
    QStringList imageFormats;
    QStringList containers;

    bool supportsWindow = false;
    bool supportsFocused = false;
    bool supportsRegion = false;
    bool supportsPortal = false;
    QVector<MonitorInfo> monitors;
    QVector<V4l2DeviceMode> v4l2Modes;

    [[nodiscard]] bool hasVideoCodec(const QString &codec) const {
        return videoCodecs.contains(codec);
    }

    [[nodiscard]] bool supportsYuv444(const QString &codec) const {
        return yuv444Codecs.contains(codec);
    }

    [[nodiscard]] bool hasHardwareCodec() const {
        for (const QString &codec : videoCodecs) {
            if (codec != QStringLiteral("h264_software")) {
                return true;
            }
        }
        return false;
    }

    [[nodiscard]] QStringList uniqueV4l2Devices() const {
        QStringList devices;
        for (const V4l2DeviceMode &mode : v4l2Modes) {
            if (!mode.devicePath.isEmpty() && !devices.contains(mode.devicePath)) {
                devices.append(mode.devicePath);
            }
        }
        return devices;
    }

    [[nodiscard]] QString vendorDisplayName() const {
        switch (gpuVendor) {
        case GpuVendor::Amd:
            return QStringLiteral("AMD");
        case GpuVendor::Intel:
            return QStringLiteral("Intel");
        case GpuVendor::Nvidia:
            return QStringLiteral("NVIDIA");
        case GpuVendor::Broadcom:
            return QStringLiteral("Broadcom");
        case GpuVendor::Apple:
            return QStringLiteral("Apple");
        case GpuVendor::Unknown:
            break;
        }
        return QStringLiteral("Unknown");
    }

    [[nodiscard]] QString displayServerName() const {
        switch (displayServer) {
        case DisplayServer::Wayland:
            return QStringLiteral("Wayland");
        case DisplayServer::X11:
            return QStringLiteral("X11");
        case DisplayServer::Unknown:
            break;
        }
        return QStringLiteral("Unknown");
    }
};

} // namespace gsr

Q_DECLARE_METATYPE(gsr::GsrCapabilities)
Q_DECLARE_METATYPE(gsr::AudioDevice)
Q_DECLARE_METATYPE(QVector<gsr::AudioDevice>)
