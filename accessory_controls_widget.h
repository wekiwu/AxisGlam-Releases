// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// accessory_controls_widget.h -- Unified accessory panel.
//
// Dynamically shows sub-widgets for configured accessories:
// vacuum table zones, dust collection toggle, enclosure door/exhaust/lighting,
// air assist slider, and conveyor controls.

#include <QWidget>
#include <QLabel>
#include <QSlider>
#include <QPushButton>
#include <QProgressBar>

class QVBoxLayout;

namespace laserapp {

class MachineSession;
class VacuumTableController;
class DustCollectionController;
class EnclosureController;
class VariableAirAssistController;
class ConveyorController;

class AccessoryControlsWidget : public QWidget {
	Q_OBJECT
public:
	explicit AccessoryControlsWidget(QWidget *parent = nullptr);

	void setSession(MachineSession *session);

private:
	void rebuildUi();
	void buildVacuumSection(QVBoxLayout *layout);
	void buildDustSection(QVBoxLayout *layout);
	void buildEnclosureSection(QVBoxLayout *layout);
	void buildAirAssistSection(QVBoxLayout *layout);
	void buildConveyorSection(QVBoxLayout *layout);

	MachineSession *session_ = nullptr;
};

} // namespace laserapp
