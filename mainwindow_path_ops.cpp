// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

// mainwindow_path_ops.cpp - Path and text operations for MainWindow
//
// This file contains path manipulation and text-to-path operations extracted from main.cpp:
// - Shape to path conversion (shapeToLocalPath, shapeToScenePath)
// - Path release operation (releaseSelection)
// - Path reversal (reverseSelectedPaths)
// - Text on path operations (textOnPath, textToPathOnScenePath)
// - Text to outline conversion (textToOutline, textShapeToOutlineLocalPath, bakeAllTextToOutlines)

#include "mainwindow.h"

// Qt Core
#include <QVector>
#include <QTransform>
#include <QPointF>

// Qt Gui
#include <QPainterPath>
#include <QFont>
#include <QFontMetricsF>

// Standard library
#include <cmath>
#include <algorithm>

#ifndef M_PI_2
#define M_PI_2 1.57079632679489661923
#endif


// ============================================================================
// Path Release Operation
// ============================================================================

void MainWindow::releaseSelection() {

	if (!structuredDoc_.has_value() || !preview_->isStructuredMode()) {

		statusBar()->showMessage("Release requires structured edit (simple SVG).", 5000);

		return;

	}



	QVector<int> selected = preview_->selectedShapeIndices();

	if (selected.isEmpty()) {

		statusBar()->showMessage("Select a path to release.", 5000);

		return;

	}

	std::sort(selected.begin(), selected.end());

	selected.erase(std::unique(selected.begin(), selected.end()), selected.end());



	// Only allow single selection for release

	if (selected.size() != 1) {

		statusBar()->showMessage("Select exactly one path to release.", 5000);

		return;

	}



	const int idx = selected[0];

	if (idx < 0 || idx >= structuredDoc_->shapes.size()) {

		return;

	}



	const laserapp::SvgShape &shape = structuredDoc_->shapes[idx];



	// Only works on paths

	if (shape.type != laserapp::SvgShapeType::Path) {

		statusBar()->showMessage("Only paths can be released.", 5000);

		return;

	}



	const QPainterPath path = shape.path;



	// Extract subpaths (contours) from the path

	QVector<QPainterPath> subpaths;

	QPainterPath current;



	for (int i = 0; i < path.elementCount(); ++i) {

		const QPainterPath::Element elem = path.elementAt(i);

		switch (elem.type) {

			case QPainterPath::MoveToElement:

				// Start of a new subpath

				if (!current.isEmpty()) {

					subpaths.push_back(current);

					current = QPainterPath();

				}

				current.moveTo(elem);

				break;

			case QPainterPath::LineToElement:

				current.lineTo(elem);

				break;

			case QPainterPath::CurveToElement: {

				// Cubic Bezier: need next 2 elements too

				if (i + 2 < path.elementCount()) {

					const QPainterPath::Element cp1 = path.elementAt(i + 1);

					const QPainterPath::Element cp2 = path.elementAt(i + 2);

					current.cubicTo(elem, QPointF(cp1), QPointF(cp2));

					i += 2;

				}

				break;

			}

			case QPainterPath::CurveToDataElement:

				// Already handled as part of CurveToElement

				break;

		}

	}

	if (!current.isEmpty()) {

		subpaths.push_back(current);

	}



	// If only one subpath, nothing to release

	if (subpaths.size() <= 1) {

		statusBar()->showMessage("Path has only one contour (nothing to release).", 5000);

		return;

	}



	// Create new document with decomposed shapes

	laserapp::SvgDocument before = *structuredDoc_;

	laserapp::SvgDocument after = *structuredDoc_;



	// Remove the original path

	after.shapes.removeAt(idx);



	// Add each subpath as a separate shape, preserving style

	QVector<int> newIndices;

	for (const QPainterPath &subpath : subpaths) {

		laserapp::SvgShape newShape;

		newShape.type = laserapp::SvgShapeType::Path;

		newShape.style = shape.style;

		newShape.translate = shape.translate;

		newShape.transform = shape.transform;

		newShape.layerIndex = shape.layerIndex;

		newShape.outputEnabled = shape.outputEnabled;

		newShape.path = subpath;

		newShape.path.setFillRule(Qt::OddEvenFill);



		after.shapes.push_back(newShape);

		newIndices.push_back(after.shapes.size() - 1);

	}



	pendingReselectIndices_ = newIndices;

	undoStack_.push(new BooleanCommand(this, "Release Path", before, after, QVector<int>{idx}, newIndices));

	statusBar()->showMessage(QString("Released path into %1 contours.").arg(subpaths.size()), 2000);

}


// ============================================================================
// Path Reversal Operation
// ============================================================================

