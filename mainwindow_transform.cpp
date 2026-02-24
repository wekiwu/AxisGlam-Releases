#include "mainwindow.h"
#include <QDialog>
#include <QSettings>
#include <QFormLayout>
#include <QDoubleSpinBox>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QComboBox>
#include <QStackedWidget>
#include <QLabel>
#include <QSpinBox>
#include <QObject>
#include <QVBoxLayout>
#include <QSignalBlocker>
#include <QPainterPath>
#include <algorithm>
#include <cmath>
#include "offset_closed_polygon.h"
#include "gcode_export.h"
#include "gcode_raster_export.h"
#include "geometry_helpers.h"
#include "main_parts/offset_helpers.h"
#include "preview_helpers.h"
#include "main_parts/offset_selection_helpers.h"
#include "misc_helpers.h"
#include "potrace_curve_fit.h"

#include <clipper2/clipper.h>
// ============================================================================
// HELPER ENUMS AND STATIC FUNCTIONS
// ============================================================================

namespace {

static QPointF pivotPointForRect(const QRectF &r, MainWindow::PivotPoint p) {
	switch (p) {
		case MainWindow::PivotPoint::TopLeft:
			return r.topLeft();
		case MainWindow::PivotPoint::Top:
			return QPointF(r.center().x(), r.top());
		case MainWindow::PivotPoint::TopRight:
			return r.topRight();
		case MainWindow::PivotPoint::Left:
			return QPointF(r.left(), r.center().y());
		case MainWindow::PivotPoint::Center:
			return r.center();
		case MainWindow::PivotPoint::Right:
			return QPointF(r.right(), r.center().y());
		case MainWindow::PivotPoint::BottomLeft:
			return r.bottomLeft();
		case MainWindow::PivotPoint::Bottom:
			return QPointF(r.center().x(), r.bottom());
		case MainWindow::PivotPoint::BottomRight:
			return r.bottomRight();
	}
	return r.center();
}

static void splitToTranslateAndAffine(const QTransform &m, QPointF &outTranslate, QTransform &outAffine) {
	outTranslate = QPointF(m.dx(), m.dy());
	outAffine = m;
	outAffine.setMatrix(
		outAffine.m11(), outAffine.m12(), outAffine.m13(),
		outAffine.m21(), outAffine.m22(), outAffine.m23(),
		0.0, 0.0, outAffine.m33());
}

} // anonymous namespace

// ============================================================================
// MAINWINDOW TRANSFORM MEMBER FUNCTIONS
// ============================================================================

MainWindow::FlipMode MainWindow::currentFlipMode() const {
	if (!flipModeCombo_) return MainWindow::FlipMode::BakeVectors;
	const int v = flipModeCombo_->currentData().toInt();
	return (v == int(MainWindow::FlipMode::Transform)) ? MainWindow::FlipMode::Transform : MainWindow::FlipMode::BakeVectors;
}

MainWindow::PivotPoint MainWindow::currentFlipPivot() const {
	if (!flipPivotCombo_) return MainWindow::PivotPoint::Center;
	const int v = flipPivotCombo_->currentData().toInt();
	if (v < 0 || v > int(MainWindow::PivotPoint::BottomRight)) return MainWindow::PivotPoint::Center;
	return MainWindow::PivotPoint(v);
}

void MainWindow::applyGlobalTransformToDocument(laserapp::SvgDocument &doc, const QTransform &t) {
	for (auto &shape : doc.shapes) {
		QTransform old;
		old.translate(shape.translate.x(), shape.translate.y());
		old = old * shape.transform;
		const QTransform m = t * old;
		splitToTranslateAndAffine(m, shape.translate, shape.transform);
	}
}

QPainterPath MainWindow::shapeToLocalPath(const laserapp::SvgShape &shape) const {
	QPainterPath path;
	switch (shape.type) {
		case laserapp::SvgShapeType::Rect:
			path.addRect(shape.rect);
			break;
		case laserapp::SvgShapeType::Circle: {
			const qreal r = shape.rect.width();
			path.addEllipse(shape.p1, r, r);
			break;
		}
		case laserapp::SvgShapeType::Ellipse:
			path.addEllipse(shape.p1, shape.rect.width(), shape.rect.height());
			break;
		case laserapp::SvgShapeType::Line:
			path.moveTo(shape.p1);
			path.lineTo(shape.p2);
			break;
		case laserapp::SvgShapeType::Polyline:
		case laserapp::SvgShapeType::Polygon: {
			if (!shape.points.isEmpty()) {
				path.moveTo(shape.points[0]);
				for (int p = 1; p < shape.points.size(); ++p) {
					path.lineTo(shape.points[p]);
				}
				if (shape.type == laserapp::SvgShapeType::Polygon) {
					path.closeSubpath();
				}
			}
			break;
		}
		case laserapp::SvgShapeType::Path:
			path = shape.path;
			break;
		case laserapp::SvgShapeType::Image:
			path.addRect(shape.rect);
			break;
		case laserapp::SvgShapeType::Text: {
			QFont font;
			if (!shape.fontFamily.trimmed().isEmpty()) {
				font.setFamily(shape.fontFamily.trimmed());
			}
			font.setPointSizeF((shape.fontSize > 0.0) ? shape.fontSize : 24.0);
			if (qFuzzyIsNull(shape.textArcRadius)) {
				QFontMetricsF fm(font);
				QRectF r = fm.tightBoundingRect(shape.text);
				r = r.translated(shape.p1);
				path.addRect(r);
			} else {
				const double R = shape.textArcRadius;
				const QPointF center = shape.hasTextArcCenter ? shape.textArcCenter : QPointF(shape.p1.x(), shape.p1.y() + R);
				QFontMetricsF fm(font);
				double s = 0.0;
				const double startTheta = -M_PI_2;
				for (qsizetype i = 0; i < shape.text.size(); ++i) {
					const QString ch = shape.text.mid(i, 1);
					const double adv = fm.horizontalAdvance(ch);
					const double midS = s + adv * 0.5;
					const double theta = startTheta + (midS / R);
					const QPointF pt(center.x() + R * std::cos(theta), center.y() + R * std::sin(theta));
					const double rot = theta + M_PI_2;
					QPainterPath glyph;
					glyph.addText(0.0, 0.0, font, ch);
					if (!glyph.isEmpty()) {
						QTransform tr;
						tr.translate(pt.x(), pt.y());
						tr.rotateRadians(rot);
						tr.translate(-adv * 0.5, 0.0);
						path.addPath(tr.map(glyph));
					}
					s += adv;
				}
			}
			break;
		}
	}
	return path;
}

QPainterPath MainWindow::shapeToScenePath(const laserapp::SvgShape &shape) const {
	QPainterPath local = shapeToLocalPath(shape);
	const bool hasTranslate = !(qFuzzyIsNull(shape.translate.x()) && qFuzzyIsNull(shape.translate.y()));
	const bool hasTransform = !shape.transform.isIdentity();
	if (!hasTranslate && !hasTransform) {
		return local;
	}
	// SvgShape semantics: p' = transform(p) + translate.
	// With Qt's QTransform mapping (column-vector), this composes as:
	// M = Translate * Transform (right-hand operand applied first).
	QTransform m = hasTranslate ? QTransform::fromTranslate(shape.translate.x(), shape.translate.y()) : QTransform();
	if (hasTransform) {
		m = m * shape.transform;
	}
	return m.map(local);
}

QPainterPath MainWindow::textShapeToOutlineLocalPath(const laserapp::SvgShape &shape) const {
	QPainterPath out;
	if (shape.type != laserapp::SvgShapeType::Text) {
		return out;
	}
	if (shape.text.trimmed().isEmpty()) {
		return out;
	}
	QFont font;
	if (!shape.fontFamily.trimmed().isEmpty()) {
		font.setFamily(shape.fontFamily.trimmed());
	}
	font.setPointSizeF((shape.fontSize > 0.0) ? shape.fontSize : 24.0);

	const double R = shape.textArcRadius;
	if (qFuzzyIsNull(R)) {
		out.addText(shape.p1.x(), shape.p1.y(), font, shape.text);
		return out;
	}

	QPointF center;
	if (shape.hasTextArcCenter) {
		center = shape.textArcCenter;
	} else {
		center = QPointF(shape.p1.x(), shape.p1.y() + R);
	}

	QFontMetricsF fm(font);
	double s = 0.0;
	const double startTheta = -M_PI_2;
	for (qsizetype i = 0; i < shape.text.size(); ++i) {
		const QString ch = shape.text.mid(i, 1);
		const double adv = fm.horizontalAdvance(ch);
		const double midS = s + adv * 0.5;
		const double theta = startTheta + (midS / R);
		const QPointF pt(center.x() + R * std::cos(theta), center.y() + R * std::sin(theta));
		const double rot = theta + M_PI_2;
		QPainterPath glyph;
		glyph.addText(0.0, 0.0, font, ch);
		if (!glyph.isEmpty()) {
			QTransform tr;
			tr.translate(pt.x(), pt.y());
			tr.rotateRadians(rot);
			tr.translate(-adv * 0.5, 0.0);
			out.addPath(tr.map(glyph));
		}
		s += adv;
	}
	return out;
}

void MainWindow::commitSelectionTransform(const QVector<int> &indices, const QTransform &t, const QString &label) {
	if (!structuredDoc_.has_value() || indices.isEmpty() || t.isIdentity()) {
		return;
	}
	laserapp::SvgDocument before = *structuredDoc_;
	laserapp::SvgDocument after = *structuredDoc_;
	for (int idx : indices) {
		if (idx < 0 || idx >= after.shapes.size()) {
			continue;
		}
		applyTransformToShape(after.shapes[idx], t);
	}
	pendingReselectIndices_ = indices;
	undoStack_.push(new ReplaceDocumentCommand(this, label, before, after));
}

void MainWindow::resizeSelection(const QVector<int> &indices, double newW, double newH) {
	if (!structuredDoc_.has_value() || indices.isEmpty()) return;

	// Calculate current bounds
	QRectF bounds;
	for (int idx : indices) {
		if (idx < 0 || idx >= structuredDoc_->shapes.size()) continue;
		const auto &shape = structuredDoc_->shapes[idx];
		QRectF r = shape.rect;
		r.translate(shape.translate);
		if (bounds.isNull()) {
			bounds = r;
		} else {
			bounds = bounds.united(r);
		}
	}

	const double oldW = bounds.width();
	const double oldH = bounds.height();
	if (!(oldW > 1e-9 && oldH > 1e-9)) return;

	const double sx = newW / oldW;
	const double sy = newH / oldH;
	if (!(std::isfinite(sx) && std::isfinite(sy)) || (std::abs(sx - 1.0) < 1e-12 && std::abs(sy - 1.0) < 1e-12)) {
		return;
	}

	const QPointF c = bounds.center();
	QTransform t;
	t.translate(c.x(), c.y());
	t.scale(sx, sy);
	t.translate(-c.x(), -c.y());
	commitSelectionTransform(indices, t, "Resize");
}

void MainWindow::resizeSelection() {
	if (!structuredDoc_.has_value() || !preview_->isStructuredMode()) {
		statusBar()->showMessage("Resize requires structured edit (simple SVG).", 2500);
		return;
	}
	const QVector<int> selected = preview_->selectedShapeIndices();
	if (selected.isEmpty()) {
		statusBar()->showMessage("Select one or more shapes first.", 2000);
		return;
	}

	QRectF bounds;
	bool any = false;
	for (int idx : selected) {
		if (idx < 0 || idx >= structuredDoc_->shapes.size()) {
			continue;
		}
		const QRectF b = shapeToScenePath(structuredDoc_->shapes[idx]).boundingRect();
		if (!b.isValid() || b.isEmpty()) {
			continue;
		}
		bounds = any ? (bounds | b) : b;
		any = true;
	}
	if (!any || bounds.width() <= 0.0 || bounds.height() <= 0.0) {
		statusBar()->showMessage("Selection has no measurable size.", 2500);
		return;
	}

	QDialog dlg(this);
	dlg.setWindowTitle("Resize Selection");
	auto *form = new QFormLayout(&dlg);
	form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

	auto *wSpin = new QDoubleSpinBox(&dlg);
	wSpin->setDecimals(3);
	wSpin->setRange(0.001, 100000.0);
	wSpin->setValue(bounds.width());
	wSpin->setSuffix(" mm");
	form->addRow("Width", wSpin);

	auto *hSpin = new QDoubleSpinBox(&dlg);
	hSpin->setDecimals(3);
	hSpin->setRange(0.001, 100000.0);
	hSpin->setValue(bounds.height());
	hSpin->setSuffix(" mm");
	form->addRow("Height", hSpin);

	auto *lock = new QCheckBox("Lock aspect ratio", &dlg);
	lock->setChecked(true);
	form->addRow("", lock);

	const double aspect = bounds.width() / bounds.height();
	QObject::connect(wSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, [=](double v) {
		if (!lock->isChecked()) {
			return;
		}
		QSignalBlocker b(*hSpin);
		hSpin->setValue(v / aspect);
	});
	QObject::connect(hSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, [=](double v) {
		if (!lock->isChecked()) {
			return;
		}
		QSignalBlocker b(*wSpin);
		wSpin->setValue(v * aspect);
	});

	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
	form->addRow(buttons);
	QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
	QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

	if (dlg.exec() != QDialog::Accepted) {
		return;
	}

	const double newW = wSpin->value();
	const double newH = hSpin->value();
	if (newW <= 0.0 || newH <= 0.0) {
		return;
	}
	const double sx = newW / bounds.width();
	const double sy = newH / bounds.height();
	if (!(sx > 0.0 && sy > 0.0)) {
		return;
	}

	laserapp::SvgDocument before = *structuredDoc_;
	laserapp::SvgDocument after = *structuredDoc_;

	const QPointF c = bounds.center();
	QTransform t;
	t.translate(c.x(), c.y());
	t.scale(sx, sy);
	t.translate(-c.x(), -c.y());

	for (int idx : selected) {
		if (idx < 0 || idx >= after.shapes.size()) {
			continue;
		}
		applyTransformToShape(after.shapes[idx], t);
	}

	undoStack_.push(new ReplaceDocumentCommand(this, "Resize Selection", before, after));
	statusBar()->showMessage("Selection resized.", 2000);
}

