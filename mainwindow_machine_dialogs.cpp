// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "mainwindow.h"
#include "grbl_controller.h"
#include "machine_helpers.h"
#include "machine_profile_dialog.h"
#include "profiles_manager.h"
#include "controller_registry.h"
#include <QDialog>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QScrollArea>
#include <QComboBox>
#include <QLabel>
#include <QGroupBox>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QCheckBox>
#include <QLineEdit>
#include <QDialogButtonBox>
#include <QPushButton>
#include <QMessageBox>
#include <QSettings>
#include <QStandardPaths>
#include <QDir>

QString MainWindow::grblJobsDirPath() const {

	const QString base = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);

	return QDir(base).filePath("grbl_jobs");

}

void MainWindow::saveMachineType() {

	QSettings s("AxisGlam", "AxisGlam");

	s.setValue("machine/type", machineTypeToString(machineType_));

	s.setValue("machine/controllerType", controllerType_);

	s.setValue("machine/canvasWidthMm", lastGcodeSettings_.canvasWidthMm);

	s.setValue("machine/canvasHeightMm", lastGcodeSettings_.canvasHeightMm);

	s.setValue("machine/beamWidthMm", lastGcodeSettings_.beamWidthMm);

	s.setValue("machine/invertY", lastGcodeSettings_.invertY);

	s.setValue("machine/kerfWidthMm", lastGcodeSettings_.kerfWidthMm);

	s.setValue("machine/kerfMode", int(lastGcodeSettings_.kerfMode));

	s.setValue("machine/mmPerSvgUnit", lastGcodeSettings_.mmPerSvgUnit);

	s.setValue("machine/defaultFeedRateMmPerMin", lastGcodeSettings_.feedRateMmPerMin);

	s.setValue("machine/rapidRateMmPerMin", lastGcodeSettings_.rapidRateMmPerMin);

	s.setValue("machine/defaultPowerS", lastGcodeSettings_.powerS);

	s.setValue("machine/useAbsoluteCoords", lastGcodeSettings_.useAbsolute);

	s.setValue("machine/startFrom", int(lastGcodeSettings_.startFrom));

	s.setValue("machine/jobOrigin", int(lastGcodeSettings_.jobOrigin));

	s.setValue("machine/pathOptimizeMode", int(lastGcodeSettings_.pathOptimizeMode));

	s.setValue("machine/pathOptimizeLookahead", lastGcodeSettings_.pathOptimizeLookahead);

	s.setValue("machine/rasterScanStrategy", int(lastGcodeSettings_.rasterScanStrategy));

	s.setValue("machine/rasterFastBlankTravel", lastGcodeSettings_.rasterFastBlankTravel);

	s.setValue("machine/userOriginX", lastGcodeSettings_.userOriginX);

	s.setValue("machine/userOriginY", lastGcodeSettings_.userOriginY);

	s.setValue("machine/laserWatts", machineLaserWatts_);

	s.setValue("machine/surfaceMode", machineSurfaceModeToInt(machineSurfaceMode_));

	// Rotary settings.

	s.setValue("machine/rotaryRollerDiameterMm", rotaryRollerDiameterMm_);

	s.setValue("machine/rotaryObjectDiameterMm", rotaryObjectDiameterMm_);

	s.setValue("machine/rotaryStepsPerRev", rotaryStepsPerRev_);

	s.setValue("machine/rotaryIsChuck", rotaryIsChuck_);

	s.setValue("machine/rotaryMirrorOutput", rotaryMirrorOutput_);

	s.setValue("machine/rotaryAxis", rotaryAxis_);

	s.setValue("machine/frameLaserOn", frameLaserOn_);

	s.setValue("machine/frameLaserPercent", frameLaserPercent_);

	s.setValue("machine/grblFrameSpeedMmPerMin", grblFrameSpeedMmPerMin_);

	s.setValue("machine/grblFramePowerS", grblFramePowerS_);

	s.setValue("machine/grblAutoHomeInAbsolute", grblAutoHomeInAbsolute_);

	s.setValue("machine/grblAutoUnlockAfterHome", grblAutoUnlockAfterHome_);

	s.setValue("machine/grblAutoUnlockInRelative", grblAutoUnlockInRelative_);

	s.setValue("machine/grblReturnHomeAfterJob", grblReturnHomeAfterJob_);

	s.setValue("machine/grblAirAssistM8", grblAirAssistM8_);

	s.setValue("machine/xtoolWifiHost", xtoolWifiHost_);

	s.setValue("machine/xtoolWifiPort", xtoolWifiPort_);

	s.setValue("machine/xtoolWifiAutoHomeInAbsolute", xtoolWifiAutoHomeInAbsolute_);

	s.setValue("machine/xtoolWifiG92RemapAfterHome", xtoolWifiG92RemapAfterHome_);

	s.setValue("machine/xtoolWifiStartMode", xtoolWifiStartMode_);

}

QString MainWindow::grblSessionDisplayName(const GrblSession &s) const {

	const QString base = s.label.isEmpty() ? QStringLiteral("Controller") : s.label;

	if (s.controller && s.controller->isConnected()) {

		return base + QStringLiteral(" (Connected)");

	}

	return base;

}

QString MainWindow::grblQueueCheckpointPath(int sessionId) {

	const QString base = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);

	return QDir(base).filePath(QStringLiteral("grbl_queue_checkpoint_%1.json").arg(sessionId));

}


