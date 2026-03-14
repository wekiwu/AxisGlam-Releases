// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QtCore/QJsonObject>
#include <QtCore/QString>
#include <QtCore/QStringList>

namespace laserapp {

struct SvgDocument;

namespace marketplace {

struct ExportResult {
	bool success = false;
	QString status;
	QString generatorKind;
	QString error;
	QStringList galleryImages;
	QStringList preview3dImages;
	QStringList instructionFiles;
	QStringList instructionPreviewImages;
	QStringList digitalFiles;
	QStringList notes;

	QJsonObject toJson() const;
};

ExportResult exportListingAssets(const QJsonObject &spec, const QString &outputDir);

/// Export the current in-app document as a marketplace listing bundle.
/// All rendering is performed inline — no Overpass or network calls required.
ExportResult exportListingFromDocument(SvgDocument doc,
                                       const QString &title,
                                       const QString &subtitle,
                                       const QString &outputDir);

} // namespace marketplace
} // namespace laserapp