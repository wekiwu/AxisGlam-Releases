// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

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
		case laserapp::MachineType::GweikeFiber: return QStringLiteral("gweike_fiber");
		case laserapp::MachineType::Industrial: return QStringLiteral("industrial");
		case laserapp::MachineType::CncMill: return QStringLiteral("cnc_mill");
		case laserapp::MachineType::CncMillFourAxis: return QStringLiteral("cnc_mill_4axis");
		case laserapp::MachineType::FdmPrinter: return QStringLiteral("fdm_printer");
		case laserapp::MachineType::ResinPrinter: return QStringLiteral("resin_printer");
		case laserapp::MachineType::Robot6Axis: return QStringLiteral("robot_6axis");
		case laserapp::MachineType::RobotScara: return QStringLiteral("robot_scara");
		case laserapp::MachineType::RobotDelta: return QStringLiteral("robot_delta");
		case laserapp::MachineType::LaserCnc: return QStringLiteral("laser_cnc");
		case laserapp::MachineType::KlipperPrinter: return QStringLiteral("klipper_printer");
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
	if (v == QLatin1String("gweike_fiber") || v == QLatin1String("gweike")) return laserapp::MachineType::GweikeFiber;
	if (v == QLatin1String("industrial")) return laserapp::MachineType::Industrial;
	if (v == QLatin1String("cnc_mill")) return laserapp::MachineType::CncMill;
	if (v == QLatin1String("cnc_mill_4axis")) return laserapp::MachineType::CncMillFourAxis;
	if (v == QLatin1String("cnc_mill_5axis")) return laserapp::MachineType::RobotScara;
	if (v == QLatin1String("cnc_mill_6axis")) return laserapp::MachineType::Robot6Axis;
	if (v == QLatin1String("centroid") || v == QLatin1String("centroid_cnc")) return laserapp::MachineType::CncMill;
	if (v == QLatin1String("rottler") || v == QLatin1String("rottler_cnc")) return laserapp::MachineType::CncMill;
	if (v == QLatin1String("fdm_printer")) return laserapp::MachineType::FdmPrinter;
	if (v == QLatin1String("resin_printer")) return laserapp::MachineType::ResinPrinter;
	if (v == QLatin1String("robot_6axis")) return laserapp::MachineType::Robot6Axis;
	if (v == QLatin1String("robot_scara")) return laserapp::MachineType::RobotScara;
	if (v == QLatin1String("robot_delta")) return laserapp::MachineType::RobotDelta;
	if (v == QLatin1String("laser_cnc")) return laserapp::MachineType::LaserCnc;
	if (v == QLatin1String("klipper_printer")) return laserapp::MachineType::KlipperPrinter;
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
		case laserapp::MachineType::GweikeFiber: return QStringLiteral("Gweike Fiber Laser");
		case laserapp::MachineType::Industrial: return QStringLiteral("Industrial (Modbus TCP)");
		case laserapp::MachineType::CncMill: return QStringLiteral("CNC Mill (3-Axis)");
		case laserapp::MachineType::CncMillFourAxis: return QStringLiteral("CNC Mill (4-Axis)");
		case laserapp::MachineType::FdmPrinter: return QStringLiteral("FDM 3D Printer");
		case laserapp::MachineType::ResinPrinter: return QStringLiteral("Resin 3D Printer (SLA/DLP)");
		case laserapp::MachineType::Robot6Axis: return QStringLiteral("6-Axis Robot");
		case laserapp::MachineType::RobotScara: return QStringLiteral("SCARA Robot");
		case laserapp::MachineType::RobotDelta: return QStringLiteral("Delta Robot");
		case laserapp::MachineType::LaserCnc: return QStringLiteral("Laser + CNC Hybrid");
		case laserapp::MachineType::KlipperPrinter: return QStringLiteral("Klipper 3D Printer");
    }
    return QStringLiteral("GRBL Laser");
}

} // namespace machine_helpers
