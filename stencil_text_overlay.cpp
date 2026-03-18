// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "stencil_text_overlay.h"
#include "mainwindow.h"
#include "main_helpers.h"

#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QComboBox>
#include <QLineEdit>
#include <QCheckBox>
#include <QFormLayout>
#include <QFont>
#include <QFontDatabase>
#include <QPainterPath>

StencilTextOverlay::StencilTextOverlay(GeneratorOverlayHost *host,
										QWidget *canvasContainer,
										QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent)
{
	setPreviewDebounceMs(100);
}

void StencilTextOverlay::buildForm(QFormLayout *form) {
	textEdit_ = new QLineEdit(this);
	textEdit_->setText(QStringLiteral("LASER"));
	form->addRow(QStringLiteral("Text:"), textEdit_);

	fontSizeSpin_ = new QDoubleSpinBox(this);
	fontSizeSpin_->setRange(5.0, 200.0);
	fontSizeSpin_->setDecimals(1);
	fontSizeSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Font size:"), fontSizeSpin_);

	fontFamilyCombo_ = new QComboBox(this);
	const QStringList families = QFontDatabase::families();
	fontFamilyCombo_->addItems(families);
	if (families.contains(QStringLiteral("Arial")))
		fontFamilyCombo_->setCurrentText(QStringLiteral("Arial"));
	else if (!families.isEmpty())
		fontFamilyCombo_->setCurrentIndex(0);
	form->addRow(QStringLiteral("Font family:"), fontFamilyCombo_);

	bridgeWidthSpin_ = new QDoubleSpinBox(this);
	bridgeWidthSpin_->setRange(0.5, 10.0);
	bridgeWidthSpin_->setDecimals(1);
	bridgeWidthSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Bridge width:"), bridgeWidthSpin_);

	bridgeCountCombo_ = new QComboBox(this);
	bridgeCountCombo_->addItems({
		QStringLiteral("Auto"),
		QStringLiteral("1"),
		QStringLiteral("2"),
		QStringLiteral("3")
	});
	form->addRow(QStringLiteral("Bridge count:"), bridgeCountCombo_);

	boldCheck_ = new QCheckBox(this);
	boldCheck_->setChecked(false);
	form->addRow(QStringLiteral("Bold:"), boldCheck_);

	connect(textEdit_, &QLineEdit::textChanged,
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(fontSizeSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(fontFamilyCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(bridgeWidthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(bridgeCountCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(boldCheck_, &QCheckBox::toggled,
			this, &GeneratorOverlay::schedulePreviewUpdate);
}

void StencilTextOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	textEdit_->setText(s.value(kb + QStringLiteral("text"), QStringLiteral("LASER")).toString());
	fontSizeSpin_->setValue(s.value(kb + QStringLiteral("fontSizeMm"), 30.0).toDouble());
	const QString savedFamily = s.value(kb + QStringLiteral("fontFamily"), QStringLiteral("Arial")).toString();
	const int familyIdx = fontFamilyCombo_->findText(savedFamily);
	if (familyIdx >= 0)
		fontFamilyCombo_->setCurrentIndex(familyIdx);
	bridgeWidthSpin_->setValue(s.value(kb + QStringLiteral("bridgeWidthMm"), 1.5).toDouble());
	bridgeCountCombo_->setCurrentIndex(
		std::clamp(s.value(kb + QStringLiteral("bridgeCountIdx"), 0).toInt(), 0, 3));
	boldCheck_->setChecked(s.value(kb + QStringLiteral("bold"), false).toBool());
}

void StencilTextOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + QStringLiteral("text"), textEdit_->text());
	s.setValue(kb + QStringLiteral("fontSizeMm"), fontSizeSpin_->value());
	s.setValue(kb + QStringLiteral("fontFamily"), fontFamilyCombo_->currentText());
	s.setValue(kb + QStringLiteral("bridgeWidthMm"), bridgeWidthSpin_->value());
	s.setValue(kb + QStringLiteral("bridgeCountIdx"), bridgeCountCombo_->currentIndex());
	s.setValue(kb + QStringLiteral("bold"), boldCheck_->isChecked());
}

QVector<QPainterPath> StencilTextOverlay::generatePreviewPaths() {
	const QString text = textEdit_->text().trimmed();
	if (text.isEmpty()) return {};

	const double fontSize = fontSizeSpin_->value();
	const double bridgeWidth = bridgeWidthSpin_->value();

	// Determine bridge count per island
	int bridgesPerIsland = 2; // default for "Auto"
	const int bridgeIdx = bridgeCountCombo_->currentIndex();
	if (bridgeIdx >= 1 && bridgeIdx <= 3)
		bridgesPerIsland = bridgeIdx; // 1, 2, or 3

	// Build the font
	QFont font(fontFamilyCombo_->currentText(), 100); // point size placeholder
	font.setPixelSize(static_cast<int>(fontSize));
	if (boldCheck_->isChecked())
		font.setWeight(QFont::Bold);

	// Convert text to painter path
	QPainterPath textPath;
	textPath.addText(0, 0, font, text);

	if (textPath.isEmpty()) return {};

	// --- Stencil bridge logic ---
	// Get all subpath polygons
	const QList<QPolygonF> polygons = textPath.toSubpathPolygons();

	// Identify islands: a polygon whose centroid is contained by another polygon
	// For each island we record its index and the index of its containing outline
	struct IslandInfo {
		int islandIdx;
		int outlineIdx;
	};
	QVector<IslandInfo> islands;

	for (int i = 0; i < polygons.size(); ++i) {
		const QPolygonF &poly = polygons[i];
		const QRectF bbox = poly.boundingRect();
		const QPointF centroid = bbox.center();

		for (int j = 0; j < polygons.size(); ++j) {
			if (i == j) continue;
			QPainterPath containerPath;
			containerPath.addPolygon(polygons[j]);
			if (containerPath.contains(centroid)) {
				// poly i is an island inside poly j
				islands.append({i, j});
				break;
			}
		}
	}

	// For each island, create bridge rectangles and subtract from the text path
	QPainterPath stencilPath = textPath;

	for (const auto &info : islands) {
		const QRectF islandBBox = polygons[info.islandIdx].boundingRect();

		// Compute bridge positions evenly distributed vertically around the island
		QVector<QPointF> bridgePoints;
		if (bridgesPerIsland == 1) {
			// Single bridge at the top
			bridgePoints.append(QPointF(islandBBox.center().x(), islandBBox.top()));
		} else if (bridgesPerIsland == 2) {
			// Top and bottom
			bridgePoints.append(QPointF(islandBBox.center().x(), islandBBox.top()));
			bridgePoints.append(QPointF(islandBBox.center().x(), islandBBox.bottom()));
		} else {
			// 3 bridges: top, bottom, and right side
			bridgePoints.append(QPointF(islandBBox.center().x(), islandBBox.top()));
			bridgePoints.append(QPointF(islandBBox.center().x(), islandBBox.bottom()));
			bridgePoints.append(QPointF(islandBBox.right(), islandBBox.center().y()));
		}

		// Extend the bridge rectangle beyond the island to cut through the outline
		const double extension = fontSize * 0.15;

		for (const QPointF &pt : bridgePoints) {
			QPainterPath bridgePath;
			if (qFuzzyCompare(pt.x(), islandBBox.right())) {
				// Horizontal bridge (for 3rd bridge on the right side)
				bridgePath.addRect(
					pt.x() - extension,
					pt.y() - bridgeWidth / 2.0,
					islandBBox.width() * 0.5 + extension * 2.0,
					bridgeWidth);
			} else {
				// Vertical bridge at top or bottom
				double rectTop;
				if (pt.y() <= islandBBox.center().y()) {
					// Top bridge: extend upward from island top
					rectTop = pt.y() - extension;
				} else {
					// Bottom bridge: extend downward from island bottom
					rectTop = pt.y() - bridgeWidth; // start just inside
					// Adjust to straddle the outline
					rectTop = pt.y() - extension;
				}
				bridgePath.addRect(
					pt.x() - bridgeWidth / 2.0,
					rectTop,
					bridgeWidth,
					extension * 2.0 + bridgeWidth);
			}
			stencilPath = main_helpers::safeDiff(stencilPath, bridgePath);
		}
	}

	if (stencilPath.isEmpty()) return {};
	return {centerInWorkArea(stencilPath)};
}

void StencilTextOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	const QString text = textEdit_->text().trimmed();
	if (text.isEmpty()) return;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	const QVector<int> layers = h->ensureGenLayers(after, 1, QStringLiteral("Stencil Text"));
	const int layerIdx = layers.isEmpty() ? 0 : layers[0];
	const QColor c = after.layers[layerIdx].color;

	// Regenerate the final paths
	QVector<QPainterPath> paths = generatePreviewPaths();
	if (paths.isEmpty()) return;

	const QRectF wa = h->hostWorkAreaRect();
	const QRectF b = paths[0].boundingRect();
	const QPointF delta(wa.center().x() - b.center().x(), wa.center().y() - b.center().y());

	laserapp::SvgShape shape;
	shape.type = laserapp::SvgShapeType::Path;
	shape.path = paths[0];
	shape.translate = delta;
	shape.layerIndex = layerIdx;
	shape.style.stroke = c;
	shape.style.strokeWidth = 1.0;
	shape.style.fillNone = true;
	shape.outputEnabled = true;

	QVector<int> newIndices;
	newIndices.push_back(after.shapes.size());
	after.shapes.push_back(std::move(shape));

	h->pushGeneratorCommand(QStringLiteral("Generate Stencil Text"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Stencil text created: \"%1\"").arg(text), 3000);
}
