// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "name_ornament_overlay.h"
#include "mainwindow.h"
#include "main_helpers.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFont>
#include <QFormLayout>
#include <QLineEdit>
#include <QPainterPath>
#include <QtMath>

NameOrnamentOverlay::NameOrnamentOverlay(GeneratorOverlayHost *host,
										  QWidget *canvasContainer,
										  QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent)
{
	setPreviewDebounceMs(100);
}

void NameOrnamentOverlay::buildForm(QFormLayout *form) {
	nameEdit_ = new QLineEdit(this);
	nameEdit_->setPlaceholderText(QStringLiteral("Family"));
	form->addRow(QStringLiteral("Name:"), nameEdit_);

	yearEdit_ = new QLineEdit(this);
	yearEdit_->setPlaceholderText(QStringLiteral("2025"));
	form->addRow(QStringLiteral("Year:"), yearEdit_);

	showYearCheck_ = new QCheckBox(QStringLiteral("Show year"), this);
	form->addRow(QString(), showYearCheck_);

	frameShapeCombo_ = new QComboBox(this);
	frameShapeCombo_->addItem(QStringLiteral("Circle"));
	frameShapeCombo_->addItem(QStringLiteral("Star"));
	frameShapeCombo_->addItem(QStringLiteral("Christmas Tree"));
	frameShapeCombo_->addItem(QStringLiteral("Heart"));
	form->addRow(QStringLiteral("Frame shape:"), frameShapeCombo_);

	sizeSpin_ = new QDoubleSpinBox(this);
	sizeSpin_->setRange(30.0, 200.0);
	sizeSpin_->setDecimals(1);
	sizeSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Size:"), sizeSpin_);

	fontCombo_ = new QComboBox(this);
	fontCombo_->addItem(QStringLiteral("Serif"));
	fontCombo_->addItem(QStringLiteral("Sans-Serif"));
	fontCombo_->addItem(QStringLiteral("Script"));
	form->addRow(QStringLiteral("Font:"), fontCombo_);

	textArrangementCombo_ = new QComboBox(this);
	textArrangementCombo_->addItem(QStringLiteral("Straight"));
	textArrangementCombo_->addItem(QStringLiteral("Curved"));
	form->addRow(QStringLiteral("Text arrangement:"), textArrangementCombo_);

	borderStyleCombo_ = new QComboBox(this);
	borderStyleCombo_->addItem(QStringLiteral("Plain"));
	borderStyleCombo_->addItem(QStringLiteral("Scalloped"));
	form->addRow(QStringLiteral("Border style:"), borderStyleCombo_);

	hangingHoleSpin_ = new QDoubleSpinBox(this);
	hangingHoleSpin_->setRange(0.0, 8.0);
	hangingHoleSpin_->setDecimals(1);
	hangingHoleSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Hanging hole dia:"), hangingHoleSpin_);

	connect(nameEdit_, &QLineEdit::textChanged,
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(yearEdit_, &QLineEdit::textChanged,
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(showYearCheck_, &QCheckBox::toggled,
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(frameShapeCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(sizeSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(fontCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(textArrangementCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(borderStyleCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(hangingHoleSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
}

void NameOrnamentOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	nameEdit_->setText(s.value(kb + QStringLiteral("name"), QStringLiteral("Family")).toString());
	yearEdit_->setText(s.value(kb + QStringLiteral("year"), QStringLiteral("2025")).toString());
	showYearCheck_->setChecked(s.value(kb + QStringLiteral("showYear"), true).toBool());
	frameShapeCombo_->setCurrentIndex(std::clamp(s.value(kb + QStringLiteral("frameShape"), 0).toInt(), 0, 3));
	sizeSpin_->setValue(s.value(kb + QStringLiteral("sizeMm"), 80.0).toDouble());
	fontCombo_->setCurrentIndex(std::clamp(s.value(kb + QStringLiteral("font"), 0).toInt(), 0, 2));
	textArrangementCombo_->setCurrentIndex(std::clamp(s.value(kb + QStringLiteral("textArrangement"), 0).toInt(), 0, 1));
	borderStyleCombo_->setCurrentIndex(std::clamp(s.value(kb + QStringLiteral("borderStyle"), 0).toInt(), 0, 1));
	hangingHoleSpin_->setValue(s.value(kb + QStringLiteral("hangingHoleDiaMm"), 3.0).toDouble());
}

void NameOrnamentOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + QStringLiteral("name"), nameEdit_->text());
	s.setValue(kb + QStringLiteral("year"), yearEdit_->text());
	s.setValue(kb + QStringLiteral("showYear"), showYearCheck_->isChecked());
	s.setValue(kb + QStringLiteral("frameShape"), frameShapeCombo_->currentIndex());
	s.setValue(kb + QStringLiteral("sizeMm"), sizeSpin_->value());
	s.setValue(kb + QStringLiteral("font"), fontCombo_->currentIndex());
	s.setValue(kb + QStringLiteral("textArrangement"), textArrangementCombo_->currentIndex());
	s.setValue(kb + QStringLiteral("borderStyle"), borderStyleCombo_->currentIndex());
	s.setValue(kb + QStringLiteral("hangingHoleDiaMm"), hangingHoleSpin_->value());
}

// ---------- Ornament geometry helpers ----------

/// Map font combo index to a QFont family name.
static QFont makeOrnamentFont(int fontIndex, double pointSize) {
	QString family;
	switch (fontIndex) {
	case 0:  family = QStringLiteral("Times New Roman"); break;
	case 1:  family = QStringLiteral("Arial");           break;
	case 2:  family = QStringLiteral("Segoe Script");    break;
	default: family = QStringLiteral("Times New Roman"); break;
	}
	QFont f(family, static_cast<int>(pointSize));
	f.setStyleStrategy(QFont::PreferOutline);
	return f;
}

/// Build a circle frame path centered at (0,0).
static QPainterPath buildCircleFrame(double radius) {
	QPainterPath p;
	p.addEllipse(QPointF(0, 0), radius, radius);
	return p;
}

/// Build a 5-pointed star frame path centered at (0,0).
static QPainterPath buildStarFrame(double outerRadius) {
	const double innerRadius = outerRadius * 0.4;
	QPainterPath p;
	for (int i = 0; i < 10; ++i) {
		// Start from top (12 o'clock): offset by -90 degrees
		const double angleDeg = i * 36.0 - 90.0;
		const double angleRad = qDegreesToRadians(angleDeg);
		const double r = (i % 2 == 0) ? outerRadius : innerRadius;
		const double x = r * qCos(angleRad);
		const double y = r * qSin(angleRad);
		if (i == 0)
			p.moveTo(x, y);
		else
			p.lineTo(x, y);
	}
	p.closeSubpath();
	return p;
}

/// Build a Christmas tree frame path centered at (0,0).
/// Three stacked triangular tiers with a trunk.
static QPainterPath buildChristmasTreeFrame(double size) {
	const double halfW = size / 2.0;
	const double height = size;

	// The tree is built from top to bottom, centered at (0,0).
	// Top of tree at -height/2, bottom at +height/2.
	const double top = -height / 2.0;
	const double bottom = height / 2.0;

	QPainterPath p;

	// Tier 1 (top, smallest triangle)
	const double t1Top = top;
	const double t1Bot = top + height * 0.35;
	const double t1HalfW = halfW * 0.35;
	p.moveTo(0, t1Top);
	p.lineTo(t1HalfW, t1Bot);
	p.lineTo(-t1HalfW, t1Bot);
	p.closeSubpath();

	// Tier 2 (middle)
	const double t2Top = top + height * 0.25;
	const double t2Bot = top + height * 0.60;
	const double t2HalfW = halfW * 0.55;
	p.moveTo(0, t2Top);
	p.lineTo(t2HalfW, t2Bot);
	p.lineTo(-t2HalfW, t2Bot);
	p.closeSubpath();

	// Tier 3 (bottom, largest triangle)
	const double t3Top = top + height * 0.45;
	const double t3Bot = top + height * 0.82;
	const double t3HalfW = halfW * 0.80;
	p.moveTo(0, t3Top);
	p.lineTo(t3HalfW, t3Bot);
	p.lineTo(-t3HalfW, t3Bot);
	p.closeSubpath();

	// Trunk (small rectangle at bottom)
	const double trunkHalfW = halfW * 0.12;
	const double trunkTop = top + height * 0.82;
	const double trunkBot = bottom;
	p.addRect(-trunkHalfW, trunkTop, trunkHalfW * 2.0, trunkBot - trunkTop);

	// Unite all sub-paths into a single solid shape
	QPainterPath united;
	united.setFillRule(Qt::WindingFill);
	united.addPath(p);
	return main_helpers::safeSimplify(united);
}

/// Build a heart frame path centered at (0,0).
/// Constructed from two circular arcs and two lines meeting at a point.
static QPainterPath buildHeartFrame(double size) {
	const double halfW = size / 2.0;
	// Heart height is roughly equal to size
	const double height = size;
	const double top = -height * 0.35;

	// Two arcs for the upper lobes
	const double lobeRadius = halfW / 2.0;
	const double lobeCenterY = top + lobeRadius;

	QPainterPath p;

	// Left lobe arc (center at -halfW/2, lobeCenterY)
	const QPointF leftCenter(-halfW / 2.0, lobeCenterY);
	const QRectF leftRect(leftCenter.x() - lobeRadius, leftCenter.y() - lobeRadius,
						   lobeRadius * 2.0, lobeRadius * 2.0);
	p.arcMoveTo(leftRect, 135.0);
	p.arcTo(leftRect, 135.0, 225.0);

	// Bottom point of heart
	const double bottomY = height * 0.65;
	p.lineTo(0, bottomY);

	// Right lobe arc (center at +halfW/2, lobeCenterY)
	const QPointF rightCenter(halfW / 2.0, lobeCenterY);
	const QRectF rightRect(rightCenter.x() - lobeRadius, rightCenter.y() - lobeRadius,
							lobeRadius * 2.0, lobeRadius * 2.0);
	// Connect from bottom point to right arc
	p.arcMoveTo(rightRect, 180.0);
	// We need to trace from the bottom point up through the right lobe
	// Start fresh for a clean shape
	Q_UNUSED(rightRect)

	// Simpler parametric heart approach
	QPainterPath heart;
	const int segments = 200;
	for (int i = 0; i <= segments; ++i) {
		const double t = 2.0 * M_PI * i / segments;
		// Parametric heart curve
		const double x = 16.0 * qPow(qSin(t), 3);
		const double y = -(13.0 * qCos(t) - 5.0 * qCos(2.0 * t) - 2.0 * qCos(3.0 * t) - qCos(4.0 * t));
		// Scale to fit size (parametric range ~[-16,16] for x, ~[-17,15] for y)
		const double scale = size / 34.0;
		const double sx = x * scale;
		const double sy = y * scale;
		if (i == 0)
			heart.moveTo(sx, sy);
		else
			heart.lineTo(sx, sy);
	}
	heart.closeSubpath();
	return heart;
}

/// Apply scalloped border: offset the outline with semicircular bumps.
/// Works by walking along the path perimeter and adding semicircles.
static QPainterPath applyScallopedBorder(const QPainterPath &framePath, double scallopSize) {
	const double perimeter = framePath.length();
	if (perimeter < 1.0) return framePath;

	// Determine number of scallops that fit evenly
	const int numScallops = qMax(8, static_cast<int>(qRound(perimeter / scallopSize)));
	const double step = perimeter / numScallops;
	const double scallopRadius = step / 2.0;

	QPainterPath scallops;
	for (int i = 0; i < numScallops; ++i) {
		const double t = (i + 0.5) * step;
		const double pct = t / perimeter;
		const QPointF center = framePath.pointAtPercent(qMin(pct, 1.0));

		// Compute outward normal using slope
		const double pctSlightly = qMin(pct + 0.001, 1.0);
		const double pctBefore = qMax(pct - 0.001, 0.0);
		const QPointF ptAfter = framePath.pointAtPercent(pctSlightly);
		const QPointF ptBefore = framePath.pointAtPercent(pctBefore);
		const QPointF tangent = ptAfter - ptBefore;
		// Normal points outward (rotate tangent 90 degrees CCW then normalize)
		QPointF normal(-tangent.y(), tangent.x());
		const double nLen = qSqrt(normal.x() * normal.x() + normal.y() * normal.y());
		if (nLen > 0.001)
			normal /= nLen;

		// Place semicircle bump at center offset outward
		const QPointF bumpCenter = center + normal * (scallopRadius * 0.5);
		scallops.addEllipse(bumpCenter, scallopRadius, scallopRadius);
	}

	// Unite the scallops with the original frame
	return main_helpers::safeUnite(framePath, scallops);
}

/// Place text along a circular arc, centered at (0,0).
/// Returns a QPainterPath with the glyphs positioned along the arc.
static QPainterPath buildCurvedText(const QString &text, const QFont &font, double arcRadius) {
	if (text.isEmpty()) return QPainterPath();

	// First measure total text width at baseline
	QPainterPath measure;
	measure.addText(0, 0, font, text);
	const double totalWidth = measure.boundingRect().width();

	// Angular span of text along the arc (in radians)
	const double angularSpan = totalWidth / arcRadius;

	// Start angle: center the text at the top of the arc
	// We place text along the bottom half of the arc so it reads left-to-right
	const double startAngle = -M_PI / 2.0 - angularSpan / 2.0;

	QPainterPath result;
	double currentX = 0.0;

	for (int i = 0; i < text.length(); ++i) {
		const QString ch = text.mid(i, 1);
		QPainterPath charPath;
		charPath.addText(0, 0, font, ch);
		const QRectF cb = charPath.boundingRect();
		const double charWidth = cb.width();

		// Angle for this character center
		const double charCenterX = currentX + charWidth / 2.0;
		const double angle = startAngle + (charCenterX / totalWidth) * angularSpan;

		// Position on arc
		const double px = arcRadius * qCos(angle);
		const double py = arcRadius * qSin(angle);

		// Translate and rotate the character
		QTransform xf;
		xf.translate(px, py);
		xf.rotateRadians(angle + M_PI / 2.0); // rotate so baseline follows arc
		xf.translate(-cb.center().x(), -cb.center().y());

		result.addPath(xf.map(charPath));

		currentX += charWidth + 1.0; // 1mm letter spacing
	}

	return result;
}

/// Build the complete name ornament path centered at (0,0).
static QPainterPath buildNameOrnamentPath(const QString &name, const QString &year,
										   bool showYear, int frameShape, double size,
										   int fontIndex, int textArrangement,
										   int borderStyle, double hangingHoleDia)
{
	const double radius = size / 2.0;

	// --- 1. Build frame shape ---
	QPainterPath frame;
	switch (frameShape) {
	case 0:  frame = buildCircleFrame(radius);         break;
	case 1:  frame = buildStarFrame(radius);           break;
	case 2:  frame = buildChristmasTreeFrame(size);    break;
	case 3:  frame = buildHeartFrame(size);            break;
	default: frame = buildCircleFrame(radius);         break;
	}

	// --- 2. Apply scalloped border if requested ---
	if (borderStyle == 1) {
		const double scallopSize = qMax(3.0, size * 0.08);
		frame = applyScallopedBorder(frame, scallopSize);
	}

	// --- 3. Build text paths ---
	// Name font: size relative to ornament
	const double nameFontSize = qMax(6.0, size * 0.18);
	const QFont nameFont = makeOrnamentFont(fontIndex, nameFontSize);

	QPainterPath textPath;

	if (textArrangement == 1 && frameShape == 0) {
		// Curved text (circle frame only)
		const double textArcRadius = radius * 0.55;
		textPath = buildCurvedText(name, nameFont, textArcRadius);
	} else {
		// Straight text, centered
		if (!name.isEmpty()) {
			QPainterPath namePath;
			namePath.addText(0, 0, nameFont, name);
			const QRectF nb = namePath.boundingRect();
			// Center horizontally and place slightly above vertical center
			double offsetY = showYear ? -nb.height() * 0.2 : 0.0;
			const double dx = -nb.center().x();
			const double dy = -nb.center().y() + offsetY;
			textPath.addPath(namePath.translated(dx, dy));
		}
	}

	// Year text (smaller, placed below name)
	if (showYear && !year.isEmpty()) {
		const double yearFontSize = qMax(4.0, size * 0.10);
		const QFont yearFont = makeOrnamentFont(fontIndex, yearFontSize);

		QPainterPath yearPath;
		yearPath.addText(0, 0, yearFont, year);
		const QRectF yb = yearPath.boundingRect();

		// Position below the name text
		const QRectF textBounds = textPath.boundingRect();
		double yearY;
		if (textBounds.isEmpty()) {
			yearY = 0.0;
		} else {
			yearY = textBounds.bottom() + yb.height() * 0.5;
		}

		const double dx = -yb.center().x();
		const double dy = yearY - yb.top();
		textPath.addPath(yearPath.translated(dx, dy));
	}

	// --- 4. Subtract text from frame (cut-out / negative space) ---
	// Letters with enclosed counters (A, B, D, O, P, Q, R) will naturally
	// retain their counter islands as inner contours after subtraction,
	// which is correct for laser cutting.
	QPainterPath result = main_helpers::safeDiff(frame, textPath);

	// --- 5. Add hanging hole at top ---
	if (hangingHoleDia > 0.1) {
		const double holeRadius = hangingHoleDia / 2.0;
		// Find the top of the frame bounding box
		const QRectF fb = frame.boundingRect();
		const double holeY = fb.top() + holeRadius + qMax(1.5, size * 0.03);

		QPainterPath holePath;
		holePath.addEllipse(QPointF(0, holeY), holeRadius, holeRadius);
		result = main_helpers::safeDiff(result, holePath);
	}

	return result;
}

QVector<QPainterPath> NameOrnamentOverlay::generatePreviewPaths() {
	const QString name = nameEdit_->text();
	const QString year = yearEdit_->text();
	const bool showYear = showYearCheck_->isChecked();
	const int frameShape = frameShapeCombo_->currentIndex();
	const double size = sizeSpin_->value();
	const int fontIndex = fontCombo_->currentIndex();
	const int textArr = textArrangementCombo_->currentIndex();
	const int borderStyle = borderStyleCombo_->currentIndex();
	const double holeDia = hangingHoleSpin_->value();

	QPainterPath combined = buildNameOrnamentPath(
		name, year, showYear, frameShape, size,
		fontIndex, textArr, borderStyle, holeDia);

	if (combined.isEmpty()) return {};
	return {centerInWorkArea(combined)};
}

void NameOrnamentOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	const QString name = nameEdit_->text();
	const QString year = yearEdit_->text();
	const bool showYear = showYearCheck_->isChecked();
	const int frameShape = frameShapeCombo_->currentIndex();
	const double size = sizeSpin_->value();
	const int fontIndex = fontCombo_->currentIndex();
	const int textArr = textArrangementCombo_->currentIndex();
	const int borderStyle = borderStyleCombo_->currentIndex();
	const double holeDia = hangingHoleSpin_->value();

	QPainterPath ornamentPath = buildNameOrnamentPath(
		name, year, showYear, frameShape, size,
		fontIndex, textArr, borderStyle, holeDia);

	if (ornamentPath.isEmpty()) return;

	// Center in work area
	const QRectF wa = h->hostWorkAreaRect();
	const QRectF b = ornamentPath.boundingRect();
	const QPointF delta(wa.center().x() - b.center().x(),
						wa.center().y() - b.center().y());

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	auto layers = h->ensureGenLayers(after, 1, QStringLiteral("Name Ornament"));

	QVector<int> newIndices;

	// Single layer with all ornament geometry
	{
		laserapp::SvgShape s;
		s.type = laserapp::SvgShapeType::Path;
		s.layerIndex = layers[0];
		s.path = ornamentPath;
		s.translate = delta;
		s.style.stroke = after.layers[layers[0]].color;
		s.style.strokeWidth = 1.0;
		s.style.fillNone = true;
		s.outputEnabled = true;
		newIndices.push_back(after.shapes.size());
		after.shapes.push_back(std::move(s));
	}

	h->pushGeneratorCommand(QStringLiteral("Generate Name Ornament"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Name ornament created: \"%1\" %2mm %3")
		.arg(name)
		.arg(size, 0, 'f', 1)
		.arg(frameShapeCombo_->currentText()), 3000);
}