void MainWindow::reverseSelectedPaths() {

	if (!structuredDoc_.has_value() || !preview_ || !preview_->isStructuredMode()) {

		statusBar()->showMessage("Reverse requires structured edit (simple SVG).", 5000);

		return;

	}

	QVector<int> selected = preview_->selectedShapeIndices();

	if (selected.isEmpty()) {

		statusBar()->showMessage("Select one or more paths to reverse.", 5000);

		return;

	}

	std::sort(selected.begin(), selected.end());

	selected.erase(std::unique(selected.begin(), selected.end()), selected.end());



	laserapp::SvgDocument before = *structuredDoc_;

	laserapp::SvgDocument after = *structuredDoc_;

	int changed = 0;

	for (int idx : selected) {

		if (idx < 0 || idx >= after.shapes.size()) continue;

		auto &s = after.shapes[idx];

		if (s.type == laserapp::SvgShapeType::Path) {

			s.path = s.path.toReversed();

			changed++;

		} else if (s.type == laserapp::SvgShapeType::Polyline || s.type == laserapp::SvgShapeType::Polygon) {

			std::reverse(s.points.begin(), s.points.end());

			changed++;

		} else if (s.type == laserapp::SvgShapeType::Line) {

			std::swap(s.p1, s.p2);

			changed++;

		}

	}

	if (changed == 0) {

		statusBar()->showMessage("No reversible paths selected.", 5000);

		return;

	}

	pendingReselectIndices_ = selected;

	undoStack_.push(new ReplaceDocumentCommand(this, QStringLiteral("Reverse Path Direction"), before, after));

	statusBar()->showMessage(QString("Reversed %1 path(s).").arg(changed), 5000);

}


// ============================================================================
// Text on Path Operations
// ============================================================================

QPainterPath MainWindow::textToPathOnScenePath(const laserapp::SvgShape &textShape, const QPainterPath &guideScenePath) const {

	QPainterPath out;

	if (textShape.type != laserapp::SvgShapeType::Text) {

		return out;

	}

	const QString s = textShape.text;

	if (s.trimmed().isEmpty()) {

		return out;

	}

	const qreal guideLen = guideScenePath.length();

	if (!(guideLen > 1e-6)) {

		return out;

	}



	QFont font;

	if (!textShape.fontFamily.trimmed().isEmpty()) {

		font.setFamily(textShape.fontFamily.trimmed());

	}

	double fontSize = (textShape.fontSize > 0.0) ? textShape.fontSize : 24.0;

	// Best-effort: incorporate uniform scale from the text's transform into font size.

	if (!textShape.transform.isIdentity()) {

		const QTransform &m = textShape.transform;

		const double sx = std::hypot(m.m11(), m.m21());

		const double sy = std::hypot(m.m22(), m.m12());

		const double sc = (sx + sy) * 0.5;

		if (sc > 1e-6) {

			fontSize *= sc;

		}

	}

	font.setPointSizeF(fontSize);



	QFontMetricsF fm(font);

	double total = 0.0;

	for (qsizetype i = 0; i < s.size(); ++i) {

		const QString ch = s.mid(i, 1);

		total += fm.horizontalAdvance(ch);

	}

	double cursor = 0.0;

	double start = 0.0;

	if (total < guideLen) {

		start = (guideLen - total) * 0.5;

	}



	for (qsizetype i = 0; i < s.size(); ++i) {

		const QString ch = s.mid(i, 1);

		const double adv = fm.horizontalAdvance(ch);

		const double midS = start + cursor + adv * 0.5;

		if (midS > guideLen) {

			break;

		}

		const double pct = guideScenePath.percentAtLength(midS);

		const QPointF pt = guideScenePath.pointAtPercent(pct);

		const double angDeg = guideScenePath.angleAtPercent(pct);

		QPainterPath glyph;

		glyph.addText(0.0, 0.0, font, ch);

		if (!glyph.isEmpty()) {

			QTransform tr;

			tr.translate(pt.x(), pt.y());

			tr.rotate(-angDeg);

			tr.translate(-adv * 0.5, 0.0);

			out.addPath(tr.map(glyph));

		}

		cursor += adv;

	}

	return out;

}



