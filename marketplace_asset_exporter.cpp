// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "marketplace_asset_exporter.h"

#include "map_sign_generator.h"
#include "network_helpers.h"
#include "smart_mockup.h"
#include "svg_structured.h"

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QIODevice>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QRegularExpression>
#include <QtGui/QImage>
#include <QtGui/QLinearGradient>
#include <QtGui/QPainter>
#include <QtGui/QPainterPath>
#include <QtGui/QPen>
#include <QtSvg/QSvgRenderer>

#include <algorithm>
#include <utility>

namespace laserapp {
namespace marketplace {

namespace {

QString sanitizeFileStem(const QString &value) {
	QString stem = value.trimmed().toLower();
	stem.replace(QRegularExpression(QStringLiteral("[^a-z0-9]+")), QStringLiteral("_"));
	stem.remove(QRegularExpression(QStringLiteral("^_+|_+$")));
	return stem.isEmpty() ? QStringLiteral("asset") : stem;
}

bool ensureDir(const QString &path, QString *errorOut) {
	QDir dir;
	if (dir.mkpath(path)) {
		return true;
	}
	if (errorOut) {
		*errorOut = QStringLiteral("Failed to create directory: %1").arg(path);
	}
	return false;
}

bool writeUtf8File(const QString &path, const QString &text, QString *errorOut) {
	QFile file(path);
	if (!file.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
		if (errorOut) {
			*errorOut = QStringLiteral("Failed to open %1 for writing: %2").arg(path, file.errorString());
		}
		return false;
	}
	if (file.write(text.toUtf8()) < 0) {
		if (errorOut) {
			*errorOut = QStringLiteral("Failed to write file: %1").arg(path);
		}
		return false;
	}
	return true;
}

bool writeJsonFile(const QString &path, const QJsonObject &object, QString *errorOut) {
	return writeUtf8File(path, QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Indented)), errorOut);
}

bool saveImage(const QString &path, const QImage &image, QString *errorOut) {
	if (image.isNull()) {
		if (errorOut) {
			*errorOut = QStringLiteral("Cannot save null image to %1").arg(path);
		}
		return false;
	}
	QImage out = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
	if (!out.save(path, "PNG")) {
		if (errorOut) {
			*errorOut = QStringLiteral("Failed to save PNG: %1").arg(path);
		}
		return false;
	}
	return true;
}

QString relPath(const QDir &rootDir, const QString &absolutePath) {
	return QDir::fromNativeSeparators(rootDir.relativeFilePath(absolutePath));
}

QImage renderDocumentImage(const SvgDocument &doc, const QSize &size, const QColor &background) {
	const QString svg = documentToSvg(doc);
	if (svg.trimmed().isEmpty()) {
		return {};
	}

	QSvgRenderer renderer(svg.toUtf8());
	if (!renderer.isValid()) {
		return {};
	}

	QImage image(size, QImage::Format_ARGB32_Premultiplied);
	image.fill(background);

	QPainter painter(&image);
	painter.setRenderHint(QPainter::Antialiasing, true);
	painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
	painter.setRenderHint(QPainter::TextAntialiasing, true);

	const QRect targetRect(60, 60, size.width() - 120, size.height() - 120);
	renderer.render(&painter, targetRect);
	return image;
}

QImage buildGalleryCard(const QString &title, const QString &subtitle, const QImage &designImage) {
	QImage canvas(QSize(2000, 1500), QImage::Format_ARGB32_Premultiplied);
	canvas.fill(QColor(246, 241, 232));

	QPainter painter(&canvas);
	painter.setRenderHint(QPainter::Antialiasing, true);
	painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
	painter.setRenderHint(QPainter::TextAntialiasing, true);

	QLinearGradient bg(0, 0, canvas.width(), canvas.height());
	bg.setColorAt(0.0, QColor(248, 244, 236));
	bg.setColorAt(1.0, QColor(229, 221, 206));
	painter.fillRect(canvas.rect(), bg);

	const QRect artRect(120, 130, 1180, 1180);
	painter.setPen(Qt::NoPen);
	painter.setBrush(QColor(255, 255, 255, 235));
	painter.drawRoundedRect(artRect.adjusted(-12, -12, 12, 12), 26, 26);
	painter.drawImage(artRect, designImage);

	QFont titleFont = painter.font();
	titleFont.setPointSize(26);
	titleFont.setBold(true);
	painter.setFont(titleFont);
	painter.setPen(QColor(48, 41, 34));
	painter.drawText(QRect(1360, 170, 520, 180), Qt::TextWordWrap, title);

	QFont bodyFont = painter.font();
	bodyFont.setPointSize(15);
	bodyFont.setBold(false);
	painter.setFont(bodyFont);
	painter.setPen(QColor(90, 78, 64));
	painter.drawText(QRect(1360, 360, 480, 140), Qt::TextWordWrap, subtitle);

	painter.setBrush(QColor(214, 197, 165));
	painter.drawRoundedRect(QRect(1360, 560, 320, 70), 18, 18);
	painter.setPen(QColor(65, 54, 40));
	painter.drawText(QRect(1360, 560, 320, 70), Qt::AlignCenter, QStringLiteral("DIGITAL SVG EXPORT"));

	painter.setPen(QColor(104, 92, 77));
	painter.drawText(QRect(1360, 700, 420, 250), Qt::TextWordWrap,
		QStringLiteral("Includes cut-ready vector artwork, a marketplace mockup image, and buyer-facing finishing notes."));

	return canvas;
}

QImage buildDetailCropCard(const QImage &designImage, const QString &caption) {
	QImage canvas(QSize(2000, 1500), QImage::Format_ARGB32_Premultiplied);
	canvas.fill(QColor(237, 233, 226));

	QPainter painter(&canvas);
	painter.setRenderHint(QPainter::Antialiasing, true);
	painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
	painter.setRenderHint(QPainter::TextAntialiasing, true);

	QRect cropRect(designImage.width() * 0.18, designImage.height() * 0.12,
		designImage.width() * 0.64, designImage.height() * 0.64);
	QImage crop = designImage.copy(cropRect);
	painter.setBrush(QColor(255, 255, 255, 240));
	painter.setPen(Qt::NoPen);
	painter.drawRoundedRect(QRect(120, 120, 1760, 1120), 30, 30);
	painter.drawImage(QRect(180, 180, 1120, 980), crop);

	QFont titleFont = painter.font();
	titleFont.setPointSize(22);
	titleFont.setBold(true);
	painter.setFont(titleFont);
	painter.setPen(QColor(43, 39, 33));
	painter.drawText(QRect(1360, 220, 420, 90), Qt::TextWordWrap, QStringLiteral("Close Detail"));

	QFont bodyFont = painter.font();
	bodyFont.setPointSize(15);
	bodyFont.setBold(false);
	painter.setFont(bodyFont);
	painter.setPen(QColor(90, 80, 67));
	painter.drawText(QRect(1360, 330, 420, 260), Qt::TextWordWrap, caption);

	return canvas;
}

QImage buildInstructionPreview(const QString &title, const QStringList &lines) {
	QImage canvas(QSize(1800, 1350), QImage::Format_ARGB32_Premultiplied);
	canvas.fill(QColor(247, 244, 238));

	QPainter painter(&canvas);
	painter.setRenderHint(QPainter::Antialiasing, true);
	painter.setRenderHint(QPainter::TextAntialiasing, true);

	painter.setBrush(QColor(255, 255, 255));
	painter.setPen(QPen(QColor(220, 214, 204), 2));
	painter.drawRoundedRect(QRect(120, 100, 1560, 1150), 24, 24);

	QFont titleFont = painter.font();
	titleFont.setPointSize(28);
	titleFont.setBold(true);
	painter.setFont(titleFont);
	painter.setPen(QColor(42, 38, 32));
	painter.drawText(QRect(180, 160, 1320, 100), Qt::TextWordWrap, title);

	QFont bodyFont = painter.font();
	bodyFont.setPointSize(17);
	bodyFont.setBold(false);
	painter.setFont(bodyFont);
	painter.setPen(QColor(86, 77, 66));

	int y = 330;
	for (const QString &line : lines) {
		painter.drawText(QRect(200, y, 1360, 74), Qt::TextWordWrap, QStringLiteral("- %1").arg(line));
		y += 96;
	}

	painter.setPen(QColor(120, 109, 95));
	painter.drawText(QRect(200, 1120, 1320, 80), Qt::TextWordWrap,
		QStringLiteral("Generated automatically from the marketplace exporter scaffold."));

	return canvas;
}

QString detailPresetName(int preset) {
	switch (std::clamp(preset, 0, 3)) {
	case 0:
		return QStringLiteral("Major roads");
	case 1:
		return QStringLiteral("City roads");
	case 2:
		return QStringLiteral("Neighborhood roads");
	default:
		return QStringLiteral("All ways");
	}
}

mapsign::Params parseMapSeed(const QJsonObject &seed, QString *cityOut, QString *errorOut) {
	mapsign::Params params;
	*cityOut = seed.value(QStringLiteral("city")).toString().trimmed();

	const QJsonObject bbox = seed.value(QStringLiteral("bbox")).toObject();
	params.bbox.south = bbox.value(QStringLiteral("south")).toDouble();
	params.bbox.west = bbox.value(QStringLiteral("west")).toDouble();
	params.bbox.north = bbox.value(QStringLiteral("north")).toDouble();
	params.bbox.east = bbox.value(QStringLiteral("east")).toDouble();
	params.widthMm = seed.value(QStringLiteral("width_mm")).toDouble(300.0);
	params.heightMm = seed.value(QStringLiteral("height_mm")).toDouble(200.0);
	params.marginMm = seed.value(QStringLiteral("margin_mm")).toDouble(8.0);
	params.panelCols = seed.value(QStringLiteral("panel_cols")).toInt(1);
	params.panelRows = seed.value(QStringLiteral("panel_rows")).toInt(1);
	params.panelGapMm = seed.value(QStringLiteral("panel_gap_mm")).toDouble(8.0);
	params.includeRoads = seed.value(QStringLiteral("include_roads")).toBool(true);
	params.roadDetailPreset = seed.value(QStringLiteral("road_detail_preset")).toInt(1);
	params.includeWater = seed.value(QStringLiteral("include_water")).toBool(true);
	params.includeParks = seed.value(QStringLiteral("include_parks")).toBool(false);
	params.roadsAsRaisedPieces = seed.value(QStringLiteral("roads_as_raised_pieces")).toBool(false);
	params.addBorderCut = seed.value(QStringLiteral("add_border_cut")).toBool(true);
	params.roadStrokeMm = seed.value(QStringLiteral("road_stroke_mm")).toDouble(0.25);
	params.waterStrokeMm = seed.value(QStringLiteral("water_stroke_mm")).toDouble(0.35);
	params.parkStrokeMm = seed.value(QStringLiteral("park_stroke_mm")).toDouble(0.15);

	QString bboxError;
	if (!params.bbox.isValid(&bboxError)) {
		if (errorOut) {
			*errorOut = bboxError;
		}
	}
	return params;
}

QByteArray fetchOverpassJson(const QJsonObject &seed, const mapsign::Params &params, QString *errorOut) {
	const QString localJsonPath = seed.value(QStringLiteral("overpass_json_path")).toString().trimmed();
	if (!localJsonPath.isEmpty()) {
		QFile file(localJsonPath);
		if (!file.open(QIODevice::ReadOnly)) {
			if (errorOut) {
				*errorOut = QStringLiteral("Failed to open local Overpass JSON: %1").arg(localJsonPath);
			}
			return {};
		}
		return file.readAll();
	}

	const QByteArray query = mapsign::buildOverpassQuery(params).toUtf8();
	QStringList endpoints;
	const QString explicitUrl = seed.value(QStringLiteral("overpass_url")).toString().trimmed();
	if (!explicitUrl.isEmpty()) {
		endpoints.push_back(explicitUrl);
	}
	endpoints << QStringLiteral("https://overpass-api.de/api/interpreter")
		<< QStringLiteral("https://overpass.kumi.systems/api/interpreter")
		<< QStringLiteral("https://overpass.nchc.org.tw/api/interpreter");

	QStringList failures;
	for (const QString &endpoint : std::as_const(endpoints)) {
		QString requestError;
		const QByteArray body = network_helpers::httpPostPlain(QUrl(endpoint), query, 45000, &requestError);
		if (!body.isEmpty()) {
			return body;
		}
		if (!requestError.isEmpty()) {
			failures.push_back(QStringLiteral("%1 (%2)").arg(endpoint, requestError));
		}
	}

	if (errorOut) {
		*errorOut = failures.isEmpty()
			? QStringLiteral("All Overpass requests failed.")
			: QStringLiteral("All Overpass requests failed: %1").arg(failures.join(QStringLiteral("; ")));
	}
	return {};
}

SvgDocument buildMapDocument(const mapsign::Params &params, const mapsign::Result &result, bool includeAttribution, const QString &cityName) {
	SvgDocument doc;
	doc.width = QStringLiteral("%1mm").arg(QString::number(params.widthMm, 'f', 2));
	doc.height = QStringLiteral("%1mm").arg(QString::number(params.heightMm, 'f', 2));
	doc.viewBox = QStringLiteral("0 0 %1 %2")
		.arg(QString::number(params.widthMm, 'f', 2), QString::number(params.heightMm, 'f', 2));

	SvgLayer roadsLayer;
	roadsLayer.name = QStringLiteral("Roads");
	roadsLayer.color = QColor(33, 33, 33);
	roadsLayer.opType = LayerOperationType::Cut;
	roadsLayer.engraveMode = EngraveMode::Line;
	doc.layers.push_back(roadsLayer);

	SvgLayer waterLayer;
	waterLayer.name = QStringLiteral("Water");
	waterLayer.color = QColor(56, 122, 173);
	waterLayer.opType = LayerOperationType::Engrave;
	waterLayer.engraveMode = EngraveMode::Fill;
	doc.layers.push_back(waterLayer);

	SvgLayer parksLayer;
	parksLayer.name = QStringLiteral("Parks");
	parksLayer.color = QColor(86, 136, 89);
	parksLayer.opType = LayerOperationType::Engrave;
	parksLayer.engraveMode = EngraveMode::Fill;
	doc.layers.push_back(parksLayer);

	SvgLayer borderLayer;
	borderLayer.name = QStringLiteral("Border");
	borderLayer.color = QColor(90, 78, 64);
	borderLayer.opType = LayerOperationType::Cut;
	borderLayer.engraveMode = EngraveMode::Line;
	doc.layers.push_back(borderLayer);

	SvgLayer labelLayer;
	labelLayer.name = QStringLiteral("Labels");
	labelLayer.color = QColor(120, 109, 95);
	labelLayer.opType = LayerOperationType::Label;
	labelLayer.engraveMode = EngraveMode::Line;
	doc.layers.push_back(labelLayer);

	for (SvgShape shape : result.shapes) {
		if (shape.id.startsWith(QStringLiteral("water"))) {
			shape.layerIndex = 1;
			shape.style.stroke = waterLayer.color;
			if (!shape.style.fillNone) {
				shape.style.fill = QColor(143, 190, 223);
			}
		} else if (shape.id.startsWith(QStringLiteral("parks"))) {
			shape.layerIndex = 2;
			shape.style.stroke = parksLayer.color;
			if (!shape.style.fillNone) {
				shape.style.fill = QColor(176, 209, 171);
			}
		} else {
			shape.layerIndex = 0;
			shape.style.stroke = roadsLayer.color;
			if (!shape.style.fillNone) {
				shape.style.fill = roadsLayer.color;
			}
		}
		doc.shapes.push_back(std::move(shape));
	}

	if (params.addBorderCut) {
		SvgShape border;
		border.type = SvgShapeType::Rect;
		border.layerIndex = 3;
		border.rect = QRectF(0.0, 0.0, params.widthMm, params.heightMm);
		border.style.stroke = borderLayer.color;
		border.style.fillNone = true;
		border.style.strokeWidth = 0.35;
		doc.shapes.push_back(std::move(border));
	}

	if (includeAttribution) {
		SvgShape label;
		label.type = SvgShapeType::Text;
		label.layerIndex = 4;
		label.p1 = QPointF(params.marginMm + 4.0, params.heightMm - params.marginMm - 2.0);
		label.text = cityName.isEmpty()
			? result.attribution
			: QStringLiteral("%1 - %2").arg(cityName, result.attribution);
		label.fontSize = 4.2;
		label.style.stroke = labelLayer.color;
		label.style.fillNone = true;
		doc.shapes.push_back(std::move(label));
	}

	return doc;
}

QString buildMapInstructions(const QString &displayName, const QString &cityName, const mapsign::Params &params) {
	QStringList lines;
	lines << QStringLiteral("# %1").arg(displayName)
		<< QString()
		<< QStringLiteral("Digital layered map export for %1.").arg(cityName.isEmpty() ? displayName : cityName)
		<< QString()
		<< QStringLiteral("## Build Notes")
		<< QStringLiteral("- Finished map size: %1 mm x %2 mm").arg(params.widthMm, 0, 'f', 1).arg(params.heightMm, 0, 'f', 1)
		<< QStringLiteral("- Road detail: %1").arg(detailPresetName(params.roadDetailPreset))
		<< QStringLiteral("- Water layer: %1").arg(params.includeWater ? QStringLiteral("included") : QStringLiteral("disabled"))
		<< QStringLiteral("- Parks layer: %1").arg(params.includeParks ? QStringLiteral("included") : QStringLiteral("disabled"))
		<< QString()
		<< QStringLiteral("## Suggested Workflow")
		<< QStringLiteral("1. Cut the border and road layer from the top material.")
		<< QStringLiteral("2. Engrave or cut the water and park layers as desired.")
		<< QStringLiteral("3. Dry-fit the stack before glue-up to confirm registration.")
		<< QStringLiteral("4. Finish with paint, stain, or a contrasting backer.")
		<< QString()
		<< QStringLiteral("## Attribution")
		<< QStringLiteral("- Contains OpenStreetMap derived geometry.")
		<< QStringLiteral("- © OpenStreetMap contributors.");
	return lines.join(QLatin1Char('\n')) + QLatin1Char('\n');
}

bool exportMapSign(const QJsonObject &spec, const QString &outputDir, ExportResult *result) {
	const QJsonObject generator = spec.value(QStringLiteral("generator")).toObject();
	const QJsonObject seed = generator.value(QStringLiteral("seed")).toObject();
	const QString displayName = spec.value(QStringLiteral("display_name")).toString(
		spec.value(QStringLiteral("title")).toString(QStringLiteral("Layered Map")));
	QString parseError;
	QString cityName;
	const mapsign::Params params = parseMapSeed(seed, &cityName, &parseError);
	if (!parseError.isEmpty()) {
		result->status = QStringLiteral("generator_pending");
		result->error = parseError;
		result->notes.push_back(QStringLiteral("Map export skipped: invalid map seed."));
		return false;
	}

	QString fetchError;
	const QByteArray overpassJson = fetchOverpassJson(seed, params, &fetchError);
	if (overpassJson.isEmpty()) {
		result->status = QStringLiteral("generator_pending");
		result->error = fetchError;
		result->notes.push_back(QStringLiteral("Map export skipped: Overpass data was unavailable."));
		return false;
	}

	QString generationError;
	auto generated = mapsign::generateFromOverpassJson(overpassJson, params, &generationError);
	if (!generated.has_value()) {
		result->status = QStringLiteral("generator_pending");
		result->error = generationError;
		result->notes.push_back(QStringLiteral("Map export skipped: generator returned no geometry."));
		return false;
	}

	const QDir rootDir(outputDir);
	QString error;
	for (const QString &subdir : {QStringLiteral("gallery"), QStringLiteral("preview_3d"), QStringLiteral("instructions"), QStringLiteral("instruction_previews"), QStringLiteral("downloads")}) {
		if (!ensureDir(rootDir.filePath(subdir), &error)) {
			result->status = QStringLiteral("error");
			result->error = error;
			return false;
		}
	}

	const SvgDocument doc = buildMapDocument(params, *generated, true, cityName);
	const QString stem = sanitizeFileStem(spec.value(QStringLiteral("listing_id")).toString(displayName));
	const QString svgPath = rootDir.filePath(QStringLiteral("downloads/%1.svg").arg(stem));
	const QString seedPath = rootDir.filePath(QStringLiteral("downloads/%1_seed.json").arg(stem));
	const QString instructionPath = rootDir.filePath(QStringLiteral("instructions/%1_instructions.md").arg(stem));

	if (!writeUtf8File(svgPath, documentToSvg(doc), &error)) {
		result->status = QStringLiteral("error");
		result->error = error;
		return false;
	}
	if (!writeJsonFile(seedPath, seed, &error)) {
		result->status = QStringLiteral("error");
		result->error = error;
		return false;
	}
	if (!writeUtf8File(instructionPath, buildMapInstructions(displayName, cityName, params), &error)) {
		result->status = QStringLiteral("error");
		result->error = error;
		return false;
	}

	const QImage designImage = renderDocumentImage(doc, QSize(1600, 1200), QColor(255, 255, 255));
	if (designImage.isNull()) {
		result->status = QStringLiteral("error");
		result->error = QStringLiteral("Failed to render design preview image.");
		return false;
	}

	const QString flatPath = rootDir.filePath(QStringLiteral("gallery/01_flat_render.png"));
	const QString heroPath = rootDir.filePath(QStringLiteral("gallery/02_hero_card.png"));
	const QString detailPath = rootDir.filePath(QStringLiteral("gallery/03_detail_crop.png"));
	if (!saveImage(flatPath, designImage, &error)) {
		result->status = QStringLiteral("error");
		result->error = error;
		return false;
	}
	if (!saveImage(heroPath,
		buildGalleryCard(displayName,
			QStringLiteral("Layered city-map artwork with border cut and presentation-ready preview."),
			designImage), &error)) {
		result->status = QStringLiteral("error");
		result->error = error;
		return false;
	}
	if (!saveImage(detailPath,
		buildDetailCropCard(designImage,
			QStringLiteral("Use this view to show road density, shoreline detail, and material contrast in the listing gallery.")),
		&error)) {
		result->status = QStringLiteral("error");
		result->error = error;
		return false;
	}

	SmartMockupEngine mockupEngine;
	mockupEngine.loadBuiltInTemplates();
	MockupRenderSettings settings;
	settings.backgroundColor = QColor(236, 232, 223);
	settings.outputSize = QSizeF(1800, 1350);
	settings.frameScale = 1.0;
	auto mockup = mockupEngine.render(QStringLiteral("poster-wall"), designImage, settings);
	if (mockup.success) {
		const QString mockupPath = rootDir.filePath(QStringLiteral("preview_3d/01_wall_mockup.png"));
		if (!saveImage(mockupPath, mockup.composited, &error)) {
			result->status = QStringLiteral("error");
			result->error = error;
			return false;
		}
		result->preview3dImages.push_back(relPath(rootDir, mockupPath));
	} else {
		result->notes.push_back(QStringLiteral("Poster mockup render failed: %1").arg(mockup.error));
	}

	const QString instructionPreviewPath = rootDir.filePath(QStringLiteral("instruction_previews/01_instruction_sheet.png"));
	QStringList previewLines;
	previewLines << QStringLiteral("Size: %1 x %2 mm").arg(params.widthMm, 0, 'f', 1).arg(params.heightMm, 0, 'f', 1)
		<< QStringLiteral("Road detail: %1").arg(detailPresetName(params.roadDetailPreset))
		<< QStringLiteral("Water layer: %1").arg(params.includeWater ? QStringLiteral("on") : QStringLiteral("off"))
		<< QStringLiteral("Parks layer: %1").arg(params.includeParks ? QStringLiteral("on") : QStringLiteral("off"))
		<< QStringLiteral("Border cut: %1").arg(params.addBorderCut ? QStringLiteral("on") : QStringLiteral("off"));
	if (!saveImage(instructionPreviewPath, buildInstructionPreview(displayName, previewLines), &error)) {
		result->status = QStringLiteral("error");
		result->error = error;
		return false;
	}

	result->success = true;
	result->status = QStringLiteral("staged");
	result->galleryImages << relPath(rootDir, flatPath) << relPath(rootDir, heroPath) << relPath(rootDir, detailPath);
	result->instructionFiles << relPath(rootDir, instructionPath);
	result->instructionPreviewImages << relPath(rootDir, instructionPreviewPath);
	result->digitalFiles << relPath(rootDir, svgPath) << relPath(rootDir, seedPath);
	result->notes << QStringLiteral("Generated map-sign marketplace assets from live Overpass data.");
	if (!cityName.isEmpty()) {
		result->notes << QStringLiteral("Source location: %1").arg(cityName);
	}
	return true;
}

} // namespace

