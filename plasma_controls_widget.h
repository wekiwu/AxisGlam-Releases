// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// plasma_controls_widget.h -- THC display and controls for plasma cutting.
//
// Shows arc voltage bar, Z correction readout, target voltage spinner,
// and start/stop buttons for the torch height controller.

#include <QWidget>
#include <QLabel>
#include <QProgressBar>
#include <QDoubleSpinBox>
#include <QPushButton>

namespace laserapp {

class PlasmaThcController;

class PlasmaControlsWidget : public QWidget {
	Q_OBJECT
public:
	explicit PlasmaControlsWidget(QWidget *parent = nullptr);

	void setThcController(PlasmaThcController *thc);

	void updateVoltage(double volts);
	void updateCorrection(double mm);
	void updateArcState(bool established);
	void updateThcState(bool active);

signals:
	void startThcRequested();
	void stopThcRequested();
	void targetVoltageChanged(double volts);

private:
	void buildUi();

	PlasmaThcController *thc_ = nullptr;

	QLabel *voltageLabel_ = nullptr;
	QProgressBar *voltageBar_ = nullptr;
	QLabel *correctionLabel_ = nullptr;
	QLabel *arcStateLabel_ = nullptr;
	QDoubleSpinBox *targetSpin_ = nullptr;
	QPushButton *startBtn_ = nullptr;
	QPushButton *stopBtn_ = nullptr;
};

} // namespace laserapp
