// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "grbl_settings_parser.h"
#include <QRegularExpression>
#include <QStringList>

namespace laserapp {

GrblParsedSettings parseGrblSettings(const QString &rawText)
{
	GrblParsedSettings out;
	// Match lines like "$130=400.000" or "$30=1000"
	static const QRegularExpression rx(QStringLiteral("^\\$(\\d+)=([0-9.\\-]+)"),
	                                   QRegularExpression::MultilineOption);
	auto it = rx.globalMatch(rawText);
	while (it.hasNext()) {
		const auto m = it.next();
		bool okKey = false, okVal = false;
		const int key = m.captured(1).toInt(&okKey);
		const double val = m.captured(2).toDouble(&okVal);
		if (okKey && okVal) {
			out.settings.insert(key, val);
		}
	}
	return out;
}

} // namespace laserapp
