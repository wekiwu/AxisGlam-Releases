// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// thermal_state.h — Thermal state reporting for controllers with heaters
// (3D printers, heated beds, laser cooling systems).

#include <QString>
#include <QVector>
#include <QMetaType>

namespace laserapp {

struct ThermalReading {
	enum class HeaterType { Extruder, Bed, Chamber, Laser };
	HeaterType type = HeaterType::Extruder;
	int        index = 0;          // extruder 0, 1, 2 ...
	double     current = 0;        // degrees C
	double     target = 0;         // degrees C
	double     power = 0;          // 0-1 PWM duty
	QString    label;              // "Extruder 0", "Bed", etc.
};

struct ThermalState {
	QVector<ThermalReading> readings;

	ThermalReading extruder(int idx = 0) const {
		for (const auto &r : readings)
			if (r.type == ThermalReading::HeaterType::Extruder && r.index == idx)
				return r;
		return {};
	}

	ThermalReading bed() const {
		for (const auto &r : readings)
			if (r.type == ThermalReading::HeaterType::Bed)
				return r;
		return {};
	}

	ThermalReading chamber() const {
		for (const auto &r : readings)
			if (r.type == ThermalReading::HeaterType::Chamber)
				return r;
		return {};
	}

	bool isHeating() const {
		for (const auto &r : readings)
			if (r.target > 0 && r.current < r.target - 2.0)
				return true;
		return false;
	}

	bool isEmpty() const { return readings.isEmpty(); }
};

} // namespace laserapp

Q_DECLARE_METATYPE(laserapp::ThermalReading)
Q_DECLARE_METATYPE(laserapp::ThermalState)
