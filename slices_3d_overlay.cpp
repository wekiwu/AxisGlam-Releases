// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "slices_3d_overlay.h"
#include "mainwindow.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>

#include <clipper2/clipper.h>
#include <cmath>

Slices3dOverlay::Slices3dOverlay(GeneratorOverlayHost *host,
								   QWidget *canvasContainer,
								   QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

// ─── Form ──────────────────────────────────────────────────────────────────

void Slices3dOverlay::buildForm(QFormLayout *form) {
	auto *note = new QLabel(QStringLiteral(
		"Slice an STL/OBJ mesh into 2D cuttable parts.\n"
		"Press 'Slice' after changing parameters."), this);
	note->setWordWrap(true);
	note->setStyleSheet(QStringLiteral("color: rgba(255,255,255,0.6); font-size: 10px;"));
	form->addRow(note);

	// File picker
	fileEdit_ = new QLineEdit(this);
	fileEdit_->setPlaceholderText(QStringLiteral("Choose STL or OBJ..."));
	browseBtn_ = new QPushButton(QStringLiteral("..."), this);
	browseBtn_->setMaximumWidth(30);
	auto *fileRow = new QHBoxLayout();
	fileRow->addWidget(fileEdit_, 1);
	fileRow->addWidget(browseBtn_);
	form->addRow(QStringLiteral("Mesh:"), fileRow);
	connect(browseBtn_, &QPushButton::clicked, this, &Slices3dOverlay::onBrowseClicked);

	// Mode
	modeCombo_ = new QComboBox(this);
	modeCombo_->addItem(QStringLiteral("Stacked slices (glue)"), 0);
	modeCombo_->addItem(QStringLiteral("Ribs (interlocking)"), 1);
	form->addRow(QStringLiteral("Mode:"), modeCombo_);

	axisCombo_ = new QComboBox(this);
	axisCombo_->addItem(QStringLiteral("Z (XY slices)"), static_cast<int>(laserapp::SliceAxis::Z));
	axisCombo_->addItem(QStringLiteral("Y (XZ slices)"), static_cast<int>(laserapp::SliceAxis::Y));
	axisCombo_->addItem(QStringLiteral("X (YZ slices)"), static_cast<int>(laserapp::SliceAxis::X));
	form->addRow(QStringLiteral("Axis:"), axisCombo_);

	thicknessSpin_ = new QDoubleSpinBox(this);
	thicknessSpin_->setRange(0.1, 200.0); thicknessSpin_->setDecimals(3);
	thicknessSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Thickness:"), thicknessSpin_);

	// Units & scale
	unitsCombo_ = new QComboBox(this);
	unitsCombo_->addItem(QStringLiteral("Millimeters"), 0);
	unitsCombo_->addItem(QStringLiteral("Inches"), 1);
	form->addRow(QStringLiteral("Units:"), unitsCombo_);

	scaleModeCombo_ = new QComboBox(this);
	scaleModeCombo_->addItem(QStringLiteral("Scale factor"), 0);
	scaleModeCombo_->addItem(QStringLiteral("Target height"), 1);
	scaleModeCombo_->addItem(QStringLiteral("Target max dim"), 2);
	form->addRow(QStringLiteral("Scale:"), scaleModeCombo_);

	scaleFactorSpin_ = new QDoubleSpinBox(this);
	scaleFactorSpin_->setRange(0.001, 1000.0); scaleFactorSpin_->setDecimals(6);
	scaleFactorSpin_->setValue(1.0);
	form->addRow(QStringLiteral("Factor:"), scaleFactorSpin_);

	targetHeightSpin_ = new QDoubleSpinBox(this);
	targetHeightSpin_->setRange(0.1, 100000.0); targetHeightSpin_->setDecimals(3);
	targetHeightSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Target H:"), targetHeightSpin_);

	targetMaxSpin_ = new QDoubleSpinBox(this);
	targetMaxSpin_->setRange(0.1, 100000.0); targetMaxSpin_->setDecimals(3);
	targetMaxSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Target max:"), targetMaxSpin_);

	// Hollow
	hollowCheck_ = new QCheckBox(QStringLiteral("Hollow ring shell"), this);
	form->addRow(hollowCheck_);

	shellSpin_ = new QDoubleSpinBox(this);
	shellSpin_->setRange(0.1, 200.0); shellSpin_->setDecimals(3);
	shellSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Shell:"), shellSpin_);

	// Infill
	infillCheck_ = new QCheckBox(QStringLiteral("Rectilinear infill"), this);
	form->addRow(infillCheck_);

	infillSpacingSpin_ = new QDoubleSpinBox(this);
	infillSpacingSpin_->setRange(0.2, 500.0); infillSpacingSpin_->setDecimals(3);
	infillSpacingSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Spacing:"), infillSpacingSpin_);

	infillAngleSpin_ = new QDoubleSpinBox(this);
	infillAngleSpin_->setRange(-180.0, 180.0); infillAngleSpin_->setDecimals(1);
	infillAngleSpin_->setSuffix(QStringLiteral(" deg"));
	form->addRow(QStringLiteral("Angle:"), infillAngleSpin_);

	// Labels
	labelsCheck_ = new QCheckBox(QStringLiteral("Add labels"), this);
	form->addRow(labelsCheck_);

	// Ribs-only
	materialThickSpin_ = new QDoubleSpinBox(this);
	materialThickSpin_->setRange(0.1, 50.0); materialThickSpin_->setDecimals(3);
	materialThickSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Material:"), materialThickSpin_);

	slotKerfSpin_ = new QDoubleSpinBox(this);
	slotKerfSpin_->setRange(0.0, 2.0); slotKerfSpin_->setDecimals(3);
	slotKerfSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Slot kerf:"), slotKerfSpin_);

	// Slice button
	sliceBtn_ = new QPushButton(QStringLiteral("Slice"), this);
	sliceBtn_->setStyleSheet(QStringLiteral(
		"QPushButton { background: rgba(60,120,200,0.8); color: white; "
		"border: 1px solid rgba(60,120,200,0.5); border-radius: 4px; padding: 6px 12px; }"
		"QPushButton:hover { background: rgba(70,140,220,0.9); }"));
	form->addRow(sliceBtn_);
	connect(sliceBtn_, &QPushButton::clicked, this, &Slices3dOverlay::onSliceClicked);

	// Status
	statusLabel_ = new QLabel(QStringLiteral("Ready."), this);
	statusLabel_->setWordWrap(true);
	statusLabel_->setStyleSheet(QStringLiteral("color: rgba(255,255,255,0.55); font-size: 10px;"));
	form->addRow(statusLabel_);

	// Visibility toggle for ribs-only fields
	connect(modeCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this, [this] { updateRibsVisibility(); });
	connect(scaleModeCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this, [this] {
		const int m = scaleModeCombo_->currentIndex();
		scaleFactorSpin_->setVisible(m == 0);
		targetHeightSpin_->setVisible(m == 1);
		targetMaxSpin_->setVisible(m == 2);
	});

	updateRibsVisibility();
}

void Slices3dOverlay::updateRibsVisibility() {
	const bool ribs = modeCombo_->currentIndex() == 1;
	materialThickSpin_->setVisible(ribs);
	slotKerfSpin_->setVisible(ribs);
	hollowCheck_->setVisible(!ribs);
	shellSpin_->setVisible(!ribs);
	infillCheck_->setVisible(!ribs);
	infillSpacingSpin_->setVisible(!ribs);
	infillAngleSpin_->setVisible(!ribs);
}

// ─── Settings ──────────────────────────────────────────────────────────────

void Slices3dOverlay::loadSettings(QSettings &s) {
	fileEdit_->setText(s.value(QStringLiteral("path")).toString());
	modeCombo_->setCurrentIndex(std::clamp(s.value(QStringLiteral("mode"), 0).toInt(), 0, 1));
	axisCombo_->setCurrentIndex(std::clamp(s.value(QStringLiteral("axis"), 0).toInt(), 0, 2));
	thicknessSpin_->setValue(s.value(QStringLiteral("sliceThicknessMm"), 3.0).toDouble());
	unitsCombo_->setCurrentIndex(std::clamp(s.value(QStringLiteral("modelUnitsIndex"), 0).toInt(), 0, 1));
	scaleModeCombo_->setCurrentIndex(std::clamp(s.value(QStringLiteral("scaleModeIndex"), 0).toInt(), 0, 2));
	scaleFactorSpin_->setValue(s.value(QStringLiteral("scaleFactor"), 1.0).toDouble());
	targetHeightSpin_->setValue(s.value(QStringLiteral("targetHeightMm"), 50.0).toDouble());
	targetMaxSpin_->setValue(s.value(QStringLiteral("targetMaxDimMm"), 100.0).toDouble());
	hollowCheck_->setChecked(s.value(QStringLiteral("hollowEnabled"), false).toBool());
	shellSpin_->setValue(s.value(QStringLiteral("shellThicknessMm"), 2.0).toDouble());
	infillCheck_->setChecked(s.value(QStringLiteral("infillEnabled"), false).toBool());
	infillSpacingSpin_->setValue(s.value(QStringLiteral("infillSpacingMm"), 8.0).toDouble());
	infillAngleSpin_->setValue(s.value(QStringLiteral("infillAngleDeg"), 0.0).toDouble());
	labelsCheck_->setChecked(s.value(QStringLiteral("labelsEnabled"), false).toBool());
	materialThickSpin_->setValue(s.value(QStringLiteral("materialThicknessMm"), 3.0).toDouble());
	slotKerfSpin_->setValue(s.value(QStringLiteral("slotKerfMm"), 0.1).toDouble());

	updateRibsVisibility();
	const int sm = scaleModeCombo_->currentIndex();
	scaleFactorSpin_->setVisible(sm == 0);
	targetHeightSpin_->setVisible(sm == 1);
	targetMaxSpin_->setVisible(sm == 2);
}

void Slices3dOverlay::saveSettings(QSettings &s) {
	s.setValue(QStringLiteral("path"), fileEdit_->text());
	s.setValue(QStringLiteral("mode"), modeCombo_->currentIndex());
	s.setValue(QStringLiteral("axis"), axisCombo_->currentIndex());
	s.setValue(QStringLiteral("sliceThicknessMm"), thicknessSpin_->value());
	s.setValue(QStringLiteral("modelUnitsIndex"), unitsCombo_->currentIndex());
	s.setValue(QStringLiteral("scaleModeIndex"), scaleModeCombo_->currentIndex());
	s.setValue(QStringLiteral("scaleFactor"), scaleFactorSpin_->value());
	s.setValue(QStringLiteral("targetHeightMm"), targetHeightSpin_->value());
	s.setValue(QStringLiteral("targetMaxDimMm"), targetMaxSpin_->value());
	s.setValue(QStringLiteral("hollowEnabled"), hollowCheck_->isChecked());
	s.setValue(QStringLiteral("shellThicknessMm"), shellSpin_->value());
	s.setValue(QStringLiteral("infillEnabled"), infillCheck_->isChecked());
	s.setValue(QStringLiteral("infillSpacingMm"), infillSpacingSpin_->value());
	s.setValue(QStringLiteral("infillAngleDeg"), infillAngleSpin_->value());
	s.setValue(QStringLiteral("labelsEnabled"), labelsCheck_->isChecked());
	s.setValue(QStringLiteral("materialThicknessMm"), materialThickSpin_->value());
	s.setValue(QStringLiteral("slotKerfMm"), slotKerfSpin_->value());
}

// ─── File picker ───────────────────────────────────────────────────────────

void Slices3dOverlay::onBrowseClicked() {
	const QString path = QFileDialog::getOpenFileName(
		this, QStringLiteral("Open 3D Mesh"),
		fileEdit_->text().isEmpty() ? QString() : QFileInfo(fileEdit_->text()).absolutePath(),
		QStringLiteral("3D Meshes (*.stl *.obj);;All Files (*)"));
	if (!path.isEmpty()) {
		fileEdit_->setText(path);
		hasSliced_ = false;
	}
}

// ─── Slicing ───────────────────────────────────────────────────────────────

void Slices3dOverlay::onSliceClicked() {
	doSlice();
}

void Slices3dOverlay::doSlice() {
	const QString meshPath = fileEdit_->text().trimmed();
	if (meshPath.isEmpty()) {
		statusLabel_->setText(QStringLiteral("No mesh file selected."));
		return;
	}

	statusLabel_->setText(QStringLiteral("Loading mesh..."));
	sliceBtn_->setEnabled(false);
	QApplication::processEvents();

	// Load mesh
	cachedMesh_ = laserapp::loadMeshFromFile(meshPath);
	if (!cachedMesh_.ok()) {
		statusLabel_->setText(QStringLiteral("Load failed: %1").arg(cachedMesh_.error));
		sliceBtn_->setEnabled(true);
		hasSliced_ = false;
		return;
	}

	// Compute scale
	const double baseToMm = (unitsCombo_->currentIndex() == 1) ? 25.4 : 1.0;
	double extraScale = 1.0;

	if (scaleModeCombo_->currentIndex() == 0) {
		extraScale = scaleFactorSpin_->value();
	} else {
		// Compute mesh bounds
		QVector3D bmin(1e30f, 1e30f, 1e30f), bmax(-1e30f, -1e30f, -1e30f);
		for (const auto &v : cachedMesh_.mesh.vertices) {
			bmin.setX(std::min(bmin.x(), v.x()));
			bmin.setY(std::min(bmin.y(), v.y()));
			bmin.setZ(std::min(bmin.z(), v.z()));
			bmax.setX(std::max(bmax.x(), v.x()));
			bmax.setY(std::max(bmax.y(), v.y()));
			bmax.setZ(std::max(bmax.z(), v.z()));
		}
		const QVector3D span = bmax - bmin;
		const double spanMm[3] = {double(span.x()) * baseToMm,
								  double(span.y()) * baseToMm,
								  double(span.z()) * baseToMm};

		if (scaleModeCombo_->currentIndex() == 1) {
			// Target height along slice axis
			const int axIdx = axisCombo_->currentData().toInt();
			const double axisSpan = std::max(0.001, spanMm[axIdx]);
			extraScale = targetHeightSpin_->value() / axisSpan;
		} else {
			const double maxSpan = std::max({spanMm[0], spanMm[1], spanMm[2], 0.001});
			extraScale = targetMaxSpin_->value() / maxSpan;
		}
	}

	const double modelUnitsToMm = baseToMm * extraScale;
	ribsMode_ = (modeCombo_->currentIndex() == 1);

	statusLabel_->setText(QStringLiteral("Slicing..."));
	QApplication::processEvents();

	if (!ribsMode_) {
		laserapp::SliceSettings ss;
		ss.axis = static_cast<laserapp::SliceAxis>(axisCombo_->currentData().toInt());
		ss.sliceThicknessMm = thicknessSpin_->value();
		ss.modelUnitsToMm = modelUnitsToMm;
		ss.hollowEnabled = hollowCheck_->isChecked();
		ss.shellThicknessMm = shellSpin_->value();
		ss.infillEnabled = infillCheck_->isChecked();
		ss.infillSpacingMm = infillSpacingSpin_->value();
		ss.infillAngleDeg = infillAngleSpin_->value();

		slicedResult_ = laserapp::sliceMeshTo2D(cachedMesh_.mesh, ss);

		if (!slicedResult_.ok()) {
			statusLabel_->setText(QStringLiteral("Slice failed: %1").arg(
				slicedResult_.error.isEmpty() ? QStringLiteral("no slices") : slicedResult_.error));
			sliceBtn_->setEnabled(true);
			hasSliced_ = false;
			return;
		}

		hasSliced_ = true;
		statusLabel_->setText(QString("Sliced: %1 slices. Press ENTER to commit.")
								 .arg(slicedResult_.slices.size()));
	} else {
		// Ribs mode: two orthogonal slice sets
		const auto mainAxis = static_cast<laserapp::SliceAxis>(axisCombo_->currentData().toInt());
		laserapp::SliceAxis axA, axB;

		if (mainAxis == laserapp::SliceAxis::Z) {
			axA = laserapp::SliceAxis::X;
			axB = laserapp::SliceAxis::Y;
		} else if (mainAxis == laserapp::SliceAxis::Y) {
			axA = laserapp::SliceAxis::X;
			axB = laserapp::SliceAxis::Z;
		} else {
			axA = laserapp::SliceAxis::Y;
			axB = laserapp::SliceAxis::Z;
		}

		ribsAxisA_ = axA;
		ribsAxisB_ = axB;

		laserapp::SliceSettings sa;
		sa.axis = axA;
		sa.sliceThicknessMm = thicknessSpin_->value();
		sa.modelUnitsToMm = modelUnitsToMm;

		laserapp::SliceSettings sb = sa;
		sb.axis = axB;

		ribsA_ = laserapp::sliceMeshTo2D(cachedMesh_.mesh, sa);
		ribsB_ = laserapp::sliceMeshTo2D(cachedMesh_.mesh, sb);

		if (!ribsA_.ok() && !ribsB_.ok()) {
			statusLabel_->setText(QStringLiteral("Ribs slicing failed."));
			sliceBtn_->setEnabled(true);
			hasSliced_ = false;
			return;
		}

		hasSliced_ = true;
		statusLabel_->setText(QString("Ribs: %1 + %2 slices. Press ENTER to commit.")
								 .arg(ribsA_.slices.size()).arg(ribsB_.slices.size()));
	}

	sliceBtn_->setEnabled(true);
	updateLivePreview();
}

// ─── Preview ───────────────────────────────────────────────────────────────

QVector<QPainterPath> Slices3dOverlay::generatePreviewPaths() {
	return {}; // Manual slice-based preview
}

void Slices3dOverlay::updateLivePreview() {
	if (!hasSliced_) {
		clearLivePreview();
		return;
	}

	auto *preview = host()->canvasPreview();
	if (!preview) return;

	const QRectF wa = host()->hostWorkAreaRect();

	// Build preview paths from sliced contours, packed in rows
	QPainterPath cutPath;
	QPainterPath infillPath;

	auto addSlicesPreview = [&](const laserapp::SlicesResult &sr) {
		if (!sr.ok()) return;

		// Simple row packing for preview
		double curX = 0, curY = 0, rowH = 0;
		const double gap = 5.0;

		for (const auto &slice : sr.slices) {
			// Compute bounds of this slice
			double minU = 1e30, maxU = -1e30, minV = 1e30, maxV = -1e30;
			for (const auto &path : slice.cutClosed) {
				for (const auto &pt : path) {
					const double u = laserapp::sliceClipperToMm(pt.x);
					const double v = laserapp::sliceClipperToMm(pt.y);
					minU = std::min(minU, u); maxU = std::max(maxU, u);
					minV = std::min(minV, v); maxV = std::max(maxV, v);
				}
			}
			if (minU > maxU) continue;

			const double sliceW = maxU - minU;
			const double sliceH = maxV - minV;

			// Row wrap
			if (curX + sliceW > wa.width() && curX > 0) {
				curX = 0;
				curY += rowH + gap;
				rowH = 0;
			}

			const double dx = wa.left() + curX - minU;
			const double dy = wa.top() + curY - minV;

			// Cut contours
			for (const auto &path : slice.cutClosed) {
				if (path.size() < 2) continue;
				QPainterPath pp;
				pp.moveTo(laserapp::sliceClipperToMm(path[0].x) + dx,
						  laserapp::sliceClipperToMm(path[0].y) + dy);
				for (size_t k = 1; k < path.size(); ++k)
					pp.lineTo(laserapp::sliceClipperToMm(path[k].x) + dx,
							  laserapp::sliceClipperToMm(path[k].y) + dy);
				pp.closeSubpath();
				cutPath.addPath(pp);
			}

			// Infill
			for (const auto &path : slice.infillOpen) {
				if (path.size() < 2) continue;
				QPainterPath pp;
				pp.moveTo(laserapp::sliceClipperToMm(path[0].x) + dx,
						  laserapp::sliceClipperToMm(path[0].y) + dy);
				for (size_t k = 1; k < path.size(); ++k)
					pp.lineTo(laserapp::sliceClipperToMm(path[k].x) + dx,
							  laserapp::sliceClipperToMm(path[k].y) + dy);
				infillPath.addPath(pp);
			}

			curX += sliceW + gap;
			rowH = std::max(rowH, sliceH);
		}
	};

	if (!ribsMode_) {
		addSlicesPreview(slicedResult_);
	} else {
		addSlicesPreview(ribsA_);
		addSlicesPreview(ribsB_);
	}

	// Show cut and infill as separate previews
	preview->setExternalPreview(this, QStringLiteral("3dslice_cut"),
								QVector<QPainterPath>{cutPath},
								QVector<QColor>{QColor(80, 180, 255, 200)}, false);

	if (!infillPath.isEmpty()) {
		preview->setExternalPreview(this, QStringLiteral("3dslice_infill"),
									QVector<QPainterPath>{infillPath},
									QVector<QColor>{QColor(120, 200, 80, 150)}, false);
	}
}

// ─── Commit ────────────────────────────────────────────────────────────────

void Slices3dOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;
	if (!hasSliced_) {
		h->showStatusMessage(QStringLiteral("No sliced data. Click 'Slice' first."), 3000);
		return;
	}

	auto *mw = static_cast<MainWindow*>(h);

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();

	const QString baseName = ribsMode_ ? QStringLiteral("3D Ribs") : QStringLiteral("3D Slices");
	QVector<int> baseLayerVec = mw->ensureGeneratorLayers(after, 1, baseName);
	const int cutLayerIdx = baseLayerVec.isEmpty() ? 0 : baseLayerVec[0];
	after.layers[cutLayerIdx].opType = laserapp::LayerOperationType::Cut;

	// Infill layer
	int infillLayerIdx = cutLayerIdx;
	if (!ribsMode_ && infillCheck_->isChecked()) {
		laserapp::SvgLayer nl = after.layers[cutLayerIdx];
		nl.name = MainWindow::uniqueLayerName(after.layers, QStringLiteral("3D Slices Infill"));
		nl.color = mw->nextLayerColor(after.layers.size());
		nl.opType = laserapp::LayerOperationType::Engrave;
		nl.engraveMode = laserapp::EngraveMode::Line;
		infillLayerIdx = after.layers.size();
		after.layers.push_back(std::move(nl));
	}

	// Label layer
	int labelLayerIdx = cutLayerIdx;
	const bool labelsEnabled = labelsCheck_->isChecked();
	if (labelsEnabled) {
		laserapp::SvgLayer nl = after.layers[cutLayerIdx];
		nl.name = MainWindow::uniqueLayerName(after.layers,
			ribsMode_ ? QStringLiteral("3D Ribs Labels") : QStringLiteral("3D Slices Labels"));
		nl.color = mw->nextLayerColor(after.layers.size());
		nl.opType = laserapp::LayerOperationType::Engrave;
		nl.engraveMode = laserapp::EngraveMode::Line;
		labelLayerIdx = after.layers.size();
		after.layers.push_back(std::move(nl));
	}

	const QRectF wa = h->hostWorkAreaRect();
	const QColor cutColor = after.layers[cutLayerIdx].color;
	const QColor infillColor = (infillLayerIdx != cutLayerIdx)
								   ? after.layers[infillLayerIdx].color : cutColor;
	const QColor labelColor = (labelLayerIdx != cutLayerIdx)
								   ? after.layers[labelLayerIdx].color : cutColor;

	QVector<int> newIndices;
	const double gap = 5.0;

	// Compute max existing group ID so we can assign unique ones
	int maxGid = 0;
	for (const auto &s : after.shapes)
		if (s.groupId > maxGid) maxGid = s.groupId;

	auto addSlicesToDoc = [&](const laserapp::SlicesResult &sr, const QString &setId) {
		if (!sr.ok()) return;

		double curX = 0, curY = 0, rowH = 0;

		for (int si = 0; si < sr.slices.size(); ++si) {
			const auto &slice = sr.slices[si];

			// Compute bounds
			double minU = 1e30, maxU = -1e30, minV = 1e30, maxV = -1e30;
			for (const auto &path : slice.cutClosed) {
				for (const auto &pt : path) {
					const double u = laserapp::sliceClipperToMm(pt.x);
					const double v = laserapp::sliceClipperToMm(pt.y);
					minU = std::min(minU, u); maxU = std::max(maxU, u);
					minV = std::min(minV, v); maxV = std::max(maxV, v);
				}
			}
			if (minU > maxU) continue;

			const double sliceW = maxU - minU;
			const double sliceH = maxV - minV;

			// Row wrap
			if (curX + sliceW > wa.width() && curX > 0) {
				curX = 0;
				curY += rowH + gap;
				rowH = 0;
			}

			const double dx = wa.left() + curX - minU;
			const double dy = wa.top() + curY - minV;
			const int gid = ++maxGid;

			// Cut contours
			for (const auto &path : slice.cutClosed) {
				if (path.size() < 3) continue;
				QVector<QPointF> pts;
				pts.reserve(static_cast<int>(path.size()));
				for (const auto &pt : path)
					pts.push_back(QPointF(laserapp::sliceClipperToMm(pt.x) + dx,
										  laserapp::sliceClipperToMm(pt.y) + dy));

				laserapp::SvgShape s = MainWindow::makePolygonShape(pts);
				s.layerIndex = cutLayerIdx;
				s.style.stroke = cutColor;
				s.style.strokeWidth = 0.1;
				s.style.fillNone = true;
				s.groupId = gid;
				newIndices.push_back(after.shapes.size());
				after.shapes.push_back(std::move(s));
			}

			// Infill
			for (const auto &path : slice.infillOpen) {
				if (path.size() < 2) continue;
				QVector<QPointF> pts;
				pts.reserve(static_cast<int>(path.size()));
				for (const auto &pt : path)
					pts.push_back(QPointF(laserapp::sliceClipperToMm(pt.x) + dx,
										  laserapp::sliceClipperToMm(pt.y) + dy));

				laserapp::SvgShape s;
				s.type = laserapp::SvgShapeType::Polyline;
				s.points = std::move(pts);
				s.layerIndex = infillLayerIdx;
				s.style.stroke = infillColor;
				s.style.strokeWidth = 0.2;
				s.style.fillNone = true;
				s.groupId = gid;
				newIndices.push_back(after.shapes.size());
				after.shapes.push_back(std::move(s));
			}

			// Label
			if (labelsEnabled) {
				laserapp::SvgShape t;
				t.type = laserapp::SvgShapeType::Text;
				t.layerIndex = labelLayerIdx;
				t.p1 = QPointF(wa.left() + curX + sliceW * 0.5,
							   wa.top() + curY + sliceH * 0.5);
				t.text = QString("%1-%2").arg(setId).arg(si + 1);
				t.fontSize = std::min(sliceW, sliceH) * 0.3;
				if (t.fontSize < 1.5) t.fontSize = 1.5;
				t.style.stroke = labelColor;
				t.style.fillNone = true;
				t.groupId = gid;
				newIndices.push_back(after.shapes.size());
				after.shapes.push_back(std::move(t));
			}

			curX += sliceW + gap;
			rowH = std::max(rowH, sliceH);
		}
	};

	if (!ribsMode_) {
		addSlicesToDoc(slicedResult_, QStringLiteral("S"));
	} else {
		addSlicesToDoc(ribsA_, QStringLiteral("A"));
		addSlicesToDoc(ribsB_, QStringLiteral("B"));
	}

	if (newIndices.isEmpty()) {
		h->showStatusMessage(QStringLiteral("3D slicer produced no shapes."), 3000);
		return;
	}

	h->pushGeneratorCommand(
		ribsMode_ ? QStringLiteral("Generate 3D Ribs") : QStringLiteral("Generate 3D Slices"),
		before, after, newIndices);
	h->showStatusMessage(QString("Generated %1 shape(s) from %2.")
							 .arg(newIndices.size())
							 .arg(ribsMode_ ? QStringLiteral("ribs") : QStringLiteral("slices")),
						 3500);
}
