#include "gcode_export.h"
#include "gcode_raster_export.h"
#include "gcode_vector_export.h"
#include "gcode_path_optimizer.h"
#include "height_map_compensator.h"

#include <QRegularExpression>
#include <QtCore/QBuffer>
#include <QtCore/QFileInfo>
#include <QtCore/QRect>
#include <QtCore/QUrl>
#include <QtCore/QStringList>
#include <QtGui/QImage>
#include <QtGui/QImageReader>
#include "data_uri_utils.h"
#include <QtGui/QFont>
#include <QtGui/QFontMetricsF>
#include <QtGui/QPolygonF>
#include <QtMath>

#include "raster_toolchain.h"
#include <clipper2/clipper.h>

#include "wobble_effects.h"
#include "fill_algorithms.h"
#include "cylinder_correction.h"
#include "penbox.h"

#include <algorithm>
#include <cmath>

namespace laserapp {
namespace {

// When generating relative-coordinate (G91) programs, interpret the program's *first move target*
// as the machine's current position. This makes the job start point user-defined (where the head is
// when starting the job) and prevents large initial offsets that can trigger soft limits.
static thread_local bool *g_relativeFirstMoveAnchored = nullptr;

static ViewBox parseViewBox(const QString &viewBox) {
	ViewBox vb;
	const QString s = viewBox.trimmed();
	if (s.isEmpty()) {
		return vb;
	}
	// viewBox is: min-x min-y width height (comma/space separated)
	QString tmp = s;
	tmp.replace(',', ' ');
	QStringList parts = tmp.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
	if (parts.size() != 4) {
		return vb;
	}
	bool ok0 = false, ok1 = false, ok2 = false, ok3 = false;
	vb.minX = parts[0].toDouble(&ok0);
	vb.minY = parts[1].toDouble(&ok1);
	vb.width = parts[2].toDouble(&ok2);
	vb.height = parts[3].toDouble(&ok3);
	vb.valid = ok0 && ok1 && ok2 && ok3 && vb.width != 0.0 && vb.height != 0.0;
	return vb;
}

} // anonymous namespace

// Helper functions declared in header - must be outside anonymous namespace
QPointF svgToMachine(const QPointF &pSvg, const ViewBox &vb, const GcodeSettings &s) {
	QPointF p = pSvg;
	// Invert around the viewBox vertical extent if present.
	if (s.invertY && vb.valid) {
		const double top = vb.minY;
		const double bottom = vb.minY + vb.height;
		p.setY(top + (bottom - p.y()));
	}
	double xMm = p.x() * s.mmPerSvgUnit;
	double yMm = p.y() * s.mmPerSvgUnit;

	// Rotary axis transformation: scale Y based on object circumference.
	// For roller rotary: the roller diameter determines the drive ratio.
	// For chuck rotary: object is directly driven, so we use object diameter directly.
	if (s.rotaryEnabled && s.rotaryObjectDiameterMm > 0.0) {
		// The Y-axis represents linear distance on the object surface.
		// To rotate the object correctly, we scale Y so that one "mm" of Y movement
		// corresponds to one mm of travel on the object's circumference.
		// For roller: effective ratio = object_diameter / roller_diameter
		// For chuck: ratio = 1.0 (object is directly driven)
		double scaleFactor = 1.0;
		if (!s.rotaryIsChuck && s.rotaryRollerDiameterMm > 0.0) {
			// Roller mode: Y movement on machine needs to be scaled by the
			// ratio of object diameter to roller diameter.
			scaleFactor = s.rotaryObjectDiameterMm / s.rotaryRollerDiameterMm;
		}
		// Apply the scale factor to Y.
		yMm *= scaleFactor;
		// Mirror Y if configured.
		if (s.rotaryMirrorOutput) {
			yMm = -yMm;
		}
	}

	// Apply coordinate offset (for job origin / start from settings)
	xMm += s.coordOffsetX;
	yMm += s.coordOffsetY;

	// Cylinder correction (pre-warp for engraving on cylindrical surfaces)
	if (s.cylinderCorrectionEnabled && s.cylinderDiameterMm > 0.01) {
		CylinderConfig cc;
		cc.enabled = true;
		cc.objectDiameter = s.cylinderDiameterMm;
		cc.xAxis = s.cylinderCorrectionXAxis;
		cc.mirror = s.cylinderCorrectionMirror;
		QPointF corrected = cylinderCorrectPoint(QPointF(xMm, yMm), cc);
		xMm = corrected.x();
		yMm = corrected.y();
	}

	return QPointF(xMm, yMm);
}

QString fmt(double v) {
	// Keep output short but stable.
	return QString::number(v, 'f', 3);
}

namespace {

// Compute the point on a bounding rect corresponding to the JobOrigin setting.
// Note: bounds is in machine space after Y inversion (if enabled).
// If invertY is true, machine Y increases upward, so bounds.top() < bounds.bottom().
// But visually in the editor, "top" means smaller visual Y (which becomes larger machine Y after inversion).
static QPointF jobOriginPoint(const QRectF &bounds, JobOrigin origin, bool invertY) {
	// If Y was inverted during coordinate conversion, the visual top/bottom are swapped in machine space.
	// We need to flip top/bottom references to match user expectations.
	if (invertY) {
		switch (origin) {
			case JobOrigin::TopLeft:     return bounds.bottomLeft();  // visual top = machine bottom after inversion
			case JobOrigin::Top:         return QPointF(bounds.center().x(), bounds.bottom());
			case JobOrigin::TopRight:    return bounds.bottomRight();
			case JobOrigin::Left:        return QPointF(bounds.left(), bounds.center().y());
			case JobOrigin::Center:      return bounds.center();
			case JobOrigin::Right:       return QPointF(bounds.right(), bounds.center().y());
			case JobOrigin::BottomLeft:  return bounds.topLeft();     // visual bottom = machine top after inversion
			case JobOrigin::Bottom:      return QPointF(bounds.center().x(), bounds.top());
			case JobOrigin::BottomRight: return bounds.topRight();
			default:                     return bounds.bottomLeft();
		}
	} else {
		switch (origin) {
			case JobOrigin::TopLeft:     return bounds.topLeft();
			case JobOrigin::Top:         return QPointF(bounds.center().x(), bounds.top());
			case JobOrigin::TopRight:    return bounds.topRight();
			case JobOrigin::Left:        return QPointF(bounds.left(), bounds.center().y());
			case JobOrigin::Center:      return bounds.center();
			case JobOrigin::Right:       return QPointF(bounds.right(), bounds.center().y());
			case JobOrigin::BottomLeft:  return bounds.bottomLeft();
			case JobOrigin::Bottom:      return QPointF(bounds.center().x(), bounds.bottom());
			case JobOrigin::BottomRight: return bounds.bottomRight();
			default:                     return bounds.bottomLeft();
		}
	}
}

// Compute job bounds in machine mm coordinates.
static QRectF computeJobBoundsMm(const SvgDocument &doc, const ViewBox &vb, const GcodeSettings &s) {
	QRectF bounds;
	bool first = true;
	
	// Helper to process a single shape
	auto processShape = [&](const SvgShape &shape) {
		if (!shape.outputEnabled) return;
		QRectF shapeBounds;
		switch (shape.type) {
			case SvgShapeType::Rect:
			case SvgShapeType::Image:
				shapeBounds = shape.rect.translated(shape.translate);
				break;
			case SvgShapeType::Circle: {
				const qreal r = shape.rect.width();
				shapeBounds = QRectF(shape.p1.x() - r, shape.p1.y() - r, r * 2, r * 2);
				break;
			}
			case SvgShapeType::Ellipse:
				shapeBounds = QRectF(shape.p1.x() - shape.rect.width(),
				                     shape.p1.y() - shape.rect.height(),
				                     shape.rect.width() * 2, shape.rect.height() * 2);
				break;
			case SvgShapeType::Line:
				shapeBounds = QRectF(shape.p1, shape.p2).normalized();
				break;
			case SvgShapeType::Path:
				shapeBounds = shape.path.boundingRect();
				break;
			case SvgShapeType::Polyline:
			case SvgShapeType::Polygon:
				if (!shape.points.isEmpty()) {
					shapeBounds = QPolygonF(shape.points).boundingRect();
				}
				break;
			case SvgShapeType::Text:
				shapeBounds = QRectF(shape.p1, QSizeF(50, 20)); // approximate
				break;
			default:
				return;
		}
		if (shapeBounds.isEmpty()) return;
		// Apply shape transform if present
		if (!shape.transform.isIdentity()) {
			shapeBounds = shape.transform.mapRect(shapeBounds);
		}
		// Convert to machine coordinates
		QPointF topLeftMm = svgToMachine(shapeBounds.topLeft(), vb, s);
		QPointF bottomRightMm = svgToMachine(shapeBounds.bottomRight(), vb, s);
		QRectF mmBounds = QRectF(topLeftMm, bottomRightMm).normalized();
		if (first) {
			bounds = mmBounds;
			first = false;
		} else {
			bounds = bounds.united(mmBounds);
		}
	};
	
	// Process all shapes in doc.shapes
	for (const SvgShape &shape : doc.shapes) {
		processShape(shape);
	}
	
	return bounds;
}

} // anonymous namespace

// Prefer filled-region polygons for OddEven-filled QPainterPath values.
QList<QPolygonF> pathPolygonsPreferFill(const QPainterPath &p) {
	if (p.fillRule() == Qt::OddEvenFill) return p.toFillPolygons();
	return p.toSubpathPolygons();
}

namespace {

static double dist2(const QPointF &a, const QPointF &b) {
	const double dx = a.x() - b.x();
	const double dy = a.y() - b.y();
	return dx * dx + dy * dy;
}

static QPolygonF simplifyPolyline(const QPolygonF &in, double eps) {
	if (eps <= 0.0 || in.size() <= 2) {
		return in;
	}
	const double eps2 = eps * eps;
	QPolygonF out;
	out.reserve(in.size());
	out.push_back(in.first());
	for (int i = 1; i < in.size() - 1; ++i) {
		if (dist2(in[i], out.last()) >= eps2) {
			out.push_back(in[i]);
		}
	}
	out.push_back(in.last());
	return out;
}

static double signedAreaClosed(const QPolygonF &polyClosed) {
	QPolygonF poly = polyClosed;
	if (poly.size() >= 2 && poly.first() == poly.last()) {
		poly.removeLast();
	}
	if (poly.size() < 3) {
		return 0.0;
	}
	double a = 0.0;
	for (int i = 0; i < poly.size(); ++i) {
		const QPointF p0 = poly[i];
		const QPointF p1 = poly[(i + 1) % poly.size()];
		a += (p0.x() * p1.y()) - (p1.x() * p0.y());
	}
	return 0.5 * a;
}

static double cross2(const QPointF &a, const QPointF &b) {
	return a.x() * b.y() - a.y() * b.x();
}

static bool intersectInfiniteLines(const QPointF &p, const QPointF &r, const QPointF &q, const QPointF &s, QPointF &out) {
	const double rxs = cross2(r, s);
	if (std::abs(rxs) < 1e-12) {
		return false;
	}
	const QPointF qp = q - p;
	const double t = cross2(qp, s) / rxs;
	out = p + r * t;
	return true;
}

// Simple miter offset for closed polygons. Returns a non-closed polygon (no repeated last point).
// Uses Clipper2 for robust offsetting with miter limit.
static QPolygonF offsetClosedPolygonMiter(const QPolygonF &inPolyClosed, double offsetMm) {
	QPolygonF poly = inPolyClosed;
	if (poly.size() >= 2 && poly.first() == poly.last()) {
		poly.removeLast();
	}
	if (poly.size() < 3 || std::abs(offsetMm) < 1e-12) {
		return poly;
	}

	using namespace Clipper2Lib;
	
	// Convert QPolygonF to Clipper2 PathD (scale to preserve precision)
	constexpr double kScale = 10000.0; // Scale to avoid precision issues
	PathD subject;
	subject.reserve(poly.size());
	for (const QPointF &pt : poly) {
		subject.push_back(PointD(pt.x() * kScale, pt.y() * kScale));
	}
	
	// Inflate with miter limit of 4.0 (standard limit to prevent excessive spikes)
	PathsD solution = InflatePaths({subject}, offsetMm * kScale, JoinType::Miter, EndType::Polygon, 4.0);
	
	// Convert back to QPolygonF
	if (solution.empty() || solution[0].empty()) {
		return poly; // Return original if offset failed
	}
	
	QPolygonF result;
	result.reserve(solution[0].size());
	for (const PointD &pt : solution[0]) {
		result << QPointF(pt.x / kScale, pt.y / kScale);
	}
	
	return result;
}

} // anonymous namespace

// Helper functions declared in header - must be outside anonymous namespace
void appendMove(QStringList &lines, QPointF &curMm, const QPointF &targetMm, double rapid, bool absolute) {
	if (!absolute && g_relativeFirstMoveAnchored && !(*g_relativeFirstMoveAnchored)) {
		curMm = targetMm;
		*g_relativeFirstMoveAnchored = true;
	}
	const QPointF out = absolute ? targetMm : QPointF(targetMm.x() - curMm.x(), targetMm.y() - curMm.y());
	lines.push_back(QString("G0 X%1 Y%2 F%3").arg(fmt(out.x()), fmt(out.y()), fmt(rapid)));
	curMm = targetMm;
}

void appendCutLine(QStringList &lines, QPointF &curMm, const QPointF &targetMm, double feed, bool absolute) {
	const QPointF out = absolute ? targetMm : QPointF(targetMm.x() - curMm.x(), targetMm.y() - curMm.y());
	lines.push_back(QString("G1 X%1 Y%2 F%3").arg(fmt(out.x()), fmt(out.y()), fmt(feed)));
	curMm = targetMm;
}

void appendCutLineWithS(QStringList &lines, QPointF &curMm, const QPointF &targetMm, double feed, int s, bool absolute) {
	const QPointF out = absolute ? targetMm : QPointF(targetMm.x() - curMm.x(), targetMm.y() - curMm.y());
	lines.push_back(QString("G1 X%1 Y%2 F%3 S%4").arg(fmt(out.x()), fmt(out.y()), fmt(feed)).arg(s));
	curMm = targetMm;
}

double segmentTimeSec(const QPointF &a, const QPointF &b, double feedMmPerMin);

static void appendCutLineWithMaxOnTime(QStringList &lines,
						   QPointF &curMm,
						   QPointF &curLogical,
						   const QPointF &targetMm,
						   double feed,
						   bool emitPower,
						   bool useM4,
						   int powerS,
						   double &onAccumSec,
						   double maxOnSec,
						   bool absolute) {
	if (maxOnSec <= 0.0) {
		if (emitPower) {
			appendCutLineWithS(lines, curMm, targetMm, feed, powerS, absolute);
		} else {
			appendCutLine(lines, curMm, targetMm, feed, absolute);
		}
		curLogical = targetMm;
		return;
	}
	while (true) {
		const double segSec = segmentTimeSec(curLogical, targetMm, feed);
		double remaining = maxOnSec - onAccumSec;
		if (remaining <= 1e-9) {
			if (emitPower) {
				lines.push_back("M5");
				lines.push_back(useM4 ? QString("M4 S%1").arg(powerS) : QString("M3 S%1").arg(powerS));
			}
			onAccumSec = 0.0;
			remaining = maxOnSec;
		}
		if (segSec <= remaining + 1e-9) {
			if (emitPower) {
				appendCutLineWithS(lines, curMm, targetMm, feed, powerS, absolute);
			} else {
				appendCutLine(lines, curMm, targetMm, feed, absolute);
			}
			onAccumSec += segSec;
			curLogical = targetMm;
			break;
		}
		const double t = (segSec > 1e-12) ? (remaining / segSec) : 1.0;
		const QPointF mid(curLogical.x() + (targetMm.x() - curLogical.x()) * t,
					  curLogical.y() + (targetMm.y() - curLogical.y()) * t);
		if (emitPower) {
			appendCutLineWithS(lines, curMm, mid, feed, powerS, absolute);
		} else {
			appendCutLine(lines, curMm, mid, feed, absolute);
		}
		curLogical = mid;
		onAccumSec += remaining;
		if (emitPower) {
			lines.push_back("M5");
			lines.push_back(useM4 ? QString("M4 S%1").arg(powerS) : QString("M3 S%1").arg(powerS));
		}
		onAccumSec = 0.0;
		// Continue remaining portion to original target.
	}
}

void appendMoveZ(QStringList &lines, double &curZ, double targetZ, double rapid, bool absolute) {
	if (!absolute && g_relativeFirstMoveAnchored && !(*g_relativeFirstMoveAnchored)) {
		curZ = targetZ;
		*g_relativeFirstMoveAnchored = true;
	}
	const double out = absolute ? targetZ : (targetZ - curZ);
	lines.push_back(QString("G0 Z%1 F%2").arg(fmt(out), fmt(rapid)));
	curZ = targetZ;
}

void appendCutZ(QStringList &lines, double &curZ, double targetZ, double feed, bool absolute) {
	const double out = absolute ? targetZ : (targetZ - curZ);
	lines.push_back(QString("G1 Z%1 F%2").arg(fmt(out), fmt(feed)));
	curZ = targetZ;
}

double segmentTimeSec(const QPointF &a, const QPointF &b, double feedMmPerMin) {
	const double dx = b.x() - a.x();
	const double dy = b.y() - a.y();
	const double len = std::hypot(dx, dy);
	if (feedMmPerMin <= 1e-9) {
		return 0.0;
	}
	return (len / feedMmPerMin) * 60.0;
}

void enforceMaxLaserOnIfNeeded(QStringList &lines, bool useM4, double &onAccumSec, double maxOnSec) {
	if (maxOnSec <= 0.0) {
		return;
	}
	if (onAccumSec + 1e-9 < maxOnSec) {
		return;
	}
	// Brief reset to cap continuous laser-on time. Position is unchanged.
	lines.push_back("M5");
	lines.push_back(useM4 ? QString("M4 S0") : QString("M3 S0"));
	onAccumSec = 0.0;
}

GcodeResult generateGrblLaserGcode(const SvgDocument &doc, const GcodeSettings &settings) {
	GcodeResult out;
	QStringList lines;
	QStringList warnings;

	auto appendCustomBlock = [&](const QString &block, const QString &label) {
		const QString trimmed = block.trimmed();
		if (trimmed.isEmpty()) return;
		lines.push_back(QString("; --- %1 ---").arg(label));
		const QStringList parts = trimmed.split(QRegularExpression("[\r\n]+"), Qt::SkipEmptyParts);
		for (const auto &ln : parts) {
			lines.push_back(ln.trimmed());
		}
		lines.push_back(QString("; --- end %1 ---").arg(label));
	};

	// For "Current Position" mode, we still use G90 but with G92 to set the origin.
	// This allows all the absolute coordinate logic to work unchanged.
	bool useAbsoluteCoords = true;
	
	bool relativeAnchored = false;
	if (!settings.useAbsolute) {
		g_relativeFirstMoveAnchored = &relativeAnchored;
	}

	ViewBox vb = parseViewBox(doc.viewBox);
	// Many structured imports work in mm coordinates and don't populate an SVG viewBox.
	// If invertY is enabled, synthesize a viewBox based on the configured canvas size so
	// svgToMachine() can still flip Y correctly.
	if (!vb.valid && settings.invertY) {
		const double unit = std::max(1e-9, settings.mmPerSvgUnit);
		vb.valid = true;
		vb.minX = 0.0;
		vb.minY = 0.0;
		vb.width = std::max(0.0, settings.canvasWidthMm / unit);
		vb.height = std::max(0.0, settings.canvasHeightMm / unit);
		if (!(vb.height > 0.0)) {
			warnings.push_back("invertY enabled, but canvasHeightMm is not positive; Y inversion may be wrong.");
		}
	}

	// Compute job bounds and origin offset
	// Use a temporary settings copy without offset to compute bounds first
	GcodeSettings boundsSettings = settings;
	boundsSettings.coordOffsetX = 0;
	boundsSettings.coordOffsetY = 0;
	QRectF jobBounds = computeJobBoundsMm(doc, vb, boundsSettings);
	
	// If no shapes or empty bounds, use origin at (0,0)
	QPointF originPoint(0, 0);
	if (jobBounds.isValid() && !jobBounds.isEmpty()) {
		originPoint = jobOriginPoint(jobBounds, settings.jobOrigin, settings.invertY);
	} else {
		warnings.push_back("Job bounds empty - using origin at (0,0)");
	}
	
	// Compute the offset to apply to all coordinates
	GcodeSettings finalSettings = settings;
	finalSettings.coordOffsetX = 0.0;
	finalSettings.coordOffsetY = 0.0;
	
	if (settings.startFrom == StartFrom::CurrentPosition) {
		// For current position mode, offset so job origin is at (0,0)
		finalSettings.coordOffsetX = -originPoint.x();
		finalSettings.coordOffsetY = -originPoint.y();
	} else if (settings.startFrom == StartFrom::UserOrigin) {
		// Offset so job origin aligns with saved user origin
		finalSettings.coordOffsetX = settings.userOriginX - originPoint.x();
		finalSettings.coordOffsetY = settings.userOriginY - originPoint.y();
	}
	// For AbsoluteCoords, coordOffset stays at 0

	// Use finalSettings for all coordinate conversions from here on
	const GcodeSettings &s = finalSettings;

	appendCustomBlock(s.startGcode, QStringLiteral("Start G-code"));

	lines.push_back(s.machineType == MachineType::GrblLaser
					 ? "; LaserApp GRBL (laser) G-code"
					 : "; LaserApp GRBL (spindle) G-code (2D; no Z moves)");
	
	// Add job origin info as comment
	static const char* originNames[] = {"Top-Left", "Top", "Top-Right", "Left", "Center", "Right", "Bottom-Left", "Bottom", "Bottom-Right"};
	static const char* startFromNames[] = {"Absolute Coords", "Current Position", "User Origin"};
	lines.push_back(QString("; Job origin: %1, Start from: %2")
		.arg(originNames[int(s.jobOrigin)])
		.arg(startFromNames[int(s.startFrom)]));
	if (s.startFrom == StartFrom::UserOrigin) {
		lines.push_back(QString("; User origin: X%1 Y%2").arg(fmt(s.userOriginX)).arg(fmt(s.userOriginY)));
	}
	// Show the final offset applied
	if (s.coordOffsetX != 0.0 || s.coordOffsetY != 0.0) {
		lines.push_back(QString("; Coordinate offset: X%1 Y%2")
			.arg(fmt(s.coordOffsetX)).arg(fmt(s.coordOffsetY)));
	}
	lines.push_back(QString("; Job bounds (original): X%1 Y%2 to X%3 Y%4 (W%5 x H%6)")
		.arg(fmt(jobBounds.left())).arg(fmt(jobBounds.top()))
		.arg(fmt(jobBounds.right())).arg(fmt(jobBounds.bottom()))
		.arg(fmt(jobBounds.width())).arg(fmt(jobBounds.height())));
	
	if (s.rotaryEnabled) {
		lines.push_back(QString("; Rotary mode: %1, object diameter=%.2fmm")
			.arg(s.rotaryIsChuck ? "chuck" : "roller")
			.arg(s.rotaryObjectDiameterMm));
		if (!s.rotaryIsChuck) {
			lines.push_back(QString("; Roller diameter=%.2fmm, scale factor=%.4f")
				.arg(s.rotaryRollerDiameterMm)
				.arg(s.rotaryObjectDiameterMm / std::max(0.001, s.rotaryRollerDiameterMm)));
		}
	}
	lines.push_back("G21 ; mm");
	lines.push_back("G90 ; absolute");
	lines.push_back("G94 ; feed/min");
	
	// For "Current Position" mode, set the current position as the work origin
	if (s.startFrom == StartFrom::CurrentPosition) {
		lines.push_back("G92 X0 Y0 ; set current position as origin");
	}
	
	lines.push_back("M5");
	lines.push_back("G0 F" + fmt(s.rapidRateMmPerMin));
	lines.push_back("G1 F" + fmt(s.feedRateMmPerMin));

	const bool absolute = useAbsoluteCoords;
	QPointF curMm(0.0, 0.0);
	double curZ = 0.0;

	QVector<SvgLayer> layers = doc.layers;
	if (layers.isEmpty()) {
		SvgLayer l;
		l.name = "Layer 1";
		l.color = Qt::white;
		l.opType = LayerOperationType::Cut;
		l.feedRateMmPerMin = s.feedRateMmPerMin;
		l.powerS = s.powerS;
		l.passes = 1;
		layers.push_back(l);
	}

	QVector<QVector<const SvgShape *>> shapesByLayer;
	shapesByLayer.resize(layers.size());
	for (const SvgShape &shape : doc.shapes) {
		if (!shape.outputEnabled) {
			continue;
		}
		int li = shape.layerIndex;
		if (li < 0 || li >= layers.size()) {
			li = 0;
		}
		shapesByLayer[li].push_back(&shape);
	}

	// Path optimization using GcodePathOptimizer
	GcodePathOptimizer optimizer(vb, s);
	QVector<QVector<ShapePlan>> plansByLayer = optimizer.optimizeLayers(layers, shapesByLayer);
	out.optimizationStats = optimizer.getStats();

	int currentSpindleS = -1;
	if (s.machineType == MachineType::GrblSpindle) {
		// Start spindle once; speed can be adjusted per layer using S.
		if (!layers.isEmpty()) {
			const int basePowerS = layers[0].powerS >= 0 ? layers[0].powerS : s.powerS;
			currentSpindleS = clampPowerS(basePowerS, layers[0].minPowerS, layers[0].maxPowerS);
		} else {
			currentSpindleS = s.powerS;
		}
		lines.push_back(QString("M3 S%1").arg(currentSpindleS));
	}

	// Build a layer processing order: engrave/tool layers first, cut layers last.
	// This ensures engraving completes before pieces are cut out (which could
	// shift or fall). Relative document order is preserved within each group.
	QVector<int> layerOrder;
	layerOrder.reserve(layers.size());
	for (int li = 0; li < layers.size(); ++li) {
		if (layers[li].opType != LayerOperationType::Cut)
			layerOrder.push_back(li);
	}
	for (int li = 0; li < layers.size(); ++li) {
		if (layers[li].opType == LayerOperationType::Cut)
			layerOrder.push_back(li);
	}

	for (int li : layerOrder) {
		const SvgLayer &layer = layers[li];
		if (plansByLayer[li].isEmpty()) {
			continue;
		}
		// Skip Label layers entirely - they are for reference only
		if (layer.opType == LayerOperationType::Label) {
			continue;
		}
		const double feed = layer.feedRateMmPerMin > 0.0 ? layer.feedRateMmPerMin : s.feedRateMmPerMin;
		const int basePowerS = layer.powerS >= 0 ? layer.powerS : s.powerS;
		const int powerS = clampPowerS(basePowerS, layer.minPowerS, layer.maxPowerS);
		const int passes = layer.passes >= 1 ? layer.passes : 1;

		QString opTypeStr;
		switch (layer.opType) {
			case LayerOperationType::Cut: opTypeStr = "cut"; break;
			case LayerOperationType::Engrave: opTypeStr = "engrave"; break;
			case LayerOperationType::Tool: opTypeStr = "tool"; break;
			default: opTypeStr = "cut"; break;
		}
		lines.push_back(QString("; --- Layer: %1 (%2) ---")
					 .arg(layer.name.isEmpty() ? QString("Layer %1").arg(li + 1) : layer.name,
						  opTypeStr));

		if (s.machineType == MachineType::GrblSpindle) {
			if (powerS != currentSpindleS) {
				currentSpindleS = powerS;
				lines.push_back(QString("S%1").arg(currentSpindleS));
			}
		}

		if (std::abs(layer.zOffsetMm) > 1e-6) {
			appendMoveZ(lines, curZ, layer.zOffsetMm, s.rapidRateMmPerMin, absolute);
		}

		auto emitOneShape = [&](const SvgShape *shapePtr, bool reverse, double passOffsetMm,
							int effectivePowerS = -1, double effectiveFeed = -1.0) {
			if (!shapePtr) {
				return;
			}
			// Use per-pass overrides if provided (from penbox), otherwise layer defaults
			const int shapePowerS = (effectivePowerS >= 0) ? effectivePowerS : powerS;
			const double shapeFeed = (effectiveFeed > 0.0) ? effectiveFeed : feed;
			if (shapePtr->type == SvgShapeType::Image) {
				if (s.machineType == MachineType::GrblBlade) {
					warnings.push_back("Skipping image engraving in blade mode.");
					return;
				}
						GcodeSettings effective = s;
					if (shapePtr->rasterOverridesEnabled) {
						effective.rasterMode = RasterMode(shapePtr->rasterModeOverride);
						effective.rasterDpi = shapePtr->rasterDpiOverride;
						effective.rasterPowerLevels = shapePtr->rasterPowerLevelsOverride;
						effective.rasterInvert = shapePtr->rasterInvertOverride;
						effective.rasterThresholdEnabled = shapePtr->rasterThresholdEnabled;
						effective.rasterThresholdAuto = shapePtr->rasterThresholdAuto;
						effective.rasterThresholdValue = shapePtr->rasterThresholdValue;
						effective.rasterToneEnabled = shapePtr->rasterToneEnabled;
						effective.rasterToneBlack = shapePtr->rasterToneBlack;
						effective.rasterToneWhite = shapePtr->rasterToneWhite;
						effective.rasterToneGamma100 = shapePtr->rasterToneGamma100;
						effective.rasterAutoLevel = shapePtr->rasterAutoLevelOverride;
						effective.rasterContrast = shapePtr->rasterContrastOverride;
						effective.rasterDespeckle = shapePtr->rasterDespeckleOverride;
						effective.rasterMinPowerS = shapePtr->rasterMinPowerSOverride;
						effective.rasterBidirectional = shapePtr->rasterBidirectionalOverride;
							effective.rasterHeightMapSteps = shapePtr->rasterHeightMapStepsOverride;
							effective.rasterHeightMapDepthMm = shapePtr->rasterHeightMapDepthMmOverride;
							effective.rasterHeightMapUseZ = shapePtr->rasterHeightMapUseZOverride;
							effective.rasterHeightMapZSafeMm = shapePtr->rasterHeightMapZSafeMmOverride;
					}
						if (s.machineType == MachineType::GrblSpindle && effective.rasterMode != RasterMode::HeightMapRelief) {
							warnings.push_back("Skipping image engraving in spindle mode (use Height-map mode to allow 3D raster).");
							return;
						}
						if (s.machineType == MachineType::GrblSpindle && effective.rasterMode == RasterMode::HeightMapRelief && !effective.rasterHeightMapUseZ) {
							warnings.push_back("Height-map image in spindle mode without Z moves; set Height-map Use Z to enable depth cuts.");
						}
						if (layer.opType == LayerOperationType::Cut) {
							warnings.push_back("Image is in a cut layer; engraving it anyway.");
						}
					// For raster engraving we allow M4 if enabled, otherwise M3. (Both support inline S updates on GRBL.)
					const bool useM4 = effective.useM4DynamicPower;
						emitImageRasterLaser(lines, *shapePtr, vb, effective, effective.rapidRateMmPerMin, shapeFeed, shapePowerS, useM4, effective.rasterBidirectional, absolute, curMm, curZ, warnings);
					return;
			}

				QPainterPath scenePath = shapeToScenePath(*shapePtr);
				if (scenePath.isEmpty()) {
					if (shapePtr->type == SvgShapeType::Text) {
						warnings.push_back("Text produced empty outline path; check font availability or convert text to paths.");
					}
					return;
				}

				// Apply wobble effect to cut/line paths (not fill)
				if (layer.wobbleEnabled && layer.wobblePattern >= 0) {
					WobbleEffect wobble;
					wobble.enabled = true;
					wobble.pattern = static_cast<WobblePattern>(layer.wobblePattern);
					wobble.radius = layer.wobbleRadius;
					wobble.speed = layer.wobbleSpeed;
					// Convert path segments to polylines, wobble them, rebuild path
					const QList<QPolygonF> subPaths = scenePath.toSubpathPolygons();
					QPainterPath wobbled;
					for (const QPolygonF &poly : subPaths) {
						QVector<QPointF> pts;
						pts.reserve(poly.size());
						for (const QPointF &p : poly) pts.push_back(p);
						QVector<QPointF> result = applyWobbleToPolyline(pts, wobble);
						if (!result.isEmpty()) {
							wobbled.moveTo(result.first());
							for (int wi = 1; wi < result.size(); ++wi)
								wobbled.lineTo(result[wi]);
						}
					}
					if (!wobbled.isEmpty())
						scenePath = wobbled;
				}

				const double kerfOffsetMm = (layer.opType == LayerOperationType::Cut && s.kerfWidthMm > 0.0)
					? (s.kerfMode == KerfMode::Outside
						   ? (s.kerfWidthMm * 0.5)
						   : (s.kerfMode == KerfMode::Inside ? (-s.kerfWidthMm * 0.5) : 0.0))
					: 0.0;
				const double effectiveKerfOffset = kerfOffsetMm + passOffsetMm;
				if (s.machineType == MachineType::GrblLaser || s.machineType == MachineType::GrblBlade) {
					const bool isBlade = (s.machineType == MachineType::GrblBlade);
					const bool emitPower = !isBlade;
					const bool useM4 = emitPower && s.useM4DynamicPower;
					const bool wantFill = (layer.opType == LayerOperationType::Engrave) && (layer.engraveMode == EngraveMode::Fill) && anyClosedSubpath(scenePath);
					if (wantFill) {
						const double spacing = (layer.engraveFillIntervalMm > 0.0)
							? layer.engraveFillIntervalMm
							: (s.beamWidthMm > 0.0 ? s.beamWidthMm : 0.10);
						const bool gradientEnabled = layer.gradientFillEnabled && emitPower;
						double gradStart = (layer.gradientStartPowerS >= 0) ? layer.gradientStartPowerS : shapePowerS;
						double gradEnd = (layer.gradientEndPowerS >= 0) ? layer.gradientEndPowerS : shapePowerS;
						gradStart = clampPowerS((int)std::lround(gradStart), layer.minPowerS, layer.maxPowerS);
						gradEnd = clampPowerS((int)std::lround(gradEnd), layer.minPowerS, layer.maxPowerS);
						emitPathAsFillLaserWithSettings(
							lines,
							scenePath,
							vb,
							s,
							s.rapidRateMmPerMin,
							shapeFeed,
							shapePowerS,
							useM4,
							s.fillBidirectional,
							spacing,
							gradientEnabled,
							gradStart,
							gradEnd,
							emitPower,
							absolute,
							curMm);
					} else {
						const int cornerPowerParam = (layer.cornerPowerS >= 0) ? layer.cornerPowerS : layer.minPowerS;
						emitPathAsPolylinesLaserWithSettings(
							lines,
							scenePath,
							vb,
							s,
							s.rapidRateMmPerMin,
							shapeFeed,
							shapePowerS,
							useM4,
							emitPower,
							s.simplifyEpsilon,
							effectiveKerfOffset,
							layer.leadInMm,
							layer.leadOutMm,
							layer.dashOnMm,
							layer.dashOffMm,
							layer.cornerRampMm,
							cornerPowerParam,
							layer.cornerFeedScale,
							reverse,
							absolute,
							curMm);
					}
				} else {
					emitPathAsPolylinesSpindleWithSettings(
						lines,
						scenePath,
						vb,
						s,
						s.rapidRateMmPerMin,
						shapeFeed,
						s.simplifyEpsilon,
						effectiveKerfOffset,
						reverse,
						absolute,
						curMm);
				}
		};

		// Resolve penbox for this layer (if any)
		Penbox layerPenbox;
		bool hasPenbox = false;
		if (!layer.penboxName.isEmpty()) {
			const auto &lib = PenboxLibrary::instance();
			if (lib.contains(layer.penboxName)) {
				layerPenbox = lib.getPenbox(layer.penboxName);
				hasPenbox = true;
			}
		}

		if (!s.passesPerShape) {
			for (int pass = 0; pass < passes; ++pass) {
				if (passes > 1) {
					lines.push_back(QString("; pass %1/%2").arg(pass + 1).arg(passes));
				}
				double passOffsetMm = (layer.opType == LayerOperationType::Cut) ? (layer.passOffsetMm * pass) : 0.0;
				int passPowerS = powerS;
				double passFeed = feed;
				if (hasPenbox) {
					auto pp = layerPenbox.getPassParams(pass, passes);
					passPowerS = std::clamp(powerS + static_cast<int>(std::lround(pp.powerDelta * 10.0)), 0, 1000);
					passFeed = std::max(1.0, feed + pp.speedDelta);
					passOffsetMm += pp.passOffsetMm;
					if (std::abs(pp.zOffsetDelta) > 1e-6) {
						appendMoveZ(lines, curZ, layer.zOffsetMm + pp.zOffsetDelta, s.rapidRateMmPerMin, absolute);
					}
				}
				for (const auto &plan : plansByLayer[li]) {
					emitOneShape(plan.shape, plan.reverse, passOffsetMm, passPowerS, passFeed);
				}
			}
		} else {
			for (const auto &plan : plansByLayer[li]) {
				for (int pass = 0; pass < passes; ++pass) {
					if (passes > 1) {
						lines.push_back(QString("; pass %1/%2").arg(pass + 1).arg(passes));
					}
					double passOffsetMm = (layer.opType == LayerOperationType::Cut) ? (layer.passOffsetMm * pass) : 0.0;
					int passPowerS = powerS;
					double passFeed = feed;
					if (hasPenbox) {
						auto pp = layerPenbox.getPassParams(pass, passes);
						passPowerS = std::clamp(powerS + static_cast<int>(std::lround(pp.powerDelta * 10.0)), 0, 1000);
						passFeed = std::max(1.0, feed + pp.speedDelta);
						passOffsetMm += pp.passOffsetMm;
						if (std::abs(pp.zOffsetDelta) > 1e-6) {
							appendMoveZ(lines, curZ, layer.zOffsetMm + pp.zOffsetDelta, s.rapidRateMmPerMin, absolute);
						}
					}
					emitOneShape(plan.shape, plan.reverse, passOffsetMm, passPowerS, passFeed);
				}
			}
		}
	}

	// Return to origin BEFORE the final M5. Each layer already ends with M5
	// (laser off), so this rapid move is safe. Some xTool firmwares stop reading
	// the SD-card file after the final M5, so the return move must come first to
	// ensure the head is back at the user's start position.
	if (absolute) {
		appendMove(lines, curMm, QPointF(0.0, 0.0), s.rapidRateMmPerMin, absolute);
	}

	lines.push_back("M5");

	// Clear G92 offset if we set it for Current Position mode
	if (s.startFrom == StartFrom::CurrentPosition) {
		lines.push_back("G92.1 ; clear G92 offset");
	}
	
	lines.push_back("; end");
	appendCustomBlock(s.endGcode, QStringLiteral("End G-code"));

	if (!s.useAbsolute) {
		g_relativeFirstMoveAnchored = nullptr;
	}

	out.gcode = lines.join('\n') + "\n";

	// Height-map surface compensation: post-process all G1 moves to insert Z
	if (s.heightMapCompensation && s.heightMapData) {
		HeightMapCompensator::Config hmc;
		hmc.referenceZ = s.heightMapReferenceZ;
		hmc.maxCorrectionMm = s.heightMapMaxCorrectionMm;
		hmc.maxSegmentMm = s.heightMapMaxSegmentMm;
		HeightMapCompensator compensator(s.heightMapData, hmc);
		if (compensator.isReady())
			out.gcode = compensator.compensateGcode(out.gcode);
	}

	out.warnings = warnings.join('\n');
	return out;
}

} // namespace laserapp