void MainWindow::resizeDocument() {
	if (!structuredDoc_.has_value() || !preview_->isStructuredMode()) {
		statusBar()->showMessage("Resize requires structured edit (simple SVG).", 2500);
		return;
	}

	QRectF vb;
	if (!tryParseViewBoxRect(structuredDoc_->viewBox, vb)) {
		vb = workAreaRect();
	}
	if (vb.width() <= 0.0 || vb.height() <= 0.0) {
		return;
	}

	QDialog dlg(this);
	dlg.setWindowTitle("Resize Document");
	auto *form = new QFormLayout(&dlg);
	form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

	auto *wSpin = new QDoubleSpinBox(&dlg);
	wSpin->setDecimals(3);
	wSpin->setRange(0.001, 100000.0);
	wSpin->setValue(vb.width());
	wSpin->setSuffix(" mm");
	form->addRow("Width", wSpin);

	auto *hSpin = new QDoubleSpinBox(&dlg);
	hSpin->setDecimals(3);
	hSpin->setRange(0.001, 100000.0);
	hSpin->setValue(vb.height());
	hSpin->setSuffix(" mm");
	form->addRow("Height", hSpin);

	auto *lock = new QCheckBox("Lock aspect ratio", &dlg);
	lock->setChecked(true);
	form->addRow("", lock);

	auto *scaleArtwork = new QCheckBox("Scale artwork to match", &dlg);
	scaleArtwork->setChecked(true);
	form->addRow("", scaleArtwork);

	const double aspect = vb.width() / vb.height();
	QObject::connect(wSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, [=](double v) {
		if (!lock->isChecked()) {
			return;
		}
		QSignalBlocker b(*hSpin);
		hSpin->setValue(v / aspect);
	});
	QObject::connect(hSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, [=](double v) {
		if (!lock->isChecked()) {
			return;
		}
		QSignalBlocker b(*wSpin);
		wSpin->setValue(v * aspect);
	});

	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
	form->addRow(buttons);
	QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
	QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

	if (dlg.exec() != QDialog::Accepted) {
		return;
	}

	const double newW = wSpin->value();
	const double newH = hSpin->value();
	if (newW <= 0.0 || newH <= 0.0) {
		return;
	}

	laserapp::SvgDocument before = *structuredDoc_;
	laserapp::SvgDocument after = *structuredDoc_;

	const double sx = newW / vb.width();
	const double sy = newH / vb.height();
	if (scaleArtwork->isChecked() && (sx != 1.0 || sy != 1.0)) {
		const QPointF c = vb.center();
		QTransform t;
		t.translate(c.x(), c.y());
		t.scale(sx, sy);
		t.translate(-c.x(), -c.y());
		applyGlobalTransformToDocument(after, t);
	}

	after.width = QString::number(newW, 'f', 3) + "mm";
	after.height = QString::number(newH, 'f', 3) + "mm";
	after.viewBox = QString("%1 %2 %3 %4")
				 .arg(QString::number(vb.x(), 'f', 3))
				 .arg(QString::number(vb.y(), 'f', 3))
				 .arg(QString::number(newW, 'f', 3))
				 .arg(QString::number(newH, 'f', 3));

	undoStack_.push(new ReplaceDocumentCommand(this, "Resize Document", before, after));
	updateWorkspaceStatus();
	statusBar()->showMessage("Document resized.", 2000);
}

void MainWindow::rotateSelection() {
	if (!structuredDoc_.has_value() || !preview_->isStructuredMode()) {
		statusBar()->showMessage("Rotate requires structured edit (simple SVG).", 2500);
		return;
	}
	const QVector<int> selected = preview_->selectedShapeIndices();
	if (selected.isEmpty()) {
		statusBar()->showMessage("Select one or more shapes first.", 2000);
		return;
	}

	QRectF bounds;
	if (!selectionBounds(selected, bounds)) {
		statusBar()->showMessage("Selection has no measurable bounds.", 2500);
		return;
	}

	QDialog dlg(this);
	dlg.setWindowTitle("Rotate Selection");
	auto *form = new QFormLayout(&dlg);
	form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

	auto *angle = new QDoubleSpinBox(&dlg);
	angle->setDecimals(2);
	angle->setRange(-3600.0, 3600.0);
	angle->setValue(0.0);
	angle->setSuffix(" deg");
	form->addRow("Angle", angle);

	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
	form->addRow(buttons);
	QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
	QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

	if (dlg.exec() != QDialog::Accepted) {
		return;
	}

	const double a = angle->value();
	if (a == 0.0) {
		return;
	}

	laserapp::SvgDocument before = *structuredDoc_;
	laserapp::SvgDocument after = *structuredDoc_;

	const QPointF c = bounds.center();
	QTransform t;
	t.translate(c.x(), c.y());
	t.rotate(a);
	t.translate(-c.x(), -c.y());

	for (int idx : selected) {
		if (idx < 0 || idx >= after.shapes.size()) {
			continue;
		}
		applyTransformToShape(after.shapes[idx], t);
	}

	undoStack_.push(new ReplaceDocumentCommand(this, "Rotate Selection", before, after));
	statusBar()->showMessage("Selection rotated.", 2000);
}

void MainWindow::rotateSelectionByDegrees(double degrees, const QString &label) {
	if (!structuredDoc_.has_value() || !preview_->isStructuredMode()) {
		statusBar()->showMessage("Rotate requires structured edit (simple SVG).", 2500);
		return;
	}
	const QVector<int> selected = preview_->selectedShapeIndices();
	if (selected.isEmpty()) {
		statusBar()->showMessage("Select one or more shapes first.", 2000);
		return;
	}
	QRectF bounds;
	if (!selectionBounds(selected, bounds)) {
		statusBar()->showMessage("Selection has no measurable bounds.", 2500);
		return;
	}
	if (degrees == 0.0) {
		return;
	}
	laserapp::SvgDocument before = *structuredDoc_;
	laserapp::SvgDocument after = *structuredDoc_;
	const QPointF c = bounds.center();
	QTransform t;
	t.translate(c.x(), c.y());
	t.rotate(degrees);
	t.translate(-c.x(), -c.y());
	for (int idx : selected) {
		if (idx < 0 || idx >= after.shapes.size()) {
			continue;
		}
		applyTransformToShape(after.shapes[idx], t);
	}
	undoStack_.push(new ReplaceDocumentCommand(this, label, before, after));
	statusBar()->showMessage(label + ".", 2000);
}

void MainWindow::flipSelection(bool horizontal, const QString &label) {
	if (!structuredDoc_.has_value() || !preview_ || !preview_->isStructuredMode()) {
		statusBar()->showMessage("Flip requires structured edit (simple SVG).", 2500);
		return;
	}
	QVector<int> selected = preview_->selectedShapeIndices();
	if (selected.isEmpty()) {
		statusBar()->showMessage("Select one or more shapes first.", 2000);
		return;
	}
	QRectF bounds;
	if (!selectionBounds(selected, bounds)) {
		statusBar()->showMessage("Selection has no measurable bounds.", 2500);
		return;
	}
	const QPointF pivot = pivotPointForRect(bounds, currentFlipPivot());
	QTransform t;
	t.translate(pivot.x(), pivot.y());
	t.scale(horizontal ? -1.0 : 1.0, horizontal ? 1.0 : -1.0);
	t.translate(-pivot.x(), -pivot.y());
	if (currentFlipMode() == FlipMode::Transform) {
		commitSelectionTransform(selected, t, label);
		statusBar()->showMessage(label + ".", 2000);
		return;
	}

	// Bake flips into geometry for normal vector shapes.
	// This avoids negative-scale item transforms which can cause rendering/selection oddities.
	laserapp::SvgDocument before = *structuredDoc_;
	laserapp::SvgDocument after = *structuredDoc_;
	for (int idx : selected) {
		if (idx < 0 || idx >= after.shapes.size()) {
			continue;
		}
		const auto type = before.shapes[idx].type;
		if (type == laserapp::SvgShapeType::Image) {
			applyTransformToShape(after.shapes[idx], t);
			continue;
		}
		if (type == laserapp::SvgShapeType::Text) {
			QPainterPath outlineLocal = textShapeToOutlineLocalPath(before.shapes[idx]);
			if (outlineLocal.isEmpty()) {
				// If we can't outline the text, fall back to transform-based flip.
				applyTransformToShape(after.shapes[idx], t);
				continue;
			}
			// Map local text outline into scene using SvgShape semantics: scene = Translate * Transform * local.
			const auto &src = before.shapes[idx];
			const QTransform m = QTransform::fromTranslate(src.translate.x(), src.translate.y()) * src.transform;
			QPainterPath scenePath = m.map(outlineLocal);
			scenePath = t.map(scenePath);
			if (scenePath.isEmpty()) {
				applyTransformToShape(after.shapes[idx], t);
				continue;
			}
			laserapp::SvgShape s = after.shapes[idx];
			s.type = laserapp::SvgShapeType::Path;
			s.path = scenePath;
			s.path.setFillRule(s.style.fillRule);
			s.points.clear();
			s.translate = QPointF(0, 0);
			s.transform = QTransform();
			// Clear text-only fields.
			s.text.clear();
			s.fontFamily.clear();
			s.fontSize = 0.0;
			s.textArcRadius = 0.0;
			s.hasTextArcCenter = false;
			s.textArcCenter = QPointF(0, 0);
			// Clear other geometry fields that no longer apply.
			s.rect = QRectF();
			s.p1 = QPointF(0, 0);
			s.p2 = QPointF(0, 0);
			after.shapes[idx] = s;
			continue;
		}
		QPainterPath scenePath = shapeToScenePath(before.shapes[idx]);
		if (scenePath.isEmpty()) {
			// Best-effort fallback: keep transform-based flip.
			applyTransformToShape(after.shapes[idx], t);
			continue;
		}
		scenePath = t.map(scenePath);
		if (scenePath.isEmpty()) {
			applyTransformToShape(after.shapes[idx], t);
			continue;
		}
		laserapp::SvgShape s = after.shapes[idx];
		s.type = laserapp::SvgShapeType::Path;
		s.path = scenePath;
		s.path.setFillRule(s.style.fillRule);
		s.points.clear();
		s.translate = QPointF(0, 0);
		s.transform = QTransform();
		// Clear geometry fields that no longer apply.
		s.rect = QRectF();
		s.p1 = QPointF(0, 0);
		s.p2 = QPointF(0, 0);
		s.text.clear();
		s.textArcRadius = 0.0;
		s.hasTextArcCenter = false;
		s.textArcCenter = QPointF(0, 0);
		after.shapes[idx] = s;
	}
	pendingReselectIndices_ = selected;
	undoStack_.push(new ReplaceDocumentCommand(this, label, before, after));
	statusBar()->showMessage(label + ".", 2000);
}

void MainWindow::tileAndRepeatSelection() {
	if (!structuredDoc_.has_value() || !preview_ || !preview_->isStructuredMode()) {
		statusBar()->showMessage("Tile & Repeat requires structured edit (simple SVG).", 2500);
		return;
	}
	QVector<int> selected = preview_->selectedShapeIndices();
	if (selected.isEmpty()) {
		statusBar()->showMessage("Select one or more shapes first.", 2000);
		return;
	}
	std::sort(selected.begin(), selected.end());
	selected.erase(std::unique(selected.begin(), selected.end()), selected.end());
	QRectF bounds;
	if (!selectionBounds(selected, bounds)) {
		statusBar()->showMessage("Selection has no measurable bounds.", 2500);
		return;
	}

	QDialog dlg(this);
	dlg.setWindowTitle("Tile & Repeat");
	auto *outer = new QVBoxLayout(&dlg);
	auto *form = new QFormLayout();
	outer->addLayout(form);
	auto *cols = new QSpinBox(&dlg);
	cols->setRange(1, 1000);
	cols->setValue(2);
	form->addRow("Columns:", cols);
	auto *rows = new QSpinBox(&dlg);
	rows->setRange(1, 1000);
	rows->setValue(2);
	form->addRow("Rows:", rows);
	auto *gapX = new QDoubleSpinBox(&dlg);
	gapX->setDecimals(3);
	gapX->setRange(0.0, 100000.0);
	gapX->setSuffix(" mm");
	gapX->setValue(1.0);
	form->addRow("Gap X:", gapX);

	auto *gapY = new QDoubleSpinBox(&dlg);
	gapY->setDecimals(3);
	gapY->setRange(0.0, 100000.0);
	gapY->setSuffix(" mm");
	gapY->setValue(1.0);
	form->addRow("Gap Y:", gapY);

	auto *offsetX = new QDoubleSpinBox(&dlg);
	offsetX->setDecimals(3);
	offsetX->setRange(-100000.0, 100000.0);
	offsetX->setSuffix(" mm");
	offsetX->setValue(0.0);
	offsetX->setToolTip("Extra X shift per row (stagger). Each row adds this offset.");
	form->addRow("Offset X / row:", offsetX);

	auto *offsetY = new QDoubleSpinBox(&dlg);
	offsetY->setDecimals(3);
	offsetY->setRange(-100000.0, 100000.0);
	offsetY->setSuffix(" mm");
	offsetY->setValue(0.0);
	offsetY->setToolTip("Extra Y shift per column (stagger). Each column adds this offset.");
	form->addRow("Offset Y / col:", offsetY);

	auto *alternateOffsets = new QCheckBox("Alternate (brick) offsets", &dlg);
	alternateOffsets->setChecked(false);
	alternateOffsets->setToolTip("When enabled, offsets apply only on every other row/column (brick pattern).\nWhen disabled, offsets accumulate each row/column.");
	form->addRow(QString(), alternateOffsets);

	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
	outer->addWidget(buttons);
	connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

	if (dlg.exec() != QDialog::Accepted) {
		return;
	}

	const int c = cols->value();
	const int r = rows->value();
	if (c <= 0 || r <= 0 || (c == 1 && r == 1)) {
		return;
	}
	const double gx = gapX->value();
	const double gy = gapY->value();
	const double ox = offsetX->value();
	const double oy = offsetY->value();
	const double stepX = bounds.width() + gx;
	const double stepY = bounds.height() + gy;
	const bool brick = alternateOffsets->isChecked();
	if (!(stepX > 0.0) || !(stepY > 0.0)) {
		statusBar()->showMessage("Tile & Repeat: invalid spacing.", 2500);
		return;
	}

	laserapp::SvgDocument before = *structuredDoc_;
	laserapp::SvgDocument after = *structuredDoc_;
	// Compute max existing group id so we can allocate unique ids for each tiled instance.
	int maxGid = 0;
	for (const auto &s : after.shapes) {
		maxGid = qMax(maxGid, s.groupId);
	}

	QVector<int> reselect = selected;
	for (int yy = 0; yy < r; ++yy) {
		for (int xx = 0; xx < c; ++xx) {
			if (xx == 0 && yy == 0) {
				continue; // original stays
			}
			QHash<int, int> gidMap;
			const int rowFactor = brick ? (yy & 1) : yy;
			const int colFactor = brick ? (xx & 1) : xx;
			const double dx = stepX * xx + ox * rowFactor;
			const double dy = stepY * yy + oy * colFactor;
			QTransform offset = QTransform::fromTranslate(dx, dy);
			for (int idx : selected) {
				if (idx < 0 || idx >= before.shapes.size()) continue;
				laserapp::SvgShape s = before.shapes[idx];
				if (s.groupId > 0) {
					if (!gidMap.contains(s.groupId)) {
						gidMap.insert(s.groupId, ++maxGid);
					}
					s.groupId = gidMap.value(s.groupId);
				}
				applyTransformToShape(s, offset);
				after.shapes.push_back(std::move(s));
				reselect.push_back(after.shapes.size() - 1);
			}
		}
	}

	pendingReselectIndices_ = reselect;
	undoStack_.push(new ReplaceDocumentCommand(this, "Tile & Repeat", before, after));
	statusBar()->showMessage("Tile & Repeat applied.", 2000);
}

