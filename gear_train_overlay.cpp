#include "pch.h"
#include "gear_train_overlay.h"
#include "mainwindow.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QTableWidgetItem>

GearTrainOverlay::GearTrainOverlay(GeneratorOverlayHost *host,
								   QWidget *canvasContainer,
								   QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

// ─── Form ──────────────────────────────────────────────────────────────────

void GearTrainOverlay::buildForm(QFormLayout *form) {
	auto *mw = static_cast<MainWindow*>(host());
	useInches_ = mw->usesInches();
	unitToMm_ = mw->mmPerDocUnit();

	ratioSpin_ = new QDoubleSpinBox(this);
	ratioSpin_->setDecimals(6);
	ratioSpin_->setRange(0.05, 100.0);
	ratioSpin_->setValue(5.0);
	form->addRow(QStringLiteral("Target ratio:"), ratioSpin_);

	minTeethSpin_ = new QSpinBox(this);
	minTeethSpin_->setRange(6, 200);
	minTeethSpin_->setValue(12);
	form->addRow(QStringLiteral("Min teeth:"), minTeethSpin_);

	maxTeethSpin_ = new QSpinBox(this);
	maxTeethSpin_->setRange(6, 400);
	maxTeethSpin_->setValue(80);
	form->addRow(QStringLiteral("Max teeth:"), maxTeethSpin_);

	stagesCombo_ = new QComboBox(this);
	stagesCombo_->addItem(QStringLiteral("1 stage"), 1);
	stagesCombo_->addItem(QStringLiteral("2 stages"), 2);
	form->addRow(QStringLiteral("Stages:"), stagesCombo_);

	// Solve button
	solveBtn_ = new QPushButton(QStringLiteral("Solve"), this);
	solveBtn_->setStyleSheet(QStringLiteral(
		"QPushButton { background: rgba(200,170,30,0.8); color: white; "
		"border: 1px solid rgba(200,170,30,0.5); border-radius: 4px; padding: 6px 12px; }"
		"QPushButton:hover { background: rgba(220,190,40,0.9); }"));
	form->addRow(solveBtn_);
	connect(solveBtn_, &QPushButton::clicked, this, &GearTrainOverlay::onSolveClicked);

	// Solutions table
	solutionsTable_ = new QTableWidget(this);
	solutionsTable_->setColumnCount(4);
	solutionsTable_->setHorizontalHeaderLabels({
		QStringLiteral("Stage 1"),
		QStringLiteral("Stage 2"),
		QStringLiteral("Ratio"),
		QStringLiteral("Error")
	});
	solutionsTable_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
	solutionsTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
	solutionsTable_->setSelectionMode(QAbstractItemView::SingleSelection);
	solutionsTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
	solutionsTable_->setMinimumHeight(120);
	form->addRow(solutionsTable_);
	connect(solutionsTable_, &QTableWidget::currentCellChanged,
			this, [this](int row, int, int, int) { updatePreviewForRow(row); });

	infoLabel_ = new QLabel(this);
	infoLabel_->setWordWrap(true);
	infoLabel_->setStyleSheet(QStringLiteral("color: rgba(255,255,255,0.7); font-size: 10px;"));
	form->addRow(QStringLiteral("Selected:"), infoLabel_);

	form->addRow(new QLabel(QStringLiteral("─── Gear Parameters ───"), this));

	moduleOrDpSpin_ = new QDoubleSpinBox(this);
	moduleOrDpSpin_->setDecimals(4);
	if (useInches_) {
		moduleOrDpSpin_->setRange(0.5, 200.0);
		moduleOrDpSpin_->setValue(16.0);
		form->addRow(QStringLiteral("Diametral pitch:"), moduleOrDpSpin_);
	} else {
		moduleOrDpSpin_->setRange(0.05, 50.0);
		moduleOrDpSpin_->setValue(2.0);
		moduleOrDpSpin_->setSuffix(QStringLiteral(" mm"));
		form->addRow(QStringLiteral("Module:"), moduleOrDpSpin_);
	}
	connect(moduleOrDpSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, [this](double) { updatePreviewForRow(solutionsTable_->currentRow()); });

	pressureSpin_ = new QDoubleSpinBox(this);
	pressureSpin_->setRange(5.0, 35.0);
	pressureSpin_->setDecimals(1);
	pressureSpin_->setValue(20.0);
	pressureSpin_->setSuffix(QStringLiteral("\u00B0"));
	form->addRow(QStringLiteral("Pressure angle:"), pressureSpin_);
	connect(pressureSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, [this](double) { updatePreviewForRow(solutionsTable_->currentRow()); });

	backlashSpin_ = new QDoubleSpinBox(this);
	backlashSpin_->setRange(0.0, useInches_ ? 0.100 : 5.0);
	backlashSpin_->setDecimals(3);
	backlashSpin_->setValue(0.0);
	backlashSpin_->setSuffix(useInches_ ? QStringLiteral(" in") : QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Backlash:"), backlashSpin_);
	connect(backlashSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, [this](double) { updatePreviewForRow(solutionsTable_->currentRow()); });

	clearanceSpin_ = new QDoubleSpinBox(this);
	clearanceSpin_->setRange(0.0, useInches_ ? 0.200 : 10.0);
	clearanceSpin_->setDecimals(3);
	clearanceSpin_->setValue(0.0);
	clearanceSpin_->setSuffix(useInches_ ? QStringLiteral(" in") : QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Root clearance:"), clearanceSpin_);
	connect(clearanceSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, [this](double) { updatePreviewForRow(solutionsTable_->currentRow()); });

	kerfSpin_ = new QDoubleSpinBox(this);
	kerfSpin_->setRange(0.0, useInches_ ? 0.100 : 5.0);
	kerfSpin_->setDecimals(3);
	kerfSpin_->setValue(useInches_ ? 0.004 : 0.10);
	kerfSpin_->setSuffix(useInches_ ? QStringLiteral(" in") : QStringLiteral(" mm"));
	kerfSpin_->setToolTip(QStringLiteral("Measured cut kerf. 0 disables kerf compensation."));
	form->addRow(QStringLiteral("Kerf:"), kerfSpin_);
	connect(kerfSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, [this](double) { updatePreviewForRow(solutionsTable_->currentRow()); });

	layersSpin_ = new QSpinBox(this);
	layersSpin_->setRange(1, 64);
	layersSpin_->setValue(1);
	form->addRow(QStringLiteral("Layers:"), layersSpin_);

	splitStagesCheck_ = new QCheckBox(QStringLiteral("Split stages across layers"), this);
	splitStagesCheck_->setChecked(true);
	splitStagesCheck_->setToolTip(QStringLiteral(
		"Stage 1 (G1/G2) uses layer 1 and stage 2 (G3/G4) uses layer 2 when available."));
	form->addRow(splitStagesCheck_);
}

// ─── Settings ──────────────────────────────────────────────────────────────

void GearTrainOverlay::loadSettings(QSettings &s) {
	ratioSpin_->setValue(s.value(QStringLiteral("targetRatio"), 5.0).toDouble());
	minTeethSpin_->setValue(s.value(QStringLiteral("minTeeth"), 12).toInt());
	maxTeethSpin_->setValue(s.value(QStringLiteral("maxTeeth"), 80).toInt());
	stagesCombo_->setCurrentIndex(std::clamp(s.value(QStringLiteral("stagesIndex"), 0).toInt(), 0, 1));
	moduleOrDpSpin_->setValue(s.value(QStringLiteral("moduleOrDp"), useInches_ ? 16.0 : 2.0).toDouble());
	pressureSpin_->setValue(s.value(QStringLiteral("pressureAngle"), 20.0).toDouble());
	backlashSpin_->setValue(s.value(QStringLiteral("backlash"), 0.0).toDouble());
	clearanceSpin_->setValue(s.value(QStringLiteral("clearance"), 0.0).toDouble());
	kerfSpin_->setValue(s.value(QStringLiteral("kerf"), useInches_ ? 0.004 : 0.10).toDouble());
	layersSpin_->setValue(s.value(QStringLiteral("layers"), 1).toInt());
	splitStagesCheck_->setChecked(s.value(QStringLiteral("splitStages"), true).toBool());
}

void GearTrainOverlay::saveSettings(QSettings &s) {
	s.setValue(QStringLiteral("targetRatio"), ratioSpin_->value());
	s.setValue(QStringLiteral("minTeeth"), minTeethSpin_->value());
	s.setValue(QStringLiteral("maxTeeth"), maxTeethSpin_->value());
	s.setValue(QStringLiteral("stagesIndex"), stagesCombo_->currentIndex());
	s.setValue(QStringLiteral("moduleOrDp"), moduleOrDpSpin_->value());
	s.setValue(QStringLiteral("pressureAngle"), pressureSpin_->value());
	s.setValue(QStringLiteral("backlash"), backlashSpin_->value());
	s.setValue(QStringLiteral("clearance"), clearanceSpin_->value());
	s.setValue(QStringLiteral("kerf"), kerfSpin_->value());
	s.setValue(QStringLiteral("layers"), layersSpin_->value());
	s.setValue(QStringLiteral("splitStages"), splitStagesCheck_->isChecked());
}

// ─── Solve ─────────────────────────────────────────────────────────────────

void GearTrainOverlay::onSolveClicked() {
	const double ratio = ratioSpin_->value();
	const int minT = minTeethSpin_->value();
	const int maxT = std::max(minT, maxTeethSpin_->value());
	const int stages = stagesCombo_->currentData().toInt();

	solutions_ = helical_gears::solveGearTrain(ratio, minT, maxT, stages);

	solutionsTable_->setRowCount(solutions_.size());
	for (int r = 0; r < solutions_.size(); ++r) {
		const auto &sol = solutions_[r];
		const QString s1 = QStringLiteral("%1\u2192%2").arg(sol.gear1Teeth).arg(sol.gear2Teeth);
		const QString s2 = (sol.gear3Teeth > 0)
			? QStringLiteral("%1\u2192%2").arg(sol.gear3Teeth).arg(sol.gear4Teeth)
			: QStringLiteral("-");
		solutionsTable_->setItem(r, 0, new QTableWidgetItem(s1));
		solutionsTable_->setItem(r, 1, new QTableWidgetItem(s2));
		solutionsTable_->setItem(r, 2, new QTableWidgetItem(QString::number(sol.actualRatio, 'f', 4)));
		solutionsTable_->setItem(r, 3, new QTableWidgetItem(
			QString::number(sol.error * 100.0, 'f', 3) + QStringLiteral("%")));
	}

	if (solutions_.isEmpty()) {
		infoLabel_->setText(QStringLiteral("No solutions found."));
		clearLivePreview();
		return;
	}

	solutionsTable_->selectRow(0);
	updatePreviewForRow(0);
}

// ─── Preview ───────────────────────────────────────────────────────────────

QVector<QPainterPath> GearTrainOverlay::generatePreviewPaths() {
	return {}; // Manual preview via updatePreviewForRow
}

double computeModuleMmLocal(bool useInches, double value) {
	if (useInches) {
		const double dp = std::max(0.001, value);
		return 25.4 / dp;
	}
	return value;
}

void GearTrainOverlay::updatePreviewForRow(int row) {
	auto *preview = host()->canvasPreview();

	if (row < 0 || row >= solutions_.size()) {
		infoLabel_->setText(QStringLiteral("No solution selected"));
		if (preview) preview->clearExternalPreview(this, QStringLiteral("gear"));
		return;
	}

	const auto &sol = solutions_[row];
	const double m = computeModuleMmLocal(useInches_, moduleOrDpSpin_->value());
	const double pa = pressureSpin_->value();
	const double kerfMm = kerfSpin_->value() * unitToMm_;
	const double backlashMm = (backlashSpin_->value() * unitToMm_) - kerfMm;
	const double clearanceMm = clearanceSpin_->value() * unitToMm_;
	const double cd1 = 0.5 * m * (sol.gear1Teeth + sol.gear2Teeth);
	const bool twoStage = (sol.gear3Teeth > 0 && sol.gear4Teeth > 0);
	const double cd2 = twoStage ? 0.5 * m * (sol.gear3Teeth + sol.gear4Teeth) : 0.0;

	infoLabel_->setText(twoStage
		? QStringLiteral("%1\u2192%2 \u00D7 %3\u2192%4  (ratio %5)")
				.arg(sol.gear1Teeth)
				.arg(sol.gear2Teeth)
				.arg(sol.gear3Teeth)
				.arg(sol.gear4Teeth)
				.arg(QString::number(sol.actualRatio, 'f', 4))
		: QStringLiteral("%1\u2192%2  (ratio %3)")
				.arg(sol.gear1Teeth)
				.arg(sol.gear2Teeth)
				.arg(QString::number(sol.actualRatio, 'f', 4)));

	if (!preview) return;

	auto *mw = static_cast<MainWindow*>(host());

	QVector<laserapp::SvgShape> g1 = mw->makeGearShapes(sol.gear1Teeth, m, pa, 0.0, backlashMm, clearanceMm);
	QVector<laserapp::SvgShape> g2 = mw->makeGearShapes(sol.gear2Teeth, m, pa, 0.0, backlashMm, clearanceMm);
	MainWindow::rotateShapes(g1, 0.0);
	MainWindow::rotateShapes(g2, 180.0 - MainWindow::halfPitchDeg(sol.gear2Teeth));

	QVector<laserapp::SvgShape> g3, g4;
	if (twoStage) {
		g3 = mw->makeGearShapes(sol.gear3Teeth, m, pa, 0.0, backlashMm, clearanceMm);
		g4 = mw->makeGearShapes(sol.gear4Teeth, m, pa, 0.0, backlashMm, clearanceMm);
		MainWindow::rotateShapes(g3, 0.0);
		MainWindow::rotateShapes(g4, 180.0 - MainWindow::halfPitchDeg(sol.gear4Teeth));
	}

	if (!g1.isEmpty()) g1 = { MainWindow::combineContoursIntoSinglePath(g1) };
	if (!g2.isEmpty()) g2 = { MainWindow::combineContoursIntoSinglePath(g2) };
	if (twoStage) {
		if (!g3.isEmpty()) g3 = { MainWindow::combineContoursIntoSinglePath(g3) };
		if (!g4.isEmpty()) g4 = { MainWindow::combineContoursIntoSinglePath(g4) };
	}

	if (g1.isEmpty() || g2.isEmpty() || (twoStage && (g3.isEmpty() || g4.isEmpty()))) {
		preview->clearExternalPreview(this, QStringLiteral("gear"));
		return;
	}

	const QRectF wa = host()->hostWorkAreaRect();
	const QPointF center(wa.center().x(), wa.center().y());
	const QPointF c1 = center + QPointF(-cd1, 0.0);
	const QPointF c2 = center;
	const QPointF c3 = center;
	const QPointF c4 = center + QPointF(cd2, 0.0);

	auto addGear = [](QPainterPath &pp, const QVector<laserapp::SvgShape> &shapes, const QPointF &c) {
		const QTransform t = QTransform::fromTranslate(c.x(), c.y());
		for (const auto &s : shapes) {
			if (s.type == laserapp::SvgShapeType::Path) pp.addPath(t.map(s.path));
		}
	};

	QPainterPath stage1, stage2;
	addGear(stage1, g1, c1);
	addGear(stage1, g2, c2);
	if (twoStage) {
		addGear(stage2, g3, c3);
		addGear(stage2, g4, c4);
	}

	const bool splitStages = splitStagesCheck_->isChecked() && twoStage;
	if (splitStages) {
		preview->setExternalPreview(this, QStringLiteral("gear"),
			QVector<QPainterPath>{ stage1, stage2 },
			QVector<QColor>{ QColor(255, 220, 0, 220), QColor(120, 200, 255, 220) }, true);
	} else {
		QPainterPath pp = stage1;
		pp.addPath(stage2);
		preview->setExternalPreview(this, QStringLiteral("gear"),
			QVector<QPainterPath>{ pp },
			QVector<QColor>{ QColor(255, 220, 0, 220) }, true);
	}
}

void GearTrainOverlay::updateLivePreview() {
	if (solutions_.isEmpty()) {
		clearLivePreview();
		return;
	}
	updatePreviewForRow(solutionsTable_->currentRow());
}

// ─── Commit ────────────────────────────────────────────────────────────────

void GearTrainOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	if (solutions_.isEmpty()) {
		h->showStatusMessage(QStringLiteral("No solutions. Click 'Solve' first."), 3000);
		return;
	}

	const int sel = std::max(0, solutionsTable_->currentRow());
	if (sel >= solutions_.size()) {
		h->showStatusMessage(QStringLiteral("No solution selected."), 3000);
		return;
	}

	auto *mw = static_cast<MainWindow*>(h);
	const auto &sol = solutions_[sel];
	const double m = computeModuleMmLocal(useInches_, moduleOrDpSpin_->value());
	const double pa = pressureSpin_->value();
	const double kerfMm = kerfSpin_->value() * unitToMm_;
	const double backlashMm = (backlashSpin_->value() * unitToMm_) - kerfMm;
	const double clearanceMm = clearanceSpin_->value() * unitToMm_;
	const double cd1 = 0.5 * m * (sol.gear1Teeth + sol.gear2Teeth);
	const bool twoStage = (sol.gear3Teeth > 0 && sol.gear4Teeth > 0);
	const double cd2 = twoStage ? 0.5 * m * (sol.gear3Teeth + sol.gear4Teeth) : 0.0;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	const QVector<int> layers = mw->ensureGeneratorLayers(after, layersSpin_->value(),
		QStringLiteral("Gear Train"));

	const QRectF wa = h->hostWorkAreaRect();
	const QPointF center(wa.center().x(), wa.center().y());
	const QPointF c1 = center + QPointF(-cd1, 0.0);
	const QPointF c2 = center;
	const QPointF c3 = center;
	const QPointF c4 = center + QPointF(cd2, 0.0);

	const bool splitStages = splitStagesCheck_->isChecked() && layers.size() >= 2 && twoStage;

	QVector<laserapp::SvgShape> g1 = mw->makeGearShapes(sol.gear1Teeth, m, pa, 0.0, backlashMm, clearanceMm);
	QVector<laserapp::SvgShape> g2 = mw->makeGearShapes(sol.gear2Teeth, m, pa, 0.0, backlashMm, clearanceMm);
	MainWindow::rotateShapes(g1, 0.0);
	MainWindow::rotateShapes(g2, 180.0 - MainWindow::halfPitchDeg(sol.gear2Teeth));

	QVector<laserapp::SvgShape> g3, g4;
	if (twoStage) {
		g3 = mw->makeGearShapes(sol.gear3Teeth, m, pa, 0.0, backlashMm, clearanceMm);
		g4 = mw->makeGearShapes(sol.gear4Teeth, m, pa, 0.0, backlashMm, clearanceMm);
		MainWindow::rotateShapes(g3, 0.0);
		MainWindow::rotateShapes(g4, 180.0 - MainWindow::halfPitchDeg(sol.gear4Teeth));
	}

	if (!g1.isEmpty()) g1 = { MainWindow::combineContoursIntoSinglePath(g1) };
	if (!g2.isEmpty()) g2 = { MainWindow::combineContoursIntoSinglePath(g2) };
	if (twoStage) {
		if (!g3.isEmpty()) g3 = { MainWindow::combineContoursIntoSinglePath(g3) };
		if (!g4.isEmpty()) g4 = { MainWindow::combineContoursIntoSinglePath(g4) };
	}

	if (g1.isEmpty() || g2.isEmpty() || (twoStage && (g3.isEmpty() || g4.isEmpty()))) {
		h->showStatusMessage(QStringLiteral("Invalid geometry from selected solution."), 3000);
		return;
	}

	QVector<int> newIndices;

	auto appendStage = [&](int layerIdx, const QColor &c,
						   const QVector<laserapp::SvgShape> &shapes, const QPointF &centerPt) {
		for (auto s : shapes) {
			s.layerIndex = layerIdx;
			s.style.stroke = c;
			s.translate += centerPt;
			newIndices.push_back(after.shapes.size());
			after.shapes.push_back(std::move(s));
		}
	};

	if (splitStages) {
		const int stage1Layer = layers[0];
		const int stage2Layer = layers[1];
		appendStage(stage1Layer, after.layers[stage1Layer].color, g1, c1);
		appendStage(stage1Layer, after.layers[stage1Layer].color, g2, c2);
		appendStage(stage2Layer, after.layers[stage2Layer].color, g3, c3);
		appendStage(stage2Layer, after.layers[stage2Layer].color, g4, c4);
	} else {
		for (int layerIdx : layers) {
			const QColor c = after.layers[layerIdx].color;
			appendStage(layerIdx, c, g1, c1);
			appendStage(layerIdx, c, g2, c2);
			if (twoStage) {
				appendStage(layerIdx, c, g3, c3);
				appendStage(layerIdx, c, g4, c4);
			}
		}
	}

	h->pushGeneratorCommand(QStringLiteral("Generate Gear Train"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Generated gear train (%1 shapes).").arg(newIndices.size()), 3500);
}
