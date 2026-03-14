// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#ifndef GRBL_SETTINGS_PARSER_H
#define GRBL_SETTINGS_PARSER_H

#include <QMap>
#include <QString>

namespace laserapp {

/// Key-value pairs parsed from GRBL `$$` output.
/// Settings numbers follow the GRBL specification:
///   $30  = Max spindle speed (RPM or PWM)
///   $110 = X-axis max rate (mm/min)
///   $111 = Y-axis max rate (mm/min)
///   $130 = X-axis max travel (mm)
///   $131 = Y-axis max travel (mm)
struct GrblParsedSettings {
	QMap<int, double> settings; // $N=V pairs

	double value(int key, double defaultVal = -1.0) const { return settings.value(key, defaultVal); }

	double maxTravelX()  const { return value(130); } // $130
	double maxTravelY()  const { return value(131); } // $131
	double maxRateX()    const { return value(110); } // $110
	double maxRateY()    const { return value(111); } // $111
	double maxSpindleS() const { return value(30);  } // $30

	bool hasWorkArea()   const { return maxTravelX() > 0 && maxTravelY() > 0; }
	bool hasMaxRates()   const { return maxRateX() > 0 || maxRateY() > 0; }
	bool hasMaxSpindle() const { return maxSpindleS() > 0; }
	bool isEmpty()       const { return settings.isEmpty(); }
};

/// Parse raw text from a GRBL `$$` response into structured settings.
/// Lines matching `$N=V` are extracted; all other lines (ok, status reports,
/// blank lines) are silently skipped.
GrblParsedSettings parseGrblSettings(const QString &rawText);

} // namespace laserapp

#endif // GRBL_SETTINGS_PARSER_H
