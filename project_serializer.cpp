// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "project_serializer.h"
#include "app_utils.h"
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonValue>
#include <QtCore/QDebug>
#include <QtCore/QBuffer>
#include <QtCore/QByteArray>
#include <QtSvg/QSvgRenderer>
#include <QtGui/QPainter>
#include <QGuiApplication>
#include <QPalette>

namespace laserapp {

static QByteArray renderProjectThumbnailPng(const SvgDocument &doc) {
	const QString svg = documentToSvg(doc);
	if (svg.trimmed().isEmpty()) return {};

	QSvgRenderer renderer(svg.toUtf8());
	if (!renderer.isValid()) return {};

	constexpr int kThumbSize = 256;
	QImage image(kThumbSize, kThumbSize, QImage::Format_ARGB32_Premultiplied);
	image.fill(QColor(18, 22, 30, 255));

	QPainter painter(&image);
	painter.setRenderHint(QPainter::Antialiasing, true);
	painter.setRenderHint(QPainter::SmoothPixmapTransform, true);

	const QRect targetRect(8, 8, kThumbSize - 16, kThumbSize - 16);
	renderer.render(&painter, targetRect);

	const int badgeSize = 44;
	const QRect badgeRect(kThumbSize - badgeSize - 8, kThumbSize - badgeSize - 8, badgeSize, badgeSize);
	painter.setPen(Qt::NoPen);
	painter.setBrush(QColor(64, 180, 255, 220));
	painter.drawRoundedRect(badgeRect, 10, 10);
	painter.setPen(QColor(240, 250, 255));
	QFont f = painter.font();
	f.setBold(true);
	f.setPointSize(18);
	painter.setFont(f);
	painter.drawText(badgeRect, Qt::AlignCenter, QStringLiteral("A"));

	painter.end();

	QByteArray png;
	QBuffer buf(&png);
	if (!buf.open(QIODevice::WriteOnly)) return {};
	if (!image.save(&buf, "PNG")) return {};
	return png;
}

ProjectMetadata createDefaultMetadata() {
	ProjectMetadata meta;
	meta.documentUnits = "mm";
	meta.viewportCenter = QPointF(0, 0);
	meta.viewportScale = 1.0;
	meta.activeLayerIndex = 0;
	meta.showPropertiesPanel = true;
	
	// Tool & editing defaults
	meta.activeTool = 0;  // Select tool
	meta.snapEnabled = false;
	meta.snapToObjectsEnabled = false;
	meta.snapDistanceMm = 0.5;
	meta.snapDiagnosticsEnabled = false;
	meta.toolStrokeWidthMm = 1.0;
	meta.toolPencilPointSpacingMm = 0.25;
	meta.toolPencilSimplifyMm = 0.15;
	meta.toolPencilCloseDistanceMm = 0.5;
	meta.toolTextFontSize = 24.0;
	
	// Grid defaults
	meta.gridEnabled = true;
	meta.gridVisibleInPreview = true;
	meta.gridStepMm = 1.0;
	meta.gridStyle = 0;
	meta.gridOpacity = 55;
	meta.gridGlowIntensity = 10;
	meta.gridColor = QColor(0, 200, 220);
	meta.kerfPreviewEnabled = false;
	meta.pathOrderVisible = false;
	meta.externalPreviewsVisible = true;
	meta.fullPixmapOnDemand = true;
	
	// Dock visibility defaults
	meta.layersDockVisible = true;
	meta.operationsDockVisible = true;
	
	return meta;
}

QByteArray serializeProject(const SvgDocument &doc, const ProjectMetadata &metadata,
							const QByteArray &scene3dData) {
	QJsonObject root;
	root["format"] = "axisglam-project";
	root["version"] = 1;
	
	// Serialize metadata
	QJsonObject metaObj;
	metaObj["documentUnits"] = metadata.documentUnits;
	metaObj["viewportCenterX"] = metadata.viewportCenter.x();
	metaObj["viewportCenterY"] = metadata.viewportCenter.y();
	metaObj["viewportScale"] = metadata.viewportScale;
	metaObj["activeLayerIndex"] = metadata.activeLayerIndex;
	metaObj["showPropertiesPanel"] = metadata.showPropertiesPanel;
	
	// Serialize tool and editing state
	metaObj["activeTool"] = metadata.activeTool;
	metaObj["snapEnabled"] = metadata.snapEnabled;
	metaObj["snapToObjectsEnabled"] = metadata.snapToObjectsEnabled;
	metaObj["snapDistanceMm"] = metadata.snapDistanceMm;
	metaObj["toolStrokeWidthMm"] = metadata.toolStrokeWidthMm;
	metaObj["toolPencilPointSpacingMm"] = metadata.toolPencilPointSpacingMm;
	metaObj["toolPencilSimplifyMm"] = metadata.toolPencilSimplifyMm;
	metaObj["toolPencilCloseDistanceMm"] = metadata.toolPencilCloseDistanceMm;
	metaObj["toolTextFontSize"] = metadata.toolTextFontSize;
	
	// Serialize grid state
	metaObj["gridEnabled"] = metadata.gridEnabled;
	metaObj["gridVisibleInPreview"] = metadata.gridVisibleInPreview;
	// snapDiagnosticsEnabled is a debug feature — don't persist in project files.
	metaObj["gridStepMm"] = metadata.gridStepMm;
	metaObj["gridStyle"] = metadata.gridStyle;
	metaObj["gridOpacity"] = metadata.gridOpacity;
	metaObj["gridGlowIntensity"] = metadata.gridGlowIntensity;
	metaObj["gridColor"] = metadata.gridColor.name(QColor::HexArgb);
	metaObj["kerfPreviewEnabled"] = metadata.kerfPreviewEnabled;
	metaObj["pathOrderVisible"] = metadata.pathOrderVisible;
	metaObj["externalPreviewsVisible"] = metadata.externalPreviewsVisible;
	metaObj["fullPixmapOnDemand"] = metadata.fullPixmapOnDemand;
	
	// Serialize dock visibility
	metaObj["layersDockVisible"] = metadata.layersDockVisible;
	metaObj["operationsDockVisible"] = metadata.operationsDockVisible;
	
	// Serialize selected indices
	QJsonArray selectedArray;
	for (int idx : metadata.selectedShapeIndices) {
		selectedArray.append(idx);
	}
	metaObj["selectedShapeIndices"] = selectedArray;
	
	// Serialize layer visibility states
	QJsonArray layerVisibleArray;
	for (bool visible : metadata.layerVisibleStates) {
		layerVisibleArray.append(visible);
	}
	metaObj["layerVisibleStates"] = layerVisibleArray;
	
	// Serialize layer locked states
	QJsonArray layerLockedArray;
	for (bool locked : metadata.layerLockedStates) {
		layerLockedArray.append(locked);
	}
	metaObj["layerLockedStates"] = layerLockedArray;
	
	root["metadata"] = metaObj;
	
	// Serialize SVG document
	QJsonObject docObj;
	docObj["width"] = doc.width;
	docObj["height"] = doc.height;
	docObj["viewBox"] = doc.viewBox;
	
	// Serialize layers with all their properties
	QJsonArray layersArray;
	for (const auto &layer : doc.layers) {
		QJsonObject layerObj;
		layerObj["name"] = layer.name;
		layerObj["color"] = layer.color.name(QColor::HexArgb);
		layerObj["opType"] = static_cast<int>(layer.opType);
		layerObj["engraveMode"] = static_cast<int>(layer.engraveMode);
		layerObj["engraveFillIntervalMm"] = layer.engraveFillIntervalMm;
		layerObj["leadInMm"] = layer.leadInMm;
		layerObj["leadOutMm"] = layer.leadOutMm;
		layerObj["dashOnMm"] = layer.dashOnMm;
		layerObj["dashOffMm"] = layer.dashOffMm;
		layerObj["passOffsetMm"] = layer.passOffsetMm;
		layerObj["zOffsetMm"] = layer.zOffsetMm;
		layerObj["minPowerS"] = layer.minPowerS;
		layerObj["maxPowerS"] = layer.maxPowerS;
		layerObj["gradientFillEnabled"] = layer.gradientFillEnabled;
		layerObj["gradientStartPowerS"] = layer.gradientStartPowerS;
		layerObj["gradientEndPowerS"] = layer.gradientEndPowerS;
		layerObj["cornerRampMm"] = layer.cornerRampMm;
		layerObj["cornerPowerS"] = layer.cornerPowerS;
		layerObj["cornerFeedScale"] = layer.cornerFeedScale;
		layerObj["feedRateMmPerMin"] = layer.feedRateMmPerMin;
		layerObj["powerS"] = layer.powerS;
		layerObj["passes"] = layer.passes;
		layerObj["visible"] = layer.visible;
		layerObj["locked"] = layer.locked;
		// Wobble, fill strategy, penbox
		layerObj["wobbleEnabled"] = layer.wobbleEnabled;
		layerObj["wobblePattern"] = layer.wobblePattern;
		layerObj["wobbleRadius"] = layer.wobbleRadius;
		layerObj["wobbleSpeed"] = layer.wobbleSpeed;
		layerObj["fillStrategy"] = layer.fillStrategy;
		layerObj["fillCrossAngle2"] = layer.fillCrossAngle2;
		if (!layer.penboxName.isEmpty())
			layerObj["penboxName"] = layer.penboxName;
		layersArray.append(layerObj);
	}
	docObj["layers"] = layersArray;
	
	// Serialize shapes (minimal metadata, actual geometry comes from SVG)
	QJsonArray shapesArray;
	for (const auto &shape : doc.shapes) {
		QJsonObject shapeObj;
		shapeObj["type"] = static_cast<int>(shape.type);
		shapeObj["id"] = shape.id;
		shapeObj["layerIndex"] = shape.layerIndex;
		shapeObj["groupId"] = shape.groupId;
		shapeObj["outputEnabled"] = shape.outputEnabled;
		shapesArray.append(shapeObj);
	}
	docObj["shapes"] = shapesArray;
	
	// Embed the full SVG representation for compatibility
	QString svgText = documentToSvg(doc);
	docObj["svgContent"] = svgText;
	
	root["document"] = docObj;

	const QByteArray thumbnailPng = renderProjectThumbnailPng(doc);
	if (!thumbnailPng.isEmpty()) {
		root["thumbnailPngBase64"] = QString::fromLatin1(thumbnailPng.toBase64());
	}

	// Embed optional 3D scene data
	if (!scene3dData.isEmpty()) {
		root["scene3d"] = QString::fromUtf8(scene3dData);
	}

	QJsonDocument jsonDoc(root);
	return jsonDoc.toJson(QJsonDocument::Compact);
}

ProjectDeserializeResult deserializeProject(const QByteArray &bytes) {
	ProjectDeserializeResult result;
	result.metadata = createDefaultMetadata();
	
	QJsonParseError parseError;
	QJsonDocument jsonDoc = QJsonDocument::fromJson(bytes, &parseError);
	
	if (parseError.error != QJsonParseError::NoError) {
		result.error = QString("JSON parse error: %1").arg(parseError.errorString());
		return result;
	}
	
	if (!jsonDoc.isObject()) {
		result.error = "Invalid project format: not a JSON object";
		return result;
	}
	
	QJsonObject root = jsonDoc.object();
	
	// Check format and version
	const QString fmt = root.value("format").toString();
	if (fmt != "axisglam-project" && fmt != "laserapp-project") {
		result.error = "Not an AxisGlam project file";
		return result;
	}
	
	if (root.value("version").toInt() != 1) {
		result.error = "Unsupported project version";
		return result;
	}
	
	// Deserialize metadata
	QJsonObject metaObj = root.value("metadata").toObject();
	result.metadata.documentUnits = metaObj.value("documentUnits").toString("mm");
	result.metadata.viewportCenter.setX(metaObj.value("viewportCenterX").toDouble());
	result.metadata.viewportCenter.setY(metaObj.value("viewportCenterY").toDouble());
	result.metadata.viewportScale = metaObj.value("viewportScale").toDouble(1.0);
	result.metadata.activeLayerIndex = metaObj.value("activeLayerIndex").toInt(0);
	result.metadata.showPropertiesPanel = metaObj.value("showPropertiesPanel").toBool(true);
	
	// Deserialize tool and editing state
	result.metadata.activeTool = metaObj.value("activeTool").toInt(0);
	result.metadata.snapEnabled = metaObj.value("snapEnabled").toBool(false);
	result.metadata.snapToObjectsEnabled = metaObj.value("snapToObjectsEnabled").toBool(false);
	result.metadata.snapDistanceMm = metaObj.value("snapDistanceMm").toDouble(0.5);
	result.metadata.toolStrokeWidthMm = metaObj.value("toolStrokeWidthMm").toDouble(1.0);
	result.metadata.toolPencilPointSpacingMm = metaObj.value("toolPencilPointSpacingMm").toDouble(0.25);
	result.metadata.toolPencilSimplifyMm = metaObj.value("toolPencilSimplifyMm").toDouble(0.15);
	result.metadata.toolPencilCloseDistanceMm = metaObj.value("toolPencilCloseDistanceMm").toDouble(0.5);
	result.metadata.toolTextFontSize = metaObj.value("toolTextFontSize").toDouble(24.0);
	
	// Deserialize grid state
	result.metadata.gridEnabled = metaObj.value("gridEnabled").toBool(true);
	result.metadata.gridVisibleInPreview = metaObj.value("gridVisibleInPreview").toBool(true);
	// snapDiagnosticsEnabled intentionally not loaded — debug feature, not user state.
	result.metadata.gridStepMm = metaObj.value("gridStepMm").toDouble(1.0);
	result.metadata.gridStyle = metaObj.value("gridStyle").toInt(0);
	result.metadata.gridOpacity = metaObj.value("gridOpacity").toInt(40);
	result.metadata.gridGlowIntensity = metaObj.value("gridGlowIntensity").toInt(0);
	result.metadata.gridColor = QColor(metaObj.value("gridColor").toString("#00c8dc"));
	result.metadata.kerfPreviewEnabled = metaObj.value("kerfPreviewEnabled").toBool(false);
	result.metadata.pathOrderVisible = metaObj.value("pathOrderVisible").toBool(false);
	result.metadata.externalPreviewsVisible = metaObj.value("externalPreviewsVisible").toBool(true);
	result.metadata.fullPixmapOnDemand = metaObj.value("fullPixmapOnDemand").toBool(true);
	
	// Deserialize dock visibility
	result.metadata.layersDockVisible = metaObj.value("layersDockVisible").toBool(true);
	result.metadata.operationsDockVisible = metaObj.value("operationsDockVisible").toBool(true);
	
	// Deserialize selected indices
	QJsonArray selectedArray = metaObj.value("selectedShapeIndices").toArray();
	for (const auto &val : selectedArray) {
		result.metadata.selectedShapeIndices.append(val.toInt());
	}
	
	// Deserialize layer visibility states
	QJsonArray layerVisibleArray = metaObj.value("layerVisibleStates").toArray();
	for (const auto &val : layerVisibleArray) {
		result.metadata.layerVisibleStates.append(val.toBool(true));
	}
	
	// Deserialize layer locked states
	QJsonArray layerLockedArray = metaObj.value("layerLockedStates").toArray();
	for (const auto &val : layerLockedArray) {
		result.metadata.layerLockedStates.append(val.toBool(false));
	}
	
	// Parse SVG content to get the document structure
	QJsonObject docObj = root.value("document").toObject();
	QString svgContent = docObj.value("svgContent").toString();
	
	if (svgContent.isEmpty()) {
		result.error = "No SVG content in project";
		return result;
	}
	
	// Parse the embedded SVG
	auto parseResult = tryParseStructuredSvg(svgContent.toUtf8(), StructuredSvgMode::BestEffortEditable, true);
	if (!parseResult.doc.has_value()) {
		result.error = QString("Failed to parse embedded SVG: %1").arg(parseResult.reason);
		return result;
	}

	result.doc = parseResult.doc;
	// Apply serialized layer properties (if present) to override SVG defaults.
	QJsonArray layersArray = docObj.value("layers").toArray();
	if (!layersArray.isEmpty() && result.doc.has_value()) {
		SvgDocument &doc = *result.doc;
		const int n = std::min(layersArray.size(), doc.layers.size());
		for (int i = 0; i < n; ++i) {
			if (!layersArray[i].isObject()) continue;
			QJsonObject layerObj = layersArray[i].toObject();
			SvgLayer &layer = doc.layers[i];
			layer.name = layerObj.value("name").toString(layer.name);
			if (layerObj.contains("color")) {
				const QString c = layerObj.value("color").toString();
				if (!c.isEmpty()) layer.color = QColor(c);
			}
			if (layerObj.contains("opType")) {
				layer.opType = LayerOperationType(layerObj.value("opType").toInt(int(layer.opType)));
			}
			if (layerObj.contains("engraveMode")) {
				layer.engraveMode = EngraveMode(layerObj.value("engraveMode").toInt(int(layer.engraveMode)));
			}
			layer.engraveFillIntervalMm = layerObj.value("engraveFillIntervalMm").toDouble(layer.engraveFillIntervalMm);
			layer.leadInMm = layerObj.value("leadInMm").toDouble(layer.leadInMm);
			layer.leadOutMm = layerObj.value("leadOutMm").toDouble(layer.leadOutMm);
			layer.dashOnMm = layerObj.value("dashOnMm").toDouble(layer.dashOnMm);
			layer.dashOffMm = layerObj.value("dashOffMm").toDouble(layer.dashOffMm);
			layer.passOffsetMm = layerObj.value("passOffsetMm").toDouble(layer.passOffsetMm);
			layer.zOffsetMm = layerObj.value("zOffsetMm").toDouble(layer.zOffsetMm);
			layer.minPowerS = layerObj.value("minPowerS").toInt(layer.minPowerS);
			layer.maxPowerS = layerObj.value("maxPowerS").toInt(layer.maxPowerS);
			layer.gradientFillEnabled = layerObj.value("gradientFillEnabled").toBool(layer.gradientFillEnabled);
			layer.gradientStartPowerS = layerObj.value("gradientStartPowerS").toInt(layer.gradientStartPowerS);
			layer.gradientEndPowerS = layerObj.value("gradientEndPowerS").toInt(layer.gradientEndPowerS);
			layer.cornerRampMm = layerObj.value("cornerRampMm").toDouble(layer.cornerRampMm);
			layer.cornerPowerS = layerObj.value("cornerPowerS").toInt(layer.cornerPowerS);
			layer.cornerFeedScale = layerObj.value("cornerFeedScale").toDouble(layer.cornerFeedScale);
			layer.feedRateMmPerMin = layerObj.value("feedRateMmPerMin").toDouble(layer.feedRateMmPerMin);
			layer.powerS = layerObj.value("powerS").toInt(layer.powerS);
			layer.passes = layerObj.value("passes").toInt(layer.passes);
			layer.visible = layerObj.value("visible").toBool(layer.visible);
			layer.locked = layerObj.value("locked").toBool(layer.locked);
			// Wobble, fill strategy, penbox
			layer.wobbleEnabled = layerObj.value("wobbleEnabled").toBool(layer.wobbleEnabled);
			layer.wobblePattern = layerObj.value("wobblePattern").toInt(layer.wobblePattern);
			layer.wobbleRadius = layerObj.value("wobbleRadius").toDouble(layer.wobbleRadius);
			layer.wobbleSpeed = layerObj.value("wobbleSpeed").toDouble(layer.wobbleSpeed);
			layer.fillStrategy = layerObj.value("fillStrategy").toInt(layer.fillStrategy);
			layer.fillCrossAngle2 = layerObj.value("fillCrossAngle2").toDouble(layer.fillCrossAngle2);
			layer.penboxName = layerObj.value("penboxName").toString(layer.penboxName);
		}
	}
	
	// Extract optional 3D scene data
	if (root.contains("scene3d")) {
		result.scene3dData = root.value("scene3d").toString().toUtf8();
	}

	if (root.contains("thumbnailPngBase64")) {
		const QByteArray b64 = root.value("thumbnailPngBase64").toString().toLatin1();
		result.thumbnailPngData = QByteArray::fromBase64(b64);
	}
	
	// Convert white layers to black when not in dark mode for better visibility
	if (result.doc.has_value() && !isDarkModeActive()) {
		for (auto &layer : result.doc->layers) {
			if (layer.color == QColor(Qt::white)) {
				layer.color = QColor(Qt::black);
			}
		}
	}
	
	return result;
}

QJsonArray serializeUndoHistory(const QVector<UndoHistoryEntry> &history) {
	QJsonArray array;
	for (const auto &entry : history) {
		QJsonObject obj;
		obj["actionLabel"] = entry.actionLabel;
		obj["documentBefore"] = QString::fromUtf8(documentToSvg(entry.documentBefore).toUtf8());
		obj["documentAfter"] = QString::fromUtf8(documentToSvg(entry.documentAfter).toUtf8());
		array.append(obj);
	}
	return array;
}

QVector<UndoHistoryEntry> deserializeUndoHistory(const QJsonArray &array) {
	QVector<UndoHistoryEntry> history;
	for (const auto &val : array) {
		if (!val.isObject()) continue;
		QJsonObject obj = val.toObject();
		UndoHistoryEntry entry;
		entry.actionLabel = obj.value("actionLabel").toString();
		
		QString svgBefore = obj.value("documentBefore").toString();
		QString svgAfter = obj.value("documentAfter").toString();
		
		bool parsedBoth = true;
		if (!svgBefore.isEmpty()) {
			auto result = tryParseStructuredSvg(svgBefore.toUtf8(), StructuredSvgMode::BestEffortEditable, true);
			if (result.doc.has_value()) {
				entry.documentBefore = *result.doc;
			} else {
				qWarning() << "Undo history: failed to parse documentBefore for entry" << entry.actionLabel;
				parsedBoth = false;
			}
		}
		
		if (!svgAfter.isEmpty()) {
			auto result = tryParseStructuredSvg(svgAfter.toUtf8(), StructuredSvgMode::BestEffortEditable, true);
			if (result.doc.has_value()) {
				entry.documentAfter = *result.doc;
			} else {
				qWarning() << "Undo history: failed to parse documentAfter for entry" << entry.actionLabel;
				parsedBoth = false;
			}
		}
		
		// Skip entries where either side failed to parse — applying them would corrupt the document
		if (!parsedBoth) continue;
		history.append(entry);
	}
	return history;
}

} // namespace laserapp