QJsonObject ExportResult::toJson() const {
	QJsonObject object;
	object.insert(QStringLiteral("success"), success);
	object.insert(QStringLiteral("status"), status);
	object.insert(QStringLiteral("generator_kind"), generatorKind);
	object.insert(QStringLiteral("error"), error);

	auto toArray = [](const QStringList &values) {
		QJsonArray array;
		for (const QString &value : values) {
			array.append(value);
		}
		return array;
	};

	object.insert(QStringLiteral("gallery_images"), toArray(galleryImages));
	object.insert(QStringLiteral("preview_3d_images"), toArray(preview3dImages));
	object.insert(QStringLiteral("instruction_files"), toArray(instructionFiles));
	object.insert(QStringLiteral("instruction_preview_images"), toArray(instructionPreviewImages));
	object.insert(QStringLiteral("digital_files"), toArray(digitalFiles));
	object.insert(QStringLiteral("notes"), toArray(notes));
	return object;
}

QString buildDocumentInstructions(const QString &title, const QString &subtitle) {
	QStringList lines;
	lines << QStringLiteral("# %1").arg(title);
	if (!subtitle.isEmpty())
		lines << QStringLiteral("> %1").arg(subtitle);
	lines << QString()
		<< QStringLiteral("## What You Receive")
		<< QStringLiteral("- A cut-ready layered SVG file optimised for laser cutters.")
		<< QStringLiteral("- Scalable to any size — just resize the artboard in your laser software.")
		<< QStringLiteral("- Suitable for wood, acrylic, leather, card and most sheet materials.")
		<< QString()
		<< QStringLiteral("## Suggested Workflow")
		<< QStringLiteral("1. Open the SVG in LightBurn, RDWorks, LaserGRBL, or your preferred software.")
		<< QStringLiteral("2. Assign cut / engrave colours to your machine settings.")
		<< QStringLiteral("3. Run a test cut on scrap material at your chosen speed/power.")
		<< QStringLiteral("4. When satisfied, run the job on your final material.")
		<< QString()
		<< QStringLiteral("## Tips")
		<< QStringLiteral("- Use a honeycomb slatted bed or sacrificial backing.")
		<< QStringLiteral("- Tape masking on acrylic prevents smoke staining the surface.")
		<< QStringLiteral("- Remove protective paper/film before engraving.");
	return lines.join(QLatin1Char('\n')) + QLatin1Char('\n');
}

