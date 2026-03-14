// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "geodesic_ornament_overlay.h"
#include "mainwindow.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QPainterPath>
#include <QtMath>

GeodesicOrnamentOverlay::GeodesicOrnamentOverlay(GeneratorOverlayHost *host,
												   QWidget *canvasContainer,
												   QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent)
{
	setPreviewDebounceMs(60);
}

void GeodesicOrnamentOverlay::buildForm(QFormLayout *form) {
	polyhedronCombo_ = new QComboBox(this);
	polyhedronCombo_->addItem(QStringLiteral("Icosahedron (20 triangles)"));
	polyhedronCombo_->addItem(QStringLiteral("Dodecahedron (12 pentagons)"));
	polyhedronCombo_->addItem(QStringLiteral("Octahedron (8 triangles)"));
	polyhedronCombo_->addItem(QStringLiteral("Cube (6 squares)"));
	form->addRow(QStringLiteral("Polyhedron:"), polyhedronCombo_);

	edgeLengthSpin_ = new QDoubleSpinBox(this);
	edgeLengthSpin_->setRange(10.0, 60.0);
	edgeLengthSpin_->setDecimals(1);
	edgeLengthSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Edge length:"), edgeLengthSpin_);

	materialThickSpin_ = new QDoubleSpinBox(this);
	materialThickSpin_->setRange(1.0, 6.0);
	materialThickSpin_->setDecimals(1);
	materialThickSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Material thickness:"), materialThickSpin_);

	jointTypeCombo_ = new QComboBox(this);
	jointTypeCombo_->addItem(QStringLiteral("Tab-and-Slot"));
	jointTypeCombo_->addItem(QStringLiteral("Glue Tab"));
	form->addRow(QStringLiteral("Joint type:"), jointTypeCombo_);

	decorationCombo_ = new QComboBox(this);
	decorationCombo_->addItem(QStringLiteral("None"));
	decorationCombo_->addItem(QStringLiteral("Circle Cutout"));
	decorationCombo_->addItem(QStringLiteral("Star Cutout"));
	decorationCombo_->addItem(QStringLiteral("Snowflake"));
	form->addRow(QStringLiteral("Face decoration:"), decorationCombo_);

	decorationSizeSpin_ = new QDoubleSpinBox(this);
	decorationSizeSpin_->setRange(0.20, 0.80);
	decorationSizeSpin_->setDecimals(2);
	decorationSizeSpin_->setSingleStep(0.05);
	form->addRow(QStringLiteral("Decoration size:"), decorationSizeSpin_);

	hangingVertexCheck_ = new QCheckBox(QStringLiteral("Hanging tab"), this);
	form->addRow(QString(), hangingVertexCheck_);

	connect(polyhedronCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(edgeLengthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(materialThickSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(jointTypeCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(decorationCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(decorationSizeSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(hangingVertexCheck_, &QCheckBox::toggled,
			this, &GeneratorOverlay::schedulePreviewUpdate);
}

void GeodesicOrnamentOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	polyhedronCombo_->setCurrentIndex(std::clamp(s.value(kb + QStringLiteral("polyhedronType"), 1).toInt(), 0, 3));
	edgeLengthSpin_->setValue(s.value(kb + QStringLiteral("edgeLengthMm"), 25.0).toDouble());
	materialThickSpin_->setValue(s.value(kb + QStringLiteral("materialThickMm"), 3.0).toDouble());
	jointTypeCombo_->setCurrentIndex(std::clamp(s.value(kb + QStringLiteral("jointType"), 0).toInt(), 0, 1));
	decorationCombo_->setCurrentIndex(std::clamp(s.value(kb + QStringLiteral("decoration"), 0).toInt(), 0, 3));
	decorationSizeSpin_->setValue(s.value(kb + QStringLiteral("decorationRatio"), 0.50).toDouble());
	hangingVertexCheck_->setChecked(s.value(kb + QStringLiteral("hangingVertex"), true).toBool());
}

void GeodesicOrnamentOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + QStringLiteral("polyhedronType"), polyhedronCombo_->currentIndex());
	s.setValue(kb + QStringLiteral("edgeLengthMm"), edgeLengthSpin_->value());
	s.setValue(kb + QStringLiteral("materialThickMm"), materialThickSpin_->value());
	s.setValue(kb + QStringLiteral("jointType"), jointTypeCombo_->currentIndex());
	s.setValue(kb + QStringLiteral("decoration"), decorationCombo_->currentIndex());
	s.setValue(kb + QStringLiteral("decorationRatio"), decorationSizeSpin_->value());
	s.setValue(kb + QStringLiteral("hangingVertex"), hangingVertexCheck_->isChecked());
}

// ---------- Geodesic ornament geometry helpers ----------

struct PolyInfo {
	int faceCount;
	int sides;
};

static PolyInfo polyhedronInfo(int type)
{
	switch (type) {
	case 0:  return {20, 3}; // Icosahedron
	case 1:  return {12, 5}; // Dodecahedron
	case 2:  return {8, 3};  // Octahedron
	case 3:  return {6, 4};  // Cube
	default: return {12, 5};
	}
}

/// Regular polygon vertices centered at origin, first vertex at top.
static QVector<QPointF> polygonVertices(int sides, double edgeLen)
{
	const double R = edgeLen / (2.0 * qSin(M_PI / sides));
	QVector<QPointF> verts(sides);
	const double offset = M_PI / 2.0;
	for (int i = 0; i < sides; ++i) {
		const double angle = offset + 2.0 * M_PI * i / sides;
		verts[i] = QPointF(R * qCos(angle), -R * qSin(angle));
	}
	return verts;
}

/// Inradius (apothem) of a regular polygon.
static double polygonInradius(int sides, double edgeLen)
{
	return edgeLen / (2.0 * qTan(M_PI / sides));
}

/// Outward-pointing unit normal for a polygon edge (polygon centered at origin).
static QPointF edgeOutwardNormal(const QPointF &a, const QPointF &b)
{
	const QPointF d = b - a;
	QPointF n(-d.y(), d.x());
	const QPointF mid = (a + b) * 0.5;
	if (QPointF::dotProduct(n, mid) < 0)
		n = -n;
	const double len = qSqrt(n.x() * n.x() + n.y() * n.y());
	if (len < 1e-9)
		return QPointF(0.0, 0.0);
	return n / len;
}

/// Build the outline of one face including tabs/slots or glue flaps.
static QPainterPath buildFaceOutline(const QVector<QPointF> &verts,
									  int jointType, double edgeLen,
									  double matThick)
{
	QPainterPath path;
	const int n = verts.size();

	path.moveTo(verts[0]);

	for (int i = 0; i < n; ++i) {
		const QPointF &a = verts[i];
		const QPointF &b = verts[(i + 1) % n];
		const QPointF d = b - a;
		const double len = qSqrt(d.x() * d.x() + d.y() * d.y());
		const QPointF dir = d / len;
		const QPointF normal = edgeOutwardNormal(a, b);

		if (jointType == 0) {
			// Tab-and-Slot
			const double tabW = edgeLen * 0.4;
			const double startOff = (len - tabW) / 2.0;

			const QPointF p1 = a + dir * startOff;
			const QPointF p2 = a + dir * (startOff + tabW);

			if (i % 2 == 0) {
				// Tab: protruding outward
				path.lineTo(p1);
				path.lineTo(p1 + normal * matThick);
				path.lineTo(p2 + normal * matThick);
				path.lineTo(p2);
			} else {
				// Slot: cut inward
				path.lineTo(p1);
				path.lineTo(p1 - normal * matThick);
				path.lineTo(p2 - normal * matThick);
				path.lineTo(p2);
			}
		} else {
			// Glue Tab: trapezoidal flap on every edge
			const double flapH = 5.0;
			const double inset = 1.5;
			const double taper = 1.0;

			const QPointF p1 = a + dir * inset;
			const QPointF p2 = b - dir * inset;

			path.lineTo(p1);
			path.lineTo(p1 + dir * taper + normal * flapH);
			path.lineTo(p2 - dir * taper + normal * flapH);
			path.lineTo(p2);
		}

		path.lineTo(b);
	}

	path.closeSubpath();
	return path;
}

/// Add a centered face decoration cutout to the path.
static void addDecoration(QPainterPath &path, int type, double inradius,
						   double ratio)
{
	if (type == 0)
		return; // None

	const double r = inradius * ratio;

	switch (type) {
	case 1: // Circle Cutout
		path.addEllipse(QPointF(0, 0), r, r);
		break;

	case 2: { // Star Cutout (5-pointed)
		const double innerR = r * 0.382;
		QPainterPath star;
		for (int i = 0; i < 10; ++i) {
			const double angle = M_PI / 2.0 + i * 2.0 * M_PI / 10.0;
			const double rad = (i % 2 == 0) ? r : innerR;
			const QPointF pt(rad * qCos(angle), -rad * qSin(angle));
			if (i == 0)
				star.moveTo(pt);
			else
				star.lineTo(pt);
		}
		star.closeSubpath();
		path.addPath(star);
		break;
	}

	case 3: { // Snowflake (6-arm star)
		const double innerR = r * 0.38;
		QPainterPath flake;
		for (int i = 0; i < 12; ++i) {
			const double angle = M_PI / 2.0 + i * M_PI / 6.0;
			const double rad = (i % 2 == 0) ? r : innerR;
			const QPointF pt(rad * qCos(angle), -rad * qSin(angle));
			if (i == 0)
				flake.moveTo(pt);
			else
				flake.lineTo(pt);
		}
		flake.closeSubpath();
		path.addPath(flake);
		break;
	}
	}
}

/// Add a hanging tab (open U-shape + hole) at vertex 0 for string.
static void addHangingTab(QPainterPath &path, const QVector<QPointF> &verts)
{
	const QPointF &v = verts[0];
	const double vLen = qSqrt(v.x() * v.x() + v.y() * v.y());
	if (vLen < 1e-9)
		return;
	const QPointF outDir = v / vLen;
	const QPointF perpDir(-outDir.y(), outDir.x());

	const double tabW = 4.0;
	const double tabH = 8.0;
	const double holeR = 1.0;

	const QPointF bl = v - perpDir * (tabW / 2.0);
	const QPointF br = v + perpDir * (tabW / 2.0);
	const QPointF tl = bl + outDir * tabH;
	const QPointF tr = br + outDir * tabH;

	// Three-sided open path (base remains uncut, attached to face)
	path.moveTo(bl);
	path.lineTo(tl);
	path.lineTo(tr);
	path.lineTo(br);

	// Hole for string near the tip
	const QPointF holeC = v + outDir * (tabH - 2.5);
	path.addEllipse(holeC, holeR, holeR);
}

/// Build the complete ornament layout — all faces in a grid.
static QPainterPath buildOrnamentPath(int polyType, double edgeLen,
									   double matThick, int jointType,
									   int decoType, double decoRatio,
									   bool hanging)
{
	const PolyInfo info = polyhedronInfo(polyType);
	const int faceCount = info.faceCount;
	const int sides = info.sides;
	const double inrad = polygonInradius(sides, edgeLen);

	const QVector<QPointF> verts = polygonVertices(sides, edgeLen);

	// Construct a reference face to measure bounds
	QPainterPath refFace = buildFaceOutline(verts, jointType, edgeLen, matThick);
	addDecoration(refFace, decoType, inrad, decoRatio);

	QRectF cellBounds = refFace.boundingRect();

	// If hanging tab is enabled, enlarge cell to accommodate it
	if (hanging) {
		QPainterPath hangRef = refFace;
		addHangingTab(hangRef, verts);
		cellBounds = cellBounds.united(hangRef.boundingRect());
	}

	const double cellW = cellBounds.width();
	const double cellH = cellBounds.height();
	const double gap = 3.0;
	const int cols = qCeil(qSqrt(static_cast<double>(faceCount)));

	const double ox = -cellBounds.left();
	const double oy = -cellBounds.top();

	QPainterPath combined;

	for (int i = 0; i < faceCount; ++i) {
		QPainterPath face = refFace;

		if (hanging && i == 0)
			addHangingTab(face, verts);

		const int row = i / cols;
		const int col = i % cols;
		const double x = ox + col * (cellW + gap);
		const double y = oy + row * (cellH + gap);

		combined.addPath(face.translated(x, y));
	}

	return combined;
}

QVector<QPainterPath> GeodesicOrnamentOverlay::generatePreviewPaths() {
	const int polyType = polyhedronCombo_->currentIndex();
	const double edgeLen = edgeLengthSpin_->value();
	const double matThick = materialThickSpin_->value();
	const int jointType = jointTypeCombo_->currentIndex();
	const int decoType = decorationCombo_->currentIndex();
	const double decoRatio = decorationSizeSpin_->value();
	const bool hanging = hangingVertexCheck_->isChecked();

	QPainterPath combined = buildOrnamentPath(
		polyType, edgeLen, matThick, jointType, decoType, decoRatio, hanging);

	if (combined.isEmpty())
		return {};
	return {centerInWorkArea(combined)};
}

void GeodesicOrnamentOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc())
		return;

	const int polyType = polyhedronCombo_->currentIndex();
	const double edgeLen = edgeLengthSpin_->value();
	const double matThick = materialThickSpin_->value();
	const int jointType = jointTypeCombo_->currentIndex();
	const int decoType = decorationCombo_->currentIndex();
	const double decoRatio = decorationSizeSpin_->value();
	const bool hanging = hangingVertexCheck_->isChecked();

	QPainterPath ornamentPath = buildOrnamentPath(
		polyType, edgeLen, matThick, jointType, decoType, decoRatio, hanging);

	if (ornamentPath.isEmpty())
		return;

	// Center in work area
	const QRectF wa = h->hostWorkAreaRect();
	const QRectF b = ornamentPath.boundingRect();
	const QPointF delta(wa.center().x() - b.center().x(),
						wa.center().y() - b.center().y());

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	auto layers = h->ensureGenLayers(after, 1, QStringLiteral("Geodesic Ornament"));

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

	const PolyInfo info = polyhedronInfo(polyType);
	h->pushGeneratorCommand(QStringLiteral("Generate Geodesic Ornament"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Geodesic ornament created: %1, %2 faces, %3 mm edge")
		.arg(polyhedronCombo_->currentText())
		.arg(info.faceCount)
		.arg(edgeLen, 0, 'f', 1), 3000);
}