void MainWindow::createTestGridSelection() {
	if (!structuredDoc_.has_value() || !preview_ || !preview_->isStructuredMode()) {
		statusBar()->showMessage("Array tool requires structured edit (simple SVG).", 2500);
		return;
	}
	QVector<int> selected = preview_->selectedShapeIndices();
	if (selected.isEmpty()) {
		statusBar()->showMessage("Select one or more shapes first.", 2000);
		return;
	}
	std::sort(selected.begin(), selected.end());
	selected.erase(std::unique(selected.begin(), selected.end()), selected.end());

	QRectF bounds;
	if (!selectionBounds(selected, bounds)) {
		statusBar()->showMessage("Selection has no measurable bounds.", 2500);
		return;
	}

	const int layerCount = structuredDoc_->layers.size();
	if (layerCount <= 0) {
		statusBar()->showMessage("Array: document has no layers.", 2500);
		return;
	}
	const int baseLayerIndex = std::clamp(structuredDoc_->shapes[selected.front()].layerIndex, 0, layerCount - 1);
	for (int idx : selected) {
		if (idx < 0 || idx >= structuredDoc_->shapes.size()) continue;
		if (structuredDoc_->shapes[idx].layerIndex != baseLayerIndex) {
			statusBar()->showMessage("Array: selection must be on a single layer.", 3500);
			return;
		}
	}
	const laserapp::SvgLayer baseLayer = structuredDoc_->layers.value(baseLayerIndex);

	QDialog dlg(this);
	dlg.setWindowTitle("Create Array");
	auto *outer = new QVBoxLayout(&dlg);

	// Live preview for array creation while editing parameters.
	auto *arrayPreviewOwner = new QObject(&dlg);
	const laserapp::SvgDocument previewDoc = *structuredDoc_;
	const QVector<int> previewSel = selected;
	const QRectF previewBounds = bounds;
	auto updateArrayPreview = [&](int modeIndex,
						 int colsCount, int rowsCount, double gapXmm, double gapYmm, double brickOffsetMm, bool brickEveryOther,
							 int circCount, double circAngleDeg, double circRadiusMm, double circGapMm, bool circRotate,
							 double circOffsetRadiusMm, double circOffsetAngleDeg, bool circAlternateOffsets) {
		if (!preview_ || !preview_->isStructuredMode()) {
			return;
		}
		QPainterPath acc;
		if (modeIndex == 0) {
			// Linear grid
			if (colsCount <= 0 || rowsCount <= 0 || (colsCount == 1 && rowsCount == 1)) {
				preview_->clearExternalPreview(arrayPreviewOwner, QStringLiteral("array"));
				return;
			}
			const double stepX = previewBounds.width() + gapXmm;
			const double stepY = previewBounds.height() + gapYmm;
			if (!(stepX > 0.0) || !(stepY > 0.0)) {
				preview_->clearExternalPreview(arrayPreviewOwner, QStringLiteral("array"));
				return;
			}
			for (int yy = 0; yy < rowsCount; ++yy) {
				for (int xx = 0; xx < colsCount; ++xx) {
					if (xx == 0 && yy == 0) continue;
					double dx = stepX * xx;
					double dy = stepY * yy;
					if (brickEveryOther && (yy & 1)) {
						dx += brickOffsetMm;
					}
					const QTransform xf = QTransform::fromTranslate(dx, dy);
					for (int idx : previewSel) {
						if (idx < 0 || idx >= previewDoc.shapes.size()) continue;
						laserapp::SvgShape s = previewDoc.shapes[idx];
						applyTransformToShape(s, xf);
						const QPainterPath p = shapeToScenePath(s);
						if (!p.isEmpty()) acc.addPath(p);
					}
				}
			}
		} else {
			// Circular / radial
			if (circCount < 2) {
				preview_->clearExternalPreview(arrayPreviewOwner, QStringLiteral("array"));
				return;
			}
			const QPointF selCenter = previewBounds.center();
			const double angleStep = (circCount > 1) ? (circAngleDeg / (circCount - 1)) : 0.0;
			const double angleStepRad = angleStep * M_PI / 180.0;
			const double shapeRadius = 0.5 * std::max(previewBounds.width(), previewBounds.height());
			const double minCenterDist = 2.0 * shapeRadius + circGapMm;
			const double minRadius = (std::abs(angleStepRad) > 1e-12)
				? (minCenterDist / (2.0 * std::sin(std::abs(angleStepRad) / 2.0)))
				: circRadiusMm;
			for (int i = 1; i < circCount; ++i) {
				double angleDeg = i * angleStep;
				double radiusVal = std::max(circRadiusMm, minRadius);

				if (circOffsetAngleDeg != 0.0 && (!circAlternateOffsets || (i % 2 == 1))) {
					angleDeg += circOffsetAngleDeg * i;
				}
				if (circOffsetRadiusMm != 0.0 && (!circAlternateOffsets || (i % 2 == 1))) {
					radiusVal += circOffsetRadiusMm * i;
				}

				const double angleRad = angleDeg * M_PI / 180.0;
				for (int idx : previewSel) {
					if (idx < 0 || idx >= previewDoc.shapes.size()) continue;
					const laserapp::SvgShape &original = previewDoc.shapes[idx];
					laserapp::SvgShape copy = original;

					const QRectF origBounds = shapeToScenePath(original).boundingRect();
					const QPointF origCenter = origBounds.center();
					const QPointF offset = origCenter - selCenter;
					const double newX = offset.x() * std::cos(angleRad) - offset.y() * std::sin(angleRad);
					const double newY = offset.x() * std::sin(angleRad) + offset.y() * std::cos(angleRad);
					const QPointF newCenter = selCenter + QPointF(
						newX + radiusVal * std::cos(angleRad),
						newY + radiusVal * std::sin(angleRad));
					const QPointF delta = newCenter - origCenter;
					copy.translate = original.translate + delta;
					if (circRotate) {
						QTransform rotation;
						rotation.rotateRadians(angleRad);
						copy.transform = rotation * original.transform;
					}
					const QPainterPath p = shapeToScenePath(copy);
					if (!p.isEmpty()) acc.addPath(p);
				}
			}
		}

		if (acc.isEmpty()) {
			preview_->clearExternalPreview(arrayPreviewOwner, QStringLiteral("array"));
			return;
		}
		QColor previewColor = palette().color(QPalette::Highlight);
		previewColor.setAlpha(210);
		preview_->setExternalPreview(arrayPreviewOwner, QStringLiteral("array"), QVector<QPainterPath>{acc}, QVector<QColor>{previewColor}, false);
	};

	// Mode selector
	auto *modeCombo = new QComboBox(&dlg);
	modeCombo->addItem("Linear (Grid)");
	modeCombo->addItem("Circular (Radial)");
	auto *modeForm = new QFormLayout();
	outer->addLayout(modeForm);
	modeForm->addRow("Array Type:", modeCombo);

	// Stacked widget for linear/circular options
	auto *stackedWidget = new QStackedWidget(&dlg);
	outer->addWidget(stackedWidget);

	// LINEAR PAGE
	auto *linearPage = new QWidget(&dlg);
	auto *linearWidget = new QWidget(&dlg);
	auto *form = new QFormLayout(linearPage);
	stackedWidget->addWidget(linearPage);

	auto *cols = new QSpinBox(&dlg);
	cols->setRange(1, 50);
	cols->setValue(5);
	form->addRow("Columns:", cols);

	auto *rows = new QSpinBox(&dlg);
	rows->setRange(1, 50);
	rows->setValue(5);
	form->addRow("Rows:", rows);

	auto *gapX = new QDoubleSpinBox(&dlg);
	gapX->setDecimals(3);
	gapX->setRange(0.0, 100000.0);
	gapX->setSuffix(" mm");
	gapX->setValue(5.0);
	form->addRow("Gap X:", gapX);

	auto *gapY = new QDoubleSpinBox(&dlg);
	gapY->setDecimals(3);
	gapY->setRange(0.0, 100000.0);
	gapY->setSuffix(" mm");
	gapY->setValue(5.0);
	form->addRow("Gap Y:", gapY);

	// Brick/offset options for linear grids
	auto *brickOffset = new QDoubleSpinBox(&dlg);
	brickOffset->setDecimals(3);
	brickOffset->setRange(-100000.0, 100000.0);
	brickOffset->setSuffix(" mm");
	brickOffset->setValue(0.0);
	brickOffset->setToolTip("Extra X offset applied to every other row (brick pattern). Negative values offset left.");
	form->addRow("Row offset (brick):", brickOffset);

	auto *brickEveryOther = new QCheckBox("Apply offset on odd rows (brick)", &dlg);
	brickEveryOther->setChecked(true);
	brickEveryOther->setToolTip("When checked, the row offset is applied to rows 1,3,5,... to create a brick pattern.");
	form->addRow(QString(), brickEveryOther);

	auto *speedStart = new QDoubleSpinBox(&dlg);
	speedStart->setDecimals(1);
	speedStart->setRange(1.0, 50000.0);
	speedStart->setSuffix(" mm/min");
	speedStart->setValue(std::max(1.0, baseLayer.feedRateMmPerMin));
	speedStart->setToolTip("Speed varies across columns: start + step * column");
	form->addRow("Speed start:", speedStart);

	auto *speedStep = new QDoubleSpinBox(&dlg);
	speedStep->setDecimals(1);
	speedStep->setRange(-50000.0, 50000.0);
	speedStep->setSuffix(" mm/min");
	speedStep->setValue(100.0);
	form->addRow("Speed step / col:", speedStep);

	auto *powerStart = new QSpinBox(&dlg);
	powerStart->setRange(0, 100000);
	powerStart->setValue(std::max(0, baseLayer.powerS));
	powerStart->setToolTip("Power varies down rows: start + step * row");
	form->addRow("Power start (S):", powerStart);

	auto *powerStep = new QSpinBox(&dlg);
	powerStep->setRange(-100000, 100000);
	powerStep->setValue(10);
	form->addRow("Power step / row (S):", powerStep);

	auto *simpleCheck = new QCheckBox("Simple mode (all copies on same layer, no power/speed variation)", &dlg);
	simpleCheck->setChecked(false);
	outer->addWidget(simpleCheck);

	auto *note = new QLabel("<b>Test Grid Mode:</b> Creates one new layer per position with varying power/speed for material testing.", &dlg);
	note->setWordWrap(true);
	outer->addWidget(note);

	// CIRCULAR PAGE
	auto *circularPage = new QWidget(&dlg);
	auto *circForm = new QFormLayout(circularPage);

	auto *circCount = new QSpinBox(&dlg);
	circCount->setRange(2, 100);
	circCount->setValue(8);
	circCount->setToolTip("Number of copies including original");
	circForm->addRow("Count:", circCount);

	auto *circAngle = new QDoubleSpinBox(&dlg);
	circAngle->setDecimals(1);
	circAngle->setRange(-720.0, 720.0);
	circAngle->setSuffix("°");
	circAngle->setValue(360.0);
	circAngle->setToolTip("Total angle to sweep (360° for full circle)");
	circForm->addRow("Angle:", circAngle);

	auto *circRadius = new QDoubleSpinBox(&dlg);
	circRadius->setDecimals(3);
	circRadius->setRange(0.0, 10000.0);
	circRadius->setSuffix(" mm");
	circRadius->setValue(50.0);
	circRadius->setToolTip("Radius from selection center");
	circForm->addRow("Radius:", circRadius);

	auto *circGap = new QDoubleSpinBox(&dlg);
	circGap->setDecimals(3);
	circGap->setRange(0.0, 10000.0);
	circGap->setSuffix(" mm");
	circGap->setValue(0.0);
	circGap->setToolTip("Desired gap between adjacent copies along the ring");
	circForm->addRow("Gap between copies:", circGap);

	auto *circRotate = new QCheckBox("Rotate around center", &dlg);
	circRotate->setChecked(false);
	circRotate->setToolTip("If checked, shapes rotate as they orbit");
	circForm->addRow(circRotate);

	// Offset controls for circular arrays
	auto *circOffsetRadius = new QDoubleSpinBox(&dlg);
	circOffsetRadius->setDecimals(3);
	circOffsetRadius->setRange(-100000.0, 100000.0);
	circOffsetRadius->setSuffix(" mm");
	circOffsetRadius->setValue(0.0);
	circOffsetRadius->setToolTip("Extra radius shift per ring position (radial stagger).");
	circForm->addRow("Offset Radius / ring:", circOffsetRadius);

	auto *circOffsetAngle = new QDoubleSpinBox(&dlg);
	circOffsetAngle->setDecimals(1);
	circOffsetAngle->setRange(-360.0, 360.0);
	circOffsetAngle->setSuffix(" °");
	circOffsetAngle->setValue(0.0);
	circOffsetAngle->setToolTip("Extra angle shift per position (angular stagger).");
	circForm->addRow("Offset Angle / position:", circOffsetAngle);

	auto *circAlternateOffsets = new QCheckBox("Alternate (zigzag) offsets", &dlg);
	circAlternateOffsets->setChecked(false);
	circAlternateOffsets->setToolTip("When enabled, offsets apply only on every other position (zigzag pattern).\nWhen disabled, offsets accumulate each position.");
	circForm->addRow(QString(), circAlternateOffsets);

	stackedWidget->addWidget(circularPage);

	// Connect mode selector to stacked widget
	QObject::connect(modeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), stackedWidget, &QStackedWidget::setCurrentIndex);
	stackedWidget->setCurrentIndex(0);

	auto updateUI = [=]() {
		const bool simple = simpleCheck->isChecked();
		speedStart->setEnabled(!simple);
		speedStep->setEnabled(!simple);
		powerStart->setEnabled(!simple);
		powerStep->setEnabled(!simple);
		note->setVisible(!simple);
	};
	QObject::connect(simpleCheck, &QCheckBox::toggled, updateUI);
	updateUI();

	auto updateLivePreviewFromUi = [=]() {
		updateArrayPreview(
			modeCombo->currentIndex(),
			cols->value(), rows->value(), gapX->value(), gapY->value(), brickOffset->value(), brickEveryOther->isChecked(),
			circCount->value(), circAngle->value(), circRadius->value(), circGap->value(), circRotate->isChecked(),
			circOffsetRadius->value(), circOffsetAngle->value(), circAlternateOffsets->isChecked());
	};

	QObject::connect(modeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), &dlg, updateLivePreviewFromUi);
	QObject::connect(cols, QOverload<int>::of(&QSpinBox::valueChanged), &dlg, updateLivePreviewFromUi);
	QObject::connect(rows, QOverload<int>::of(&QSpinBox::valueChanged), &dlg, updateLivePreviewFromUi);
	QObject::connect(gapX, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, updateLivePreviewFromUi);
	QObject::connect(gapY, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, updateLivePreviewFromUi);
	QObject::connect(brickOffset, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, updateLivePreviewFromUi);
	QObject::connect(brickEveryOther, &QCheckBox::toggled, &dlg, updateLivePreviewFromUi);
	QObject::connect(circCount, QOverload<int>::of(&QSpinBox::valueChanged), &dlg, updateLivePreviewFromUi);
	QObject::connect(circAngle, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, updateLivePreviewFromUi);
	QObject::connect(circRadius, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, updateLivePreviewFromUi);
	QObject::connect(circGap, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, updateLivePreviewFromUi);
	QObject::connect(circRotate, &QCheckBox::toggled, &dlg, updateLivePreviewFromUi);
	QObject::connect(circOffsetRadius, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, updateLivePreviewFromUi);
	QObject::connect(circOffsetAngle, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, updateLivePreviewFromUi);
	QObject::connect(circAlternateOffsets, &QCheckBox::toggled, &dlg, updateLivePreviewFromUi);
	QObject::connect(simpleCheck, &QCheckBox::toggled, &dlg, updateLivePreviewFromUi);
	updateLivePreviewFromUi();

	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
	outer->addWidget(buttons);
	QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
	QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

	if (dlg.exec() != QDialog::Accepted) {
		return;
	}

	const bool isLinearMode = (modeCombo->currentIndex() == 0);
	const int c = cols->value();
	const int r = rows->value();
	const double brickOffsetVal = brickOffset->value();
	const bool brickEveryOtherVal = brickEveryOther->isChecked();
	const int circCountVal = circCount->value();
	const double circAngleVal = circAngle->value();
	const double circRadiusVal = circRadius->value();
	const double circGapVal = circGap->value();
	const bool circRotateVal = circRotate->isChecked();
	const double circOffsetRadiusVal = circOffsetRadius->value();
	const double circOffsetAngleVal = circOffsetAngle->value();
	const bool circAlternateVal = circAlternateOffsets->isChecked();

	if (isLinearMode) {
		if (c <= 0 || r <= 0) {
			return;
		}
		if (c == 1 && r == 1) {
			statusBar()->showMessage("Array: grid is 1×1; nothing to do.", 2500);
			return;
		}
	} else {
		if (circCountVal < 2) {
			statusBar()->showMessage("Circular array needs at least 2 copies.", 2500);
			return;
		}
	}

	double stepX = 0, stepY = 0;
	if (isLinearMode) {
		const double gx = gapX->value();
		const double gy = gapY->value();
		stepX = bounds.width() + gx;
		stepY = bounds.height() + gy;
		if (!(stepX > 0.0) || !(stepY > 0.0)) {
			statusBar()->showMessage("Array: invalid spacing.", 2500);
			return;
		}
	}

	const bool isSimple = simpleCheck->isChecked();
	const double s0 = speedStart->value();
	const double ds = speedStep->value();
	const int p0 = powerStart->value();
	const int dp = powerStep->value();

	laserapp::SvgDocument before = *structuredDoc_;
	laserapp::SvgDocument after = *structuredDoc_;

	// Compute max existing group id so we can allocate unique ids for each instance.
	int maxGid = 0;
	for (const auto &s : after.shapes) {
		maxGid = qMax(maxGid, s.groupId);
	}

	QVector<int> reselect;
	reselect.reserve(selected.size() * c * r);

	// Compute center point of selection for circular arrays
	const QPointF selCenter = bounds.center();

	if (isSimple) {
		if (isLinearMode) {
			// Simple linear grid: all copies stay on original layer
			for (int idx : selected) {
				if (idx < 0 || idx >= after.shapes.size()) continue;
				reselect.push_back(idx);
			}
			for (int yy = 0; yy < r; ++yy) {
				for (int xx = 0; xx < c; ++xx) {
					if (xx == 0 && yy == 0) continue;
					QHash<int, int> gidMap;
					double dx = stepX * xx;
					double dy = stepY * yy;
					if (brickEveryOtherVal && (yy & 1)) {
						dx += brickOffsetVal;
					}
					const QTransform offset = QTransform::fromTranslate(dx, dy);
					for (int idx : selected) {
						if (idx < 0 || idx >= before.shapes.size()) continue;
						laserapp::SvgShape s = before.shapes[idx];
						if (s.groupId > 0) {
							if (!gidMap.contains(s.groupId)) {
								gidMap.insert(s.groupId, ++maxGid);
							}
							s.groupId = gidMap.value(s.groupId);
						}
						applyTransformToShape(s, offset);
						after.shapes.push_back(std::move(s));
						reselect.push_back(after.shapes.size() - 1);
					}
				}
			}
		} else {
			// Simple circular array mode
			for (int idx : selected) {
				if (idx < 0 || idx >= after.shapes.size()) continue;
				reselect.push_back(idx);
			}
			const double angleStep = (circCountVal > 1) ? (circAngleVal / (circCountVal - 1)) : 0.0;
			const double angleStepRad = angleStep * M_PI / 180.0;
			const double shapeRadius = 0.5 * std::max(bounds.width(), bounds.height());
			const double minCenterDist = 2.0 * shapeRadius + circGapVal;
			const double minRadius = (angleStepRad > 0.0) ? (minCenterDist / (2.0 * std::sin(angleStepRad / 2.0))) : circRadiusVal;
			for (int i = 1; i < circCountVal; ++i) { // Start at 1 to skip original
				double angleDeg = i * angleStep;
				double radiusVal = std::max(circRadiusVal, minRadius);

				// Apply offsets if enabled
				if (circOffsetAngleVal != 0.0 && (!circAlternateVal || i % 2 == 1)) {
					angleDeg += circOffsetAngleVal * i;
				}
				if (circOffsetRadiusVal != 0.0 && (!circAlternateVal || i % 2 == 1)) {
					radiusVal += circOffsetRadiusVal * i;
				}

				const double angleRad = angleDeg * M_PI / 180.0;
				for (int idx : selected) {
					if (idx < 0 || idx >= before.shapes.size()) continue;
					const laserapp::SvgShape &original = before.shapes[idx];
					laserapp::SvgShape copy = original;

					// Compute position offset from selection center
					const QRectF origBounds = shapeToScenePath(original).boundingRect();
					const QPointF origCenter = origBounds.center();
					const QPointF offset = origCenter - selCenter;

					// Rotate the offset around the selection center
					const double newX = offset.x() * std::cos(angleRad) - offset.y() * std::sin(angleRad);
					const double newY = offset.x() * std::sin(angleRad) + offset.y() * std::cos(angleRad);
					const QPointF newCenter = selCenter + QPointF(newX + radiusVal * std::cos(angleRad),
					                                                 newY + radiusVal * std::sin(angleRad));

					// Update translation to move shape to new position
					const QPointF delta = newCenter - origCenter;
					copy.translate = original.translate + delta;

					// Rotate shape if requested
					if (circRotateVal) {
						QTransform rotation;
						rotation.rotateRadians(angleRad);
						copy.transform = rotation * original.transform;
					}

					after.shapes.push_back(copy);
					reselect.push_back(after.shapes.size() - 1);
				}
			}
		}
	} else {
		if (!isLinearMode) {
			// Test grid circular with power/speed variations per ring
			const double angleStep = (circCountVal > 1) ? (circAngleVal / (circCountVal - 1)) : 0.0;
			const double angleStepRad = angleStep * M_PI / 180.0;
			const double shapeRadius = 0.5 * std::max(bounds.width(), bounds.height());
			const double minCenterDist = 2.0 * shapeRadius + circGapVal;
			const double minRadius = (angleStepRad > 0.0) ? (minCenterDist / (2.0 * std::sin(angleStepRad / 2.0))) : circRadiusVal;

			// Create a layer for each circular position (include original at index 0)
			QVector<int> ringLayerIndex;
			ringLayerIndex.reserve(circCountVal);
			for (int i = 0; i < circCountVal; ++i) {
				laserapp::SvgLayer layer = baseLayer;
				layer.feedRateMmPerMin = std::max(1.0, s0 + ds * i);
				layer.powerS = std::max(0, p0 + dp * i);
				layer.name = QStringLiteral("Test Ring %1  P%2  S%3")
						.arg(i + 1)
						.arg(layer.powerS)
						.arg(QString::number(layer.feedRateMmPerMin, 'f', 0));
				after.layers.push_back(layer);
				ringLayerIndex.push_back(after.layers.size() - 1);
			}

			for (int i = 1; i < circCountVal; ++i) { // Start at 1 to skip original
				double angleDeg = i * angleStep;
				double radiusVal = std::max(circRadiusVal, minRadius);

				// Apply offsets if enabled
				if (circOffsetAngleVal != 0.0 && (!circAlternateVal || i % 2 == 1)) {
					angleDeg += circOffsetAngleVal * i;
				}
				if (circOffsetRadiusVal != 0.0 && (!circAlternateVal || i % 2 == 1)) {
					radiusVal += circOffsetRadiusVal * i;
				}

				const double angleRad = angleDeg * M_PI / 180.0;

				// Calculate layer index for this ring position
				const int layerIdx = ringLayerIndex.value(i, ringLayerIndex.value(0, baseLayerIndex));

				for (int idx : selected) {
					if (idx < 0 || idx >= before.shapes.size()) continue;
					const laserapp::SvgShape &original = before.shapes[idx];
					laserapp::SvgShape copy = original;

					// Compute position offset from selection center
					const QRectF origBounds = shapeToScenePath(original).boundingRect();
					const QPointF origCenter = origBounds.center();
					const QPointF offset = origCenter - selCenter;

					// Rotate the offset around the selection center
					const double newX = offset.x() * std::cos(angleRad) - offset.y() * std::sin(angleRad);
					const double newY = offset.x() * std::sin(angleRad) + offset.y() * std::cos(angleRad);
					const QPointF newCenter = selCenter + QPointF(newX + radiusVal * std::cos(angleRad),
					                                                 newY + radiusVal * std::sin(angleRad));

					// Update translation to move shape to new position
					const QPointF delta = newCenter - origCenter;
					copy.translate = original.translate + delta;

					// Rotate shape if requested
					if (circRotateVal) {
						QTransform rotation;
						rotation.rotateRadians(angleRad);
						copy.transform = rotation * original.transform;
					}

					// Assign to its ring layer
					copy.layerIndex = layerIdx;

					after.shapes.push_back(copy);
					reselect.push_back(after.shapes.size() - 1);
				}
			}
		} else {
			// Test grid: create layer for each cell with varying power/speed
			QVector<int> cellLayerIndex;
			cellLayerIndex.reserve(c * r);
			for (int yy = 0; yy < r; ++yy) {
				for (int xx = 0; xx < c; ++xx) {
					laserapp::SvgLayer layer = baseLayer;
					layer.feedRateMmPerMin = std::max(1.0, s0 + ds * xx);
					layer.powerS = std::max(0, p0 + dp * yy);
					layer.name = QStringLiteral("Test %1,%2  P%3  S%4")
								 .arg(yy + 1)
								 .arg(xx + 1)
								 .arg(layer.powerS)
								 .arg(QString::number(layer.feedRateMmPerMin, 'f', 0));
					after.layers.push_back(layer);
					cellLayerIndex.push_back(after.layers.size() - 1);
				}
			}

			// Put original selection into the (0,0) cell's layer.
			const int layer00 = cellLayerIndex.front();
			for (int idx : selected) {
				if (idx < 0 || idx >= after.shapes.size()) continue;
				after.shapes[idx].layerIndex = layer00;
				reselect.push_back(idx);
			}

			// Create copies for the remaining cells.
			for (int yy = 0; yy < r; ++yy) {
				for (int xx = 0; xx < c; ++xx) {
					if (xx == 0 && yy == 0) continue;
					QHash<int, int> gidMap;
					double dx = stepX * xx;
					double dy = stepY * yy;
					if (brickEveryOtherVal && (yy & 1)) {
						dx += brickOffsetVal;
					}
					const QTransform offset = QTransform::fromTranslate(dx, dy);
					const int cellIdx = yy * c + xx;
					const int layerIdx = cellLayerIndex.value(cellIdx, layer00);
					for (int idx : selected) {
						if (idx < 0 || idx >= before.shapes.size()) continue;
						laserapp::SvgShape s = before.shapes[idx];
						s.layerIndex = layerIdx;
						if (s.groupId > 0) {
							if (!gidMap.contains(s.groupId)) {
								gidMap.insert(s.groupId, ++maxGid);
							}
							s.groupId = gidMap.value(s.groupId);
						}
						applyTransformToShape(s, offset);
						after.shapes.push_back(std::move(s));
						reselect.push_back(after.shapes.size() - 1);
					}
				}
			}
		}
	}

	pendingReselectIndices_ = reselect;
	const QString cmdName = isSimple ? (isLinearMode ? "Create Array" : "Create Circular Array")
		: (isLinearMode ? "Create Test Grid" : "Create Test Circular Array");
	undoStack_.push(new ReplaceDocumentCommand(this, cmdName, before, after));
	statusBar()->showMessage(cmdName + " completed.", 2500);
}

