// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "marketplace_asset_exporter.h"

#include <QtCore/QCommandLineOption>
#include <QtCore/QCommandLineParser>
#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QStringList>
#include <QtCore/QTextStream>
#include <QtGui/QGuiApplication>

int main(int argc, char **argv) {
	QGuiApplication app(argc, argv);
	QCoreApplication::setApplicationName(QStringLiteral("MarketplaceAssetExporter"));
	QCoreApplication::setApplicationVersion(QStringLiteral("1.0.0"));

	QCommandLineParser parser;
	parser.setApplicationDescription(QStringLiteral("Generate marketplace-ready assets for supported AxisGlam generators."));
	parser.addHelpOption();
	parser.addVersionOption();

	QCommandLineOption specOption(QStringList{QStringLiteral("spec")}, QStringLiteral("Path to a listing spec JSON file."), QStringLiteral("file"));
	QCommandLineOption outOption(QStringList{QStringLiteral("out")}, QStringLiteral("Output directory for generated assets."), QStringLiteral("dir"));
	parser.addOption(specOption);
	parser.addOption(outOption);

	if (!parser.parse(QCoreApplication::arguments())) {
		QTextStream(stderr) << parser.errorText() << '\n';
		return 2;
	}

	if (!parser.isSet(specOption) || !parser.isSet(outOption)) {
		parser.showHelp(2);
	}

	QFile specFile(parser.value(specOption));
	if (!specFile.open(QIODevice::ReadOnly)) {
		QTextStream(stderr) << QStringLiteral("Failed to open spec file: %1\n").arg(specFile.fileName());
		return 1;
	}

	QJsonParseError parseError;
	const QJsonDocument doc = QJsonDocument::fromJson(specFile.readAll(), &parseError);
	if (!doc.isObject()) {
		QTextStream(stderr) << QStringLiteral("Spec JSON parse failed: %1\n").arg(parseError.errorString());
		return 1;
	}

	const QString outDir = parser.value(outOption);
	const auto result = laserapp::marketplace::exportListingAssets(doc.object(), outDir);

	QFile resultFile(QDir(outDir).filePath(QStringLiteral("generated_assets.json")));
	if (!resultFile.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
		QTextStream(stderr) << QStringLiteral("Failed to write generated_assets.json\n");
		return 1;
	}
	resultFile.write(QJsonDocument(result.toJson()).toJson(QJsonDocument::Indented));
	resultFile.close();

	QTextStream(stdout) << QString::fromUtf8(QJsonDocument(result.toJson()).toJson(QJsonDocument::Compact)) << '\n';
	return 0;
}