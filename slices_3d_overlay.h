// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"
#include "mesh_slicer.h"

#include <QComboBox>
#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>

class Slices3dOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit Slices3dOverlay(GeneratorOverlayHost *host,
							  QWidget *canvasContainer,
							  QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("3D SLICER"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/3DSlices/"); }
	int overlayWidth() const override { return 320; }
	int overlayMaxHeight() const override { return 700; }
	QColor accentColor() const override { return QColor(80, 140, 220); }

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;
	void updateLivePreview() override;
	QString previewId() const override { return QString(); }

private slots:
	void onBrowseClicked();
	void onSliceClicked();

private:
	void updateRibsVisibility();
	void doSlice();

	// File
	QLineEdit *fileEdit_ = nullptr;
	QPushButton *browseBtn_ = nullptr;

	// Mode
	QComboBox *modeCombo_ = nullptr;
	QComboBox *axisCombo_ = nullptr;
	QDoubleSpinBox *thicknessSpin_ = nullptr;

	// Units & scaling
	QComboBox *unitsCombo_ = nullptr;
	QComboBox *scaleModeCombo_ = nullptr;
	QDoubleSpinBox *scaleFactorSpin_ = nullptr;
	QDoubleSpinBox *targetHeightSpin_ = nullptr;
	QDoubleSpinBox *targetMaxSpin_ = nullptr;

	// Hollow
	QCheckBox *hollowCheck_ = nullptr;
	QDoubleSpinBox *shellSpin_ = nullptr;

	// Infill
	QCheckBox *infillCheck_ = nullptr;
	QDoubleSpinBox *infillSpacingSpin_ = nullptr;
	QDoubleSpinBox *infillAngleSpin_ = nullptr;

	// Labels
	QCheckBox *labelsCheck_ = nullptr;

	// Ribs
	QDoubleSpinBox *materialThickSpin_ = nullptr;
	QDoubleSpinBox *slotKerfSpin_ = nullptr;

	// Slice button + status
	QPushButton *sliceBtn_ = nullptr;
	QLabel *statusLabel_ = nullptr;

	// Cached results
	laserapp::MeshImportResult cachedMesh_;
	laserapp::SlicesResult slicedResult_;
	laserapp::SlicesResult ribsA_, ribsB_;
	laserapp::SliceAxis ribsAxisA_ = laserapp::SliceAxis::X;
	laserapp::SliceAxis ribsAxisB_ = laserapp::SliceAxis::Y;
	bool hasSliced_ = false;
	bool ribsMode_ = false;
};