// ============================================================================
// Helper Functions
// ============================================================================

QPointF MainWindow::pivotPointForRect(const QRectF &r, PivotPoint p) {
	switch (p) {
		case PivotPoint::TopLeft:
			return r.topLeft();
		case PivotPoint::Top:
			return QPointF(r.center().x(), r.top());
		case PivotPoint::TopRight:
			return r.topRight();
		case PivotPoint::Left:
			return QPointF(r.left(), r.center().y());
		case PivotPoint::Center:
			return r.center();
		case PivotPoint::Right:
			return QPointF(r.right(), r.center().y());
		case PivotPoint::BottomLeft:
			return r.bottomLeft();
		case PivotPoint::Bottom:
			return QPointF(r.center().x(), r.bottom());
		case PivotPoint::BottomRight:
			return r.bottomRight();
	}
	return r.center();
}
QRectF MainWindow::documentBoundsInScene(const laserapp::SvgDocument &doc) const {

		QRectF bounds;

		bool any = false;

		for (const auto &s : doc.shapes) {

			if (!s.outputEnabled) continue;

			const QRectF b = shapeToScenePath(s).boundingRect();

			if (!b.isValid() || b.isEmpty()) {

				continue;

			}

			bounds = any ? (bounds | b) : b;

			any = true;

		}
		return bounds;
	}

