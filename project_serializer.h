// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QtCore/QString>
#include <QtCore/QByteArray>
#include <QtCore/QPointF>
#include <QtCore/QJsonArray>
#include <QtGui/QColor>
#include <QtGui/QTransform>
#include <optional>

#include "svg_structured.h"

namespace laserapp {

// Enhanced project file format that preserves all settings and metadata
struct ProjectMetadata {
	// Document state
	QString documentUnits;  // "mm" or "inches"
	QPointF viewportCenter;
	double viewportScale = 1.0;
	
	// Selection state
	QVector<int> selectedShapeIndices;
	
	// UI state
	int activeLayerIndex = 0;
	bool showPropertiesPanel = true;
	
	// Tool & editing state
	int activeTool = 0;  // Tool mode (matches SvgView::Tool enum)
	bool snapEnabled = false;
	bool snapToObjectsEnabled = false;
	double snapDistanceMm = 0.5;
	double toolStrokeWidthMm = 1.0;
	double toolPencilPointSpacingMm = 0.25;
	double toolPencilSimplifyMm = 0.15;
	double toolPencilCloseDistanceMm = 0.5;
	double toolTextFontSize = 24.0;
	bool snapDiagnosticsEnabled = false;
	
	// Grid and view settings
	bool gridEnabled = true;
	bool gridVisibleInPreview = true;
	double gridStepMm = 1.0;
	int gridStyle = 0;
	int gridOpacity = 40;
	int gridGlowIntensity = 0;
	QColor gridColor = QColor(0, 200, 220);
	bool kerfPreviewEnabled = false;
	bool pathOrderVisible = false;
	bool externalPreviewsVisible = true;
	bool fullPixmapOnDemand = true;
	
	// Layer visibility and lock states
	QVector<bool> layerVisibleStates;
	QVector<bool> layerLockedStates;
	
	// Dock visibility states
	bool layersDockVisible = true;
	bool operationsDockVisible = true;
	
	// Additional future state can be added here without breaking compatibility
};

// History entry for undo/redo stack (defined before ProjectDeserializeResult which uses it)
struct UndoHistoryEntry {
	SvgDocument documentBefore;
	SvgDocument documentAfter;
	QString actionLabel;
};

// Serializes a complete project (document + metadata) to JSON bytes
// scene3dData is optional serialized Scene3dDocument bytes
QByteArray serializeProject(const SvgDocument &doc, const ProjectMetadata &metadata,
							const QByteArray &scene3dData = QByteArray());

// Deserializes a project from JSON bytes
// Returns doc and metadata if successful
struct ProjectDeserializeResult {
	std::optional<SvgDocument> doc;
	ProjectMetadata metadata;
	QVector<UndoHistoryEntry> undoHistory;
	int undoIndex = 0;
	QByteArray scene3dData;  // Optional serialized Scene3dDocument
	QByteArray thumbnailPngData; // Optional embedded project thumbnail (PNG bytes)
	QString error;
	bool success() const { return doc.has_value() && error.isEmpty(); }
};

ProjectDeserializeResult deserializeProject(const QByteArray &bytes);

// Converts legacy SVG to project format
ProjectMetadata createDefaultMetadata();

// Serializes undo/redo history to JSON
QJsonArray serializeUndoHistory(const QVector<UndoHistoryEntry> &history);

// Deserializes undo/redo history from JSON
QVector<UndoHistoryEntry> deserializeUndoHistory(const QJsonArray &array);

} // namespace laserapp
