// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "mainwindow.h"
#include "grbl_controller.h"
#include <QDialog>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QLabel>
#include <QGroupBox>
#include <QRadioButton>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QCheckBox>
#include <QPushButton>
#include <QDialogButtonBox>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QHeaderView>
#include <QTimer>
#include <QMessageBox>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QFileDialog>
#include <QApplication>
#include <QClipboard>

void MainWindow::showRotarySetupWizard() {

	QDialog dlg(this);

	dlg.setWindowTitle(QStringLiteral("Rotary Setup Wizard"));

	dlg.setMinimumWidth(480);

	auto *outer = new QVBoxLayout(&dlg);



	// Header with illustration

	auto *headerLabel = new QLabel(QStringLiteral(

		"<h2>Rotary Attachment Setup</h2>"

		"<p>Configure your rotary attachment for engraving cylindrical objects like cups, tumblers, and pens.</p>"));

	headerLabel->setWordWrap(true);

	outer->addWidget(headerLabel);



	auto *form = new QFormLayout();

	outer->addLayout(form);



	// Step 1: Rotary Type

	auto *typeGroup = new QGroupBox(QStringLiteral("Step 1: Rotary Type"), &dlg);

	auto *typeLayout = new QVBoxLayout(typeGroup);

	auto *rollerRadio = new QRadioButton(QStringLiteral("Roller Rotary - object rests on driven rollers"), &dlg);

	auto *chuckRadio = new QRadioButton(QStringLiteral("Chuck Rotary - object clamped to spindle (like a lathe)"), &dlg);

	rollerRadio->setChecked(!rotaryIsChuck_);

	chuckRadio->setChecked(rotaryIsChuck_);

	typeLayout->addWidget(rollerRadio);

	typeLayout->addWidget(chuckRadio);

	auto *presetCombo = new QComboBox(&dlg);

	presetCombo->addItem(QStringLiteral("Preset: Custom"), QStringLiteral("custom"));

	presetCombo->addItem(QStringLiteral("xTool RA2 (roller 17mm)"), QStringLiteral("ra2_17"));

	presetCombo->addItem(QStringLiteral("xTool RA2 Pro (roller 38mm)"), QStringLiteral("ra2pro_38"));

	presetCombo->addItem(QStringLiteral("xTool RA2 Pro (chuck)"), QStringLiteral("ra2pro_chuck"));

	presetCombo->setToolTip(QStringLiteral("Apply common rotary presets (you can still fine-tune measurements below)."));

	typeLayout->addWidget(presetCombo);

	auto *typeHint = new QLabel(QStringLiteral(

		"<i>Most xTool RA2 and similar accessories are roller-type.</i>"));

	typeHint->setWordWrap(true);

	typeLayout->addWidget(typeHint);

	outer->addWidget(typeGroup);



	// Step 2: Measurements

	auto *measureGroup = new QGroupBox(QStringLiteral("Step 2: Measurements"), &dlg);

	auto *measureForm = new QFormLayout(measureGroup);



	auto *rollerDiaSpin = new QDoubleSpinBox(&dlg);

	rollerDiaSpin->setRange(1.0, 500.0);

	rollerDiaSpin->setDecimals(2);

	rollerDiaSpin->setSuffix(" mm");

	rollerDiaSpin->setValue(rotaryRollerDiameterMm_);

	rollerDiaSpin->setToolTip(QStringLiteral("Diameter of the drive rollers. Common values: 17mm (RA2), 38mm (larger units)."));

	measureForm->addRow(QStringLiteral("Roller diameter:"), rollerDiaSpin);



	auto *objectDiaSpin = new QDoubleSpinBox(&dlg);

	objectDiaSpin->setRange(1.0, 1000.0);

	objectDiaSpin->setDecimals(2);

	objectDiaSpin->setSuffix(" mm");

	objectDiaSpin->setValue(rotaryObjectDiameterMm_);

	objectDiaSpin->setToolTip(QStringLiteral("Diameter of the object you want to engrave. Measure with calipers for best results."));

	measureForm->addRow(QStringLiteral("Object diameter:"), objectDiaSpin);



	auto *commonSizesCombo = new QComboBox(&dlg);

	commonSizesCombo->addItem("Select common object...", 0.0);

	commonSizesCombo->addItem("Standard tumbler (85mm)", 85.0);

	commonSizesCombo->addItem("Wine glass stem (25mm)", 25.0);

	commonSizesCombo->addItem("Coffee mug (80mm)", 80.0);

	commonSizesCombo->addItem("Pen/Pencil (10mm)", 10.0);

	commonSizesCombo->addItem("Yeti 20oz (73mm)", 73.0);

	commonSizesCombo->addItem("Yeti 30oz (85mm)", 85.0);

	commonSizesCombo->addItem("Stanley 40oz (100mm)", 100.0);

	measureForm->addRow(QStringLiteral("Quick select:"), commonSizesCombo);



	connect(commonSizesCombo, &QComboBox::currentIndexChanged, &dlg, [&](int idx) {

		double val = commonSizesCombo->currentData().toDouble();

		if (val > 0.0) {

			objectDiaSpin->setValue(val);

		}

	});



	outer->addWidget(measureGroup);



	// Step 3: Advanced Settings

	auto *advGroup = new QGroupBox(QStringLiteral("Step 3: Advanced Settings (optional)"), &dlg);

	advGroup->setCheckable(true);

	advGroup->setChecked(false);

	auto *advForm = new QFormLayout(advGroup);



	auto *axisCombo = new QComboBox(&dlg);

	axisCombo->addItem("Y-axis (most common)", 1);

	axisCombo->addItem("A-axis", 0);

	axisCombo->addItem("B-axis", 2);

	axisCombo->setCurrentIndex(rotaryAxis_ == 0 ? 1 : (rotaryAxis_ == 2 ? 2 : 0));

	advForm->addRow(QStringLiteral("Rotary axis:"), axisCombo);



	auto *stepsSpin = new QDoubleSpinBox(&dlg);

	stepsSpin->setRange(1.0, 100000.0);

	stepsSpin->setDecimals(2);

	stepsSpin->setValue(rotaryStepsPerRev_);

	advForm->addRow(QStringLiteral("Steps per revolution:"), stepsSpin);



	auto *mirrorCheck = new QCheckBox(QStringLiteral("Mirror output (if image appears reversed)"), &dlg);

	mirrorCheck->setChecked(rotaryMirrorOutput_);

	advForm->addRow(QString(), mirrorCheck);

	// Cylinder correction (geometric pre-warp for curved surfaces)
	auto *cylCorrGroup = new QGroupBox(QStringLiteral("Cylinder Correction"), &dlg);
	cylCorrGroup->setToolTip(QStringLiteral("Pre-warp coordinates so that engraving appears undistorted on cylindrical surfaces"));
	auto *cylForm = new QFormLayout(cylCorrGroup);
	auto *cylCorrCheck = new QCheckBox(QStringLiteral("Enable geometric cylinder correction"), &dlg);
	cylCorrCheck->setToolTip(QStringLiteral("Apply x' = r·sin(x/r) correction to compensate for surface curvature"));
	cylForm->addRow(QString(), cylCorrCheck);
	auto *cylDiaSpin = new QDoubleSpinBox(&dlg);
	cylDiaSpin->setRange(1.0, 1000.0);
	cylDiaSpin->setDecimals(2);
	cylDiaSpin->setSuffix(" mm");
	cylDiaSpin->setValue(objectDiaSpin->value());
	cylForm->addRow(QStringLiteral("Correction diameter:"), cylDiaSpin);
	auto *cylAxisCombo = new QComboBox(&dlg);
	cylAxisCombo->addItem("X-axis (horizontal cylinder)", 1);
	cylAxisCombo->addItem("Y-axis (vertical cylinder)", 0);
	cylForm->addRow(QStringLiteral("Correction axis:"), cylAxisCombo);
	connect(objectDiaSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, [cylDiaSpin](double v) {
		cylDiaSpin->setValue(v);
	});
	advForm->addRow(cylCorrGroup);

	outer->addWidget(advGroup);



	// Enable/Disable based on type

	auto updateTypeUi = [&]() {

		const bool isRoller = rollerRadio->isChecked();

		rollerDiaSpin->setEnabled(isRoller);

	};

	connect(rollerRadio, &QRadioButton::toggled, &dlg, [&](bool) { updateTypeUi(); });

	updateTypeUi();



	connect(presetCombo, &QComboBox::currentIndexChanged, &dlg, [&](int) {

		const QString preset = presetCombo->currentData().toString();

		if (preset == QStringLiteral("ra2_17")) {

			rollerRadio->setChecked(true);

			rollerDiaSpin->setValue(17.0);

			stepsSpin->setValue(360.0);

		} else if (preset == QStringLiteral("ra2pro_38")) {

			rollerRadio->setChecked(true);

			rollerDiaSpin->setValue(38.0);

			stepsSpin->setValue(360.0);

		} else if (preset == QStringLiteral("ra2pro_chuck")) {

			chuckRadio->setChecked(true);

			stepsSpin->setValue(360.0);

		}

		updateTypeUi();

	});



	// Circumference calculator

	auto *circumLabel = new QLabel(&dlg);

	auto updateCircum = [&]() {

		const double d = objectDiaSpin->value();

		const double c = M_PI * d;

		circumLabel->setText(QString("Object circumference: %1 mm = design max Y").arg(c, 0, 'f', 1));

	};

	connect(objectDiaSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dlg, [&](double) { updateCircum(); });

	updateCircum();

	outer->addWidget(circumLabel);



	// Test button

	auto *testGroup = new QGroupBox(QStringLiteral("Step 4: Test (optional)"), &dlg);

	auto *testLayout = new QHBoxLayout(testGroup);

	auto *testBtn = new QPushButton(QStringLiteral("Run Rotary Test Pattern"), &dlg);

	testBtn->setToolTip(QStringLiteral("Draws a small test rectangle to verify rotary settings are correct."));

	testLayout->addWidget(testBtn);

	connect(testBtn, &QPushButton::clicked, &dlg, [this, objectDiaSpin]() {

		statusBar()->showMessage(QStringLiteral("Rotary test pattern would be sent to connected machine..."), 3000);

	});

	outer->addWidget(testGroup);



	// Buttons

	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);

	auto *applyBtn = buttons->button(QDialogButtonBox::Ok);

	applyBtn->setText(QStringLiteral("Apply && Enable Rotary"));

	outer->addWidget(buttons);

	connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);

	connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);



	if (dlg.exec() != QDialog::Accepted) return;



	// Apply settings

	rotaryIsChuck_ = chuckRadio->isChecked();

	rotaryRollerDiameterMm_ = rollerDiaSpin->value();

	rotaryObjectDiameterMm_ = objectDiaSpin->value();

	rotaryAxis_ = axisCombo->currentData().toInt();

	rotaryStepsPerRev_ = stepsSpin->value();

	rotaryMirrorOutput_ = mirrorCheck->isChecked();

	// Apply cylinder correction settings
	cylinderCorrectionEnabled_ = cylCorrCheck->isChecked();
	cylinderCorrectionDiameterMm_ = cylDiaSpin->value();
	cylinderCorrectionXAxis_ = (cylAxisCombo->currentData().toInt() == 1);

	machineSurfaceMode_ = MachineSurfaceMode::Rotary;



	saveMachineType();

	statusBar()->showMessage(QString("Rotary mode enabled. Object diameter: %1mm").arg(rotaryObjectDiameterMm_), 3000);

}
void MainWindow::showGrblSettingsViewer() {

	if (!grbl_.isConnected()) {

		QMessageBox::warning(this, QStringLiteral("GRBL Settings"),

			QStringLiteral("Please connect to a GRBL controller first using the GRBL panel."));

		return;

	}



	// Create dialog

	QDialog dlg(this);

	dlg.setWindowTitle(QStringLiteral("GRBL Settings ($$ Viewer)"));

	dlg.setMinimumSize(500, 400);

	auto *outer = new QVBoxLayout(&dlg);



	auto *infoLabel = new QLabel(QStringLiteral(

		"<p>This shows the current GRBL configuration from your controller.</p>"

		"<p><b>Requesting settings...</b></p>"));

	infoLabel->setWordWrap(true);

	outer->addWidget(infoLabel);



	auto *table = new QTableWidget(&dlg);

	table->setColumnCount(3);

	table->setHorizontalHeaderLabels({QStringLiteral("Setting"), QStringLiteral("Value"), QStringLiteral("Description")});

	table->horizontalHeader()->setStretchLastSection(true);

	table->setEditTriggers(QAbstractItemView::NoEditTriggers);

	table->setSelectionBehavior(QAbstractItemView::SelectRows);

	outer->addWidget(table, 1);



	// GRBL setting descriptions

	static const QHash<int, QString> grblDescriptions = {

		{0, "Step pulse (µs)"},

		{1, "Step idle delay (ms)"},

		{2, "Step port invert mask"},

		{3, "Direction port invert mask"},

		{4, "Step enable invert"},

		{5, "Limit pins invert"},

		{6, "Probe pin invert"},

		{10, "Status report mask"},

		{11, "Junction deviation (mm)"},

		{12, "Arc tolerance (mm)"},

		{13, "Report inches"},

		{20, "Soft limits enable"},

		{21, "Hard limits enable"},

		{22, "Homing cycle enable"},

		{23, "Homing direction invert mask"},

		{24, "Homing feed (mm/min)"},

		{25, "Homing seek (mm/min)"},

		{26, "Homing debounce (ms)"},

		{27, "Homing pull-off (mm)"},

		{30, "Max spindle speed (RPM)"},

		{31, "Min spindle speed (RPM)"},

		{32, "Laser mode"},

		{100, "X steps/mm"},

		{101, "Y steps/mm"},

		{102, "Z steps/mm"},

		{110, "X max rate (mm/min)"},

		{111, "Y max rate (mm/min)"},

		{112, "Z max rate (mm/min)"},

		{120, "X acceleration (mm/s²)"},

		{121, "Y acceleration (mm/s²)"},

		{122, "Z acceleration (mm/s²)"},

		{130, "X max travel (mm)"},

		{131, "Y max travel (mm)"},

		{132, "Z max travel (mm)"},

	};



	// Capture settings from log

	QVector<QPair<QString, QString>> capturedSettings;

	auto originalLogHandler = grbl_.onLogLine;

	grbl_.onLogLine = [&capturedSettings, originalLogHandler](const QString &line) {

		if (line.startsWith('$') && line.contains('=')) {

			int eq = line.indexOf('=');

			if (eq > 0) {

				QString key = line.left(eq).trimmed();

				QString val = line.mid(eq + 1).trimmed();

				capturedSettings.append({key, val});

			}

		}

		if (originalLogHandler) originalLogHandler(line);

	};



	// Send $$ command

	grbl_.sendImmediateLine(QStringLiteral("$$"));



	// Wait briefly and update table

	QTimer::singleShot(1000, &dlg, [&]() {

		grbl_.onLogLine = originalLogHandler;

		

		if (capturedSettings.isEmpty()) {

			infoLabel->setText(QStringLiteral("<p>No settings received. Make sure the controller supports $$ command.</p>"));

			return;

		}



		infoLabel->setText(QString("<p>Received %1 settings from controller.</p>").arg(capturedSettings.size()));

		table->setRowCount(capturedSettings.size());



		for (int i = 0; i < capturedSettings.size(); ++i) {

			const auto &[key, val] = capturedSettings[i];

			table->setItem(i, 0, new QTableWidgetItem(key));

			table->setItem(i, 1, new QTableWidgetItem(val));

			

			// Extract number from key like "$32"

			QString desc;

			if (key.startsWith('$')) {

				bool ok;

				int num = key.mid(1).toInt(&ok);

				if (ok && grblDescriptions.contains(num)) {

					desc = grblDescriptions[num];

				}

			}

			table->setItem(i, 2, new QTableWidgetItem(desc));

		}

		table->resizeColumnsToContents();

	});



	auto readSettingValue = [&capturedSettings](int key, double fallback) {

		const QString k = QStringLiteral("$") + QString::number(key);

		for (const auto &p : capturedSettings) {

			if (p.first == k) {

				bool ok = false;

				double v = p.second.toDouble(&ok);

				return ok ? v : fallback;

			}

		}

		return fallback;

	};



	auto *refreshBtn = new QPushButton(QStringLiteral("Refresh"), &dlg);

	connect(refreshBtn, &QPushButton::clicked, &dlg, [&]() {

		capturedSettings.clear();

		grbl_.onLogLine = [&capturedSettings, originalLogHandler](const QString &line) {

			if (line.startsWith('$') && line.contains('=')) {

				int eq = line.indexOf('=');

				if (eq > 0) {

					QString key = line.left(eq).trimmed();

					QString val = line.mid(eq + 1).trimmed();

					capturedSettings.append({key, val});

				}

			}

			if (originalLogHandler) originalLogHandler(line);

		};

		grbl_.sendImmediateLine(QStringLiteral("$$"));

		QTimer::singleShot(1000, &dlg, [&]() {

			grbl_.onLogLine = originalLogHandler;

			table->setRowCount(capturedSettings.size());

			for (int i = 0; i < capturedSettings.size(); ++i) {

				const auto &[key, val] = capturedSettings[i];

				table->setItem(i, 0, new QTableWidgetItem(key));

				table->setItem(i, 1, new QTableWidgetItem(val));

				QString desc;

				if (key.startsWith('$')) {

					bool ok;

					int num = key.mid(1).toInt(&ok);

					if (ok && grblDescriptions.contains(num)) {

						desc = grblDescriptions[num];

					}

				}

				table->setItem(i, 2, new QTableWidgetItem(desc));

			}

			table->resizeColumnsToContents();

		});

	});



	auto *editMotionBtn = new QPushButton(QStringLiteral("Motion Settings…"), &dlg);

	connect(editMotionBtn, &QPushButton::clicked, &dlg, [this, readSettingValue]() {

		if (!grbl_.isConnected()) {

			QMessageBox::warning(this, QStringLiteral("GRBL Settings"), QStringLiteral("Please connect to a GRBL controller first."));

			return;

		}

		QDialog mdlg(this);

		mdlg.setWindowTitle(QStringLiteral("Motion Settings ($11, $120–$122)"));

		auto *ml = new QVBoxLayout(&mdlg);

		auto *form = new QFormLayout();

		auto *xAcc = new QDoubleSpinBox(&mdlg);

		xAcc->setRange(1.0, 50000.0);

		xAcc->setDecimals(1);

		xAcc->setValue(readSettingValue(120, 300.0));

		xAcc->setSuffix(" mm/s²");

		form->addRow("X acceleration ($120)", xAcc);

		auto *yAcc = new QDoubleSpinBox(&mdlg);

		yAcc->setRange(1.0, 50000.0);

		yAcc->setDecimals(1);

		yAcc->setValue(readSettingValue(121, 300.0));

		yAcc->setSuffix(" mm/s²");

		form->addRow("Y acceleration ($121)", yAcc);

		auto *zAcc = new QDoubleSpinBox(&mdlg);

		zAcc->setRange(1.0, 50000.0);

		zAcc->setDecimals(1);

		zAcc->setValue(readSettingValue(122, 100.0));

		zAcc->setSuffix(" mm/s²");

		form->addRow("Z acceleration ($122)", zAcc);

		auto *junction = new QDoubleSpinBox(&mdlg);

		junction->setRange(0.001, 5.0);

		junction->setDecimals(4);

		junction->setSingleStep(0.001);

		junction->setValue(readSettingValue(11, 0.010));

		junction->setSuffix(" mm");

		form->addRow("Junction deviation ($11)", junction);

		ml->addLayout(form);

		auto *mb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &mdlg);

		connect(mb, &QDialogButtonBox::accepted, &mdlg, &QDialog::accept);

		connect(mb, &QDialogButtonBox::rejected, &mdlg, &QDialog::reject);

		ml->addWidget(mb);

		if (mdlg.exec() != QDialog::Accepted) return;

		QStringList lines;

		lines << QStringLiteral("$11=%1").arg(junction->value(), 0, 'f', 4);

		lines << QStringLiteral("$120=%1").arg(xAcc->value(), 0, 'f', 1);

		lines << QStringLiteral("$121=%1").arg(yAcc->value(), 0, 'f', 1);

		lines << QStringLiteral("$122=%1").arg(zAcc->value(), 0, 'f', 1);

		if (!grbl_.sendImmediateLines(lines)) {

			QMessageBox::warning(this, QStringLiteral("GRBL Settings"), QStringLiteral("Failed to send settings (controller busy?)."));

			return;

		}

		statusBar()->showMessage(QStringLiteral("Motion settings sent to controller."), 5000);

	});



	auto *btnLayout = new QHBoxLayout();

	btnLayout->addWidget(refreshBtn);

	btnLayout->addWidget(editMotionBtn);

	btnLayout->addStretch();

	auto *closeBtn = new QPushButton(QStringLiteral("Close"), &dlg);

	connect(closeBtn, &QPushButton::clicked, &dlg, &QDialog::accept);

	btnLayout->addWidget(closeBtn);

	outer->addLayout(btnLayout);



	dlg.exec();

}
void MainWindow::showFirmwareUpdateDialog() {

	QDialog dlg(this);

	dlg.setWindowTitle(QStringLiteral("Firmware Update"));

	dlg.setMinimumWidth(560);

	auto *outer = new QVBoxLayout(&dlg);



	auto *info = new QLabel(QStringLiteral(

		"<p><b>Firmware update helper</b></p>"

		"<p>Firmware flashing is device-specific. This helper prepares common commands and links for external tools.</p>"));

	info->setWordWrap(true);

	outer->addWidget(info);



	QString connectionInfo = QStringLiteral("Not connected");

	if (grbl_.isConnected()) {

		connectionInfo = QStringLiteral("Connected: %1").arg(grbl_.portName());

	}

	auto *statusLabel = new QLabel(connectionInfo, &dlg);

	statusLabel->setWordWrap(true);

	outer->addWidget(statusLabel);



	auto *form = new QFormLayout();

	form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);



	auto *fwCombo = new QComboBox(&dlg);

	fwCombo->addItem(QStringLiteral("GRBL / FluidNC"), QStringLiteral("grbl"));

	fwCombo->addItem(QStringLiteral("Marlin (Laser/CNC)"), QStringLiteral("marlin"));

	fwCombo->addItem(QStringLiteral("DSP (Ruida/Trocen)"), QStringLiteral("dsp"));

	fwCombo->addItem(QStringLiteral("Other"), QStringLiteral("other"));

	if (grblFirmwareCombo_) {

		const QString fw = grblFirmwareCombo_->currentData().toString().trimmed().toLower();

		const int idx = fwCombo->findData(fw);

		if (idx >= 0) fwCombo->setCurrentIndex(idx);

	}

	form->addRow(QStringLiteral("Controller type"), fwCombo);



	auto *fileEdit = new QLineEdit(&dlg);

	fileEdit->setPlaceholderText(QStringLiteral("Select firmware file (.hex/.bin)"));

	auto *browseBtn = new QPushButton(QStringLiteral("Browse…"), &dlg);

	connect(browseBtn, &QPushButton::clicked, &dlg, [fileEdit, &dlg]() {

		const QString path = QFileDialog::getOpenFileName(&dlg, QStringLiteral("Select Firmware"), QString(), QStringLiteral("Firmware (*.hex *.bin *.uf2 *.dfu);;All files (*.*)"));

		if (!path.isEmpty()) fileEdit->setText(path);

	});

	auto *fileRow = new QWidget(&dlg);

	auto *fileRowLayout = new QHBoxLayout(fileRow);

	fileRowLayout->setContentsMargins(0, 0, 0, 0);

	fileRowLayout->addWidget(fileEdit, 1);

	fileRowLayout->addWidget(browseBtn);

	form->addRow(QStringLiteral("Firmware file"), fileRow);



	outer->addLayout(form);



	auto *cmdLabel = new QLabel(QStringLiteral("Suggested command / notes"), &dlg);

	outer->addWidget(cmdLabel);

	auto *cmdBox = new QPlainTextEdit(&dlg);

	cmdBox->setReadOnly(true);

	cmdBox->setMinimumHeight(140);

	outer->addWidget(cmdBox, 1);



	auto buildCommand = [&]() -> QString {

		const QString fw = fwCombo->currentData().toString();

		const QString filePath = fileEdit->text().trimmed().isEmpty() ? QStringLiteral("firmware.hex") : fileEdit->text().trimmed();

		const QString port = grbl_.isConnected() ? grbl_.portName() : QStringLiteral("COM3");

		const QString baud = grblBaudCombo_ ? grblBaudCombo_->currentText().trimmed() : QStringLiteral("115200");

		if (fw == QStringLiteral("grbl")) {

			return QStringLiteral(

				"GRBL / FluidNC (example using avrdude)\n"

				"- Ensure the controller is in bootloader mode.\n"

				"- Install avrdude or use your vendor flasher.\n\n"

				"avrdude -p atmega328p -c arduino -P %1 -b %2 -D -U flash:w:\"%3\":i\n\n"

				"If your controller is not ATmega328p, change the MCU and programmer accordingly.")

				.arg(port, baud, filePath);

		}

		if (fw == QStringLiteral("marlin")) {

			return QStringLiteral(

				"Marlin (example using avrdude)\n"

				"- Use the correct MCU/programmer for your board.\n\n"

				"avrdude -p atmega2560 -c wiring -P %1 -b %2 -D -U flash:w:\"%3\":i\n")

				.arg(port, baud, filePath);

		}

		if (fw == QStringLiteral("dsp")) {

			return QStringLiteral(

				"DSP controllers (Ruida/Trocen) use proprietary upload tools.\n"

				"Recommended workflow:\n"

				"- Export your job to SVG/DXF and import into RDWorks/LightBurn.\n"

				"- Use the vendor firmware utility for updates.");

		}

		return QStringLiteral(

			"Select a controller type to see recommended flashing instructions.\n"

			"Use the vendor-provided updater when available.");

	};



	auto updateCmd = [&]() {

		cmdBox->setPlainText(buildCommand());

	};

	QObject::connect(fwCombo, &QComboBox::currentIndexChanged, &dlg, [&](int) { updateCmd(); });

	QObject::connect(fileEdit, &QLineEdit::textChanged, &dlg, [&](const QString &) { updateCmd(); });

	updateCmd();



	auto *btnRow = new QHBoxLayout();

	auto *copyBtn = new QPushButton(QStringLiteral("Copy Command"), &dlg);

	connect(copyBtn, &QPushButton::clicked, &dlg, [&]() {

		QApplication::clipboard()->setText(cmdBox->toPlainText());

		statusBar()->showMessage(QStringLiteral("Firmware command copied to clipboard."), 2000);

	});

	btnRow->addWidget(copyBtn);

	btnRow->addStretch();

	auto *closeBtn = new QPushButton(QStringLiteral("Close"), &dlg);

	connect(closeBtn, &QPushButton::clicked, &dlg, &QDialog::accept);

	btnRow->addWidget(closeBtn);

	outer->addLayout(btnRow);



	dlg.exec();

}