void MainWindow::traceSelectedImage() {

		if (!structuredDoc_.has_value() || !preview_->isStructuredMode()) {

			statusBar()->showMessage("Trace requires structured edit (simple SVG).", 2500);

			return;

		}

		const QVector<int> selected = preview_->selectedShapeIndices();

		if (selected.size() != 1) {

			statusBar()->showMessage("Select exactly one image to trace.", 2500);

			return;

		}

		const int idx = selected[0];

		if (idx < 0 || idx >= structuredDoc_->shapes.size()) {

			return;

		}

		laserapp::SvgShape shape = structuredDoc_->shapes[idx];

		if (shape.type != laserapp::SvgShapeType::Image) {

			statusBar()->showMessage("Selected shape is not an image.", 2500);

			return;

		}



		QDialog dlg(this);

		dlg.setWindowTitle("Trace Image");

		auto *form = new QFormLayout(&dlg);

		form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);



		auto *modeCombo = new QComboBox(&dlg);

		modeCombo->addItem("Black / White", 0);

		modeCombo->addItem("Edge (Sobel)", 1);

		modeCombo->addItem("Multi-color", 2);

		modeCombo->setCurrentIndex(0);

		form->addRow("Mode", modeCombo);



		auto *thrRow = new QWidget(&dlg);

		auto *thrLayout = new QHBoxLayout(thrRow);

		thrLayout->setContentsMargins(0, 0, 0, 0);

		auto *thresholdSlider = new QSlider(Qt::Horizontal, thrRow);

		thresholdSlider->setRange(0, 255);

		thresholdSlider->setValue(128);

		auto *thresholdSpin = new QSpinBox(thrRow);

		thresholdSpin->setRange(0, 255);

		thresholdSpin->setValue(128);

		thrLayout->addWidget(thresholdSlider, 1);

		thrLayout->addWidget(thresholdSpin);

		form->addRow("Threshold", thrRow);

		QObject::connect(thresholdSlider, &QSlider::valueChanged, thresholdSpin, &QSpinBox::setValue);

		QObject::connect(thresholdSpin, QOverload<int>::of(&QSpinBox::valueChanged), thresholdSlider, &QSlider::setValue);



		auto *invert = new QCheckBox("Invert", &dlg);

		invert->setChecked(false);

		form->addRow("", invert);



		auto *autoThreshold = new QCheckBox("Auto threshold", &dlg);

		autoThreshold->setChecked(true);

		form->addRow("", autoThreshold);



		auto *despeckleSpin = new QSpinBox(&dlg);

		despeckleSpin->setRange(0, 500000);

		despeckleSpin->setValue(25);

		despeckleSpin->setToolTip("Remove small islands. 0 disables. Value is minimum component area in pixels.");

		form->addRow("Despeckle (min px)", despeckleSpin);



		auto *mcRow = new QWidget(&dlg);

		auto *mcLayout = new QHBoxLayout(mcRow);

		mcLayout->setContentsMargins(0, 0, 0, 0);

		auto *colorsSpin = new QSpinBox(mcRow);

		colorsSpin->setRange(2, 12);

		colorsSpin->setValue(4);

		auto *ignoreBackground = new QCheckBox("Ignore near-white", mcRow);

		ignoreBackground->setChecked(true);

		ignoreBackground->setToolTip("Skips near-white pixels when choosing colors and tracing.");

		mcLayout->addWidget(colorsSpin);

		mcLayout->addWidget(ignoreBackground);

		auto *previewEnabled = new QCheckBox("Live preview", &dlg);

		previewEnabled->setChecked(true);

		form->addRow("", previewEnabled);



		auto *previewOutline = new QCheckBox("Preview as outline", &dlg);

		previewOutline->setChecked(false);

		form->addRow("", previewOutline);



		auto *thinEdges = new QCheckBox("Thin edges", &dlg);

		thinEdges->setChecked(true);

		thinEdges->setToolTip("Reduce thick edge masks to a single-pixel outline (edge mode only).");

		form->addRow("", thinEdges);



		auto *edgeOutlineOnly = new QCheckBox("Edge outline only", &dlg);

		edgeOutlineOnly->setChecked(true);

		edgeOutlineOnly->setToolTip("Keep only the outer boundary of detected edges (edge mode only).");

		form->addRow("", edgeOutlineOnly);



		auto *previewQualityCombo = new QComboBox(&dlg);

		previewQualityCombo->addItem(QStringLiteral("Draft"), 400);

		previewQualityCombo->addItem(QStringLiteral("Balanced"), 800);

		previewQualityCombo->addItem(QStringLiteral("High"), 1200);

		previewQualityCombo->setCurrentIndex(1);

		previewQualityCombo->setToolTip(QStringLiteral("Preview resolution cap (higher = more detail, slower)"));

		form->addRow("Preview quality", previewQualityCombo);



		auto *simpRow = new QWidget(&dlg);

		auto *simpLayout = new QHBoxLayout(simpRow);

		simpLayout->setContentsMargins(0, 0, 0, 0);

		auto *simplifySlider = new QSlider(Qt::Horizontal, simpRow);

		// 0..1000 => 0.000..10.000mm

		simplifySlider->setRange(0, 1000);

		simplifySlider->setValue(25); // 0.25mm

		auto *simplifySpin = new QDoubleSpinBox(simpRow);

		simplifySpin->setRange(0.0, 10.0);

		simplifySpin->setDecimals(3);

		simplifySpin->setSingleStep(0.05);

		simplifySpin->setValue(0.25);

		simplifySpin->setSuffix(" mm");

		simpLayout->addWidget(simplifySlider, 1);

		simpLayout->addWidget(simplifySpin);

		form->addRow("Simplify", simpRow);

		QObject::connect(simplifySlider, &QSlider::valueChanged, &dlg, [simplifySpin](int v) {

			QSignalBlocker b(*simplifySpin);

			simplifySpin->setValue(double(v) / 100.0);

		});

		QObject::connect(simplifySpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, [simplifySlider](double v) {

			QSignalBlocker b(*simplifySlider);

			simplifySlider->setValue(int(std::lround(v * 100.0)));

		});



		auto *outerOnly = new QCheckBox("Outer shapes only", &dlg);

		outerOnly->setChecked(true);

		form->addRow("", outerOnly);



		auto *smoothRow = new QWidget(&dlg);

		auto *smoothLayout = new QHBoxLayout(smoothRow);

		smoothLayout->setContentsMargins(0, 0, 0, 0);

		auto *smoothSlider = new QSlider(Qt::Horizontal, smoothRow);

		// 0..150 => 0.00..1.50

		smoothSlider->setRange(0, 150);

		smoothSlider->setValue(100); // 1.00 = balanced (Potrace default)

		auto *smoothSpin = new QDoubleSpinBox(smoothRow);

		smoothSpin->setRange(0.0, 1.5);

		smoothSpin->setDecimals(2);

		smoothSpin->setSingleStep(0.05);

		smoothSpin->setValue(1.0);

		smoothSpin->setToolTip("Curve smoothness. 0=polygon (all corners), 1.0=balanced, 1.34+=fully smooth curves.");

		smoothLayout->addWidget(smoothSlider, 1);

		smoothLayout->addWidget(smoothSpin);

		form->addRow("Smooth curves", smoothRow);

		QObject::connect(smoothSlider, &QSlider::valueChanged, &dlg, [smoothSpin](int v) {

			QSignalBlocker b(*smoothSpin);

			smoothSpin->setValue(double(v) / 100.0);

		});

		QObject::connect(smoothSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, [smoothSlider](double v) {

			QSignalBlocker b(*smoothSlider);

			smoothSlider->setValue(int(std::lround(v * 100.0)));

		});



		auto *optimizeCurves = new QCheckBox("Optimize curves", &dlg);

		optimizeCurves->setChecked(true);

		optimizeCurves->setToolTip("Merge compatible adjacent curve segments to reduce node count.");

		form->addRow("", optimizeCurves);



		auto *offsetAfter = new QCheckBox("Offset traced outline", &dlg);

		offsetAfter->setChecked(false);

		form->addRow("", offsetAfter);



		auto *offsetDistRow = new QWidget(&dlg);

		auto *offsetDistLayout = new QHBoxLayout(offsetDistRow);

		offsetDistLayout->setContentsMargins(0, 0, 0, 0);

		auto *offsetDistSlider = new QSlider(Qt::Horizontal, offsetDistRow);

		// -50.0..50.0 mm in 0.1mm steps

		offsetDistSlider->setRange(-500, 500);

		offsetDistSlider->setValue(0);

		auto *offsetDistSpin = new QDoubleSpinBox(offsetDistRow);

		offsetDistSpin->setDecimals(3);

		offsetDistSpin->setRange(-50.0, 50.0);

		offsetDistSpin->setSingleStep(0.1);

		offsetDistSpin->setValue(0.0);

		offsetDistSpin->setSuffix(" mm");

		offsetDistLayout->addWidget(offsetDistSlider, 1);

		offsetDistLayout->addWidget(offsetDistSpin);

		form->addRow("Offset", offsetDistRow);

		QObject::connect(offsetDistSlider, &QSlider::valueChanged, &dlg, [offsetDistSpin](int v) {

			QSignalBlocker b(*offsetDistSpin);

			offsetDistSpin->setValue(double(v) / 10.0);

		});

		QObject::connect(offsetDistSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, [offsetDistSlider](double v) {

			QSignalBlocker b(*offsetDistSlider);

			offsetDistSlider->setValue(int(std::lround(v * 10.0)));

		});



		auto *cornerStyleCombo = new QComboBox(&dlg);

		cornerStyleCombo->addItems({"Miter", "Bevel", "Round"});

		form->addRow("Corners", cornerStyleCombo);



		auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);

		form->addRow(buttons);

		QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);

		QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);



		QImage src = loadImageFromHref(shape.href);

		src = applyImageCropIfEnabled(std::move(src), shape);

		if (src.isNull()) {

			QMessageBox::warning(this, "Trace Image", "Failed to load image for tracing.");

			preview_->clearExternalPreview(&dlg, QStringLiteral("trace"));

			return;

		}

		const QImage srcFull = src.convertToFormat(QImage::Format_ARGB32);

		if (srcFull.isNull() || srcFull.width() <= 1 || srcFull.height() <= 1) {

			QMessageBox::warning(this, "Trace Image", "Image is empty or too small to trace.");

			return;

		}



		const QRectF r = shape.rect.normalized();

		if (r.width() <= 0.0 || r.height() <= 0.0) {

			QMessageBox::warning(this, "Trace Image", "Image has non-positive SVG width/height.");

			return;

		}



		auto buildWorkingImage = [&](int maxDim) -> QImage {

			QImage img = srcFull;

			if (maxDim > 0 && (img.width() > maxDim || img.height() > maxDim)) {

				img = img.scaled(maxDim, maxDim, Qt::KeepAspectRatio, Qt::FastTransformation);

			}

			return img;

		};

		// Live preview plumbing. This vector always represents the *output* paths.

		QVector<QPainterPath> previewPaths;

		QVector<QColor> previewPathColors;

		auto buildTracePaths = [&](int maxDim, bool doPreview) {

			previewPaths.clear();

			previewPathColors.clear();

			const int capDim = maxDim;

			QImage img = buildWorkingImage(capDim);

			if (img.isNull() || img.width() <= 1 || img.height() <= 1) {

				if (doPreview) preview_->clearExternalPreview(&dlg, "trace");

				return;

			}

			const int w = img.width();

			const int h = img.height();

			QVector<quint8> inside;

			inside.resize(w * h);

			int thr = thresholdSpin->value();

			const bool inv = invert->isChecked();

			const int despeckleMinPx = despeckleSpin->value();

			const double simpMm = simplifySpin->value();

			const double curveSmoothness = smoothSpin->value();

			const bool curveOptimize = optimizeCurves->isChecked();

			const bool outerOnlyEnabled = outerOnly->isChecked();

			const bool offsetEnabled = offsetAfter->isChecked();

			const double offsetMm = offsetDistSpin->value();

			const int modeIndex = modeCombo->currentIndex();

			const bool edgeMode = (modeIndex == 1);

			const bool multiColor = (modeIndex == 2);

			const int numColors = colorsSpin->value();

			const bool ignoreBg = ignoreBackground->isChecked();

			const bool outlineOnly = previewOutline->isChecked();

			const bool doThinEdges = thinEdges->isChecked();

			const bool edgeOutline = edgeOutlineOnly->isChecked();

			CornerStyle cornerStyle = CornerStyle::Miter;

			switch (cornerStyleCombo->currentIndex()) {

				case 1: cornerStyle = CornerStyle::Bevel; break;

				case 2: cornerStyle = CornerStyle::Round; break;

				default: cornerStyle = CornerStyle::Miter; break;

			}



			auto despeckleMask = [&](QVector<quint8> &mask, int minAreaPx) {

				if (minAreaPx <= 0) return;

				QVector<qint32> comp;

				comp.resize(w * h);

				std::fill(comp.begin(), comp.end(), -1);

				QVector<int> q;

				q.reserve(4096);

				int nextId = 0;

				QVector<int> area;

				for (int y = 0; y < h; ++y) {

					for (int x = 0; x < w; ++x) {

						const int start = y * w + x;

						if (!mask[start] || comp[start] != -1) continue;

						q.clear();

						q.push_back(start);

						comp[start] = nextId;

						int a = 0;

						for (int qi = 0; qi < q.size(); ++qi) {

							const int p = q[qi];

							++a;

							const int px = p % w;

							const int py = p / w;

							for (int dy = -1; dy <= 1; ++dy) {

								for (int dx = -1; dx <= 1; ++dx) {

									if (dx == 0 && dy == 0) continue;

									const int nx = px + dx;

									const int ny = py + dy;

									if (nx < 0 || ny < 0 || nx >= w || ny >= h) continue;

									const int ni = ny * w + nx;

									if (!mask[ni] || comp[ni] != -1) continue;

									comp[ni] = nextId;

									q.push_back(ni);

								}

							}

						}

						area.push_back(a);

						++nextId;

					}

				}

				if (area.isEmpty()) return;

				for (int i = 0; i < w * h; ++i) {

					const int cid = comp[i];

					if (cid < 0) continue;

					if (area[cid] < minAreaPx) mask[i] = 0;

				}

			};



			auto traceMaskToPaths = [&](QVector<quint8> mask, const QColor &pathColor) {

				despeckleMask(mask, despeckleMinPx);

				auto inAt = [&](int x, int y) -> bool {

					if (x < 0 || y < 0 || x >= w || y >= h) {

						return false;

					}

					return mask[y * w + x] != 0;

				};



				struct Seg { quint64 a; quint64 b; };

				QVector<Seg> segments;

				segments.reserve((w - 1) * (h - 1));

				auto keyOf = [](int x2, int y2) -> quint64 {

					return (quint64(quint32(x2)) << 32) | quint32(y2);

				};

				auto addSeg = [&](int ax2, int ay2, int bx2, int by2) {

					Seg s{keyOf(ax2, ay2), keyOf(bx2, by2)};

					segments.push_back(s);

				};



				for (int y = 0; y < h - 1; ++y) {

					for (int x = 0; x < w - 1; ++x) {

						const bool a = inAt(x, y);

						const bool b = inAt(x + 1, y);

						const bool c = inAt(x + 1, y + 1);

						const bool d = inAt(x, y + 1);

						const int idx4 = (a ? 1 : 0) | (b ? 2 : 0) | (c ? 4 : 0) | (d ? 8 : 0);

						if (idx4 == 0 || idx4 == 15) {

							continue;

						}

						const int x2 = x * 2;

						const int y2 = y * 2;

						const int topx = x2 + 1;

						const int topy = y2;

						const int rightx = x2 + 2;

						const int righty = y2 + 1;

						const int botx = x2 + 1;

						const int boty = y2 + 2;

						const int leftx = x2;

						const int lefty = y2 + 1;

						switch (idx4) {

							case 1:  addSeg(leftx, lefty, topx, topy); break;

							case 2:  addSeg(topx, topy, rightx, righty); break;

							case 3:  addSeg(leftx, lefty, rightx, righty); break;

							case 4:  addSeg(rightx, righty, botx, boty); break;

							case 5:

								// Ambiguous (checkerboard). Use a stable tie-breaker to reduce stitching artifacts.

								if (((x + y) & 1) == 0) {

									addSeg(leftx, lefty, topx, topy);

									addSeg(rightx, righty, botx, boty);

								} else {

									addSeg(topx, topy, rightx, righty);

									addSeg(leftx, lefty, botx, boty);

								}

								break;

							case 6:  addSeg(topx, topy, botx, boty); break;

							case 7:  addSeg(leftx, lefty, botx, boty); break;

							case 8:  addSeg(leftx, lefty, botx, boty); break;

							case 9:  addSeg(topx, topy, botx, boty); break;

							case 10:

								// Ambiguous (checkerboard). Use a stable tie-breaker to reduce stitching artifacts.

								if (((x + y) & 1) == 0) {

									addSeg(topx, topy, rightx, righty);

									addSeg(leftx, lefty, botx, boty);

								} else {

									addSeg(leftx, lefty, topx, topy);

									addSeg(rightx, righty, botx, boty);

								}

								break;

							case 11: addSeg(rightx, righty, botx, boty); break;

							case 12: addSeg(leftx, lefty, rightx, righty); break;

							case 13: addSeg(topx, topy, rightx, righty); break;

							case 14: addSeg(leftx, lefty, topx, topy); break;

							default: break;

						}

					}

				}

				if (segments.isEmpty()) {

					return;

				}



				QHash<quint64, QVector<quint64>> adj;

				adj.reserve(segments.size() * 2);

				QHash<quint64, QHash<quint64, int>> edgeCount;

				for (const Seg &s : segments) {

					adj[s.a].push_back(s.b);

					adj[s.b].push_back(s.a);

					edgeCount[s.a][s.b] += 1;

					edgeCount[s.b][s.a] += 1;

				}

				auto takeEdge = [&](quint64 u, quint64 v) -> bool {

					auto itU = edgeCount.find(u);

					if (itU == edgeCount.end()) {

						return false;

					}

					auto itUV = itU->find(v);

					if (itUV == itU->end() || itUV.value() <= 0) {

						return false;

					}

					itUV.value() -= 1;

					auto itV = edgeCount.find(v);

					if (itV != edgeCount.end()) {

						auto itVU = itV->find(u);

						if (itVU != itV->end()) {

							itVU.value() -= 1;

						}

					}

					return true;

				};

				auto hasUnusedFrom = [&](quint64 u) -> bool {

					auto itU = edgeCount.find(u);

					if (itU == edgeCount.end()) {

						return false;

					}

					for (auto it = itU->begin(); it != itU->end(); ++it) {

						if (it.value() > 0) {

							return true;

						}

					}

					return false;

				};



				QVector<QPolygonF> polygons;

				polygons.reserve(64);

				for (auto it = adj.begin(); it != adj.end(); ++it) {

					const quint64 start = it.key();

					while (hasUnusedFrom(start)) {

						quint64 next = 0;

						for (quint64 cand : adj[start]) {

							if (edgeCount[start].value(cand, 0) > 0) { next = cand; break; }

						}

						if (next == 0) break;

						QVector<quint64> chain;

						chain.reserve(256);

						chain.push_back(start);

						quint64 prev = start;

						quint64 cur = next;

						takeEdge(prev, cur);

						chain.push_back(cur);

						int guard = segments.size() + 10;

						while (guard-- > 0) {

							if (cur == start) break;

							quint64 chosen = 0;

							for (quint64 cand : adj[cur]) {

								if (cand == prev) continue;

								if (edgeCount[cur].value(cand, 0) > 0) { chosen = cand; break; }

							}

							if (chosen == 0) {

								for (quint64 cand : adj[cur]) {

									if (edgeCount[cur].value(cand, 0) > 0) { chosen = cand; break; }

								}

							}

							if (chosen == 0) break;

							prev = cur;

							cur = chosen;

							takeEdge(prev, cur);

							chain.push_back(cur);

						}

						// Only accept closed loops; force-closing open chains creates long stray lines.

						if (chain.size() < 4) continue;

						if (chain.last() != start) continue;



						QPolygonF poly;

						poly.reserve(chain.size());

						for (quint64 k : chain) {

							const int x2p = int((k >> 32) & 0xFFFFFFFFu);

							const int y2p = int(k & 0xFFFFFFFFu);

							const double xf = double(x2p) * 0.5;

							const double yf = double(y2p) * 0.5;

							const double lx = r.left() + (xf / double(w)) * r.width();

							const double ly = r.top() + (yf / double(h)) * r.height();

							poly.push_back(laserapp::mapImageLocalToSvgScene(shape, QPointF(lx, ly)));

						}

						if (poly.first() != poly.last()) poly.push_back(poly.first());

						if (curveSmoothness > 0.001) {
							// When curve smoothing is on, skip heavy RDP — the curve
							// fitter needs the dense marching-squares points to fit
							// smooth Beziers.  Use a very light pre-filter just to
							// remove perfectly collinear points.
							QPolygonF light = rdpSimplify(poly, simpMm * 0.05);
							if (light.size() < 4) continue;
							polygons.push_back(light);
						} else {
							QPolygonF simp = rdpSimplify(poly, simpMm);
							if (simp.size() < 4) continue;
							polygons.push_back(simp);
						}

					}

				}



				if (polygons.isEmpty()) {

					return;

				}

				if (outerOnlyEnabled) {

					polygons = keepOuterPolygonsOnly(polygons);

				}



				auto polyToPath = [&](const QPolygonF &poly) -> QPainterPath {
					if (curveSmoothness > 0.001) {
						laserapp::CurveFitOptions cfOpts;
						// Remap UI value to internal threshold.
						// UI (Potrace convention): 0 = all corners, 1.34 = fully smooth.
						// Internal alpha: high = straight, low = sharp corner.
						// isCorner = (alpha < alphaMax), so HIGH alphaMax = more corners.
						// Invert: user's high value → low internal threshold → fewer corners.
						cfOpts.alphaMax = std::max(0.001, (4.0 / 3.0) - curveSmoothness);
						cfOpts.optimizeCurves = curveOptimize;
						cfOpts.optTolerance = 0.2;
						return laserapp::fitCurvesToPolygon(poly, cfOpts);
					}
					QPainterPath p;
					p.moveTo(poly.first());
					for (int i = 1; i < poly.size(); ++i) p.lineTo(poly[i]);
					p.closeSubpath();
					return p;
				};

				for (const QPolygonF &simp : polygons) {

					if (simp.size() < 4) continue;

					if (!offsetEnabled) {

						previewPaths.push_back(polyToPath(simp));

						previewPathColors.push_back(pathColor);

						continue;

					}

					if (qFuzzyIsNull(offsetMm)) {

						continue;

					}

					QPolygonF base = simp;

					if (!base.isEmpty() && base.first() == base.last()) {

						base.removeLast();

					}

					QPolygonF off = offsetClosedPolygon(base, offsetMm, cornerStyle);

					if (off.size() < 3) continue;

					off.push_back(off.first());

					QPolygonF simpOff = rdpSimplify(off, simpMm);

					if (simpOff.size() < 4) continue;

					previewPaths.push_back(polyToPath(simpOff));

					previewPathColors.push_back(pathColor);

				}

			};



			if (!multiColor) {

				if (autoThreshold->isChecked()) {

					if (!edgeMode) {

						int hist[256] = {0};

						int total = 0;

						for (int y = 0; y < h; ++y) {

							const auto *row = reinterpret_cast<const QRgb *>(img.constScanLine(y));

							for (int x = 0; x < w; ++x) {

								const QRgb px = row[x];

								if (qAlpha(px) <= 8) continue;

								const int g = qGray(px);

								hist[g]++;

								total++;

							}

						}

						if (total > 0) {

							double sum = 0.0;

							for (int i = 0; i < 256; ++i) sum += double(i * hist[i]);

							double sumB = 0.0;

							int wB = 0;

							double maxVar = -1.0;

							int best = 128;

							for (int i = 0; i < 256; ++i) {

								wB += hist[i];

								if (wB == 0) continue;

								const int wF = total - wB;

								if (wF == 0) break;

								sumB += double(i * hist[i]);

								const double mB = sumB / double(wB);

								const double mF = (sum - sumB) / double(wF);

								const double varBetween = double(wB) * double(wF) * (mB - mF) * (mB - mF);

								if (varBetween > maxVar) { maxVar = varBetween; best = i; }

							}

							thr = best;

						}

					} else {

						int hist[256] = {0};

						int total = 0;

						for (int y = 1; y < h - 1; ++y) {

							const auto *rowPrev = reinterpret_cast<const QRgb *>(img.constScanLine(y - 1));

							const auto *rowCurr = reinterpret_cast<const QRgb *>(img.constScanLine(y));

							const auto *rowNext = reinterpret_cast<const QRgb *>(img.constScanLine(y + 1));

							for (int x = 1; x < w - 1; ++x) {

								const QRgb px = rowCurr[x];

								if (qAlpha(px) <= 8) continue;

								const int g00 = qGray(rowPrev[x - 1]);

								const int g10 = qGray(rowPrev[x]);

								const int g20 = qGray(rowPrev[x + 1]);

								const int g01 = qGray(rowCurr[x - 1]);

								const int g21 = qGray(rowCurr[x + 1]);

								const int g02 = qGray(rowNext[x - 1]);

								const int g12 = qGray(rowNext[x]);

								const int g22 = qGray(rowNext[x + 1]);

								const int gx = -g00 - (g01 * 2) - g02 + g20 + (g21 * 2) + g22;

								const int gy = -g00 - (g10 * 2) - g20 + g02 + (g12 * 2) + g22;

								const int mag = std::clamp((std::abs(gx) + std::abs(gy)) / 8, 0, 255);

								hist[mag]++;

								total++;

							}

						}

						if (total > 0) {

							double sum = 0.0;

							for (int i = 0; i < 256; ++i) sum += double(i * hist[i]);

							double sumB = 0.0;

							int wB = 0;

							double maxVar = -1.0;

							int best = 80;

							for (int i = 0; i < 256; ++i) {

								wB += hist[i];

								if (wB == 0) continue;

								const int wF = total - wB;

								if (wF == 0) break;

								sumB += double(i * hist[i]);

								const double mB = sumB / double(wB);

								const double mF = (sum - sumB) / double(wF);

								const double varBetween = double(wB) * double(wF) * (mB - mF) * (mB - mF);

								if (varBetween > maxVar) { maxVar = varBetween; best = i; }

							}

							thr = best;

						}

					}

				}

				// Build inside mask (binary).

				if (!edgeMode) {

					for (int y = 0; y < h; ++y) {

						const auto *row = reinterpret_cast<const QRgb *>(img.constScanLine(y));

						for (int x = 0; x < w; ++x) {

							const QRgb px = row[x];

							const int a = qAlpha(px);

							if (a <= 8) {

								inside[y * w + x] = 0;

								continue;

							}

							const int g = qGray(px);

							const bool in = inv ? (g > thr) : (g < thr);

							inside[y * w + x] = in ? 1 : 0;

						}

					}

					traceMaskToPaths(inside, offsetEnabled ? QColor(255, 180, 0) : QColor(0, 200, 220));

				} else {

					inside.fill(0);

					for (int y = 1; y < h - 1; ++y) {

						const auto *rowPrev = reinterpret_cast<const QRgb *>(img.constScanLine(y - 1));

						const auto *rowCurr = reinterpret_cast<const QRgb *>(img.constScanLine(y));

						const auto *rowNext = reinterpret_cast<const QRgb *>(img.constScanLine(y + 1));

						for (int x = 1; x < w - 1; ++x) {

							const QRgb px = rowCurr[x];

							const int a = qAlpha(px);

							if (a <= 8) {

								inside[y * w + x] = 0;

								continue;

							}

							const int g00 = qGray(rowPrev[x - 1]);

							const int g10 = qGray(rowPrev[x]);

							const int g20 = qGray(rowPrev[x + 1]);

							const int g01 = qGray(rowCurr[x - 1]);

							const int g21 = qGray(rowCurr[x + 1]);

							const int g02 = qGray(rowNext[x - 1]);

							const int g12 = qGray(rowNext[x]);

							const int g22 = qGray(rowNext[x + 1]);

							const int gx = -g00 - (g01 * 2) - g02 + g20 + (g21 * 2) + g22;

							const int gy = -g00 - (g10 * 2) - g20 + g02 + (g12 * 2) + g22;

							const int mag = std::clamp((std::abs(gx) + std::abs(gy)) / 8, 0, 255);

							const bool in = inv ? (mag < thr) : (mag > thr);

							inside[y * w + x] = in ? 1 : 0;

						}

					}

					if (doThinEdges) {

						QVector<quint8> thinned = inside;

						for (int y = 1; y < h - 1; ++y) {

							for (int x = 1; x < w - 1; ++x) {

								const int i = y * w + x;

								if (!inside[i]) continue;

								bool surrounded = true;

								for (int dy = -1; dy <= 1 && surrounded; ++dy) {

									for (int dx = -1; dx <= 1; ++dx) {

										if (dx == 0 && dy == 0) continue;

										if (!inside[(y + dy) * w + (x + dx)]) { surrounded = false; break; }

									}

								}

								if (surrounded) thinned[i] = 0;

							}

						}

						inside.swap(thinned);

					}

					if (edgeOutline) {

						QVector<quint8> outline = inside;

						for (int y = 1; y < h - 1; ++y) {

							for (int x = 1; x < w - 1; ++x) {

								const int i = y * w + x;

								if (!inside[i]) { outline[i] = 0; continue; }

								bool surrounded = true;

								for (int dy = -1; dy <= 1 && surrounded; ++dy) {

									for (int dx = -1; dx <= 1; ++dx) {

										if (dx == 0 && dy == 0) continue;

										if (!inside[(y + dy) * w + (x + dx)]) { surrounded = false; break; }

									}

								}

								outline[i] = surrounded ? 0 : 1;

							}

						}

						inside.swap(outline);

					}

					traceMaskToPaths(inside, offsetEnabled ? QColor(255, 180, 0) : QColor(255, 80, 80));

				}

				if (doPreview) {

					QPainterPath combined;

					for (const QPainterPath &p : previewPaths) combined.addPath(p);

					preview_->setExternalPreview(&dlg, QStringLiteral("trace"), QVector<QPainterPath>{combined}, QVector<QColor>{ offsetEnabled ? QColor(255, 180, 0) : (edgeMode ? QColor(255, 80, 80) : QColor(0, 200, 220)) }, !outlineOnly);

				}

				return;

			}



			// Multi-color tracing.

			QVector<QRgb> samples;

			samples.reserve(20000);

			const int stride = qMax(1, qMin(w, h) / 200);

			for (int y = 0; y < h; y += stride) {

				const auto *row = reinterpret_cast<const QRgb *>(img.constScanLine(y));

				for (int x = 0; x < w; x += stride) {

					const QRgb px = row[x];

					if (qAlpha(px) <= 8) continue;

					const int g = qGray(px);

					if (ignoreBg && g >= 245) continue;

					samples.push_back(px);

					if (samples.size() >= 20000) break;

				}

				if (samples.size() >= 20000) break;

			}

				if (samples.size() < 4) {

				if (doPreview) preview_->clearExternalPreview(&dlg, "trace");

				return;

			}

			const int k = qBound(2, numColors, 12);

			struct Cent { double r; double g; double b; };

			QVector<Cent> cents;

			cents.resize(k);

			for (int i = 0; i < k; ++i) {

				const QRgb px = samples[(i * samples.size()) / k];

				cents[i] = Cent{double(qRed(px)), double(qGreen(px)), double(qBlue(px))};

			}

			auto dist2 = [](double r, double g, double b, const Cent &c) -> double {

				const double dr = r - c.r;

				const double dg = g - c.g;

				const double db = b - c.b;

				return dr * dr + dg * dg + db * db;

			};

			for (int iter = 0; iter < 8; ++iter) {

				QVector<double> sr(k, 0.0), sg(k, 0.0), sb(k, 0.0);

				QVector<int> cnt(k, 0);

				for (const QRgb px : samples) {

					const double r0 = double(qRed(px));

					const double g0 = double(qGreen(px));

					const double b0 = double(qBlue(px));

					int best = 0;

					double bestD = dist2(r0, g0, b0, cents[0]);

					for (int j = 1; j < k; ++j) {

						const double d = dist2(r0, g0, b0, cents[j]);

						if (d < bestD) { bestD = d; best = j; }

					}

					sr[best] += r0;

					sg[best] += g0;

					sb[best] += b0;

					cnt[best] += 1;

				}

				for (int j = 0; j < k; ++j) {

					if (cnt[j] <= 0) continue;

					cents[j].r = sr[j] / double(cnt[j]);

					cents[j].g = sg[j] / double(cnt[j]);

					cents[j].b = sb[j] / double(cnt[j]);

				}

			}



			QVector<quint8> labels;

			labels.resize(w * h);

			QVector<quint8> valid;

			valid.resize(w * h);

			for (int y = 0; y < h; ++y) {

				const auto *row = reinterpret_cast<const QRgb *>(img.constScanLine(y));

				for (int x = 0; x < w; ++x) {

					const int i = y * w + x;

					const QRgb px = row[x];

					if (qAlpha(px) <= 8) { valid[i] = 0; labels[i] = 0; continue; }

					const int g = qGray(px);

					if (ignoreBg && g >= 245) { valid[i] = 0; labels[i] = 0; continue; }

					const double r0 = double(qRed(px));

					const double g0 = double(qGreen(px));

					const double b0 = double(qBlue(px));

					int best = 0;

					double bestD = dist2(r0, g0, b0, cents[0]);

					for (int j = 1; j < k; ++j) {

						const double d = dist2(r0, g0, b0, cents[j]);

						if (d < bestD) { bestD = d; best = j; }

					}

					valid[i] = 1;

					labels[i] = quint8(best);

				}

			}



			QVector<QPainterPath> byColor;

			QVector<QColor> byColorColors;

			byColor.resize(k);

			byColorColors.reserve(k);

			for (int j = 0; j < k; ++j) {

				const QColor c(int(std::lround(cents[j].r)), int(std::lround(cents[j].g)), int(std::lround(cents[j].b)));

				byColorColors.push_back(c);

			}

			for (int j = 0; j < k; ++j) {

				QVector<quint8> mask;

				mask.resize(w * h);

				for (int i = 0; i < w * h; ++i) {

					mask[i] = (valid[i] && labels[i] == j) ? 1 : 0;

				}

				const QColor c = byColorColors[j];

				traceMaskToPaths(mask, c);

			}

			if (doPreview) {

				// Build per-color combined paths for preview.

				QVector<QPainterPath> combinedByColor;

				combinedByColor.resize(k);

				for (int i = 0; i < previewPaths.size(); ++i) {

					const QColor c = (i < previewPathColors.size()) ? previewPathColors[i] : QColor(0, 200, 220);

					int best = 0;

					double bestD = dist2(c.red(), c.green(), c.blue(), cents[0]);

					for (int j = 1; j < k; ++j) {

						const double d = dist2(c.red(), c.green(), c.blue(), cents[j]);

						if (d < bestD) { bestD = d; best = j; }

					}

					combinedByColor[best].addPath(previewPaths[i]);

				}

				preview_->setExternalPreview(&dlg, QStringLiteral("trace"), combinedByColor, byColorColors, !outlineOnly);

			}

		};

		auto recomputeTracePreview = [&]() {

			const int maxDim = previewQualityCombo->currentData().toInt();

			buildTracePaths(maxDim, previewEnabled->isChecked());

		};



		auto schedulePreview = preview_helpers::makePreviewScheduler(&dlg, [&] {

			recomputeTracePreview();

		}, 150);

		QObject::connect(thresholdSlider, &QSlider::valueChanged, &dlg, schedulePreview);

		QObject::connect(thresholdSpin, QOverload<int>::of(&QSpinBox::valueChanged), &dlg, schedulePreview);

		QObject::connect(invert, &QCheckBox::toggled, &dlg, schedulePreview);

		QObject::connect(autoThreshold, &QCheckBox::toggled, &dlg, [&] {

			const bool en = autoThreshold->isChecked();

			thresholdSlider->setEnabled(!en);

			thresholdSpin->setEnabled(!en);

			schedulePreview();

		});

		QObject::connect(simplifySlider, &QSlider::valueChanged, &dlg, schedulePreview);

		QObject::connect(simplifySpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, schedulePreview);

		QObject::connect(despeckleSpin, QOverload<int>::of(&QSpinBox::valueChanged), &dlg, schedulePreview);

		QObject::connect(outerOnly, &QCheckBox::toggled, &dlg, schedulePreview);

		QObject::connect(modeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), &dlg, [&] {

			const int idx = modeCombo->currentIndex();

			const bool mc = (idx == 2);

			const bool edge = (idx == 1);

			thrRow->setEnabled(!mc);

			invert->setEnabled(!mc);

			autoThreshold->setEnabled(!mc);

			thresholdSlider->setEnabled(!mc && !autoThreshold->isChecked());

			thresholdSpin->setEnabled(!mc && !autoThreshold->isChecked());

			thinEdges->setEnabled(edge && !mc);

			edgeOutlineOnly->setEnabled(edge && !mc); // Enable edge outline only if edge is selected

			mcRow->setEnabled(mc);

			schedulePreview();

		});

		QObject::connect(colorsSpin, QOverload<int>::of(&QSpinBox::valueChanged), &dlg, schedulePreview);

		QObject::connect(ignoreBackground, &QCheckBox::toggled, &dlg, schedulePreview);

		QObject::connect(previewEnabled, &QCheckBox::toggled, &dlg, [&] {

			if (!previewEnabled->isChecked()) {

				preview_->clearExternalPreview(&dlg, QStringLiteral("trace"));

				return;

			}

			schedulePreview();

		});

		QObject::connect(previewOutline, &QCheckBox::toggled, &dlg, schedulePreview);

		QObject::connect(thinEdges, &QCheckBox::toggled, &dlg, schedulePreview);

		QObject::connect(edgeOutlineOnly, &QCheckBox::toggled, &dlg, schedulePreview);

		QObject::connect(previewQualityCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), &dlg, schedulePreview);

		QObject::connect(offsetAfter, &QCheckBox::toggled, &dlg, [&] {

			const bool en = offsetAfter->isChecked();

			offsetDistRow->setEnabled(en);

			cornerStyleCombo->setEnabled(en);

			schedulePreview();

		});

		QObject::connect(offsetDistSlider, &QSlider::valueChanged, &dlg, schedulePreview);

		QObject::connect(offsetDistSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, schedulePreview);

		QObject::connect(cornerStyleCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), &dlg, schedulePreview);

		QObject::connect(smoothSlider, &QSlider::valueChanged, &dlg, schedulePreview);

		QObject::connect(smoothSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, schedulePreview);

		QObject::connect(optimizeCurves, &QCheckBox::toggled, &dlg, schedulePreview);

		QObject::connect(&dlg, &QDialog::finished, &dlg, [this, &dlg](int) {

			preview_->clearExternalPreview(&dlg, QStringLiteral("trace"));

		});

		offsetDistRow->setEnabled(false);

		cornerStyleCombo->setEnabled(false);

		mcRow->setEnabled(false);

		thinEdges->setEnabled(false);

		edgeOutlineOnly->setEnabled(false); // Disable edge outline only

		thresholdSlider->setEnabled(!autoThreshold->isChecked());

		thresholdSpin->setEnabled(!autoThreshold->isChecked());



		// Initial preview.

		recomputeTracePreview();



		if (dlg.exec() != QDialog::Accepted) {

			preview_->clearExternalPreview(&dlg, QStringLiteral("trace"));

			return;

		}



		if (previewPaths.isEmpty()) {

			constexpr int kFinalMaxTraceDim = 1200;

			buildTracePaths(kFinalMaxTraceDim, false);

		}

		preview_->clearExternalPreview(&dlg, QStringLiteral("trace"));

		if (previewPaths.isEmpty()) {

			statusBar()->showMessage("Trace produced no contours (try adjusting threshold/invert).", 3500);

			return;

		}



		laserapp::SvgDocument before = *structuredDoc_;

		laserapp::SvgDocument after = *structuredDoc_;

		const int baseLayer = (shape.layerIndex >= 0) ? shape.layerIndex : activeLayerIndex_;

		if (after.layers.isEmpty()) {

			laserapp::SvgLayer l;

			l.name = "Layer 1";

			l.color = Qt::white;

			l.opType = laserapp::LayerOperationType::Cut;

			l.feedRateMmPerMin = lastGcodeSettings_.feedRateMmPerMin;

			l.powerS = lastGcodeSettings_.powerS;

			l.passes = 1;

			after.layers.push_back(l);

		}

		const int baseLayerClamped = (baseLayer >= 0 && baseLayer < after.layers.size()) ? baseLayer : 0;

		const QString baseName = after.layers[baseLayerClamped].name.trimmed().isEmpty()

			? QString("Layer %1").arg(baseLayerClamped + 1)

			: after.layers[baseLayerClamped].name.trimmed();



		QHash<QRgb, int> layerForColor;

		layerForColor.reserve(16);

		auto ensureLayerForColor = [&](const QColor &c) -> int {

			QColor rgb = c;

			if (!rgb.isValid()) {

				rgb = after.layers[baseLayerClamped].color;

			}

			rgb = rgb.toRgb();

			const QRgb key = rgb.rgb() & 0x00FFFFFF;

			auto it = layerForColor.find(key);

			if (it != layerForColor.end()) {

				return it.value();

			}

			const QString hex = rgb.name(QColor::HexRgb).toUpper();

			const QString traceName = QString("%1 (Trace %2)").arg(baseName, hex);

			const int li = ensureTraceLayerInDoc(after, baseLayerClamped, traceName, rgb);

			layerForColor.insert(key, li);

			return li;

		};

		auto ensureSingleTraceLayer = [&]() -> int {

			const QString traceName = QString("%1 (Trace)").arg(baseName);

			return ensureTraceLayerInDoc(after, baseLayerClamped, traceName, after.layers[baseLayerClamped].color);

		};



		const bool multiColor = (modeCombo->currentIndex() == 1);

		const int traceLayer = multiColor ? -1 : ensureSingleTraceLayer();



		int added = 0;

		for (int i = 0; i < previewPaths.size(); ++i) {

			const QPainterPath &p = previewPaths[i];

			if (p.isEmpty()) continue;

			laserapp::SvgShape outShape;

			outShape.type = laserapp::SvgShapeType::Path;

			outShape.style = shape.style;

			if (multiColor && i < previewPathColors.size()) {

				const QColor c = previewPathColors[i].toRgb();

				outShape.style.stroke = c;

				outShape.style.fill = Qt::transparent;

				outShape.style.fillNone = true;

				outShape.layerIndex = ensureLayerForColor(c);

			} else {

				outShape.layerIndex = traceLayer;

			}

			outShape.translate = QPointF(0, 0);

			outShape.transform = QTransform();

			outShape.path = p;

			after.shapes.push_back(outShape);

			added++;

		}



		if (added == 0) {

			statusBar()->showMessage("Trace produced no paths.", 2500);

			return;

		}



		undoStack_.push(new ReplaceDocumentCommand(this, "Trace Image", before, after));

		statusBar()->showMessage(QString("Traced image into %1 path(s).").arg(added), 3000);

		return;

		// (Old non-preview implementation removed)

	}