void MainWindow::selectMachineType(bool forceDialog) {

		QDialog dlg(this);

		dlg.setWindowTitle("Select Machine Type");

		auto *outer = new QVBoxLayout(&dlg);

		outer->setContentsMargins(10, 10, 10, 10);

		outer->setSpacing(10);



		auto *scroll = new QScrollArea(&dlg);

		scroll->setWidgetResizable(true);

		auto *content = new QWidget(scroll);

		scroll->setWidget(content);

		outer->addWidget(scroll, 1);

		auto *layout = new QVBoxLayout(content);

		layout->setContentsMargins(0, 0, 0, 0);

		layout->setSpacing(10);



		auto *combo = new QComboBox(content);

		combo->addItem(machineTypeDisplayName(laserapp::MachineType::GrblLaser), machineTypeToString(laserapp::MachineType::GrblLaser));

		combo->addItem(machineTypeDisplayName(laserapp::MachineType::GrblSpindle), machineTypeToString(laserapp::MachineType::GrblSpindle));

		combo->addItem(machineTypeDisplayName(laserapp::MachineType::GrblBlade), machineTypeToString(laserapp::MachineType::GrblBlade));

		combo->addItem(QStringLiteral("CNC Mill (4-Axis)"), QStringLiteral("cnc_mill_4axis"));

		combo->addItem(QStringLiteral("CNC Mill (5-Axis)"), QStringLiteral("cnc_mill_5axis"));

		combo->addItem(QStringLiteral("CNC Mill (6-Axis)"), QStringLiteral("cnc_mill_6axis"));

		combo->addItem(QStringLiteral("Centroid CNC"), QStringLiteral("centroid"));

		combo->addItem(QStringLiteral("Rottler CNC"), QStringLiteral("rottler"));

		{

			const int idx = combo->findData(machineTypeToString(machineType_));

			if (idx >= 0) combo->setCurrentIndex(idx);

		}

		layout->addWidget(new QLabel("Machine type:", content));

		layout->addWidget(combo);



		// Controller type selector (communication backend from ControllerRegistry).

		auto *controllerCombo = new QComboBox(content);

		{

			const auto controllers = laserapp::ControllerRegistry::instance().availableControllers();

			for (const auto &info : controllers) {

				// All backends with real controller implementations

				const bool isImplemented = (info.id == QStringLiteral("grbl") || info.id == QStringLiteral("ruida") || info.id == QStringLiteral("smoothie") || info.id == QStringLiteral("galvo") || info.id == QStringLiteral("industrial") || info.id == QStringLiteral("gweike") || info.id == QStringLiteral("k40") || info.id == QStringLiteral("moshi") || info.id == QStringLiteral("newly") || info.id == QStringLiteral("chained"));

				const QString label = isImplemented ? info.displayName

					: QString("%1 (coming soon)").arg(info.displayName);

				controllerCombo->addItem(label, info.id);

			}

			const int idx = controllerCombo->findData(controllerType_);

			if (idx >= 0) controllerCombo->setCurrentIndex(idx);

			else if (controllerCombo->count() > 0) controllerCombo->setCurrentIndex(0);

		}

		controllerCombo->setToolTip(

			QStringLiteral("Select the communication backend for your laser controller.\n"

				"GRBL: G-code streaming for GRBL/Marlin/Smoothie machines.\n"

				"Ruida DSP: For Ruida CO2 laser controllers.\n"

				"K40: For Lihuiyu M2/M3-Nano (K40) via USB HID.\n"

				"Moshiboard: For Moshiboard MS10105 CO2 controllers.\n"

				"NewlyDraw: For NewlyDraw / RayLaser CO2 controllers.\n"

				"Galvo/EZCAD: For fiber laser galvo systems.\n"

				"Smoothie: For Smoothieware/RepRapFirmware.\n"

				"Gweike: For Gweike fiber laser cutting machines (CypCut).\n"

				"Industrial: For Modbus TCP industrial controllers."));

		layout->addWidget(new QLabel("Controller type:", content));

		layout->addWidget(controllerCombo);

		layout->addWidget(new QLabel("Machine profile:", content));

		auto *profileRow = new QWidget(content);

		auto *profileRowLayout = new QHBoxLayout(profileRow);

		profileRowLayout->setContentsMargins(0, 0, 0, 0);

		profileRowLayout->setSpacing(6);

		auto *profileCombo = new QComboBox(profileRow);

		profileCombo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

		profileRowLayout->addWidget(profileCombo, 1);

		auto *newProfileBtn = new QPushButton(QStringLiteral("New…"), profileRow);

		newProfileBtn->setToolTip(QStringLiteral("Create a new machine profile (optionally based on the selected profile)"));

		profileRowLayout->addWidget(newProfileBtn);

		auto *editProfileBtn = new QPushButton(QStringLiteral("Edit…"), profileRow);

		editProfileBtn->setToolTip(QStringLiteral("Edit the selected machine profile"));

		profileRowLayout->addWidget(editProfileBtn);

		auto *deleteProfileBtn = new QPushButton(QStringLiteral("Delete"), profileRow);

		deleteProfileBtn->setToolTip(QStringLiteral("Delete the selected machine profile"));

		profileRowLayout->addWidget(deleteProfileBtn);

		layout->addWidget(profileRow);



		auto *detailsGroup = new QGroupBox("Machine Details", content);

		auto *form = new QFormLayout(detailsGroup);

		form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);



		auto *canvasW = new QDoubleSpinBox(content);

		canvasW->setDecimals(1);

		canvasW->setRange(10.0, 10000.0);

		canvasW->setSuffix(" mm");

		canvasW->setValue(lastGcodeSettings_.canvasWidthMm);

		form->addRow("Canvas width", canvasW);



		auto *canvasH = new QDoubleSpinBox(content);

		canvasH->setDecimals(1);

		canvasH->setRange(10.0, 10000.0);

		canvasH->setSuffix(" mm");

		canvasH->setValue(lastGcodeSettings_.canvasHeightMm);

		form->addRow("Canvas height", canvasH);



		auto *beamW = new QDoubleSpinBox(content);

		beamW->setDecimals(3);

		beamW->setRange(0.001, 50.0);

		beamW->setSuffix(" mm");

		beamW->setValue(lastGcodeSettings_.beamWidthMm);

		form->addRow("Beam width", beamW);



		auto *kerfW = new QDoubleSpinBox(content);

		kerfW->setDecimals(3);

		kerfW->setRange(0.0, 50.0);

		kerfW->setSuffix(" mm");

		kerfW->setValue(lastGcodeSettings_.kerfWidthMm);

		form->addRow("Kerf width", kerfW);



		auto *kerfMode = new QComboBox(content);

		kerfMode->addItems({"On path", "Inside", "Outside"});

		kerfMode->setCurrentIndex(int(lastGcodeSettings_.kerfMode));

		form->addRow("Kerf mode", kerfMode);



		auto *mmPerUnit = new QDoubleSpinBox(content);

		mmPerUnit->setDecimals(6);

		mmPerUnit->setRange(0.000001, 10000.0);

		mmPerUnit->setValue(lastGcodeSettings_.mmPerSvgUnit);

		form->addRow("mm per SVG unit", mmPerUnit);



		auto *invertY = new QCheckBox("Invert Y (SVG down → machine up)", content);

		invertY->setChecked(lastGcodeSettings_.invertY);

		form->addRow(QString(), invertY);



		auto *defaultFeed = new QDoubleSpinBox(content);

		defaultFeed->setDecimals(1);

		defaultFeed->setRange(1.0, 50000.0);

		defaultFeed->setValue(lastGcodeSettings_.feedRateMmPerMin);

		form->addRow("Default layer feed (mm/min)", defaultFeed);



		auto *rapid = new QDoubleSpinBox(content);

		rapid->setDecimals(1);

		rapid->setRange(1.0, 50000.0);

		rapid->setValue(lastGcodeSettings_.rapidRateMmPerMin);

		form->addRow("Rapid (mm/min)", rapid);



		auto *defaultPower = new QSpinBox(content);

		defaultPower->setRange(0, 100000);

		defaultPower->setValue(lastGcodeSettings_.powerS);

		const QString powerLabel = (machineType_ == laserapp::MachineType::GrblLaser)

			? QStringLiteral("Default layer power S")

			: (machineType_ == laserapp::MachineType::GrblSpindle

				? QStringLiteral("Default layer spindle speed S")

				: QStringLiteral("Default layer blade pressure S (optional)"));

		defaultPower->setEnabled(machineType_ != laserapp::MachineType::GrblBlade);

		form->addRow(powerLabel, defaultPower);



		// Job Origin / Start From settings (replaces old Coordinate mode)

		form->addRow(new QLabel("<b>Job Origin / Start Position</b>", content), new QWidget(content));



		auto *startFrom = new QComboBox(content);

		startFrom->addItem("Absolute Coords", int(laserapp::StartFrom::AbsoluteCoords));

		startFrom->addItem("Current Position", int(laserapp::StartFrom::CurrentPosition));

		startFrom->addItem("User Origin", int(laserapp::StartFrom::UserOrigin));

		startFrom->setCurrentIndex(startFrom->findData(int(lastGcodeSettings_.startFrom)));

		if (startFrom->currentIndex() < 0) startFrom->setCurrentIndex(0);

		startFrom->setToolTip("Absolute: use machine coordinates.\nCurrent Position: laser head position is job origin (uses G92).\nUser Origin: custom origin point.");

		form->addRow("Start From", startFrom);



		auto *jobOrigin = new QComboBox(content);

		jobOrigin->addItem("Top-Left", int(laserapp::JobOrigin::TopLeft));

		jobOrigin->addItem("Top-Center", int(laserapp::JobOrigin::Top));

		jobOrigin->addItem("Top-Right", int(laserapp::JobOrigin::TopRight));

		jobOrigin->addItem("Center-Left", int(laserapp::JobOrigin::Left));

		jobOrigin->addItem("Center", int(laserapp::JobOrigin::Center));

		jobOrigin->addItem("Center-Right", int(laserapp::JobOrigin::Right));

		jobOrigin->addItem("Bottom-Left", int(laserapp::JobOrigin::BottomLeft));

		jobOrigin->addItem("Bottom-Center", int(laserapp::JobOrigin::Bottom));

		jobOrigin->addItem("Bottom-Right", int(laserapp::JobOrigin::BottomRight));

		jobOrigin->setCurrentIndex(jobOrigin->findData(int(lastGcodeSettings_.jobOrigin)));

		if (jobOrigin->currentIndex() < 0) jobOrigin->setCurrentIndex(4); // Center default

		jobOrigin->setToolTip("Which corner/center of the job bounds aligns to the start position.");

		form->addRow("Job Origin", jobOrigin);



		auto *userOriginX = new QDoubleSpinBox(content);

		userOriginX->setDecimals(3);

		userOriginX->setRange(-10000.0, 10000.0);

		userOriginX->setValue(lastGcodeSettings_.userOriginX);

		userOriginX->setSuffix(" mm");

		auto *userOriginY = new QDoubleSpinBox(content);

		userOriginY->setDecimals(3);

		userOriginY->setRange(-10000.0, 10000.0);

		userOriginY->setValue(lastGcodeSettings_.userOriginY);

		userOriginY->setSuffix(" mm");

		auto *userOriginLayout = new QHBoxLayout();

		userOriginLayout->addWidget(new QLabel("X:", content));

		userOriginLayout->addWidget(userOriginX);

		userOriginLayout->addWidget(new QLabel("Y:", content));

		userOriginLayout->addWidget(userOriginY);

		userOriginLayout->addStretch(1);

		auto *userOriginLabel = new QLabel("User Origin", content);

		form->addRow(userOriginLabel, userOriginLayout);



		auto updateJobOriginVisibility = [&]() {

			bool showUserOrigin = (laserapp::StartFrom(startFrom->currentData().toInt()) == laserapp::StartFrom::UserOrigin);

			userOriginLabel->setVisible(showUserOrigin);

			userOriginX->setVisible(showUserOrigin);

			userOriginY->setVisible(showUserOrigin);

			bool showJobOrigin = (laserapp::StartFrom(startFrom->currentData().toInt()) != laserapp::StartFrom::AbsoluteCoords);

			jobOrigin->setEnabled(showJobOrigin);

		};

		QObject::connect(startFrom, &QComboBox::currentIndexChanged, &dlg, [&](int) { updateJobOriginVisibility(); });

		updateJobOriginVisibility();



		auto *grblAutoHomeAbs = new QCheckBox("Auto home ($H) before sending Absolute Coords jobs", content);

		grblAutoHomeAbs->setChecked(grblAutoHomeInAbsolute_);

		grblAutoHomeAbs->setToolTip(

			"When enabled and Start From is 'Absolute Coords', AxisGlam will send $H before starting a job over a serial GRBL connection.\n"

			"Note: this requires homing to be enabled/configured on the controller.");

		form->addRow(QString(), grblAutoHomeAbs);



		auto *grblAutoUnlockAfterHome = new QCheckBox("After auto-home, send unlock ($X)", content);

		grblAutoUnlockAfterHome->setChecked(grblAutoUnlockAfterHome_);

		grblAutoUnlockAfterHome->setToolTip(

			"When enabled, AxisGlam will send $X immediately after $H when starting a serial job.\n"

			"Useful if your controller sometimes remains in an alarm/locked state after homing.");

		form->addRow(QString(), grblAutoUnlockAfterHome);



		auto *grblAutoUnlockRel = new QCheckBox("Before Current Position jobs, send unlock ($X)", content);

		grblAutoUnlockRel->setChecked(grblAutoUnlockInRelative_);

		grblAutoUnlockRel->setToolTip(

			"When enabled and Start From is 'Current Position', AxisGlam will send $X before starting the job (serial GRBL).\n"

			"This can clear an ALARM/locked state without homing.");

		form->addRow(QString(), grblAutoUnlockRel);

		auto *grblReturnHome = new QCheckBox("Return to home (G0 X0 Y0) after job completes", content);
		grblReturnHome->setChecked(grblReturnHomeAfterJob_);
		grblReturnHome->setToolTip(
			"When enabled, AxisGlam will send G0 X0 Y0 after each job completes to return the head to the origin.\n"
			"This makes it easy to place the next workpiece.");
		form->addRow(QString(), grblReturnHome);

		auto *grblAirAssist = new QCheckBox("Air assist (M8/M9) during serial jobs", content);

		grblAirAssist->setChecked(grblAirAssistM8_);

		grblAirAssist->setToolTip(

			"When enabled, AxisGlam will emit M8 at the start of queued serial GRBL jobs and M9 at the end.\n"

			"Use this for air-assist / fan / coolant outputs wired to GRBL's coolant pins.");

		form->addRow(QString(), grblAirAssist);



		auto updateGrblAutoOptionsEnabled = [&]() {

			const bool on = grblAutoHomeAbs->isChecked();

			grblAutoUnlockAfterHome->setEnabled(on);

		};

		QObject::connect(grblAutoHomeAbs, &QCheckBox::toggled, &dlg, [&](bool) { updateGrblAutoOptionsEnabled(); });

		updateGrblAutoOptionsEnabled();



		auto *laserWatts = new QSpinBox(content);

		laserWatts->setRange(1, 200);

		laserWatts->setSuffix(" W");

		laserWatts->setValue(machineLaserWatts_);

		form->addRow("Laser power", laserWatts);



		auto applyProfileToWidgets = [&](const ProfilesManager::MachineProfile &mp) {

			if (mp.workspaceWidthMm > 0.0) canvasW->setValue(mp.workspaceWidthMm);

			if (mp.workspaceHeightMm > 0.0) canvasH->setValue(mp.workspaceHeightMm);

			const auto ex = mp.extras;

			if (ex.contains(QStringLiteral("beamWidthMm"))) {

				const double bw = ex.value(QStringLiteral("beamWidthMm")).toDouble(0.0);

				if (bw > 0.0) beamW->setValue(bw);

			}

			if (ex.contains(QStringLiteral("invertY"))) {

				invertY->setChecked(ex.value(QStringLiteral("invertY")).toBool(invertY->isChecked()));

			}

			if (ex.contains(QStringLiteral("defaultPowerS"))) {

				const int s = ex.value(QStringLiteral("defaultPowerS")).toInt(defaultPower->value());

				defaultPower->setValue(std::max(0, s));

			}

			if (ex.contains(QStringLiteral("defaultFeedMmPerMin"))) {

				const double v = ex.value(QStringLiteral("defaultFeedMmPerMin")).toDouble(defaultFeed->value());

				defaultFeed->setValue(std::max(1.0, v));

			}

			if (ex.contains(QStringLiteral("rapidMmPerMin"))) {

				const double v = ex.value(QStringLiteral("rapidMmPerMin")).toDouble(rapid->value());

				rapid->setValue(std::max(1.0, v));

			}

			if (ex.contains(QStringLiteral("laserWatts"))) {

				const int w = ex.value(QStringLiteral("laserWatts")).toInt(laserWatts->value());

				laserWatts->setValue(std::clamp(w, 1, 200));

			}

			if (ex.contains(QStringLiteral("useAbsolute"))) {

				const bool abs = ex.value(QStringLiteral("useAbsolute")).toBool(true);

				// Map old useAbsolute to new startFrom setting

				const auto newStartFrom = abs ? laserapp::StartFrom::AbsoluteCoords : laserapp::StartFrom::CurrentPosition;

				const int idx = startFrom->findData(int(newStartFrom));

				if (idx >= 0) startFrom->setCurrentIndex(idx);

			}

		};



		auto rebuildProfileCombo = [&]() {

			const QString keep = profileCombo->currentData().toString();

			QSignalBlocker b(profileCombo);

			profileCombo->clear();

			QVector<ProfilesManager::MachineProfile> profiles = ProfilesManager::instance().machines();

			std::sort(profiles.begin(), profiles.end(), [](const auto &a, const auto &b) {

				return QString::localeAwareCompare(a.name, b.name) < 0;

			});

			for (const auto &p : profiles) {

				if (p.name.trimmed().isEmpty()) continue;

				profileCombo->addItem(p.name, p.name);

			}

			int idx = keep.isEmpty() ? -1 : profileCombo->findData(keep);

			if (idx < 0) {

				const QString active = ProfilesManager::instance().activeMachineName();

				idx = active.isEmpty() ? -1 : profileCombo->findData(active);

			}

			if (idx < 0 && profileCombo->count() > 0) idx = 0;

			if (idx >= 0) profileCombo->setCurrentIndex(idx);

		};



		auto isBuiltinMachineName = [&](const QString &name) {

			const QString n = name.trimmed();

			return n == QStringLiteral("Generic GRBL Diode")

				|| n == QStringLiteral("xTool D1 / D1 Pro (430×400)");

		};



		QObject::connect(newProfileBtn, &QPushButton::clicked, &dlg, [&]() {

			const QString baseName = profileCombo->currentData().toString().trimmed();

			auto mp = ProfilesManager::instance().machineByName(baseName);

			if (mp.name.trimmed().isEmpty()) {

				mp = ProfilesManager::MachineProfile{};

			}

			mp.name = baseName.isEmpty() ? QStringLiteral("New Machine") : (QStringLiteral("Copy of ") + baseName);

			if (!editMachineProfileDialog(&dlg, mp)) {

				return;

			}

			const QString newName = mp.name.trimmed();

			if (newName.isEmpty()) {

				QMessageBox::warning(&dlg, QStringLiteral("New Machine"), QStringLiteral("Machine profile name cannot be empty."));

				return;

			}



			const bool exists = (profileCombo->findData(newName) >= 0);

			if (exists) {

				const auto res = QMessageBox::question(

					&dlg,

					QStringLiteral("New Machine"),

					QStringLiteral("A machine profile named '%1' already exists. Overwrite it?").arg(newName),

					QMessageBox::Yes | QMessageBox::No,

					QMessageBox::No);

				if (res != QMessageBox::Yes) {

					return;

				}

				if (!ProfilesManager::instance().updateMachine(newName, mp)) {

					QMessageBox::warning(&dlg, QStringLiteral("New Machine"), QStringLiteral("Failed to overwrite machine profile."));

					return;

				}

			} else {

				if (!ProfilesManager::instance().addMachine(mp)) {

					QMessageBox::warning(&dlg, QStringLiteral("New Machine"), QStringLiteral("Failed to create machine profile (name may be invalid)."));

					return;

				}

			}



			ProfilesManager::instance().setActiveMachine(newName);

			rebuildProfileCombo();

			const int idx = profileCombo->findData(newName);

			if (idx >= 0) profileCombo->setCurrentIndex(idx);

			applyProfileToWidgets(mp);

		});



		QObject::connect(editProfileBtn, &QPushButton::clicked, &dlg, [&]() {

			const QString oldName = profileCombo->currentData().toString().trimmed();

			if (oldName.isEmpty()) return;

			auto mp = ProfilesManager::instance().machineByName(oldName);

			if (mp.name.trimmed().isEmpty()) return;

			if (!editMachineProfileDialog(&dlg, mp)) {

				return;

			}

			if (!ProfilesManager::instance().updateMachine(oldName, mp)) {

				QMessageBox::warning(&dlg, QStringLiteral("Edit Machine"), QStringLiteral("Failed to update machine profile (name may already exist or be invalid)."));

				return;

			}

			ProfilesManager::instance().setActiveMachine(mp.name);

			rebuildProfileCombo();

			const int idx = profileCombo->findData(mp.name);

			if (idx >= 0) profileCombo->setCurrentIndex(idx);

			applyProfileToWidgets(mp);

		});



		QObject::connect(deleteProfileBtn, &QPushButton::clicked, &dlg, [&]() {

			const QString name = profileCombo->currentData().toString().trimmed();

			if (name.isEmpty()) return;

			if (isBuiltinMachineName(name)) {

				QMessageBox::information(

					&dlg,

					QStringLiteral("Delete Machine"),

					QStringLiteral("'%1' is a built-in machine profile and cannot be deleted.").arg(name));

				return;

			}

			const auto res = QMessageBox::question(

				&dlg,

				QStringLiteral("Delete Machine"),

				QStringLiteral("Delete machine profile '%1'? This cannot be undone.").arg(name),

				QMessageBox::Yes | QMessageBox::No,

				QMessageBox::No);

			if (res != QMessageBox::Yes) {

				return;

			}

			if (!ProfilesManager::instance().removeMachine(name)) {

				QMessageBox::warning(&dlg, QStringLiteral("Delete Machine"), QStringLiteral("Failed to delete machine profile."));

				return;

			}

			rebuildProfileCombo();

			const QString active = ProfilesManager::instance().activeMachineName();

			const auto mp = ProfilesManager::instance().machineByName(active);

			if (!mp.name.trimmed().isEmpty()) {

				applyProfileToWidgets(mp);

			}

		});



		QObject::connect(profileCombo, &QComboBox::currentIndexChanged, &dlg, [&](int) {

			const QString name = profileCombo->currentData().toString();

			const auto mp = ProfilesManager::instance().machineByName(name);

			if (!mp.name.trimmed().isEmpty()) {

				applyProfileToWidgets(mp);

			}

		});



		auto *surfaceMode = new QComboBox(content);

		surfaceMode->addItem("Flat surface", machineSurfaceModeToInt(MachineSurfaceMode::Flat));

		surfaceMode->addItem("With extension", machineSurfaceModeToInt(MachineSurfaceMode::Extension));

		surfaceMode->addItem("Rotary", machineSurfaceModeToInt(MachineSurfaceMode::Rotary));

		{

			const int idx2 = surfaceMode->findData(machineSurfaceModeToInt(machineSurfaceMode_));

			if (idx2 >= 0) surfaceMode->setCurrentIndex(idx2);

		}

		form->addRow("Surface mode", surfaceMode);



		// Rotary configuration group (visible when surface mode is Rotary).

		auto *rotaryGroup = new QGroupBox("Rotary Axis Settings", content);

		auto *rotaryForm = new QFormLayout(rotaryGroup);

		rotaryForm->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);



		auto *rotaryType = new QComboBox(content);

		rotaryType->addItem("Roller (object rests on rollers)", 0);

		rotaryType->addItem("Chuck (object clamped to spindle)", 1);

		rotaryType->setCurrentIndex(rotaryIsChuck_ ? 1 : 0);

		rotaryType->setToolTip(

			"Roller: The rotary uses driven rollers that spin the object by friction.\n"

			"Chuck: The object is clamped directly to a rotating chuck/spindle.");

		rotaryForm->addRow("Rotary type", rotaryType);



		auto *rotaryAxis = new QComboBox(content);

		rotaryAxis->addItem("A-axis", 0);

		rotaryAxis->addItem("Y-axis (most common)", 1);

		rotaryAxis->addItem("B-axis", 2);

		rotaryAxis->setCurrentIndex(std::clamp(rotaryAxis_, 0, 2));

		rotaryAxis->setToolTip(

			"The axis that the rotary attachment replaces.\n"

			"Most rotary attachments replace the Y-axis.");

		rotaryForm->addRow("Rotary axis", rotaryAxis);



		auto *rotaryRollerDia = new QDoubleSpinBox(content);

		rotaryRollerDia->setRange(1.0, 500.0);

		rotaryRollerDia->setDecimals(2);

		rotaryRollerDia->setSuffix(" mm");

		rotaryRollerDia->setValue(rotaryRollerDiameterMm_);

		rotaryRollerDia->setToolTip(

			"The diameter of the drive roller(s) in your rotary attachment.\n"

			"This is typically printed on the rotary or in its specifications.");

		rotaryForm->addRow("Roller diameter", rotaryRollerDia);



		auto *rotaryObjDia = new QDoubleSpinBox(content);

		rotaryObjDia->setRange(1.0, 1000.0);

		rotaryObjDia->setDecimals(2);

		rotaryObjDia->setSuffix(" mm");

		rotaryObjDia->setValue(rotaryObjectDiameterMm_);

		rotaryObjDia->setToolTip(

			"The diameter of the cylindrical object you're engraving.\n"

			"This is used to calculate the correct Y-axis scaling for the rotary.");

		rotaryForm->addRow("Object diameter", rotaryObjDia);



		auto *rotarySteps = new QDoubleSpinBox(content);

		rotarySteps->setRange(1.0, 100000.0);

		rotarySteps->setDecimals(2);

		rotarySteps->setValue(rotaryStepsPerRev_);

		rotarySteps->setToolTip(

			"Steps per full revolution of the rotary axis.\n"

			"This depends on your motor and driver settings (e.g., 200 steps × 16 microsteps = 3200).");

		rotaryForm->addRow("Steps per revolution", rotarySteps);



		auto *rotaryMirror = new QCheckBox("Mirror Y output", content);

		rotaryMirror->setChecked(rotaryMirrorOutput_);

		rotaryMirror->setToolTip(

			"Mirror the rotary axis output if the image appears reversed.\n"

			"Try toggling this if your engraving is backwards.");

		rotaryForm->addRow(QString(), rotaryMirror);



		auto updateRotaryEnabled = [&]() {

			const bool isRotary = machineSurfaceModeFromInt(surfaceMode->currentData().toInt()) == MachineSurfaceMode::Rotary;

			rotaryGroup->setEnabled(isRotary);

			rotaryGroup->setVisible(isRotary);

			// Roller diameter is only relevant for roller-type rotary.

			const bool isRoller = rotaryType->currentData().toInt() == 0;

			rotaryRollerDia->setEnabled(isRoller);

		};

		QObject::connect(surfaceMode, &QComboBox::currentIndexChanged, &dlg, [&](int) { updateRotaryEnabled(); });

		QObject::connect(rotaryType, &QComboBox::currentIndexChanged, &dlg, [&](int) { updateRotaryEnabled(); });

		updateRotaryEnabled();



		auto *frameGroup = new QGroupBox("Framing", content);

		auto *frameForm = new QFormLayout(frameGroup);

		frameForm->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);



		auto *frameLaserOn = new QCheckBox("Turn laser on while framing", content);

		frameLaserOn->setChecked(frameLaserOn_);

		frameLaserOn->setToolTip(

			"When enabled, the xTool Wi‑Fi Frame action will trace the rectangle with the laser ON at a low power.\n"

			"Use with caution and only with proper eye protection.");

		frameForm->addRow(QString(), frameLaserOn);



		auto *frameLaserPct = new QSpinBox(content);

		frameLaserPct->setRange(0, 100);

		frameLaserPct->setSuffix(" %");

		frameLaserPct->setValue(std::clamp(frameLaserPercent_, 0, 100));

		frameLaserPct->setToolTip(

			"Laser power percentage for framing.\n"

			"This is scaled against the machine's Default power S.");

		frameForm->addRow("Frame laser power", frameLaserPct);



		auto updateFrameEnabled = [&]() {

			frameLaserPct->setEnabled(frameLaserOn->isChecked());

		};

		QObject::connect(frameLaserOn, &QCheckBox::toggled, &dlg, [&](bool) { updateFrameEnabled(); });

		updateFrameEnabled();



		auto *wifiGroup = new QGroupBox("xTool Wi‑Fi", content);

		auto *wifiForm = new QFormLayout(wifiGroup);

		wifiForm->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);



		auto *wifiHost = new QLineEdit(content);

		wifiHost->setText(xtoolWifiHost_);

		wifiHost->setPlaceholderText(QStringLiteral("192.168.0.80"));

		wifiForm->addRow("Host", wifiHost);



		auto *wifiPort = new QSpinBox(content);

		wifiPort->setRange(1, 65535);

		wifiPort->setValue(std::clamp(xtoolWifiPort_, 1, 65535));

		wifiForm->addRow("Port", wifiPort);



		auto *wifiAutoHomeAbs = new QCheckBox("Auto home ($H) before Frame/Start in Absolute mode (G90)", content);

		wifiAutoHomeAbs->setChecked(xtoolWifiAutoHomeInAbsolute_);

		wifiAutoHomeAbs->setToolTip(

			"When enabled and Coordinate mode is Absolute (G90), LaserApp will send $H before xTool Wi‑Fi framing and before starting a Wi‑Fi job.\n"

			"This requires homing to be enabled/configured on the machine.");

		wifiForm->addRow(QString(), wifiAutoHomeAbs);



		auto *wifiG92Remap = new QCheckBox("After auto-home, remap work coords for max-corner homing (G92 X=W Y=H)", content);

		wifiG92Remap->setChecked(xtoolWifiG92RemapAfterHome_);

		wifiG92Remap->setToolTip(

			"Some machines home at the maximum X/Y corner (top-right), which makes the reachable work area negative X/Y from machine zero.\n"

			"Enable this to remap the current (homed) position to (canvasW, canvasH) so program coords (0..W, 0..H) land within the reachable area.\n"

			"If enabling this causes an immediate stop after homing, turn it off (your machine likely homes at the minimum corner).");

		wifiForm->addRow(QString(), wifiG92Remap);



		auto *wifiStartMode = new QComboBox(content);

		wifiStartMode->addItem(QStringLiteral("Stream over Wi-Fi (auto-start)"), 0);

		wifiStartMode->addItem(QStringLiteral("Upload only (press Start on machine)"), 1);

		wifiStartMode->setCurrentIndex(wifiStartMode->findData(xtoolWifiStartMode_));

		wifiStartMode->setToolTip(

			"Stream: sends G-code over /cmd and starts immediately.\n"

			"Upload only: transfers /tmp.gcode and waits for you to press Start on the machine.");

		wifiForm->addRow(QStringLiteral("Wi-Fi start mode"), wifiStartMode);

		bool applyXtoolCompatPresetOnAccept = false;
		auto *xtoolCompatBtn = new QPushButton(QStringLiteral("Apply xTool D1 Pro (LightBurn-Compatible)"), content);
		xtoolCompatBtn->setToolTip(
			QStringLiteral("Applies software-side defaults aligned with xTool's LightBurn guidance:\n"
				"- GRBL laser + xTool D1 Pro workspace (430x400)\n"
				"- Start From: Current Position\n"
				"- Invert Y, S max 1000, M106 S0 start code\n"
				"- Raster-friendly defaults (overscan + skip blanks)"));
		wifiForm->addRow(QString(), xtoolCompatBtn);
		QObject::connect(xtoolCompatBtn, &QPushButton::clicked, &dlg, [&]() {
			const int machineIdx = combo->findData(machineTypeToString(laserapp::MachineType::GrblLaser));
			if (machineIdx >= 0) combo->setCurrentIndex(machineIdx);
			const int controllerIdx = controllerCombo->findData(QStringLiteral("grbl"));
			if (controllerIdx >= 0) controllerCombo->setCurrentIndex(controllerIdx);

			const int profileIdx = profileCombo->findData(QStringLiteral("xTool D1 / D1 Pro (430×400)"));
			if (profileIdx >= 0) {
				profileCombo->setCurrentIndex(profileIdx);
			}

			canvasW->setValue(430.0);
			canvasH->setValue(400.0);
			beamW->setValue(0.08);
			invertY->setChecked(true);
			defaultPower->setValue(1000);
			defaultFeed->setValue(800.0);
			rapid->setValue(3000.0);
			laserWatts->setValue(20);

			const int startFromIdx = startFrom->findData(int(laserapp::StartFrom::CurrentPosition));
			if (startFromIdx >= 0) startFrom->setCurrentIndex(startFromIdx);
			const int jobOriginIdx = jobOrigin->findData(int(laserapp::JobOrigin::TopLeft));
			if (jobOriginIdx >= 0) jobOrigin->setCurrentIndex(jobOriginIdx);
			userOriginX->setValue(0.0);
			userOriginY->setValue(0.0);

			grblAutoHomeAbs->setChecked(false);
			grblAutoUnlockAfterHome->setChecked(false);
			grblAutoUnlockRel->setChecked(false);
			grblReturnHome->setChecked(false);
			grblAirAssist->setChecked(false);

			wifiAutoHomeAbs->setChecked(false);
			wifiG92Remap->setChecked(false);
			const int wifiStartModeIdx = wifiStartMode->findData(0);
			if (wifiStartModeIdx >= 0) wifiStartMode->setCurrentIndex(wifiStartModeIdx);

			applyXtoolCompatPresetOnAccept = true;
			statusBar()->showMessage(QStringLiteral("xTool LightBurn-compatible preset applied to this dialog."), 3000);
		});



		auto updateLaserFieldsEnabled = [&]() {

			const laserapp::MachineType t = machineTypeFromString(combo->currentData().toString());

			laserWatts->setEnabled(t == laserapp::MachineType::GrblLaser);

			surfaceMode->setEnabled(t == laserapp::MachineType::GrblLaser);

			updateRotaryEnabled();

		};

		QObject::connect(combo, &QComboBox::currentIndexChanged, &dlg, [&](int) { updateLaserFieldsEnabled(); });

		updateLaserFieldsEnabled();



		layout->addWidget(detailsGroup);

		layout->addWidget(rotaryGroup);

		layout->addWidget(frameGroup);

		layout->addWidget(wifiGroup);

		applyCompactValueInputs(content);



		auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);

		outer->addWidget(buttons);

		QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);

		QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);



		if (!forceDialog) {

			if (dlg.exec() != QDialog::Accepted) {

				return;

			}

		} else {

			if (dlg.exec() != QDialog::Accepted) {

				return;

			}

		}



		// Persist selected machine profile and use it as a source of defaults.

		{

			const QString name = profileCombo->currentData().toString();

			if (!name.trimmed().isEmpty()) {

				ProfilesManager::instance().setActiveMachine(name);

			}

		}

		const laserapp::MachineType selected = machineTypeFromString(combo->currentData().toString());

		applyMachinePreset(selected);

		// Save selected controller type.

		controllerType_ = controllerCombo->currentData().toString();

		if (selected == laserapp::MachineType::GrblLaser) {

			machineLaserWatts_ = laserWatts->value();

			machineSurfaceMode_ = machineSurfaceModeFromInt(surfaceMode->currentData().toInt());

			// Rotary settings.

			rotaryIsChuck_ = rotaryType->currentData().toInt() == 1;

			rotaryAxis_ = std::clamp(rotaryAxis->currentData().toInt(), 0, 2);

			rotaryRollerDiameterMm_ = std::max(1.0, rotaryRollerDia->value());

			rotaryObjectDiameterMm_ = std::max(1.0, rotaryObjDia->value());

			rotaryStepsPerRev_ = std::max(1.0, rotarySteps->value());

			rotaryMirrorOutput_ = rotaryMirror->isChecked();

		}

		lastGcodeSettings_.canvasWidthMm = qBound(10.0, canvasW->value(), 10000.0);

		lastGcodeSettings_.canvasHeightMm = qBound(10.0, canvasH->value(), 10000.0);

		lastGcodeSettings_.beamWidthMm = std::max(0.001, beamW->value());

		lastGcodeSettings_.kerfWidthMm = std::max(0.0, kerfW->value());

		lastGcodeSettings_.kerfMode = laserapp::KerfMode(kerfMode->currentIndex());

		if (preview_) {

			preview_->setKerfSettings(lastGcodeSettings_.kerfWidthMm, int(lastGcodeSettings_.kerfMode));

		}

		lastGcodeSettings_.mmPerSvgUnit = std::max(0.000001, mmPerUnit->value());

		lastGcodeSettings_.invertY = invertY->isChecked();

		lastGcodeSettings_.feedRateMmPerMin = std::max(1.0, defaultFeed->value());

		lastGcodeSettings_.rapidRateMmPerMin = std::max(1.0, rapid->value());

		lastGcodeSettings_.powerS = std::max(0, defaultPower->value());

		lastGcodeSettings_.startFrom = laserapp::StartFrom(startFrom->currentData().toInt());

		lastGcodeSettings_.jobOrigin = laserapp::JobOrigin(jobOrigin->currentData().toInt());

		lastGcodeSettings_.userOriginX = userOriginX->value();

		lastGcodeSettings_.userOriginY = userOriginY->value();

		// G-code generator always uses G90 absolute; CurrentPosition uses G90+G92.
		lastGcodeSettings_.useAbsolute = true;

		frameLaserOn_ = frameLaserOn->isChecked();

		frameLaserPercent_ = std::clamp(frameLaserPct->value(), 0, 100);

		grblAutoHomeInAbsolute_ = grblAutoHomeAbs->isChecked();

		grblAutoUnlockAfterHome_ = grblAutoUnlockAfterHome->isChecked();

		grblAutoUnlockInRelative_ = grblAutoUnlockRel->isChecked();

		grblReturnHomeAfterJob_ = grblReturnHome->isChecked();

		grblAirAssistM8_ = grblAirAssist->isChecked();

		xtoolWifiHost_ = wifiHost->text().trimmed();
		xtoolWifiHostConfigured_ = !xtoolWifiHost_.isEmpty();

		xtoolWifiPort_ = std::clamp(wifiPort->value(), 1, 65535);

		xtoolWifiAutoHomeInAbsolute_ = wifiAutoHomeAbs->isChecked();

		xtoolWifiG92RemapAfterHome_ = wifiG92Remap->isChecked();

		xtoolWifiStartMode_ = wifiStartMode->currentData().toInt();

		if (applyXtoolCompatPresetOnAccept) {
			lastGcodeSettings_.startGcode = QStringLiteral("M106 S0");
			lastGcodeSettings_.rasterScanStrategy = laserapp::RasterScanStrategy::SkipBlanks;
			lastGcodeSettings_.rasterFastBlankTravel = true;
			lastGcodeSettings_.rasterSkipBlankGapMm = 5.0;
			lastGcodeSettings_.rasterBidirectional = true;
			lastGcodeSettings_.rasterOverScanMm = 1.0;
		}

		saveMachineType();

		syncMaterialsUiFromProfiles();

		const auto ctrlInfo = laserapp::ControllerRegistry::instance().infoFor(controllerType_);

		const QString ctrlName = ctrlInfo.displayName.isEmpty() ? controllerType_ : ctrlInfo.displayName;

		statusBar()->showMessage(QString("Machine: %1, Controller: %2").arg(machineTypeDisplayName(machineType_), ctrlName), 3000);

	}
