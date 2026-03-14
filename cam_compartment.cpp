// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "cam_compartment.h"
#include "gcode_export.h"
#include "gcode_dialect.h"

#include <QHBoxLayout>
#include <QHeaderView>
#include <QFormLayout>
#include <QDialog>
#include <QDialogButtonBox>
#include <QMessageBox>
#include <QFileDialog>
#include <QFile>
#include <QLineEdit>
#include <QCheckBox>
#include <QGuiApplication>
#include <QClipboard>
#include <QSettings>

namespace laserapp {

// ─── Styling constants ──────────────────────────────────────────────────────

static const QColor kAccent(64, 200, 120);

static const char *kSectionStyle =
	"QLabel { "
	"  color: rgba(64, 200, 120, 0.50); "
	"  font-size: 8px; "
	"  font-weight: 700; "
	"  letter-spacing: 1px; "
	"  background: transparent; "
	"  border: none; "
	"  padding: 0px; "
	"}";

static const char *kButtonStyle =
	"QPushButton { "
	"  color: rgba(180, 240, 200, 0.90); "
	"  background: rgba(64, 200, 120, 0.12); "
	"  border: 1px solid rgba(64, 200, 120, 0.30); "
	"  border-radius: 4px; "
	"  padding: 4px 8px; "
	"  font-size: 10px; "
	"  font-weight: 600; "
	"} "
	"QPushButton:hover { "
	"  background: rgba(64, 200, 120, 0.22); "
	"  border: 1px solid rgba(64, 200, 120, 0.45); "
	"} "
	"QPushButton:disabled { "
	"  color: rgba(200, 200, 210, 0.25); "
	"  background: rgba(64, 200, 120, 0.05); "
	"  border: 1px solid rgba(64, 200, 120, 0.10); "
	"}";

static const char *kPrimaryButtonStyle =
	"QPushButton { "
	"  color: rgba(220, 255, 230, 0.95); "
	"  background: rgba(64, 200, 120, 0.25); "
	"  border: 1px solid rgba(64, 200, 120, 0.45); "
	"  border-radius: 5px; "
	"  padding: 6px 10px; "
	"  font-size: 10px; "
	"  font-weight: 700; "
	"} "
	"QPushButton:hover { "
	"  background: rgba(64, 200, 120, 0.35); "
	"  border: 1px solid rgba(64, 200, 120, 0.6); "
	"}";

static const char *kFormLabelStyle =
	"QLabel { "
	"  color: rgba(200, 200, 210, 0.70); "
	"  font-size: 9px; "
	"  background: transparent; "
	"  border: none; "
	"}";

static QLabel *makeSectionLabel(const QString &text, QWidget *parent) {
	auto *lbl = new QLabel(text, parent);
	lbl->setStyleSheet(QLatin1String(kSectionStyle));
	return lbl;
}

// ---------------------------------------------------------------------------
// Construction
// ---------------------------------------------------------------------------

CamCompartment::CamCompartment(QWidget *parent)
	: CanvasCompartment(parent)
{
	setCompartmentStyle(QStringLiteral("CAM OPERATIONS"), kAccent, 440, 620);
	createContent();

	// Restore persisted stock dimensions
	QSettings settings;
	settings.beginGroup(QStringLiteral("CamCompartment"));
	if (stockWidthSpin_) stockWidthSpin_->setValue(settings.value(QStringLiteral("stockWidth"), 100.0).toDouble());
	if (stockHeightSpin_) stockHeightSpin_->setValue(settings.value(QStringLiteral("stockHeight"), 100.0).toDouble());
	if (stockThickSpin_) stockThickSpin_->setValue(settings.value(QStringLiteral("stockThick"), 10.0).toDouble());
	if (postProcessorCombo_) postProcessorCombo_->setCurrentIndex(settings.value(QStringLiteral("postProcessor"), 0).toInt());
	settings.endGroup();
}

CamCompartment::~CamCompartment()
{
	QSettings settings;
	settings.beginGroup(QStringLiteral("CamCompartment"));
	if (stockWidthSpin_) settings.setValue(QStringLiteral("stockWidth"), stockWidthSpin_->value());
	if (stockHeightSpin_) settings.setValue(QStringLiteral("stockHeight"), stockHeightSpin_->value());
	if (stockThickSpin_) settings.setValue(QStringLiteral("stockThick"), stockThickSpin_->value());
	if (postProcessorCombo_) settings.setValue(QStringLiteral("postProcessor"), postProcessorCombo_->currentIndex());
	settings.endGroup();
}

// ---------------------------------------------------------------------------
// createContent
// ---------------------------------------------------------------------------

void CamCompartment::createContent()
{
	auto *layout = contentLayout();
	if (!layout) return;

	setupStockFields();

	layout->addSpacing(6);

	setupOperationTable();

	layout->addSpacing(4);

	setupButtons();

	layout->addSpacing(6);

	setupOperationEditor();

	layout->addStretch();
}

void CamCompartment::setupStockFields()
{
	auto *layout = contentLayout();

	layout->addWidget(makeSectionLabel(QStringLiteral("STOCK SETUP"), getContentWidget()));
	layout->addSpacing(2);

	const QString spinStyle = QStringLiteral(
		"QDoubleSpinBox { background: rgba(0,0,0,0.2); "
		"color: rgba(200,200,210,0.85); border: 1px solid rgba(64,200,120,0.18); "
		"border-radius: 3px; padding: 2px 4px; font-size: 10px; }");

	auto *stockGroup = new QWidget();
	auto *form = new QFormLayout(stockGroup);
	form->setSpacing(3);
	form->setContentsMargins(0, 0, 0, 0);
	form->setLabelAlignment(Qt::AlignRight);

	auto makeFormLabel = [](const QString &text) {
		auto *lbl = new QLabel(text);
		lbl->setStyleSheet(QLatin1String(kFormLabelStyle));
		return lbl;
	};

	stockWidthSpin_ = new QDoubleSpinBox();
	stockWidthSpin_->setRange(1, 5000);
	stockWidthSpin_->setValue(job_.stock.width);
	stockWidthSpin_->setSuffix(QStringLiteral(" mm"));
	stockWidthSpin_->setStyleSheet(spinStyle);
	form->addRow(makeFormLabel(QStringLiteral("Width:")), stockWidthSpin_);

	stockHeightSpin_ = new QDoubleSpinBox();
	stockHeightSpin_->setRange(1, 5000);
	stockHeightSpin_->setValue(job_.stock.height);
	stockHeightSpin_->setSuffix(QStringLiteral(" mm"));
	stockHeightSpin_->setStyleSheet(spinStyle);
	form->addRow(makeFormLabel(QStringLiteral("Height:")), stockHeightSpin_);

	stockThickSpin_ = new QDoubleSpinBox();
	stockThickSpin_->setRange(0.1, 500);
	stockThickSpin_->setValue(job_.stock.thickness);
	stockThickSpin_->setSuffix(QStringLiteral(" mm"));
	stockThickSpin_->setStyleSheet(spinStyle);
	form->addRow(makeFormLabel(QStringLiteral("Thick:")), stockThickSpin_);

	connect(stockWidthSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
	        this, [this](double) { updateStockFromUI(); });
	connect(stockHeightSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
	        this, [this](double) { updateStockFromUI(); });
	connect(stockThickSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
	        this, [this](double) { updateStockFromUI(); });

	layout->addWidget(stockGroup);
}

void CamCompartment::setupOperationTable()
{
	auto *layout = contentLayout();

	headerLabel_ = new QLabel(QStringLiteral("OPERATIONS (0)"));
	headerLabel_->setStyleSheet(QLatin1String(kSectionStyle));
	layout->addWidget(headerLabel_);
	layout->addSpacing(2);

	opTable_ = new QTableWidget(0, 4);
	opTable_->setHorizontalHeaderLabels({
		QStringLiteral("#"),
		QStringLiteral("Type"),
		QStringLiteral("Tool"),
		QStringLiteral("Depth"),
	});

	opTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
	opTable_->setSelectionMode(QAbstractItemView::SingleSelection);
	opTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
	opTable_->verticalHeader()->setVisible(false);
	opTable_->horizontalHeader()->setStretchLastSection(true);
	opTable_->setColumnWidth(0, 25);
	opTable_->setColumnWidth(1, 120);
	opTable_->setColumnWidth(2, 50);
	opTable_->setMaximumHeight(160);

	opTable_->setStyleSheet(
		QStringLiteral("QTableWidget { background: rgba(0,0,0,0.2); "
		               "color: rgba(200,200,210,0.85); border: 1px solid rgba(64,200,120,0.12); "
		               "border-radius: 4px; font-size: 9px; } "
		               "QTableWidget::item { padding: 1px 3px; } "
		               "QTableWidget::item:selected { background: rgba(64,200,120,0.2); } "
		               "QHeaderView::section { background: rgba(0,0,0,0.3); "
		               "color: rgba(64,200,120,0.55); font-size: 8px; font-weight: 600; "
		               "border: none; padding: 2px; }"));

	connect(opTable_, &QTableWidget::itemSelectionChanged,
	        this, &CamCompartment::onTableSelectionChanged);
	connect(opTable_, &QTableWidget::cellDoubleClicked,
	        this, [this](int row, int) { showOperationEditor(row); });

	layout->addWidget(opTable_);
}

void CamCompartment::setupButtons()
{
	auto *layout = contentLayout();

	auto *row1 = new QHBoxLayout();
	row1->setSpacing(4);
	addBtn_ = new QPushButton(QStringLiteral("Add"));
	removeBtn_ = new QPushButton(QStringLiteral("Remove"));
	dupOpBtn_ = new QPushButton(QStringLiteral("Dup"));
	upBtn_ = new QPushButton(QStringLiteral("Up"));
	downBtn_ = new QPushButton(QStringLiteral("Down"));

	addBtn_->setStyleSheet(QLatin1String(kButtonStyle));
	removeBtn_->setStyleSheet(QLatin1String(kButtonStyle));
	dupOpBtn_->setStyleSheet(QLatin1String(kButtonStyle));
	upBtn_->setStyleSheet(QLatin1String(kButtonStyle));
	downBtn_->setStyleSheet(QLatin1String(kButtonStyle));
	addBtn_->setCursor(Qt::PointingHandCursor);
	removeBtn_->setCursor(Qt::PointingHandCursor);
	dupOpBtn_->setCursor(Qt::PointingHandCursor);
	upBtn_->setCursor(Qt::PointingHandCursor);
	downBtn_->setCursor(Qt::PointingHandCursor);
	addBtn_->setToolTip(QStringLiteral("Add new CAM operation"));
	removeBtn_->setToolTip(QStringLiteral("Remove selected operation"));
	dupOpBtn_->setToolTip(QStringLiteral("Duplicate selected operation"));
	upBtn_->setToolTip(QStringLiteral("Move operation up in execution order"));
	downBtn_->setToolTip(QStringLiteral("Move operation down in execution order"));
	removeBtn_->setEnabled(false);
	dupOpBtn_->setEnabled(false);
	upBtn_->setEnabled(false);
	downBtn_->setEnabled(false);

	connect(addBtn_, &QPushButton::clicked, this, &CamCompartment::onAddOperation);
	connect(removeBtn_, &QPushButton::clicked, this, &CamCompartment::onRemoveOperation);
	connect(dupOpBtn_, &QPushButton::clicked, this, &CamCompartment::onDuplicateOperation);
	connect(upBtn_, &QPushButton::clicked, this, &CamCompartment::onMoveUp);
	connect(downBtn_, &QPushButton::clicked, this, &CamCompartment::onMoveDown);

	row1->addWidget(addBtn_);
	row1->addWidget(removeBtn_);
	row1->addWidget(dupOpBtn_);
	row1->addWidget(upBtn_);
	row1->addWidget(downBtn_);
	layout->addLayout(row1);

	layout->addSpacing(4);

	generateBtn_ = new QPushButton(QStringLiteral("Generate G-code"));
	generateBtn_->setStyleSheet(QLatin1String(kPrimaryButtonStyle));
	generateBtn_->setCursor(Qt::PointingHandCursor);
	generateBtn_->setMinimumHeight(32);
	generateBtn_->setToolTip(QStringLiteral("Generate G-code from all operations (Ctrl+G)"));
	generateBtn_->setShortcut(QKeySequence(QStringLiteral("Ctrl+G")));
	connect(generateBtn_, &QPushButton::clicked, this, &CamCompartment::onGenerate);
	layout->addWidget(generateBtn_);
}

void CamCompartment::setupOperationEditor()
{
	auto *layout = contentLayout();

	// Post-processor selection
	layout->addWidget(makeSectionLabel(QStringLiteral("POST-PROCESSOR"), getContentWidget()));
	layout->addSpacing(2);

	auto *ppRow = new QHBoxLayout();
	ppRow->setSpacing(6);
	auto *ppLabel = new QLabel(QStringLiteral("Dialect:"), getContentWidget());
	ppLabel->setStyleSheet(QLatin1String(kFormLabelStyle));
	ppRow->addWidget(ppLabel);

	postProcessorCombo_ = new QComboBox(getContentWidget());
	postProcessorCombo_->addItem(QStringLiteral("GRBL"), static_cast<int>(GcodeDialect::Grbl));
	postProcessorCombo_->addItem(QStringLiteral("Marlin"), static_cast<int>(GcodeDialect::Marlin));
	postProcessorCombo_->addItem(QStringLiteral("LinuxCNC"), static_cast<int>(GcodeDialect::LinuxCNC));
	postProcessorCombo_->addItem(QStringLiteral("Mach3"), static_cast<int>(GcodeDialect::Mach3));
	postProcessorCombo_->setStyleSheet(
		QStringLiteral("QComboBox { background: rgba(0,0,0,0.2); "
		               "color: rgba(200,200,210,0.85); border: 1px solid rgba(64,200,120,0.18); "
		               "border-radius: 3px; padding: 2px 6px; font-size: 10px; }"));
	postProcessorCombo_->setToolTip(QStringLiteral("Select G-code dialect for your machine controller"));
	ppRow->addWidget(postProcessorCombo_, 1);
	layout->addLayout(ppRow);

	layout->addSpacing(4);

	// Contour info
	contourInfoLabel_ = new QLabel(QStringLiteral("No contour loaded"), getContentWidget());
	contourInfoLabel_->setStyleSheet(QLatin1String(kFormLabelStyle));
	layout->addWidget(contourInfoLabel_);

	// Estimated time
	estimatedTimeLabel_ = new QLabel(QStringLiteral("Est. time: \u2014"), getContentWidget());
	estimatedTimeLabel_->setStyleSheet(
		QStringLiteral("QLabel { color: rgba(64,200,120,0.8); font-size: 10px; font-weight: 600; "
		               "background: transparent; }"));
	layout->addWidget(estimatedTimeLabel_);

	layout->addSpacing(6);

	layout->addWidget(makeSectionLabel(QStringLiteral("OUTPUT"), getContentWidget()));
	layout->addSpacing(2);

	resultText_ = new QTextEdit();
	resultText_->setReadOnly(true);
	resultText_->setMaximumHeight(50);
	resultText_->setStyleSheet(
		QStringLiteral("QTextEdit { background: rgba(0,0,0,0.2); "
		               "color: rgba(200,200,210,0.75); border: 1px solid rgba(64,200,120,0.10); "
		               "border-radius: 4px; font-size: 9px; font-family: 'Consolas', monospace; }"));
	resultText_->setPlaceholderText(QStringLiteral("G-code generation results..."));
	layout->addWidget(resultText_);

	auto *gcodeButtonRow = new QHBoxLayout();
	gcodeButtonRow->setSpacing(4);

	saveGcodeBtn_ = new QPushButton(QStringLiteral("Save G-code to File..."));
	saveGcodeBtn_->setStyleSheet(QLatin1String(kButtonStyle));
	saveGcodeBtn_->setToolTip(QStringLiteral("Save generated G-code to file"));
	saveGcodeBtn_->setEnabled(false);
	connect(saveGcodeBtn_, &QPushButton::clicked, this, &CamCompartment::onSaveGcode);
	gcodeButtonRow->addWidget(saveGcodeBtn_);

	copyGcodeBtn_ = new QPushButton(QStringLiteral("Copy to Clipboard"));
	copyGcodeBtn_->setStyleSheet(QLatin1String(kButtonStyle));
	copyGcodeBtn_->setToolTip(QStringLiteral("Copy generated G-code to clipboard"));
	copyGcodeBtn_->setEnabled(false);
	connect(copyGcodeBtn_, &QPushButton::clicked, this, [this]() {
		if (lastGeneratedGcode_.isEmpty()) return;
		QGuiApplication::clipboard()->setText(lastGeneratedGcode_);
		if (resultText_)
			resultText_->setText(QStringLiteral("Copied %1 lines to clipboard").arg(lastGeneratedGcode_.count(QChar('\n'))));
	});
	gcodeButtonRow->addWidget(copyGcodeBtn_);

	layout->addLayout(gcodeButtonRow);
}

// ---------------------------------------------------------------------------
// Public
// ---------------------------------------------------------------------------

void CamCompartment::setContour(const QPainterPath &contour)
{
	currentContour_ = contour;
	updateContourInfo();
}

// ---------------------------------------------------------------------------
// Refresh
// ---------------------------------------------------------------------------

void CamCompartment::refreshOperationTable()
{
	headerLabel_->setText(QStringLiteral("OPERATIONS (%1)").arg(job_.operations.size()));

	opTable_->setRowCount(job_.operations.size());
	for (int i = 0; i < job_.operations.size(); ++i) {
		const auto &entry = job_.operations[i];
		opTable_->setItem(i, 0, new QTableWidgetItem(QString::number(i + 1)));
		opTable_->setItem(i, 1, new QTableWidgetItem(camOpTypeDisplayName(entry.def.type)));
		opTable_->setItem(i, 2, new QTableWidgetItem(QStringLiteral("T%1").arg(entry.def.toolNumber)));
		opTable_->setItem(i, 3, new QTableWidgetItem(
			QStringLiteral("%1mm").arg(entry.def.totalDepth, 0, 'f', 1)));
		opTable_->setRowHeight(i, 22);
	}

	removeBtn_->setEnabled(false);
	dupOpBtn_->setEnabled(false);
	upBtn_->setEnabled(false);
	downBtn_->setEnabled(false);
	selectedOp_ = -1;
}

void CamCompartment::updateStockFromUI()
{
	job_.stock.width = stockWidthSpin_->value();
	job_.stock.height = stockHeightSpin_->value();
	job_.stock.thickness = stockThickSpin_->value();
}

// ---------------------------------------------------------------------------
// Slots
// ---------------------------------------------------------------------------

void CamCompartment::onTableSelectionChanged()
{
	const auto items = opTable_->selectedItems();
	if (items.isEmpty()) {
		selectedOp_ = -1;
		removeBtn_->setEnabled(false);
		upBtn_->setEnabled(false);
		downBtn_->setEnabled(false);
		return;
	}

	selectedOp_ = items.first()->row();
	removeBtn_->setEnabled(true);
	dupOpBtn_->setEnabled(true);
	upBtn_->setEnabled(selectedOp_ > 0);
	downBtn_->setEnabled(selectedOp_ < job_.operations.size() - 1);
	emit operationSelected(selectedOp_);
}

void CamCompartment::onAddOperation()
{
	showOperationEditor(-1);
}

void CamCompartment::onRemoveOperation()
{
	if (selectedOp_ < 0) return;
	auto answer = QMessageBox::question(this, QStringLiteral("Remove Operation"),
		QStringLiteral("Remove operation #%1?").arg(selectedOp_ + 1),
		QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
	if (answer != QMessageBox::Yes) return;
	job_.removeOperation(selectedOp_);
	refreshOperationTable();
}

void CamCompartment::onDuplicateOperation()
{
	const int sel = selectedOp_;
	if (sel < 0 || sel >= job_.operations.size()) return;
	auto copy = job_.operations[sel];
	copy.def.name = copy.def.name + QStringLiteral(" (copy)");
	job_.addOperation(copy);
	refreshOperationTable();
}

void CamCompartment::onMoveUp()
{
	if (selectedOp_ <= 0) return;
	job_.moveOperation(selectedOp_, selectedOp_ - 1);
	refreshOperationTable();
}

void CamCompartment::onMoveDown()
{
	if (selectedOp_ < 0 || selectedOp_ >= job_.operations.size() - 1) return;
	job_.moveOperation(selectedOp_, selectedOp_ + 1);
	refreshOperationTable();
}

void CamCompartment::onGenerate()
{
	if (job_.operations.isEmpty()) {
		resultText_->setText(QStringLiteral("No operations defined."));
		return;
	}

	// Validate operations before generation
	QStringList warnings;
	for (int i = 0; i < job_.operations.size(); ++i) {
		const auto &op = job_.operations[i].def;
		if (op.feedRate <= 0)
			warnings.append(QStringLiteral("Op %1: Feed rate is zero").arg(i + 1));
		if (op.totalDepth > job_.stock.thickness && job_.stock.thickness > 0)
			warnings.append(QStringLiteral("Op %1: Depth (%2) exceeds stock thickness (%3)")
				.arg(i + 1).arg(op.totalDepth).arg(job_.stock.thickness));
		if (op.stepOver > 1.0)
			warnings.append(QStringLiteral("Op %1: Step-over (%2) exceeds 1.0 (fraction of tool diameter)")
				.arg(i + 1).arg(op.stepOver));
	}
	if (!warnings.isEmpty()) {
		auto answer = QMessageBox::warning(this, QStringLiteral("Validation Warnings"),
			warnings.join(QChar('\n')) + QStringLiteral("\n\nGenerate anyway?"),
			QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
		if (answer != QMessageBox::Yes) return;
	}

	GcodeSettings settings;
	settings.gcodeDialect = static_cast<GcodeDialect>(
		postProcessorCombo_->currentData().toInt());
	settings.machineType = MachineType::CncMill;

	const QString gcode = job_.generateGcode(settings);
	lastGeneratedGcode_ = gcode;
	const int lineCount = gcode.count(QChar('\n'));
	resultText_->setText(QStringLiteral("Generated %1 lines (%2 dialect).")
		.arg(lineCount).arg(postProcessorCombo_->currentText()));
	if (saveGcodeBtn_) saveGcodeBtn_->setEnabled(!gcode.isEmpty());
	if (copyGcodeBtn_) copyGcodeBtn_->setEnabled(!gcode.isEmpty());
	updateEstimatedTime();
	emit gcodeGenerated(gcode);
}

// ---------------------------------------------------------------------------
// Operation editor dialog
// ---------------------------------------------------------------------------

void CamCompartment::showOperationEditor(int opIndex)
{
	const bool isEdit = (opIndex >= 0 && opIndex < job_.operations.size());
	CamOperationDef def;
	if (isEdit)
		def = job_.operations[opIndex].def;

	QDialog dlg(this);
	dlg.setWindowTitle(isEdit ? QStringLiteral("Edit Operation") : QStringLiteral("Add Operation"));
	dlg.setMinimumWidth(380);
	dlg.setStyleSheet(QStringLiteral(
		"QDialog { background: #2b2b3d; color: #ddd; }"
		"QLabel { color: #ccc; }"
		"QLineEdit, QDoubleSpinBox, QSpinBox, QComboBox { background: #363649; color: #ddd; "
		"border: 1px solid rgba(64,200,120,0.25); border-radius: 3px; padding: 3px; }"));

	auto *form = new QFormLayout(&dlg);

	auto *nameEdit = new QLineEdit(def.name);
	form->addRow(QStringLiteral("Name:"), nameEdit);

	auto *typeCombo = new QComboBox();
	const auto types = allCamOpTypes();
	for (const auto &pair : types)
		typeCombo->addItem(pair.second, static_cast<int>(pair.first));
	typeCombo->setCurrentIndex(static_cast<int>(def.type));
	form->addRow(QStringLiteral("Type:"), typeCombo);

	auto *toolSpin = new QSpinBox();
	toolSpin->setRange(1, 999);
	toolSpin->setValue(def.toolNumber);
	form->addRow(QStringLiteral("Tool T#:"), toolSpin);

	auto *feedSpin = new QDoubleSpinBox();
	feedSpin->setRange(1, 100000);
	feedSpin->setValue(def.feedRate);
	feedSpin->setSuffix(QStringLiteral(" mm/min"));
	form->addRow(QStringLiteral("Feed Rate:"), feedSpin);

	auto *plungeSpin = new QDoubleSpinBox();
	plungeSpin->setRange(1, 50000);
	plungeSpin->setValue(def.plungeRate);
	plungeSpin->setSuffix(QStringLiteral(" mm/min"));
	form->addRow(QStringLiteral("Plunge Rate:"), plungeSpin);

	auto *rpmSpin = new QDoubleSpinBox();
	rpmSpin->setRange(0, 100000);
	rpmSpin->setValue(def.spindleRpm);
	rpmSpin->setSuffix(QStringLiteral(" RPM"));
	form->addRow(QStringLiteral("Spindle RPM:"), rpmSpin);

	auto *depthSpin = new QDoubleSpinBox();
	depthSpin->setRange(0.01, 200);
	depthSpin->setValue(def.totalDepth);
	depthSpin->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Total Depth:"), depthSpin);

	auto *dppSpin = new QDoubleSpinBox();
	dppSpin->setRange(0.01, 50);
	dppSpin->setValue(def.depthPerPass);
	dppSpin->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Depth/Pass:"), dppSpin);

	auto *safeSpin = new QDoubleSpinBox();
	safeSpin->setRange(0.5, 100);
	safeSpin->setValue(def.safeZ);
	safeSpin->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Safe Z:"), safeSpin);

	auto *stepOverSpin = new QDoubleSpinBox();
	stepOverSpin->setRange(0.05, 1.0);
	stepOverSpin->setValue(def.stepOver);
	stepOverSpin->setSingleStep(0.05);
	form->addRow(QStringLiteral("Step Over:"), stepOverSpin);

	// Lead-in/Lead-out
	auto *leadInSpin = new QDoubleSpinBox();
	leadInSpin->setRange(0, 50);
	leadInSpin->setValue(def.leadInRadius);
	leadInSpin->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Lead-In R:"), leadInSpin);

	auto *leadOutSpin = new QDoubleSpinBox();
	leadOutSpin->setRange(0, 50);
	leadOutSpin->setValue(def.leadOutRadius);
	leadOutSpin->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Lead-Out R:"), leadOutSpin);

	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
	connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
	form->addRow(buttons);

	if (dlg.exec() != QDialog::Accepted) return;

	def.name          = nameEdit->text().trimmed();
	if (def.name.isEmpty())
		def.name = QStringLiteral("Op %1").arg(isEdit ? opIndex + 1 : job_.operations.size() + 1);
	def.type          = static_cast<CamOpType>(typeCombo->currentData().toInt());
	def.toolNumber    = toolSpin->value();
	def.feedRate      = feedSpin->value();
	def.plungeRate    = plungeSpin->value();
	def.spindleRpm    = rpmSpin->value();
	def.totalDepth    = depthSpin->value();
	def.depthPerPass  = dppSpin->value();
	def.safeZ         = safeSpin->value();
	def.stepOver      = stepOverSpin->value();
	def.leadInRadius  = leadInSpin->value();
	def.leadOutRadius = leadOutSpin->value();

	if (isEdit) {
		job_.operations[opIndex].def = def;
	} else {
		CamJobEntry entry;
		entry.def = def;
		entry.contour = currentContour_;
		job_.addOperation(entry);
	}

	refreshOperationTable();
}

void CamCompartment::updateContourInfo()
{
	if (!contourInfoLabel_) return;
	if (currentContour_.isEmpty()) {
		contourInfoLabel_->setText(QStringLiteral("No contour loaded"));
	} else {
		const auto br = currentContour_.boundingRect();
		contourInfoLabel_->setText(QStringLiteral("Contour: %1\u00d7%2 mm | %3 elements")
			.arg(br.width(), 0, 'f', 1)
			.arg(br.height(), 0, 'f', 1)
			.arg(currentContour_.elementCount()));
	}
}

void CamCompartment::updateEstimatedTime()
{
	if (!estimatedTimeLabel_) return;
	if (job_.operations.isEmpty()) {
		estimatedTimeLabel_->setText(QStringLiteral("Est. time: \u2014"));
		return;
	}

	double totalMinutes = 0;
	for (const auto &entry : job_.operations) {
		const auto &d = entry.def;
		if (d.feedRate > 0 && d.totalDepth > 0 && d.depthPerPass > 0) {
			const int passes = static_cast<int>(std::ceil(d.totalDepth / d.depthPerPass));
			const double pathLength = entry.contour.length();
			const double timePerPass = pathLength / d.feedRate; // minutes
			totalMinutes += timePerPass * passes;
		}
	}

	if (totalMinutes < 1.0)
		estimatedTimeLabel_->setText(QStringLiteral("Est. time: < 1 min"));
	else
		estimatedTimeLabel_->setText(QStringLiteral("Est. time: %1 min").arg(totalMinutes, 0, 'f', 1));
}

void CamCompartment::onSaveGcode()
{
	if (lastGeneratedGcode_.isEmpty()) return;
	const QString path = QFileDialog::getSaveFileName(this,
		QStringLiteral("Save G-code"), QStringLiteral("cam_output.nc"),
		QStringLiteral("G-code Files (*.nc *.gcode *.ngc);;All Files (*)"));
	if (path.isEmpty()) return;

	QFile f(path);
	if (f.open(QIODevice::WriteOnly | QIODevice::Text)) {
		f.write(lastGeneratedGcode_.toUtf8());
		resultText_->append(QStringLiteral("Saved to: %1").arg(path));
	}
}

} // namespace laserapp