ExportResult exportListingFromDocument(SvgDocument doc,
                                        const QString &title,
                                        const QString &subtitle,
                                        const QString &outputDir) {
	ExportResult result;
	result.generatorKind = QStringLiteral("svg_document");

	const QString galleryDir   = outputDir + QStringLiteral("/gallery");
	const QString previewDir   = outputDir + QStringLiteral("/preview_3d");
	const QString downloadsDir = outputDir + QStringLiteral("/downloads");
	const QString instrDir     = outputDir + QStringLiteral("/instructions");
	const QString instrPrevDir = outputDir + QStringLiteral("/instruction_previews");
	QString err;
	for (const QString &d : {galleryDir, previewDir, downloadsDir, instrDir, instrPrevDir}) {
		if (!ensureDir(d, &err)) { result.error = err; return result; }
	}

	const QString displayTitle = title.isEmpty() ? QStringLiteral("Custom Design") : title;

	// 1. Flat render
	const QImage flatImage = renderDocumentImage(doc, QSize(2000, 1300), Qt::white);
	if (flatImage.isNull()) {
		result.error = QStringLiteral("Failed to render document to image.");
		return result;
	}
	const QString flatPath = galleryDir + QStringLiteral("/01_flat_render.png");
	if (!saveImage(flatPath, flatImage, &err)) { result.error = err; return result; }
	result.galleryImages << flatPath;

	// 2. Hero gallery card
	const QImage heroCard = buildGalleryCard(displayTitle, subtitle, flatImage);
	const QString heroPath = galleryDir + QStringLiteral("/02_hero_card.png");
	if (!saveImage(heroPath, heroCard, &err)) { result.error = err; return result; }
	result.galleryImages << heroPath;

	// 3. Detail crop card
	const QImage detailCard = buildDetailCropCard(flatImage, QStringLiteral("Detail View"));
	const QString detailPath = galleryDir + QStringLiteral("/03_detail_crop.png");
	if (!saveImage(detailPath, detailCard, &err)) { result.error = err; return result; }
	result.galleryImages << detailPath;

	// 4. Wall mockup
	SmartMockupEngine engine;
	engine.loadBuiltInTemplates();
	const MockupRenderSettings mockupSettings;
	const MockupResult mockup = engine.render(QStringLiteral("wall_poster"), flatImage, mockupSettings);
	if (mockup.success && !mockup.composited.isNull()) {
		const QString mockupPath = previewDir + QStringLiteral("/01_wall_mockup.png");
		if (saveImage(mockupPath, mockup.composited, &err))
			result.preview3dImages << mockupPath;
	}

	// 5. SVG download
	const QString svgPath = downloadsDir + QStringLiteral("/design.svg");
	if (!writeUtf8File(svgPath, documentToSvg(doc), &err)) { result.error = err; return result; }
	result.digitalFiles << svgPath;

	// 6. Instructions markdown
	const QString instrPath = instrDir + QStringLiteral("/instructions.md");
	if (!writeUtf8File(instrPath, buildDocumentInstructions(displayTitle, subtitle), &err)) {
		result.error = err; return result;
	}
	result.instructionFiles << instrPath;

	// 7. Instruction preview image
	const QStringList instrLines = buildDocumentInstructions(displayTitle, subtitle)
		.split(QLatin1Char('\n')).mid(0, 14);
	const QImage instrPreview = buildInstructionPreview(displayTitle, instrLines);
	const QString instrPrevPath = instrPrevDir + QStringLiteral("/01_instruction_sheet.png");
	if (!saveImage(instrPrevPath, instrPreview, &err)) { result.error = err; return result; }
	result.instructionPreviewImages << instrPrevPath;

	// 8. Manifest
	const QString manifestPath = outputDir + QStringLiteral("/generated_assets.json");
	writeJsonFile(manifestPath, result.toJson(), nullptr);

	result.success = true;
	result.status  = QStringLiteral("ok");
	return result;
}

ExportResult exportListingAssets(const QJsonObject &spec, const QString &outputDir) {
	ExportResult result;
	result.status = QStringLiteral("generator_pending");

	const QJsonObject generator = spec.value(QStringLiteral("generator")).toObject();
	const QString kind = generator.value(QStringLiteral("kind")).toString().trimmed();
	result.generatorKind = kind;

	if (kind.isEmpty()) {
		result.error = QStringLiteral("Listing spec has no generator kind.");
		return result;
	}

	if (kind == QStringLiteral("map_sign")) {
		exportMapSign(spec, outputDir, &result);
		return result;
	}

	result.notes.push_back(QStringLiteral("Generator kind '%1' is not supported by the exporter scaffold yet.").arg(kind));
	return result;
}

} // namespace marketplace
} // namespace laserapp