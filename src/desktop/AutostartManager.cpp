#include "AutostartManager.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStandardPaths>

namespace gsr {

QString AutostartManager::autostartFilePath(const QString &configDirOverride) {
    QString configRoot = configDirOverride.trimmed();
    if (configRoot.isEmpty()) {
        configRoot = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    }
    if (configRoot.isEmpty()) {
        configRoot = QDir::homePath() + QStringLiteral("/.config");
    }
    return QDir::cleanPath(configRoot) + QStringLiteral("/autostart/org.findowry.gsrqt.desktop");
}

bool AutostartManager::isEnabled(const QString &configDirOverride) {
    return QFileInfo::exists(autostartFilePath(configDirOverride));
}

bool AutostartManager::setEnabled(bool enabled,
                                  QString *errorOut,
                                  const QString &configDirOverride) {
    const QString filePath = autostartFilePath(configDirOverride);

    if (!enabled) {
        if (!QFileInfo::exists(filePath)) {
            return true;
        }
        QFile file(filePath);
        if (!file.remove()) {
            if (errorOut) {
                *errorOut = tr("Failed to remove autostart entry '%1': %2")
                                .arg(filePath, file.errorString());
            }
            return false;
        }
        return true;
    }

    const QFileInfo info(filePath);
    if (!QDir().mkpath(info.dir().absolutePath())) {
        if (errorOut) {
            *errorOut = tr("Failed to create autostart directory: %1")
                            .arg(info.dir().absolutePath());
        }
        return false;
    }

    QSaveFile saveFile(filePath);
    if (!saveFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (errorOut) {
            *errorOut = tr("Failed to open autostart entry for writing: %1")
                            .arg(saveFile.errorString());
        }
        return false;
    }

    static constexpr const char *kDesktopContent =
        "[Desktop Entry]\n"
        "Type=Application\n"
        "Version=1.0\n"
        "Name=GSR Qt\n"
        "GenericName=Screen Recorder\n"
        "Comment=Start GSR Qt minimized to system tray\n"
        "Exec=gsr-qt --minimized\n"
        "Icon=gsr-qt\n"
        "Terminal=false\n"
        "Categories=AudioVideo;Recorder;Qt;\n"
        "StartupNotify=false\n"
        "X-GNOME-Autostart-enabled=true\n";

    const QByteArray payload(kDesktopContent);
    if (saveFile.write(payload) != payload.size()) {
        if (errorOut) {
            *errorOut = tr("Failed to write autostart entry: %1")
                            .arg(saveFile.errorString());
        }
        saveFile.cancelWriting();
        return false;
    }

    if (!saveFile.commit()) {
        if (errorOut) {
            *errorOut = tr("Failed to commit autostart entry: %1")
                            .arg(saveFile.errorString());
        }
        return false;
    }

    return true;
}

} // namespace gsr
