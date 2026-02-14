#pragma once

#include <QString>

namespace laserapp { enum class MachineType; }

namespace machine_helpers {
    QString machineTypeToString(laserapp::MachineType t);
    laserapp::MachineType machineTypeFromString(const QString &s);
    QString machineTypeDisplayName(laserapp::MachineType t);
}

// Backwards-compatible global inline wrappers
inline QString machineTypeToString(laserapp::MachineType t) { return machine_helpers::machineTypeToString(t); }
inline laserapp::MachineType machineTypeFromString(const QString &s) { return machine_helpers::machineTypeFromString(s); }
inline QString machineTypeDisplayName(laserapp::MachineType t) { return machine_helpers::machineTypeDisplayName(t); }
