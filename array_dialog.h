// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QDialog>
#include <QRectF>

class QSpinBox;
class QDoubleSpinBox;
class QCheckBox;
class QRadioButton;
class QGroupBox;
class QWidget;

namespace laserapp { struct SvgLayer; }

class ArrayDialog : public QDialog {
	Q_OBJECT
public:
	struct Result {
		bool isLinear = true;
		// Linear
		int cols = 5;
		int rows = 5;
		double gapX = 5.0;
		double gapY = 5.0;
		double brickOffset = 0.0;
		bool brickEveryOther = true;
		// Circular
		int circCount = 8;
		double circAngle = 360.0;
		double circRadius = 50.0;
		double circGap = 0.0;
		bool circRotate = false;
		double circOffsetRadius = 0.0;
		double circOffsetAngle = 0.0;
		bool circAlternateOffsets = false;
		// Test grid
		bool testGrid = false;
		double speedStart = 6000.0;
		double speedStep = 100.0;
		int powerStart = 200;
		int powerStep = 10;
	};

	explicit ArrayDialog(const QRectF &selectionBounds,
						 const laserapp::SvgLayer &baseLayer,
						 QWidget *parent = nullptr);

	Result result() const;

signals:
	void parametersChanged();

private:
	void onModeChanged();
	void emitChanged();

	// Mode
	QRadioButton *linearRadio_ = nullptr;
	QRadioButton *circularRadio_ = nullptr;

	// Linear controls
	QWidget *linearPanel_ = nullptr;
	QSpinBox *cols_ = nullptr;
	QSpinBox *rows_ = nullptr;
	QDoubleSpinBox *gapX_ = nullptr;
	QDoubleSpinBox *gapY_ = nullptr;
	QDoubleSpinBox *brickOffset_ = nullptr;
	QCheckBox *brickEveryOther_ = nullptr;

	// Circular controls
	QWidget *circularPanel_ = nullptr;
	QSpinBox *circCount_ = nullptr;
	QDoubleSpinBox *circAngle_ = nullptr;
	QDoubleSpinBox *circRadius_ = nullptr;
	QDoubleSpinBox *circGap_ = nullptr;
	QCheckBox *circRotate_ = nullptr;
	QDoubleSpinBox *circOffsetRadius_ = nullptr;
	QDoubleSpinBox *circOffsetAngle_ = nullptr;
	QCheckBox *circAlternateOffsets_ = nullptr;

	// Test grid
	QGroupBox *testGridGroup_ = nullptr;
	QDoubleSpinBox *speedStart_ = nullptr;
	QDoubleSpinBox *speedStep_ = nullptr;
	QSpinBox *powerStart_ = nullptr;
	QSpinBox *powerStep_ = nullptr;
};
