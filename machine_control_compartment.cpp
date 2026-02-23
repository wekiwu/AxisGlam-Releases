#include "pch.h"
#include "machine_control_compartment.h"
#include "laser_controller.h"
#include "machine_session.h"

#include <QVBoxLayout>
#include <QLabel>

namespace laserapp {

// ─── Styling helpers ────────────────────────────────────────────────────────

static QLabel *makeSectionLabel(const QString &text, const QColor &accent, QWidget *parent) {
	auto *lbl = new QLabel(text, parent);
	lbl->setStyleSheet(
		QStringLiteral("QLabel { color: rgba(%1,%2,%3,0.50); "
		               "font-size: 8px; font-weight: 700; letter-spacing: 1px; "
		               "background: transparent; border: none; padding: 0px; }")
		.arg(accent.red()).arg(accent.green()).arg(accent.blue()));
	return lbl;
}

// ---------------------------------------------------------------------------

static QColor accentForCategory(MachineCategory cat) {
	switch (cat) {
	case MachineCategory::LaserEngraver:
	case MachineCategory::LaserCutter:   return QColor(255, 80, 80);
	case MachineCategory::CncMill:       return QColor(64, 180, 255);
	case MachineCategory::Printer3D:     return QColor(255, 120, 50);
	case MachineCategory::MultiAxisRobot:return QColor(180, 100, 255);
	case MachineCategory::PlasmaTable:   return QColor(255, 200, 0);
	case MachineCategory::VinylCutter:   return QColor(100, 255, 200);
	}
	return QColor(64, 180, 255);
}

// ---------------------------------------------------------------------------

MachineControlCompartment::MachineControlCompartment(QWidget *parent)
	: CanvasCompartment(parent)
{
	setCompartmentStyle(QStringLiteral("MACHINE CONTROL"), QColor(64, 180, 255), 320, 0);
	setMaximumHeight(600);
	createContent();
}

void MachineControlCompartment::createContent()
{
	rebuildForCategory();
}

void MachineControlCompartment::setController(LaserController *ctrl)
{
	controller_ = ctrl;
	if (cncControls_) cncControls_->setController(ctrl);
	if (printerControls_) printerControls_->setController(ctrl);

	if (dro_) {
		connect(dro_, &DroWidget::zeroAxisRequested, this, [this](char axis) {
			if (controller_)
				controller_->sendCommand(QStringLiteral("G10 L20 P0 %1 0").arg(QChar(axis)));
		});
		connect(dro_, &DroWidget::zeroAllRequested, this, [this]() {
			if (controller_)
				controller_->sendCommand(QStringLiteral("G10 L20 P0 X0 Y0 Z0"));
		});
	}
}

void MachineControlCompartment::setSession(MachineSession *session)
{
	session_ = session;
	if (accessoryControls_)
		accessoryControls_->setSession(session);
	if (plasmaControls_ && session)
		plasmaControls_->setThcController(session->plasmaTHC());
}

void MachineControlCompartment::setMachineCategory(MachineCategory cat)
{
	if (cat == category_) return;
	category_ = cat;
	rebuildForCategory();
}

void MachineControlCompartment::rebuildForCategory()
{
	// Clear existing content
	auto *layout = contentLayout();
	if (!layout) return;

	QLayoutItem *item;
	while ((item = layout->takeAt(0)) != nullptr) {
		delete item->widget();
		delete item;
	}
	dro_ = nullptr;
	cncControls_ = nullptr;
	printerControls_ = nullptr;
	plasmaControls_ = nullptr;
	accessoryControls_ = nullptr;

	const QColor accent = accentForCategory(category_);

	// POSITION section header
	layout->addWidget(makeSectionLabel(QStringLiteral("POSITION"), accent, getContentWidget()));
	layout->addSpacing(2);

	// DRO is always present
	dro_ = new DroWidget();

	switch (category_) {
	case MachineCategory::LaserEngraver:
	case MachineCategory::LaserCutter:
	case MachineCategory::VinylCutter:
		// Laser/cutter: simple X/Y/Z DRO
		dro_->setVisibleAxes({'X', 'Y', 'Z'});
		dro_->setShowFeedRate(true);
		layout->addWidget(dro_);
		break;

	case MachineCategory::PlasmaTable: {
		// Plasma: X/Y/Z DRO + THC controls
		dro_->setVisibleAxes({'X', 'Y', 'Z'});
		dro_->setShowFeedRate(true);
		layout->addWidget(dro_);

		layout->addSpacing(6);

		plasmaControls_ = new PlasmaControlsWidget();
		layout->addWidget(plasmaControls_);
		break;
	}

	case MachineCategory::CncMill: {
		// CNC: XYZ DRO + spindle + coolant + tool
		dro_->setVisibleAxes({'X', 'Y', 'Z'});
		dro_->setShowFeedRate(true);
		dro_->setShowSpindleSpeed(true);
		dro_->setShowActiveWcs(true);
		dro_->setShowActiveTool(true);
		layout->addWidget(dro_);

		layout->addSpacing(6);

		cncControls_ = new CncControlsWidget();
		if (controller_) cncControls_->setController(controller_);
		layout->addWidget(cncControls_);
		break;
	}

	case MachineCategory::Printer3D: {
		// 3D printer: XYZ DRO + temperatures
		dro_->setVisibleAxes({'X', 'Y', 'Z'});
		dro_->setShowFeedRate(true);
		layout->addWidget(dro_);

		layout->addSpacing(6);

		printerControls_ = new PrinterControlsWidget();
		if (controller_) printerControls_->setController(controller_);
		layout->addWidget(printerControls_);
		break;
	}

	case MachineCategory::MultiAxisRobot:
		// Robot: 6-axis DRO
		dro_->setVisibleAxes({'X', 'Y', 'Z', 'A', 'B', 'C'});
		dro_->setShowFeedRate(true);
		dro_->setShowActiveTool(true);
		layout->addWidget(dro_);
		break;
	}

	// Update title/color based on category
	switch (category_) {
	case MachineCategory::LaserEngraver:
	case MachineCategory::LaserCutter:
		setCompartmentStyle(QStringLiteral("LASER CONTROL"), accent, 320, 0);
		break;
	case MachineCategory::CncMill:
		setCompartmentStyle(QStringLiteral("CNC CONTROL"), accent, 320, 0);
		break;
	case MachineCategory::Printer3D:
		setCompartmentStyle(QStringLiteral("3D PRINTER"), accent, 320, 0);
		break;
	case MachineCategory::MultiAxisRobot:
		setCompartmentStyle(QStringLiteral("ROBOT CONTROL"), accent, 320, 0);
		break;
	case MachineCategory::PlasmaTable:
		setCompartmentStyle(QStringLiteral("PLASMA CONTROL"), accent, 320, 0);
		break;
	case MachineCategory::VinylCutter:
		setCompartmentStyle(QStringLiteral("BLADE CONTROL"), accent, 320, 0);
		break;
	}

	// Accessory controls — shown for all categories when a session has accessories
	layout->addSpacing(6);
	accessoryControls_ = new AccessoryControlsWidget();
	if (session_)
		accessoryControls_->setSession(session_);
	layout->addWidget(accessoryControls_);

	setMaximumHeight(600);
	// Trigger re-layout if already visible
	if (isVisible()) {
		adjustSize();
	}
}

void MachineControlCompartment::updateFromStatus(const ControllerStatus &status)
{
	if (dro_) dro_->updateFromStatus(status);
	if (cncControls_) {
		cncControls_->updateSpindleSpeed(status.spindleSpeed);
		cncControls_->updateActiveTool(status.activeTool);
	}
}

void MachineControlCompartment::updateThermalState(const ThermalState &state)
{
	if (printerControls_)
		printerControls_->updateThermalState(state);
}

} // namespace laserapp