// ===== END OF FUNCTION =====
void MainWindow::offsetSelection() {

		if (!structuredDoc_.has_value() || !preview_->isStructuredMode()) {

			statusBar()->showMessage("Offset requires structured edit (simple SVG).", 2500);

			return;

		}

		const QVector<int> selected = preview_->selectedShapeIndices();

		if (selected.isEmpty()) {

			statusBar()->showMessage("Select one or more closed shapes first.", 2500);

			return;

		}



		QSettings offsetSettings;

		const double lastDistMm = offsetSettings.value(QStringLiteral("Offset/distanceMm"), 1.0).toDouble();

		const double lastSimplifyMm = offsetSettings.value(QStringLiteral("Offset/simplifyMm"), 0.0).toDouble();

		const int lastCornerMode = offsetSettings.value(QStringLiteral("Offset/cornerMode"), 0).toInt();

		const double lastMiterLimit = offsetSettings.value(QStringLiteral("Offset/miterLimit"), 2.0).toDouble();

		const bool lastOuterOnly = offsetSettings.value(QStringLiteral("Offset/outerOnly"), false).toBool();

		const bool lastReplace = offsetSettings.value(QStringLiteral("Offset/replaceOriginals"), false).toBool();

		const bool lastAutoInsideOutside = offsetSettings.value(QStringLiteral("Offset/autoInsideOutside"), false).toBool();



		QDialog dlg(this);

		dlg.setWindowTitle("Offset");

		auto *form = new QFormLayout(&dlg);

		form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);



		auto *distRow = new QWidget(&dlg);

		auto *distLayout = new QHBoxLayout(distRow);

		distLayout->setContentsMargins(0, 0, 0, 0);

		auto *distSlider = new QSlider(Qt::Horizontal, distRow);

		// -50.0..50.0 mm in 0.1mm steps

		distSlider->setRange(-500, 500);

		distSlider->setValue(int(std::lround(std::clamp(lastDistMm, -50.0, 50.0) * 10.0)));

		auto *distSpin = new QDoubleSpinBox(distRow);

		distSpin->setDecimals(3);

		distSpin->setRange(-50.0, 50.0);

		distSpin->setSingleStep(0.1);

		distSpin->setValue(std::clamp(lastDistMm, -50.0, 50.0));

		distSpin->setSuffix(" mm");

		const double kerfMm = std::max(0.0, lastGcodeSettings_.kerfWidthMm);

		auto *kerfInsideBtn = new QToolButton(distRow);

		kerfInsideBtn->setText("Inside");

		kerfInsideBtn->setToolTip("Set Distance to -kerf/2 using the machine kerf width.");

		auto *kerfOutsideBtn = new QToolButton(distRow);

		kerfOutsideBtn->setText("Outside");

		kerfOutsideBtn->setToolTip("Set Distance to +kerf/2 using the machine kerf width.");

		auto *kerfAutoBtn = new QToolButton(distRow);

		kerfAutoBtn->setText("Auto");

		kerfAutoBtn->setToolTip("Auto inside/outside: outers go outwards, holes go inwards (uses per-shape nesting).\nAlso sets Distance magnitude to kerf/2.");

		if (kerfMm <= 0.0) {

			kerfInsideBtn->setEnabled(false);

			kerfOutsideBtn->setEnabled(false);

			kerfAutoBtn->setEnabled(false);

			kerfInsideBtn->setToolTip("Set a non-zero machine kerf width first.");

			kerfOutsideBtn->setToolTip("Set a non-zero machine kerf width first.");

			kerfAutoBtn->setToolTip("Set a non-zero machine kerf width first.");

		}

		distLayout->addWidget(distSlider, 1);

		distLayout->addWidget(distSpin);

		distLayout->addWidget(kerfInsideBtn);

		distLayout->addWidget(kerfOutsideBtn);

		distLayout->addWidget(kerfAutoBtn);

		form->addRow("Distance", distRow);

		QObject::connect(distSlider, &QSlider::valueChanged, &dlg, [distSpin](int v) {

			QSignalBlocker b(*distSpin);

			distSpin->setValue(double(v) / 10.0);

		});

		QObject::connect(distSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, [distSlider](double v) {

			QSignalBlocker b(*distSlider);

			distSlider->setValue(int(std::lround(v * 10.0)));

		});

		QObject::connect(kerfInsideBtn, &QToolButton::clicked, &dlg, [distSpin, kerfMm] {

			distSpin->setValue(-0.5 * kerfMm);

		});

		QObject::connect(kerfOutsideBtn, &QToolButton::clicked, &dlg, [distSpin, kerfMm] {

			distSpin->setValue(0.5 * kerfMm);

		});



		auto *simpRow = new QWidget(&dlg);

		auto *simpLayout = new QHBoxLayout(simpRow);

		simpLayout->setContentsMargins(0, 0, 0, 0);

		auto *simplifySlider = new QSlider(Qt::Horizontal, simpRow);

		// 0..1000 => 0.000..10.000mm

		simplifySlider->setRange(0, 1000);

		simplifySlider->setValue(int(std::lround(std::clamp(lastSimplifyMm, 0.0, 10.0) * 100.0)));

		auto *simplifySpin = new QDoubleSpinBox(simpRow);

		simplifySpin->setRange(0.0, 10.0);

		simplifySpin->setDecimals(3);

		simplifySpin->setSingleStep(0.05);

		simplifySpin->setValue(std::clamp(lastSimplifyMm, 0.0, 10.0));

		simplifySpin->setSuffix(" mm");

		simpLayout->addWidget(simplifySlider, 1);

		simpLayout->addWidget(simplifySpin);

		form->addRow("Simplify", simpRow);

		QObject::connect(simplifySlider, &QSlider::valueChanged, &dlg, [simplifySpin](int v) {

			QSignalBlocker b(*simplifySpin);

			simplifySpin->setValue(double(v) / 100.0);

		});

		QObject::connect(simplifySpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, [simplifySlider](double v) {

			QSignalBlocker b(*simplifySlider);

			simplifySlider->setValue(int(std::lround(v * 100.0)));

		});



		auto *cornerStyleCombo = new QComboBox(&dlg);

		cornerStyleCombo->addItems({"Miter", "Bevel", "Round"});

		cornerStyleCombo->setCurrentIndex(std::clamp(lastCornerMode, 0, 2));

		form->addRow("Corners", cornerStyleCombo);



		auto *miterLimitSpin = new QDoubleSpinBox(&dlg);

		miterLimitSpin->setDecimals(2);

		miterLimitSpin->setRange(1.0, 20.0);

		miterLimitSpin->setSingleStep(0.25);

		miterLimitSpin->setValue(std::clamp(lastMiterLimit, 1.0, 20.0));

		form->addRow("Miter limit", miterLimitSpin);



		auto *outerOnly = new QCheckBox("Outer shapes only", &dlg);

		outerOnly->setChecked(lastOuterOnly);

		form->addRow("", outerOnly);



		auto *autoInsideOutside = new QCheckBox("Auto inside/outside (kerf)", &dlg);

		autoInsideOutside->setChecked(lastAutoInsideOutside && kerfMm > 0.0);

		autoInsideOutside->setToolTip("When enabled, each selected shape is classified as an outer contour or a hole based on nesting.\nOuters offset outward (+), holes offset inward (-).\nUses the sign per shape; magnitude comes from Distance.");

		if (kerfMm <= 0.0) {

			autoInsideOutside->setEnabled(false);

			autoInsideOutside->setToolTip("Set a non-zero machine kerf width first.");

		}

		form->addRow("", autoInsideOutside);



		auto *replaceOriginals = new QCheckBox("Replace originals", &dlg);

		replaceOriginals->setChecked(lastReplace);

		replaceOriginals->setToolTip("When enabled, the selected shapes are replaced by their offset result.\nWhen disabled, offset shapes are added as new paths.");

		form->addRow("", replaceOriginals);



		QObject::connect(kerfAutoBtn, &QToolButton::clicked, &dlg, [distSpin, autoInsideOutside, kerfMm] {

			if (kerfMm <= 0.0) return;

			distSpin->setValue(std::abs(0.5 * kerfMm));

			autoInsideOutside->setChecked(true);

		});



		auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);

		form->addRow(buttons);

		QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);

		QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);



		QVector<QPainterPath> previewPaths;

		QVector<int> previewShapeIndices;

		auto recomputeOffsetPreview = [&]() {

			previewPaths.clear();

			previewShapeIndices.clear();

			const double d = distSpin->value();

			const double simpMm = simplifySpin->value();

			const bool outerOnlyEnabled = outerOnly->isChecked();

			const double miterLimit = miterLimitSpin->value();

			const bool autoIO = autoInsideOutside->isChecked();

			CornerStyle cornerStyle = CornerStyle::Miter;

			switch (cornerStyleCombo->currentIndex()) {

				case 1: cornerStyle = CornerStyle::Bevel; break;

				case 2: cornerStyle = CornerStyle::Round; break;

				default: cornerStyle = CornerStyle::Miter; break;

			}

			if (qFuzzyIsNull(d) && !autoIO) {

				preview_->clearExternalPreview(&dlg, QStringLiteral("offset"));

				return;

			}



			using namespace Clipper2Lib;

			static constexpr double kScale = 1000.0;

			const JoinType joinType = main_parts::offset_helpers::joinTypeForCorner(cornerStyle);

			double magnitudeMm = std::abs(d);

			if (autoIO && (magnitudeMm <= 0.0) && kerfMm > 0.0) {

				magnitudeMm = 0.5 * kerfMm;

			}

			const double deltaFixed = d * kScale;



			struct ContainInfo {

				int idx = -1;

				QPainterPath closedPath;

				QPointF testPoint;

			};

			// Precompute closed polygons per selected shape for nesting classification.

			QVector<QVector<QPolygonF>> closedPolysPerShape;

			QVector<int> selectedOrder;

			closedPolysPerShape.reserve(selected.size());

			selectedOrder.reserve(selected.size());

			for (int idx : selected) {

				if (idx < 0 || idx >= structuredDoc_->shapes.size()) continue;

				const laserapp::SvgShape &s = structuredDoc_->shapes[idx];

				if (s.type == laserapp::SvgShapeType::Image || s.type == laserapp::SvgShapeType::Text) continue;

				QPainterPath scenePath = shapeToScenePath(s);

				const QList<QPolygonF> polys = laserapp::pathPolygonsPreferFill(scenePath);

				QVector<QPolygonF> closedPolys;

				closedPolys.reserve(polys.size());

				for (const QPolygonF &polyIn : polys) {

					if (polyIn.size() < 3) continue;

					QPolygonF poly = polyIn;

					if (poly.first() != poly.last()) poly.push_back(poly.first());

					if (poly.size() < 4) continue;

					closedPolys.push_back(poly);

				}

				if (closedPolys.isEmpty()) continue;

				if (outerOnlyEnabled) {

					closedPolys = keepOuterPolygonsOnly(closedPolys);

					if (closedPolys.isEmpty()) continue;

				}

				closedPolysPerShape.push_back(std::move(closedPolys));

				selectedOrder.push_back(idx);

			}



			QPainterPath combined;

			// Precompute per-shape hole classification if needed.

			QVector<bool> isHoleForShape;

			if (autoIO && !closedPolysPerShape.isEmpty()) {

				isHoleForShape = main_parts::offset_helpers::computeIsHoleForPolygons(closedPolysPerShape);

			}

			// Build per-shape signed deltas and fill rules in the same order as `closedPolysPerShape`.

			QVector<double> deltasMm;

			deltasMm.reserve(closedPolysPerShape.size());

			QVector<Qt::FillRule> fillRules;

			fillRules.reserve(closedPolysPerShape.size());

			for (qsizetype i = 0; i < closedPolysPerShape.size(); ++i) {

				const int shapeIdx = selectedOrder.value(int(i), -1);

				double outDeltaMm = d;

				if (autoIO) {

					bool isHole = false;

					if (i < isHoleForShape.size()) isHole = isHoleForShape[size_t(i)];

					const double signedMm = (isHole ? -magnitudeMm : magnitudeMm);

					outDeltaMm = signedMm;

				}

				deltasMm.push_back(outDeltaMm);

				if (shapeIdx >= 0 && shapeIdx < structuredDoc_->shapes.size()) {

					fillRules.push_back(structuredDoc_->shapes[shapeIdx].style.fillRule);

				} else {

					fillRules.push_back(Qt::WindingFill);

				}

			}



			// Compute preview paths in the helper TU.

			const QVector<QPainterPath> helperPaths = main_parts::offset_selection_helpers::computeOffsetPreviews(closedPolysPerShape, deltasMm, cornerStyle, miterLimit, simpMm, fillRules, kScale);

			for (qsizetype i = 0; i < helperPaths.size(); ++i) {

				if (helperPaths[i].isEmpty()) continue;

				const int srcIdx = selectedOrder.value(int(i), -1);

				previewPaths.push_back(helperPaths[i]);

				previewShapeIndices.push_back(srcIdx);

				combined.addPath(helperPaths[i]);

			}

			preview_->setExternalPreview(&dlg, QStringLiteral("offset"), QVector<QPainterPath>{combined}, QVector<QColor>{QColor(255, 180, 0)}, true);

		};



		auto schedulePreview = preview_helpers::makePreviewScheduler(&dlg, [&] {

			recomputeOffsetPreview();

		}, 75);

		QObject::connect(distSlider, &QSlider::valueChanged, &dlg, schedulePreview);

		QObject::connect(distSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, schedulePreview);

		QObject::connect(simplifySlider, &QSlider::valueChanged, &dlg, schedulePreview);

		QObject::connect(simplifySpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, schedulePreview);

		QObject::connect(cornerStyleCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), &dlg, schedulePreview);

		QObject::connect(miterLimitSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, schedulePreview);

		QObject::connect(outerOnly, &QCheckBox::toggled, &dlg, schedulePreview);

		QObject::connect(autoInsideOutside, &QCheckBox::toggled, &dlg, schedulePreview);

		QObject::connect(&dlg, &QDialog::finished, &dlg, [this, &dlg](int) {

			preview_->clearExternalPreview(&dlg, QStringLiteral("offset"));

		});



		recomputeOffsetPreview();

		if (dlg.exec() != QDialog::Accepted) {

			preview_->clearExternalPreview(&dlg, QStringLiteral("offset"));

			return;

		}

		offsetSettings.setValue(QStringLiteral("Offset/distanceMm"), distSpin->value());

		offsetSettings.setValue(QStringLiteral("Offset/simplifyMm"), simplifySpin->value());

		offsetSettings.setValue(QStringLiteral("Offset/cornerMode"), cornerStyleCombo->currentIndex());

		offsetSettings.setValue(QStringLiteral("Offset/miterLimit"), miterLimitSpin->value());

		offsetSettings.setValue(QStringLiteral("Offset/outerOnly"), outerOnly->isChecked());

		offsetSettings.setValue(QStringLiteral("Offset/autoInsideOutside"), autoInsideOutside->isChecked());

		offsetSettings.setValue(QStringLiteral("Offset/replaceOriginals"), replaceOriginals->isChecked());

		if (previewPaths.isEmpty()) {

			recomputeOffsetPreview();

		}

		preview_->clearExternalPreview(&dlg, QStringLiteral("trace"));



		if (previewPaths.isEmpty()) {

			statusBar()->showMessage("Offset produced no paths (requires closed shapes).", 3000);

			return;

		}



		laserapp::SvgDocument before = *structuredDoc_;

		laserapp::SvgDocument after = *structuredDoc_;

		const bool replaceMode = replaceOriginals->isChecked();

		const int startIndex = after.shapes.size();

		int added = 0;

		int replaced = 0;



		pendingReselectIndices_.clear();

		for (int k = 0; k < previewPaths.size() && k < previewShapeIndices.size(); ++k) {

			const int idx = previewShapeIndices[k];

			if (idx < 0 || idx >= before.shapes.size() || idx >= after.shapes.size()) continue;

			const laserapp::SvgShape &src = before.shapes[idx];

			if (src.type == laserapp::SvgShapeType::Image || src.type == laserapp::SvgShapeType::Text) continue;

			const QPainterPath &p = previewPaths[k];

			if (p.isEmpty()) continue;

			laserapp::SvgShape out;

			out.type = laserapp::SvgShapeType::Path;

			out.style = src.style;

			out.layerIndex = src.layerIndex;

			out.translate = QPointF(0, 0);

			out.transform = QTransform();

			out.path = p;

			if (replaceMode) {

				after.shapes[idx] = out;

				pendingReselectIndices_.push_back(idx);

				replaced++;

			} else {

				after.shapes.push_back(out);

				pendingReselectIndices_.push_back(startIndex + added);

				added++;

			}

		}



		if ((replaceMode && replaced == 0) || (!replaceMode && added == 0)) {

			statusBar()->showMessage("Offset produced no paths (requires closed shapes).", 3000);

			return;

		}



		undoStack_.push(new ReplaceDocumentCommand(this, replaceMode ? "Offset Replace" : "Offset", before, after));

		if (replaceMode) {

			statusBar()->showMessage(QString("Offset replaced %1 shape(s).").arg(replaced), 2500);

		} else {

			statusBar()->showMessage(QString("Offset created %1 path(s).").arg(added), 2500);

		}

	}

