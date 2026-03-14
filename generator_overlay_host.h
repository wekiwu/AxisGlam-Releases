// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QRectF>
#include <QColor>
#include <QString>
#include <QVector>
#include <optional>

#include "svg_structured.h"
#include "gcode_export.h"

class SvgView;

/**
 * @brief Interface that generator overlays use to interact with the main application.
 *
 * Decouples generator overlays from MainWindow. MainWindow implements this
 * interface so overlays can access the canvas, document, undo stack, etc.
 * without depending on MainWindow directly.
 */
class GeneratorOverlayHost {
public:
	virtual ~GeneratorOverlayHost() = default;

	/// Access the canvas preview widget (SvgView) for setExternalPreview().
	virtual SvgView *canvasPreview() const = 0;

	/// Bounding rectangle of the work area in scene coordinates.
	virtual QRectF hostWorkAreaRect() const = 0;

	/// Whether a structured document is loaded.
	virtual bool hasStructuredDoc() const = 0;

	/// Copy of the current structured document (for undo "before" snapshot).
	virtual laserapp::SvgDocument currentDocument() const = 0;

	/// Create a fresh document base for generators that replace the whole doc.
	virtual laserapp::SvgDocument makeGeneratorBaseDoc() const = 0;

	/// Ensure the document has at least `count` layers for the generator output.
	virtual QVector<int> ensureGenLayers(laserapp::SvgDocument &doc, int count,
										 const QString &baseName) = 0;

	/// Push a generator result to the undo stack.
	virtual void pushGeneratorCommand(const QString &label,
									  const laserapp::SvgDocument &before,
									  const laserapp::SvgDocument &after,
									  const QVector<int> &selectIndices = {}) = 0;

	/// Show a temporary status bar message.
	virtual void showStatusMessage(const QString &msg, int ms = 4000) = 0;

	/// Current active layer index.
	virtual int activeLayerIndex() const = 0;

	/// Millimeters per document unit (1.0 for mm, 25.4 for inches).
	virtual double mmPerDocUnit() const = 0;

	/// Check if document uses inches.
	virtual bool usesInches() const = 0;

	/// Ensure the generator precondition (structured mode) is met.
	virtual bool ensureStructuredForGenerator(const QString &title) = 0;

	/// Create a trace layer for a generator that needs a specific layer type.
	virtual int ensureTraceLayerInDoc(laserapp::SvgDocument &doc, int baseLayer,
									  const QString &name, const QColor &color) = 0;
};
