// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QDialog>

class QComboBox;
class QSpinBox;
class QLabel;
class QPushButton;
class QListWidget;

namespace laserapp {
struct SvgDocument;
}

/// Dialog for exporting designs to professional laser/CNC cutting services.
/// Provides a curated list of services, material selection, and one-click
/// SVG/DXF export + browser launch.
class OrderCuttingDialog : public QDialog {
	Q_OBJECT
public:
	explicit OrderCuttingDialog(const laserapp::SvgDocument *doc, QWidget *parent = nullptr);

private:
	void exportAndOpen();
	void updateEstimate();

	const laserapp::SvgDocument *doc_;

	QListWidget *serviceList_;
	QComboBox *materialCombo_;
	QComboBox *thicknessCombo_;
	QSpinBox *quantitySpin_;
	QLabel *sizeLabel_;
	QLabel *estimateLabel_;
	QPushButton *exportBtn_;
};