int MainWindow::ensureTraceLayerInDoc(laserapp::SvgDocument &doc,  int baseLayerIndex,  const QString &traceName,  const QColor &layerColor) {

	if (doc.layers.isEmpty()) {

		laserapp::SvgLayer l;

		l.name = "Layer 1";

		l.color = Qt::white;

		l.opType = laserapp::LayerOperationType::Cut;

		l.feedRateMmPerMin = lastGcodeSettings_.feedRateMmPerMin;

		l.powerS = lastGcodeSettings_.powerS;

		l.passes = 1;

		doc.layers.push_back(l);

	}

	if (baseLayerIndex < 0 || baseLayerIndex >= doc.layers.size()) {

		baseLayerIndex = 0;

	}

	for (int i = 0; i < doc.layers.size(); ++i) {

		if (doc.layers[i].name == traceName) {

			return i;

		}

	}

	laserapp::SvgLayer trace = doc.layers[baseLayerIndex];

	trace.name = traceName;

	if (layerColor.isValid()) {

		trace.color = layerColor;

	}

	trace.opType = laserapp::LayerOperationType::Cut;

	trace.passes = 1;

	doc.layers.push_back(trace);

	return doc.layers.size() - 1;

}

void MainWindow::applyTransformToShape(laserapp::SvgShape &shape, const QTransform &t) {
	misc_helpers::applyTransformToShape(shape, t);
}
