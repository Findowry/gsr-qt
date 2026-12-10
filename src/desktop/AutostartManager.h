#pragma once

#include <QCoreApplication>
#include <QString>

namespace gsr {

class AutostartManager {
    Q_DECLARE_TR_FUNCTIONS(gsr::AutostartManager)

public:
    [[nodiscard]] static QString autostartFilePath(const QString &configDirOverride = {});
    [[nodiscard]] static bool isEnabled(const QString &configDirOverride = {});
    static bool setEnabled(bool enabled,
                           QString *errorOut = nullptr,
                           const QString &configDirOverride = {});
};

} // namespace gsr
