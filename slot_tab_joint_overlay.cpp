// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "slot_tab_joint_overlay.h"
#include "main_helpers.h"
#include "mainwindow.h"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QSpinBox>

SlotTabJointOverlay::SlotTabJointOverlay(GeneratorOverlayHost *host,
										   QWidget *canvasContainer,
										   QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

QVector<QColor> SlotTabJointOverlay::previewColors() const {
	return {QColor(200, 160, 80, 220), QColor(160, 120, 60, 220)};
}

void SlotTabJointOverlay::buildForm(QFormLayout *form) {
	boardLengthSpin_ = new QDoubleSpinBox(this);
	boardLengthSpin_->setRange(20.0, 1000.0);
	boardLengthSpin_->setDecimals(1);
	boardLengthSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Board length:"), boardLengthSpin_);

	thicknessSpin_ = new QDoubleSpinBox(this);
	thicknessSpin_->setRange(1.0, 30.0);
	thicknessSpin_->setDecimals(1);
	thicknessSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Thickness:"), thicknessSpin_);

	boardHeightSpin_ = new QDoubleSpinBox(this);
	boardHeightSpin_->setRange(10.0, 500.0);
	boardHeightSpin_->setDecimals(1);
	boardHeightSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Board height:"), boardHeightSpin_);

	tabCountSpin_ = new QSpinBox(this);
	tabCountSpin_->setRange(1, 30);
	form->addRow(QStringLiteral("Tab count:"), tabCountSpin_);

	tabWidthSpin_ = new QDoubleSpinBox(this);
	tabWidthSpin_->setRange(0.0, 50.0);
	tabWidthSpin_->setDecimals(1);
	tabWidthSpin_->setSuffix(QStringLiteral(" mm"));
	tabWidthSpin_->setToolTip(QStringLiteral("0 = auto-calculate from length and count"));
	form->addRow(QStringLiteral("Tab width:"), tabWidthSpin_);

	clearanceSpin_ = new QDoubleSpinBox(this);
	clearanceSpin_->setRange(0.0, 1.0);
	clearanceSpin_->setDecimals(2);
	clearanceSpin_->setSingleStep(0.05);
	clearanceSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Clearance:"), clearanceSpin_);

	kerfSpin_ = new QDoubleSpinBox(this);
	kerfSpin_->setRange(0.0, 1.0);
	kerfSpin_->setDecimals(2);
	kerfSpin_->setSingleStep(0.05);
	kerfSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Kerf comp:"), kerfSpin_);

	jointTypeCombo_ = new QComboBox(this);
	jointTypeCombo_->addItems({QStringLiteral("Edge Joint"),
								QStringLiteral("T-Slot")});
	form->addRow(QStringLiteral("Joint type:"), jointTypeCombo_);

	connect(boardLengthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(thicknessSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(boardHeightSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(tabCountSpin_, qOverload<int>(&QSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(tabWidthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(clearanceSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(kerfSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(jointTypeCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
}

void SlotTabJointOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	boardLengthSpin_->setValue(s.value(kb + QStringLiteral("boardLength"), 200.0).toDouble());
	thicknessSpin_->setValue(s.value(kb + QStringLiteral("thickness"), 3.0).toDouble());
	boardHeightSpin_->setValue(s.value(kb + QStringLiteral("boardHeight"), 50.0).toDouble());
	tabCountSpin_->setValue(std::clamp(s.value(kb + QStringLiteral("tabCount"), 5).toInt(), 1, 30));
	tabWidthSpin_->setValue(s.value(kb + QStringLiteral("tabWidth"), 0.0).toDouble());
	clearanceSpin_->setValue(s.value(kb + QStringLiteral("clearance"), 0.05).toDouble());
	kerfSpin_->setValue(s.value(kb + QStringLiteral("kerf"), 0.1).toDouble());
	jointTypeCombo_->setCurrentIndex(std::clamp(s.value(kb + QStringLiteral("jointType"), 0).toInt(), 0, 1));
}

void SlotTabJointOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + QStringLiteral("boardLength"), boardLengthSpin_->value());
	s.setValue(kb + QStringLiteral("thickness"), thicknessSpin_->value());
	s.setValue(kb + QStringLiteral("boardHeight"), boardHeightSpin_->value());
	s.setValue(kb + QStringLiteral("tabCount"), tabCountSpin_->value());
	s.setValue(kb + QStringLiteral("tabWidth"), tabWidthSpin_->value());
	s.setValue(kb + QStringLiteral("clearance"), clearanceSpin_->value());
	s.setValue(kb + QStringLiteral("kerf"), kerfSpin_->value());
	s.setValue(kb + QStringLiteral("jointType"), jointTypeCombo_->currentIndex());
}

void SlotTabJointOverlay::buildJointPaths(QPainterPath &slotPiece, QPainterPath &tabPiece) const {
	const double length = boardLengthSpin_->value();
	const double thick = thicknessSpin_->value();
	const double height = boardHeightSpin_->value();
	const int tabCount = tabCountSpin_->value();
	const double clearance = clearanceSpin_->value();
	const double kerf = kerfSpin_->value();
	const double halfKerf = kerf * 0.5;
	const bool tSlot = (jointTypeCombo_->currentIndex() == 1);

	// Calculate tab width
	double tabW = tabWidthSpin_->value();
	if (tabW < 0.1) // auto
		tabW = length / (2.0 * tabCount + 1.0);

	const double gapW = (length - tabCount * tabW) / (tabCount + 1.0);

	if (tSlot) {
		// T-Slot: Board A has internal rectangular slots, Board B has tabs
		slotPiece = QPainterPath();
		slotPiece.addRect(0, 0, length, height);

		// Cut internal slots in board A
		const double slotY = (height - thick - clearance * 2) * 0.5;
		for (int i = 0; i < tabCount; ++i) {
			const double sx = gapW + i * (tabW + gapW);
			QPainterPath slot;
			slot.addRect(sx - halfKerf, slotY - halfKerf,
						  tabW + 2 * halfKerf, thick + clearance * 2 + 2 * halfKerf);
			slotPiece = main_helpers::safeDiff(slotPiece, slot);
		}

		// Board B: rectangle with tabs protruding from bottom
		tabPiece = QPainterPath();
		const double tabPieceY = height + 10.0;
		tabPiece.moveTo(0, tabPieceY);
		tabPiece.lineTo(length, tabPieceY);
		tabPiece.lineTo(length, tabPieceY + thick);

		// Bottom edge with tabs
		double x = length;
		for (int i = tabCount - 1; i >= 0; --i) {
			const double tabX = gapW + i * (tabW + gapW);
			tabPiece.lineTo(tabX + tabW + halfKerf, tabPieceY + thick);
			tabPiece.lineTo(tabX + tabW + halfKerf, tabPieceY + thick + thick + clearance);
			tabPiece.lineTo(tabX - halfKerf, tabPieceY + thick + thick + clearance);
			tabPiece.lineTo(tabX - halfKerf, tabPieceY + thick);
		}
		tabPiece.lineTo(0, tabPieceY + thick);
		tabPiece.closeSubpath();
	} else {
		// Edge joint: Board A has slots on bottom edge, Board B has tabs on top edge
		slotPiece = QPainterPath();
		slotPiece.moveTo(0, 0);
		slotPiece.lineTo(length, 0);
		slotPiece.lineTo(length, height);

		// Bottom edge with slots
		for (int i = tabCount - 1; i >= 0; --i) {
			const double tabX = gapW + i * (tabW + gapW);
			slotPiece.lineTo(tabX + tabW + halfKerf + clearance, height);
			slotPiece.lineTo(tabX + tabW + halfKerf + clearance, height + thick);
			slotPiece.lineTo(tabX - halfKerf - clearance, height + thick);
			slotPiece.lineTo(tabX - halfKerf - clearance, height);
		}
		slotPiece.lineTo(0, height);
		slotPiece.closeSubpath();

		// Tab piece
		const double tabPieceY = height + thick + 10.0;
		tabPiece = QPainterPath();
		tabPiece.moveTo(0, tabPieceY + thick);
		tabPiece.lineTo(0, tabPieceY + thick + height);
		tabPiece.lineTo(length, tabPieceY + thick + height);
		tabPiece.lineTo(length, tabPieceY + thick);

		// Top edge with tabs protruding upward
		for (int i = tabCount - 1; i >= 0; --i) {
			const double tabX = gapW + i * (tabW + gapW);
			tabPiece.lineTo(tabX + tabW + halfKerf, tabPieceY + thick);
			tabPiece.lineTo(tabX + tabW + halfKerf, tabPieceY);
			tabPiece.lineTo(tabX - halfKerf, tabPieceY);
			tabPiece.lineTo(tabX - halfKerf, tabPieceY + thick);
		}
		tabPiece.lineTo(0, tabPieceY + thick);
		tabPiece.closeSubpath();
	}
}

QVector<QPainterPath> SlotTabJointOverlay::generatePreviewPaths() {
	QPainterPath slotPiece, tabPiece;
	buildJointPaths(slotPiece, tabPiece);

	if (slotPiece.isEmpty()) return {};
	return {centerInWorkArea(slotPiece), centerInWorkArea(tabPiece)};
}

void SlotTabJointOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	QPainterPath slotPiece, tabPiece;
	buildJointPaths(slotPiece, tabPiece);
	if (slotPiece.isEmpty()) return;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	const QVector<int> layers = h->ensureGenLayers(after, 2, QStringLiteral("SlotTab"));
	const int slotLayer = layers.size() > 0 ? layers[0] : 0;
	const int tabLayer = layers.size() > 1 ? layers[1] : 0;

	const QRectF wa = h->hostWorkAreaRect();
	QVector<int> newIndices;

	// Slot piece
	{
		const QRectF b = slotPiece.boundingRect();
		const QPointF delta(wa.center().x() - b.center().x(),
							 wa.center().y() - b.height() - 5 - b.top());
		laserapp::SvgShape shape;
		shape.type = laserapp::SvgShapeType::Path;
		shape.path = slotPiece;
		shape.translate = delta;
		shape.layerIndex = slotLayer;
		shape.style.stroke = after.layers[slotLayer].color;
		shape.style.strokeWidth = 1.0;
		shape.style.fillNone = true;
		shape.outputEnabled = true;
		newIndices.push_back(after.shapes.size());
		after.shapes.push_back(std::move(shape));
	}

	// Tab piece
	{
		const QRectF b = tabPiece.boundingRect();
		const QPointF delta(wa.center().x() - b.center().x(),
							 wa.center().y() + 5 - b.top());
		laserapp::SvgShape shape;
		shape.type = laserapp::SvgShapeType::Path;
		shape.path = tabPiece;
		shape.translate = delta;
		shape.layerIndex = tabLayer;
		shape.style.stroke = after.layers[tabLayer].color;
		shape.style.strokeWidth = 1.0;
		shape.style.fillNone = true;
		shape.outputEnabled = true;
		newIndices.push_back(after.shapes.size());
		after.shapes.push_back(std::move(shape));
	}

	const QString typeName = jointTypeCombo_->currentIndex() == 1
		? QStringLiteral("T-slot") : QStringLiteral("Edge");
	h->pushGeneratorCommand(QStringLiteral("Generate Slot-Tab Joint"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("%1 joint created: %2 tabs, %3mm long")
		.arg(typeName)
		.arg(tabCountSpin_->value())
		.arg(boardLengthSpin_->value(), 0, 'f', 1), 3000);
}