void MainWindow::textOnPath() {

	if (!structuredDoc_.has_value() || !preview_->isStructuredMode()) {

		statusBar()->showMessage("Text on Path requires structured edit (simple SVG).", 5000);

		return;

	}

	const QVector<int> indices = preview_->selectedShapeIndices();

	if (indices.size() != 2) {

		statusBar()->showMessage("Select 1 text and 1 path.", 5000);

		return;

	}

	const int a = indices[0];

	const int b = indices[1];

	if (a < 0 || b < 0 || a >= structuredDoc_->shapes.size() || b >= structuredDoc_->shapes.size()) {

		return;

	}

	const auto ta = structuredDoc_->shapes[a].type;

	const auto tb = structuredDoc_->shapes[b].type;

	if (ta == laserapp::SvgShapeType::Image || tb == laserapp::SvgShapeType::Image) {

		statusBar()->showMessage("Text on Path doesn't support images.", 5000);

		return;

	}

	int textIdx = -1;

	int guideIdx = -1;

	if (ta == laserapp::SvgShapeType::Text) {

		textIdx = a;

		guideIdx = b;

	} else if (tb == laserapp::SvgShapeType::Text) {

		textIdx = b;

		guideIdx = a;

	} else {

		statusBar()->showMessage("Select 1 text and 1 path.", 5000);

		return;

	}



	const laserapp::SvgDocument before = *structuredDoc_;

	const laserapp::SvgShape textShape = structuredDoc_->shapes[textIdx];

	const laserapp::SvgShape guideShape = structuredDoc_->shapes[guideIdx];

	const QPainterPath guideScenePath = shapeToScenePath(guideShape);

	if (guideScenePath.isEmpty() || !(guideScenePath.length() > 1e-6)) {

		statusBar()->showMessage("Guide path is empty.", 5000);

		return;

	}



	QPainterPath outline = textToPathOnScenePath(textShape, guideScenePath);

	if (outline.isEmpty()) {

		statusBar()->showMessage("Text on Path produced empty output.", 5000);

		return;

	}



	laserapp::SvgDocument after = before;

	laserapp::SvgShape outShape = textShape;

	outShape.type = laserapp::SvgShapeType::Path;

	outShape.path = outline;

	outShape.points.clear();

	outShape.translate = QPointF(0, 0);

	outShape.transform = QTransform();

	outShape.text.clear();

	outShape.textArcRadius = 0.0;

	outShape.hasTextArcCenter = false;

	outShape.textArcCenter = QPointF(0, 0);

	after.shapes[textIdx] = outShape;



	undoStack_.push(new ReplaceDocumentCommand(this, "Text on Path", before, after));

	statusBar()->showMessage("Text on Path applied.", 2000);

}


laserapp::SvgDocument MainWindow::bakeAllTextToOutlines(const laserapp::SvgDocument &doc, int *converted, int *skipped) const {

	laserapp::SvgDocument out = doc;

	int convertedCount = 0;

	int skippedCount = 0;

	for (auto &s : out.shapes) {

		if (s.type != laserapp::SvgShapeType::Text) {

			continue;

		}

		QPainterPath outline = textShapeToOutlineLocalPath(s);

		if (outline.isEmpty()) {

			++skippedCount;

			continue;

		}

		s.type = laserapp::SvgShapeType::Path;

		s.path = outline;

		s.points.clear();

		s.text.clear();

		s.textArcRadius = 0.0;

		s.hasTextArcCenter = false;

		s.textArcCenter = QPointF(0, 0);

		++convertedCount;

	}

	if (converted) {

		*converted = convertedCount;

	}

	if (skipped) {

		*skipped = skippedCount;

	}

	return out;

}



void MainWindow::textToOutline() {

	if (!structuredDoc_.has_value() || !preview_->isStructuredMode()) {

		statusBar()->showMessage("Text to Outline requires structured edit (simple SVG).", 5000);

		return;

	}

	QVector<int> indices = preview_->selectedShapeIndices();

	if (indices.isEmpty()) {

		statusBar()->showMessage("Select one or more text objects.", 5000);

		return;

	}

	for (int idx : indices) {

		if (idx < 0 || idx >= structuredDoc_->shapes.size() || structuredDoc_->shapes[idx].type != laserapp::SvgShapeType::Text) {

			statusBar()->showMessage("Text to Outline: selection must be text only.", 5000);

			return;

		}

	}



	const laserapp::SvgDocument before = *structuredDoc_;

	laserapp::SvgDocument after = before;

	for (int idx : indices) {

		laserapp::SvgShape s = after.shapes[idx];

		QPainterPath outline = textShapeToOutlineLocalPath(s);

		if (outline.isEmpty()) {

			continue;

		}

		s.type = laserapp::SvgShapeType::Path;

		s.path = outline;

		s.points.clear();

		s.text.clear();

		s.textArcRadius = 0.0;

		s.hasTextArcCenter = false;

		s.textArcCenter = QPointF(0, 0);

		after.shapes[idx] = s;

	}

	undoStack_.push(new ReplaceDocumentCommand(this, "Text to Outline", before, after));

	statusBar()->showMessage("Text converted to outline.", 2000);

}
