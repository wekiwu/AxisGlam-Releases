#include "machine_helpers.h"
#include "gcode_export.h"

namespace machine_helpers {

QString machineTypeToString(laserapp::MachineType t) {
    switch (t) {
        case laserapp::MachineType::GrblLaser: return QStringLiteral("grbl_laser");
        case laserapp::MachineType::GrblSpindle: return QStringLiteral("grbl_spindle");
		case laserapp::MachineType::GrblBlade: return QStringLiteral("grbl_blade");
		case laserapp::MachineType::RuidaDsp: return QStringLiteral("ruida_dsp");
		case laserapp::MachineType::Moshiboard: return QStringLiteral("moshiboard");
		case laserapp::MachineType::NewlyDraw: return QStringLiteral("newly_draw");
		case laserapp::MachineType::K40: return QStringLiteral("k40");
		case laserapp::MachineType::GalvoEzcad: return QStringLiteral("galvo_ezcad");
		case laserapp::MachineType::Smoothie: return QStringLiteral("smoothie");
		case laserapp::MachineType::Industrial: return QStringLiteral("industrial");
    }
    return QStringLiteral("grbl_laser");
}

laserapp::MachineType machineTypeFromString(const QString &s) {
    const QString v = s.trimmed().toLower();
    if (v == QLatin1String("grbl_spindle")) return laserapp::MachineType::GrblSpindle;
    if (v == QLatin1String("grbl_blade")) return laserapp::MachineType::GrblBlade;
	if (v == QLatin1String("ruida_dsp")) return laserapp::MachineType::RuidaDsp;
	if (v == QLatin1String("moshiboard")) return laserapp::MachineType::Moshiboard;
	if (v == QLatin1String("newly_draw")) return laserapp::MachineType::NewlyDraw;
	if (v == QLatin1String("k40")) return laserapp::MachineType::K40;
	if (v == QLatin1String("galvo_ezcad")) return laserapp::MachineType::GalvoEzcad;
	if (v == QLatin1String("smoothie")) return laserapp::MachineType::Smoothie;
	if (v == QLatin1String("industrial")) return laserapp::MachineType::Industrial;
    return laserapp::MachineType::GrblLaser;
}

QString machineTypeDisplayName(laserapp::MachineType t) {
    switch (t) {
        case laserapp::MachineType::GrblLaser: return QStringLiteral("GRBL Laser");
        case laserapp::MachineType::GrblSpindle: return QStringLiteral("GRBL Spindle (CNC)");
		case laserapp::MachineType::GrblBlade: return QStringLiteral("GRBL Blade (Drag Knife)");
		case laserapp::MachineType::RuidaDsp: return QStringLiteral("Ruida DSP (CO2)");
		case laserapp::MachineType::Moshiboard: return QStringLiteral("Moshiboard (CO2)");
		case laserapp::MachineType::NewlyDraw: return QStringLiteral("NewlyDraw / RayLaser (CO2)");
		case laserapp::MachineType::K40: return QStringLiteral("K40 / Lihuiyu M2/M3");
		case laserapp::MachineType::GalvoEzcad: return QStringLiteral("Galvo / EZCAD (Fiber)");
		case laserapp::MachineType::Smoothie: return QStringLiteral("Smoothie / RepRap");
		case laserapp::MachineType::Industrial: return QStringLiteral("Industrial (Modbus TCP)");
    }
    return QStringLiteral("GRBL Laser");
}

} // namespace machine_helpers
