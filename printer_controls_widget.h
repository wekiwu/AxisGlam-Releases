// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// printer_controls_widget.h — Temperature, fan, and heater controls for 3D printers.

#include <QWidget>
#include <QVector>
#include <QLabel>
#include <QPushButton>
#include <QDoubleSpinBox>
#include <QSlider>
#include <QProgressBar>

#include "thermal_state.h"

namespace laserapp {

class LaserController;

class PrinterControlsWidget : public QWidget {
	Q_OBJECT

public:
	explicit PrinterControlsWidget(QWidget *parent = nullptr);

	void setController(LaserController *ctrl) { controller_ = ctrl; }
	void updateThermalState(const ThermalState &state);

signals:
	void extruderTempRequested(int index, double celsius);
	void bedTempRequested(double celsius);
	void fanSpeedRequested(int index, int speed0to255);

private:
	struct HeaterRow {
		QLabel *nameLabel = nullptr;
		QLabel *currentLabel = nullptr;
		QLabel *targetLabel = nullptr;
		QProgressBar *bar = nullptr;
		QDoubleSpinBox *setSpin = nullptr;
		QPushButton *setBtn = nullptr;
		QPushButton *offBtn = nullptr;
	};

	void buildUi();
	void addHeaterRow(const QString &name, int heaterIndex, bool isBed);
	void updateHeaterRow(HeaterRow &row, double current, double target);
	QColor tempColor(double current, double target) const;

	LaserController *controller_ = nullptr;
	QVector<HeaterRow> heaterRows_;

	// Fan
	QSlider *fanSlider_ = nullptr;
	QLabel *fanLabel_ = nullptr;
	QPushButton *fanOffBtn_ = nullptr;
};

} // namespace laserapp
