#include "gcode_export.h"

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

struct ViewBox {
	bool valid = false;
	double minX = 0.0;
	double minY = 0.0;
	double width = 0.0;
	double height = 0.0;
};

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

static QPointF svgToMachine(const QPointF &pSvg, const ViewBox &vb, const GcodeSettings &s) {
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

static QString fmt(double v) {
	// Keep output short but stable.
	return QString::number(v, 'f', 3);
}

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

// Prefer filled-region polygons for OddEven-filled QPainterPath values.
static QList<QPolygonF> pathPolygonsPreferFill(const QPainterPath &p) {
	if (p.fillRule() == Qt::OddEvenFill) return p.toFillPolygons();
	return p.toSubpathPolygons();
}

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

static void appendMove(QStringList &lines, QPointF &curMm, const QPointF &targetMm, double rapid, bool absolute) {
	if (!absolute && g_relativeFirstMoveAnchored && !(*g_relativeFirstMoveAnchored)) {
		curMm = targetMm;
		*g_relativeFirstMoveAnchored = true;
	}
	const QPointF out = absolute ? targetMm : QPointF(targetMm.x() - curMm.x(), targetMm.y() - curMm.y());
	lines.push_back(QString("G0 X%1 Y%2 F%3").arg(fmt(out.x()), fmt(out.y()), fmt(rapid)));
	curMm = targetMm;
}

static void appendCutLine(QStringList &lines, QPointF &curMm, const QPointF &targetMm, double feed, bool absolute) {
	const QPointF out = absolute ? targetMm : QPointF(targetMm.x() - curMm.x(), targetMm.y() - curMm.y());
	lines.push_back(QString("G1 X%1 Y%2 F%3").arg(fmt(out.x()), fmt(out.y()), fmt(feed)));
	curMm = targetMm;
}

static void appendCutLineWithS(QStringList &lines, QPointF &curMm, const QPointF &targetMm, double feed, int s, bool absolute) {
	const QPointF out = absolute ? targetMm : QPointF(targetMm.x() - curMm.x(), targetMm.y() - curMm.y());
	lines.push_back(QString("G1 X%1 Y%2 F%3 S%4").arg(fmt(out.x()), fmt(out.y()), fmt(feed)).arg(s));
	curMm = targetMm;
}

static double segmentTimeSec(const QPointF &a, const QPointF &b, double feedMmPerMin);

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

static void appendMoveZ(QStringList &lines, double &curZ, double targetZ, double rapid, bool absolute) {
	if (!absolute && g_relativeFirstMoveAnchored && !(*g_relativeFirstMoveAnchored)) {
		curZ = targetZ;
		*g_relativeFirstMoveAnchored = true;
	}
	const double out = absolute ? targetZ : (targetZ - curZ);
	lines.push_back(QString("G0 Z%1 F%2").arg(fmt(out), fmt(rapid)));
	curZ = targetZ;
}

static void appendCutZ(QStringList &lines, double &curZ, double targetZ, double feed, bool absolute) {
	const double out = absolute ? targetZ : (targetZ - curZ);
	lines.push_back(QString("G1 Z%1 F%2").arg(fmt(out), fmt(feed)));
	curZ = targetZ;
}

static double segmentTimeSec(const QPointF &a, const QPointF &b, double feedMmPerMin) {
	const double dx = b.x() - a.x();
	const double dy = b.y() - a.y();
	const double len = std::hypot(dx, dy);
	if (feedMmPerMin <= 1e-9) {
		return 0.0;
	}
	return (len / feedMmPerMin) * 60.0;
}

static void enforceMaxLaserOnIfNeeded(QStringList &lines, bool useM4, double &onAccumSec, double maxOnSec) {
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

static QImage loadImageFromHref(const QString &hrefRaw) {
	const QString href = hrefRaw.trimmed();
	if (href.isEmpty()) {
		return QImage();
	}
	if (href.startsWith("data:", Qt::CaseInsensitive)) {
		return decodeImageFromDataHref(href);
	}

	QUrl url(href);
	QString localPath;
	if (url.isValid() && url.isLocalFile()) {
		localPath = url.toLocalFile();
	} else {
		// Try to treat as a plain local path.
		localPath = href;
	}
	if (localPath.isEmpty() || !QFileInfo::exists(localPath)) {
		return QImage();
	}

	QImageReader reader(localPath);
	reader.setAutoTransform(true);
	return reader.read();
}

static QRect cropRectPixels01(const QSize &sz, const QRectF &crop01In) {
	const int w = sz.width();
	const int h = sz.height();
	if (w <= 0 || h <= 0) {
		return QRect();
	}
	QRectF r = crop01In.normalized();
	const double x0 = std::clamp(r.x(), 0.0, 1.0);
	const double y0 = std::clamp(r.y(), 0.0, 1.0);
	const double x1 = std::clamp(r.x() + r.width(), 0.0, 1.0);
	const double y1 = std::clamp(r.y() + r.height(), 0.0, 1.0);
	if (x1 <= x0 + 1e-12 || y1 <= y0 + 1e-12) {
		return QRect();
	}
	const int ix0 = std::clamp(int(std::floor(x0 * double(w))), 0, w - 1);
	const int iy0 = std::clamp(int(std::floor(y0 * double(h))), 0, h - 1);
	const int ix1 = std::clamp(int(std::ceil(x1 * double(w))), ix0 + 1, w);
	const int iy1 = std::clamp(int(std::ceil(y1 * double(h))), iy0 + 1, h);
	return QRect(ix0, iy0, ix1 - ix0, iy1 - iy0);
}

static QImage applyImageCropIfEnabled(QImage img, const SvgShape &shape) {
	if (shape.type != SvgShapeType::Image) {
		return img;
	}
	if (!shape.cropEnabled) {
		return img;
	}
	if (img.isNull() || img.width() <= 0 || img.height() <= 0) {
		return img;
	}
	const QRect px = cropRectPixels01(img.size(), shape.cropRect01);
	if (!px.isValid() || px.width() <= 0 || px.height() <= 0) {
		return img;
	}
	if (px == QRect(0, 0, img.width(), img.height())) {
		return img;
	}
	return img.copy(px);
}

static QPointF mapImageLocalToSvgScene(const SvgShape &shape, const QPointF &pLocal) {
	// For images, shape.rect is already in scene coordinates (applyTransformToShape
	// applies t.mapRect to rect), so pLocal is already in scene space. We only need
	// to add translate, NOT apply shape.transform again (which would double-transform).
	// The transform is still stored for other purposes, but for images with rect-based
	// coordinates, the rect already encodes the transform.
	QPointF p = pLocal + shape.translate;
	return p;
}

static bool hueInRangeDeg(int h, int start, int end) {
	start = (start % 360 + 360) % 360;
	end = (end % 360 + 360) % 360;
	h = (h % 360 + 360) % 360;
	if (start <= end) {
		return h >= start && h <= end;
	}
	// Wrapping range (e.g. 330..20)
	return h >= start || h <= end;
}

static int circularDistanceDeg(int a, int b) {
	a = (a % 360 + 360) % 360;
	b = (b % 360 + 360) % 360;
	const int d = std::abs(a - b);
	return std::min(d, 360 - d);
}

static double hueBandWeight01(const QRgb px, int startDeg, int endDeg, int overlapDeg, double neutralW) {
	const int a = qAlpha(px);
	if (a <= 0) {
		return 0.0;
	}
	QColor c = QColor::fromRgba(px);
	int hh = -1, ss = 0, vv = 0, aa = 0;
	c.getHsv(&hh, &ss, &vv, &aa);
	// Treat very low saturation as "neutral" (no defined hue).
	if (hh < 0 || ss < 16) {
		return std::clamp(neutralW, 0.0, 1.0);
	}
	if (hueInRangeDeg(hh, startDeg, endDeg)) {
		return 1.0;
	}
	if (overlapDeg > 0) {
		const int d = std::min(circularDistanceDeg(hh, startDeg), circularDistanceDeg(hh, endDeg));
		if (d <= overlapDeg) {
			return std::clamp(1.0 - (double(d) / double(overlapDeg)), 0.0, 1.0);
		}
	}
	return 0.0;
}

static void emitImageRasterLaser(QStringList &lines,
						const SvgShape &shape,
						const ViewBox &vb,
						const GcodeSettings &s,
						double rapid,
						double feed,
						int maxPowerS,
						bool useM4,
						bool bidirectional,
						bool absolute,
						QPointF &curMm,
						double &curZ,
						QStringList &warnings) {
	if (maxPowerS <= 0) {
		warnings.push_back("Image layer powerS is <= 0; skipping image engraving.");
		return;
	}
	
	// Safety check for href
	if (shape.href.isEmpty()) {
		warnings.push_back("Image href is empty; skipping image engraving.");
		return;
	}
	
	QImage src;
	try {
		src = loadImageFromHref(shape.href);
	} catch (...) {
		warnings.push_back("Exception while loading image for engraving.");
		return;
	}
	
	if (src.isNull()) {
		warnings.push_back(QString("Failed to load image href for engraving: %1").arg(shape.href.left(100)));
		return;
	}
	
	QImage img = src.convertToFormat(QImage::Format_ARGB32);
	if (img.isNull()) {
		warnings.push_back("Failed to convert image to ARGB32 format.");
		return;
	}
	img = applyImageCropIfEnabled(std::move(img), shape);
	if (img.width() <= 0 || img.height() <= 0) {
		return;
	}

	// Map pixel grid to the SVG rect.
	const QRectF r = shape.rect.normalized();
	if (r.width() <= 0.0 || r.height() <= 0.0) {
		warnings.push_back("Image has non-positive width/height in SVG; skipping.");
		return;
	}

	// Heuristic: if the SVG has no viewBox and units look like px (mmPerSvgUnit=1) but
	// the image is far larger than the machine bed, treat SVG units as px @ 96 DPI.
	GcodeSettings sLocal = s;
	bool assumedPxUnits = false;
	if (!vb.valid && std::abs(s.mmPerSvgUnit - 1.0) < 1e-6) {
		const double cw = std::max(1.0, s.canvasWidthMm);
		const double ch = std::max(1.0, s.canvasHeightMm);
		const double wMm = r.width() * s.mmPerSvgUnit;
		const double hMm = r.height() * s.mmPerSvgUnit;
		const double mmPerPx = 25.4 / 96.0;
		const double wMmPx = r.width() * mmPerPx;
		const double hMmPx = r.height() * mmPerPx;
		const bool tooLarge = (wMm > cw * 1.5) || (hMm > ch * 1.5);
		const bool fitsPx = (wMmPx <= cw * 1.5) && (hMmPx <= ch * 1.5);
		if (tooLarge && fitsPx) {
			sLocal.mmPerSvgUnit = mmPerPx;
			assumedPxUnits = true;
			warnings.push_back("Image units appear to be pixels; assuming 96 DPI (1 px = 0.2646 mm).");
		}
	}
	const GcodeSettings &gs = assumedPxUnits ? sLocal : s;
	ViewBox vbUse = vb;
	if (!vbUse.valid && gs.invertY) {
		const double unit = std::max(1e-9, gs.mmPerSvgUnit);
		vbUse.valid = true;
		vbUse.minX = 0.0;
		vbUse.minY = 0.0;
		vbUse.width = std::max(0.0, gs.canvasWidthMm / unit);
		vbUse.height = std::max(0.0, gs.canvasHeightMm / unit);
	}

	// Resample to requested raster DPI to control scanline density.
	const int dpi = std::clamp(gs.rasterDpi, 50, 20000);
	const double pxSizeMm = 25.4 / double(dpi);
	const double pxSizeSvg = (gs.mmPerSvgUnit > 0.0) ? (pxSizeMm / gs.mmPerSvgUnit) : pxSizeMm;
	const int targetW = std::max(1, int(std::lround(r.width() / pxSizeSvg)));
	const int targetH = std::max(1, int(std::lround(r.height() / pxSizeSvg)));
	if (targetW != img.width() || targetH != img.height()) {
		img = img.scaled(targetW, targetH, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
		if (img.isNull() || img.width() <= 0 || img.height() <= 0) {
			warnings.push_back("Image resample failed; skipping image engraving.");
			return;
		}
	}

	// Apply optional hue-band filtering (match preview behavior), by scaling alpha.
	if (shape.hueBandEnabled) {
		const int start = std::clamp(shape.hueStartDeg, 0, 359);
		const int end = std::clamp(shape.hueEndDeg, 0, 359);
		const int overlap = std::clamp(shape.hueOverlapDeg, 0, 180);
		const double neutralW = std::clamp(shape.hueNeutralAlpha, 0, 255) / 255.0;
		for (int y = 0; y < img.height(); ++y) {
			QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
			for (int x = 0; x < img.width(); ++x) {
				const QRgb px = row[x];
				const int a = qAlpha(px);
				if (a == 0) {
					continue;
				}
				const double wgt = hueBandWeight01(px, start, end, overlap, neutralW);
				const int na = int(std::round(double(a) * wgt));
				row[x] = qRgba(qRed(px), qGreen(px), qBlue(px), na);
			}
		}
	}

	// Apply optional clip-path (match preview behavior) by masking alpha.
	if (shape.hasClipPath && !shape.clipPath.isEmpty()) {
		img = applyClipPathMask(std::move(img), shape.clipPath, r);
	}

	// Preprocess: optional brightness/sharpen/autolevel/contrast/despeckle and optional tone/levels; then optional threshold.
	RasterToneSettings tone;
	tone.enabled = gs.rasterToneEnabled;
	tone.black = gs.rasterToneBlack;
	tone.white = gs.rasterToneWhite;
	tone.gamma100 = gs.rasterToneGamma100;
	img = applyRasterPreprocess(std::move(img), gs.rasterAutoLevel, gs.rasterBrightness, gs.rasterContrast, gs.rasterSharpen, gs.rasterDespeckle, tone);
	if (gs.rasterThresholdEnabled) {
		RasterThresholdSettings ts;
		ts.enabled = true;
		ts.autoThreshold = gs.rasterThresholdAuto;
		ts.threshold = gs.rasterThresholdValue;
		img = applyBinaryThreshold(std::move(img), ts, /*invertForDecision=*/gs.rasterInvert, nullptr);
	}

	const double dx = r.width() / img.width();
	const double dy = r.height() / img.height();
	const double overscanSvg = (gs.mmPerSvgUnit > 0.0) ? std::max(0.0, gs.rasterOverScanMm / gs.mmPerSvgUnit) : 0.0;

	// Reduce command count by quantizing power.
	const int levels = std::clamp(gs.rasterPowerLevels, 2, 256);
	const int powerStep = std::max(1, maxPowerS / levels);
	const int minPowerS = std::clamp(gs.rasterMinPowerS, 0, maxPowerS);
	auto quantizePowerWithInvert = [&](int gray0to255, bool invertFlag) {
		const int g = std::clamp(gray0to255, 0, 255);
		const int burn = invertFlag ? g : (255 - g);
		int sRaw = minPowerS + ((burn * (maxPowerS - minPowerS) + 127) / 255);
		sRaw = std::clamp(sRaw, 0, maxPowerS);
		int q = ((sRaw + powerStep / 2) / powerStep) * powerStep;
		return std::clamp(q, 0, maxPowerS);
	};
	auto quantizePower = [&](int gray0to255) {
		return quantizePowerWithInvert(gray0to255, gs.rasterInvert);
	};

	// Convert alpha into a burn-scaling mask (so hue-band overlaps produce real power gradients).
	auto grayWithMask = [&](const QRgb px) -> int {
		const int a = qAlpha(px);
		if (a <= 0) {
			return 255;
		}
		const double m = std::clamp(double(a) / 255.0, 0.0, 1.0);
		const int g = qGray(px);
		if (gs.rasterInvert) {
			return std::clamp(int(std::lround(double(g) * m)), 0, 255);
		}
		// Default: treat alpha as blending toward white (no burn).
		return std::clamp(int(std::lround(255.0 - (255.0 - double(g)) * m)), 0, 255);
	};
	auto grayWithMaskForInvert = [&](const QRgb px, bool invertFlag) -> int {
		const int a = qAlpha(px);
		if (a <= 0) {
			return 255;
		}
		const double m = std::clamp(double(a) / 255.0, 0.0, 1.0);
		const int g = qGray(px);
		if (invertFlag) {
			return std::clamp(int(std::lround(double(g) * m)), 0, 255);
		}
		return std::clamp(int(std::lround(255.0 - (255.0 - double(g)) * m)), 0, 255);
	};

	// Common emission for a raster pass (power grid => scanlines).
	auto emitRasterPass = [&](const QVector<QVector<int>> &passPower,
						const QString &passLabel,
						bool useZPass,
						double passDepthMm) {
		lines.push_back(QString("; image raster %1x%2 @%3dpi mode=%4%5 into rect %6x%7")
				 .arg(img.width())
				 .arg(img.height())
				 .arg(std::clamp(gs.rasterDpi, 50, 20000))
				 .arg(int(gs.rasterMode))
				 .arg(passLabel)
				 .arg(fmt(r.width()))
				 .arg(fmt(r.height())));
		if (useZPass) {
			const double safeZ = std::max(0.0, gs.rasterHeightMapZSafeMm);
			appendMoveZ(lines, curZ, safeZ, rapid, absolute);
			appendCutZ(lines, curZ, -std::max(0.0, passDepthMm), feed, absolute);
		}
		lines.push_back(useM4 ? QString("M4 S0") : QString("M3 S0"));
		const double maxOnSec = std::max(0.0, gs.maxContinuousLaserOnSec);
		double onAccumSec = 0.0;

		const int H = img.height();
		QVector<char> rowHasOn(H, 0);
		for (int yy = 0; yy < H; ++yy) {
			for (int xx = 0; xx < img.width(); ++xx) {
				if (passPower[yy][xx] > 0) { rowHasOn[yy] = 1; break; }
			}
		}

		for (int y = 0; y < H; ++y) {
			if (!rowHasOn[y]) continue;
			const bool leftToRight = bidirectional ? ((y % 2) == 0) : true;
			const double yLocal = r.top() + (y + 0.5) * dy;
			// Compute leftmost/rightmost non-empty pixels for this row so we
			// only traverse the meaningful span.
			int leftMost = -1, rightMost = -1;
			for (int xi = 0; xi < img.width(); ++xi) {
				if (passPower[y][xi] > 0) {
					if (leftMost < 0) leftMost = xi;
					rightMost = xi;
				}
			}
			if (leftMost < 0) continue;
			const int firstX = leftToRight ? leftMost : rightMost;
			const int lastX = leftToRight ? rightMost : leftMost;

			const double xStartBoundary = leftToRight ? (r.left() + firstX * dx) : (r.left() + (firstX + 1) * dx);
			const double xEndBoundary = leftToRight ? (r.left() + (lastX + 1) * dx) : (r.left() + lastX * dx);
			double xPre = xStartBoundary;
			double xPost = xEndBoundary;
			if (overscanSvg > 1e-9) {
				xPre = xStartBoundary + (leftToRight ? -overscanSvg : overscanSvg);
				xPost = xEndBoundary + (leftToRight ? overscanSvg : -overscanSvg);
			}
			QPointF startSvg = mapImageLocalToSvgScene(shape, QPointF(xPre, yLocal));
			QPointF startMm = svgToMachine(startSvg, vbUse, gs);
			appendMove(lines, curMm, startMm, rapid, absolute);
			onAccumSec = 0.0;
			if (overscanSvg > 1e-9) {
				QPointF entrySvg = mapImageLocalToSvgScene(shape, QPointF(xStartBoundary, yLocal));
				QPointF entryMm = svgToMachine(entrySvg, vbUse, gs);
				appendCutLineWithS(lines, curMm, entryMm, feed, 0, absolute);
			}

			const int x0 = firstX;
			const int xEndExclusive = leftToRight ? (lastX + 1) : (lastX - 1);
			const int step = leftToRight ? 1 : -1;

			int runPower = passPower[y][x0];
			int runLast = x0;
			for (int x = x0; x != xEndExclusive; x += step) {
				const int p = passPower[y][x];
				const bool isFirst = (x == x0);
				if (isFirst) {
					runPower = p;
					runLast = x;
					continue;
				}
				if (p == runPower) {
					runLast = x;
					continue;
				}

				// Emit previous run ending at the boundary after runLast.
				double xBoundary;
				if (leftToRight) {
					xBoundary = r.left() + (runLast + 1) * dx;
				} else {
					xBoundary = r.left() + (runLast) * dx;
				}
				QPointF endSvg = mapImageLocalToSvgScene(shape, QPointF(xBoundary, yLocal));
				QPointF endMm = svgToMachine(endSvg, vbUse, gs);
				// For blank (S==0) runs, use rapid moves instead of feeding across empty space.
				if (runPower <= 0) {
					// Use a feed move with S0 instead of a rapid G0 so the
					// controller will treat this as a continuous feed line
					// (reducing G0/G1 switching and accelerations).
					if (maxOnSec > 0.0) {
						onAccumSec = 0.0;
					}
					appendCutLineWithS(lines, curMm, endMm, feed, 0, absolute);
				} else {
					// Enforce optional max continuous on-time by splitting long segments.
					QPointF target = endMm;
					while (true) {
						const double segSec = segmentTimeSec(curMm, target, feed);
						if (maxOnSec <= 0.0) {
							appendCutLineWithS(lines, curMm, target, feed, runPower, absolute);
							break;
						}
						double remaining = maxOnSec - onAccumSec;
						if (remaining <= 1e-9) {
							enforceMaxLaserOnIfNeeded(lines, useM4, onAccumSec, maxOnSec);
							remaining = maxOnSec;
						}
						if (segSec <= remaining + 1e-9) {
							appendCutLineWithS(lines, curMm, target, feed, runPower, absolute);
							onAccumSec += segSec;
							break;
						}

						// Split at the time limit.
						const double t = (segSec > 1e-12) ? (remaining / segSec) : 1.0;
						const QPointF mid(curMm.x() + (target.x() - curMm.x()) * t,
									curMm.y() + (target.y() - curMm.y()) * t);
						appendCutLineWithS(lines, curMm, mid, feed, runPower, absolute);
						onAccumSec += remaining;
						enforceMaxLaserOnIfNeeded(lines, useM4, onAccumSec, maxOnSec);
						// Continue remaining portion to original target.
					}
				}

				runPower = p;
				runLast = x;
			}

			// Emit final run to the row's last non-empty pixel boundary.
			double xBoundaryFinal;
			if (leftToRight) {
				xBoundaryFinal = r.left() + (lastX + 1) * dx;
			} else {
				xBoundaryFinal = r.left() + (lastX) * dx;
			}
			QPointF endSvg = mapImageLocalToSvgScene(shape, QPointF(xBoundaryFinal, yLocal));
			QPointF endMm = svgToMachine(endSvg, vbUse, gs);
			if (runPower <= 0) {
				// Use feed+S0 here as well to avoid rapid repositioning inside
				// the same scanline.
				if (maxOnSec > 0.0) {
					onAccumSec = 0.0;
				}
				appendCutLineWithS(lines, curMm, endMm, feed, 0, absolute);
			} else {
				QPointF target = endMm;
				while (true) {
					const double segSec = segmentTimeSec(curMm, target, feed);
					if (maxOnSec <= 0.0) {
						appendCutLineWithS(lines, curMm, target, feed, runPower, absolute);
						break;
					}
					double remaining = maxOnSec - onAccumSec;
					if (remaining <= 1e-9) {
						enforceMaxLaserOnIfNeeded(lines, useM4, onAccumSec, maxOnSec);
						remaining = maxOnSec;
					}
					if (segSec <= remaining + 1e-9) {
						appendCutLineWithS(lines, curMm, target, feed, runPower, absolute);
						onAccumSec += segSec;
						break;
					}
					const double t = (segSec > 1e-12) ? (remaining / segSec) : 1.0;
					const QPointF mid(curMm.x() + (target.x() - curMm.x()) * t,
									curMm.y() + (target.y() - curMm.y()) * t);
					appendCutLineWithS(lines, curMm, mid, feed, runPower, absolute);
					onAccumSec += remaining;
					enforceMaxLaserOnIfNeeded(lines, useM4, onAccumSec, maxOnSec);
				}
			}
			if (overscanSvg > 1e-9) {
				QPointF postSvg = mapImageLocalToSvgScene(shape, QPointF(xPost, yLocal));
				QPointF postMm = svgToMachine(postSvg, vbUse, gs);
				appendCutLineWithS(lines, curMm, postMm, feed, 0, absolute);
			}
		}

		lines.push_back("M5");
		if (useZPass) {
			const double safeZ = std::max(0.0, gs.rasterHeightMapZSafeMm);
			appendMoveZ(lines, curZ, safeZ, rapid, absolute);
		}
	};

	// Precompute per-pixel power for grayscale or dithering modes.
	QVector<QVector<int>> power;
	power.resize(img.height());
	for (int y = 0; y < img.height(); ++y) {
		power[y].resize(img.width());
	}

	const RasterMode mode = gs.rasterMode;
	if (mode == RasterMode::HeightMapRelief) {
		const int steps = std::clamp(gs.rasterHeightMapSteps, 2, 64);
		const double depthMm = std::max(0.0, gs.rasterHeightMapDepthMm);
		const bool useZ = gs.rasterHeightMapUseZ && (depthMm > 0.0);
		// Compute per-pixel depth in [0..255].
		QVector<QVector<int>> depth;
		depth.resize(img.height());
		for (int y = 0; y < img.height(); ++y) {
			depth[y].resize(img.width());
			for (int x = 0; x < img.width(); ++x) {
				const QRgb px = img.pixel(x, y);
				const int a = qAlpha(px);
				if (a <= 8) {
					depth[y][x] = 0;
					continue;
				}
				const int g = grayWithMask(px);
				const int d = gs.rasterInvert ? g : (255 - g);
				depth[y][x] = std::clamp(d, 0, 255);
			}
		}

		const int levels = std::clamp(gs.rasterPowerLevels, 2, 256);
		const int powerStep = std::max(1, maxPowerS / levels);
		auto quantizeS = [&](int sRaw) {
			int clamped = std::clamp(sRaw, 0, maxPowerS);
			int q = ((clamped + powerStep / 2) / powerStep) * powerStep;
			return std::clamp(q, 0, maxPowerS);
		};

		for (int pi = 1; pi <= steps; ++pi) {
			const double t01 = double(pi) / double(steps);
			const int thresh = std::clamp(int(std::lround(t01 * 255.0)), 0, 255);
			const int passPowerRaw = int(std::lround(double(gs.rasterMinPowerS) + (double(maxPowerS - gs.rasterMinPowerS) * t01)));
			const int passPower = quantizeS(passPowerRaw);
			if (passPower <= 0) {
				continue;
			}
			bool any = false;
			for (int y = 0; y < img.height(); ++y) {
				for (int x = 0; x < img.width(); ++x) {
					const int on = (depth[y][x] >= thresh) ? passPower : 0;
					power[y][x] = on;
					if (on > 0) any = true;
				}
			}
			if (!any) {
				continue;
			}
			const double passDepthMm = depthMm * t01;
			const QString passLabel = QString(" heightmap pass %1/%2 depth=%3mm power=%4")
										.arg(pi)
										.arg(steps)
										.arg(fmt(passDepthMm))
										.arg(passPower);
			emitRasterPass(power, passLabel, useZ, passDepthMm);
		}
		return;
	}

	if (mode == RasterMode::JarvisDither || mode == RasterMode::FloydSteinbergDither
		|| mode == RasterMode::AtkinsonDither || mode == RasterMode::SierraDither
		|| mode == RasterMode::StuckiDither || mode == RasterMode::BurkesDither
		|| mode == RasterMode::InvertDither) {
		struct DitherTap {
			int dx;
			int dy;
			double w;
		};
		auto runErrorDiffusion = [&](const QVector<DitherTap> &taps, double div, bool invertFlag) {
			int maxDy = 0;
			for (const auto &t : taps) maxDy = std::max(maxDy, t.dy);
			QVector<QVector<double>> err(maxDy + 1, QVector<double>(img.width(), 0.0));
			auto addErr = [&](int dy, int x, double e, double w) {
				if (dy < 0 || dy >= err.size()) return;
				if (x < 0 || x >= err[dy].size()) return;
				err[dy][x] += e * w;
			};
			for (int y = 0; y < img.height(); ++y) {
				const bool leftToRight = bidirectional ? ((y % 2) == 0) : true;
				const int dir = leftToRight ? 1 : -1;
				for (int xi = 0; xi < img.width(); ++xi) {
					const int x = leftToRight ? xi : (img.width() - 1 - xi);
					const QRgb px = img.pixel(x, y);
					const int a = qAlpha(px);
					if (a <= 8) {
						power[y][x] = 0;
						continue;
					}
					double lum = double(grayWithMaskForInvert(px, invertFlag)) + err[0][x];
					lum = std::clamp(lum, 0.0, 255.0);
					const int outGray = (lum >= 128.0) ? 255 : 0;
					power[y][x] = quantizePowerWithInvert(outGray, invertFlag);
					const double e = lum - double(outGray);
					for (const auto &t : taps) {
						addErr(t.dy, x + dir * t.dx, e, t.w / div);
					}
				}
				// Roll error buffers forward.
				if (!err.isEmpty()) {
					err[0].fill(0.0);
					for (int i = 0; i + 1 < err.size(); ++i) {
						err[i].swap(err[i + 1]);
					}
					if (!err.isEmpty()) err.last().fill(0.0);
				}
			}
		};

		const bool invertFlag = (mode == RasterMode::InvertDither) ? !gs.rasterInvert : gs.rasterInvert;
		if (mode == RasterMode::JarvisDither) {
			const QVector<DitherTap> taps = {
				{1, 0, 7}, {2, 0, 5},
				{-2, 1, 3}, {-1, 1, 5}, {0, 1, 7}, {1, 1, 5}, {2, 1, 3},
				{-2, 2, 1}, {-1, 2, 3}, {0, 2, 5}, {1, 2, 3}, {2, 2, 1},
			};
			runErrorDiffusion(taps, 48.0, invertFlag);
		} else if (mode == RasterMode::FloydSteinbergDither || mode == RasterMode::InvertDither) {
			const QVector<DitherTap> taps = {
				{1, 0, 7},
				{-1, 1, 3}, {0, 1, 5}, {1, 1, 1},
			};
			runErrorDiffusion(taps, 16.0, invertFlag);
		} else if (mode == RasterMode::AtkinsonDither) {
			const QVector<DitherTap> taps = {
				{1, 0, 1}, {2, 0, 1},
				{-1, 1, 1}, {0, 1, 1}, {1, 1, 1},
				{0, 2, 1},
			};
			runErrorDiffusion(taps, 8.0, invertFlag);
		} else if (mode == RasterMode::SierraDither) {
			const QVector<DitherTap> taps = {
				{1, 0, 5}, {2, 0, 3},
				{-2, 1, 2}, {-1, 1, 4}, {0, 1, 5}, {1, 1, 4}, {2, 1, 2},
				{-1, 2, 2}, {0, 2, 3}, {1, 2, 2},
			};
			runErrorDiffusion(taps, 32.0, invertFlag);
		} else if (mode == RasterMode::StuckiDither) {
			const QVector<DitherTap> taps = {
				{1, 0, 8}, {2, 0, 4},
				{-2, 1, 2}, {-1, 1, 4}, {0, 1, 8}, {1, 1, 4}, {2, 1, 2},
				{-2, 2, 1}, {-1, 2, 2}, {0, 2, 4}, {1, 2, 2}, {2, 2, 1},
			};
			runErrorDiffusion(taps, 42.0, invertFlag);
		} else if (mode == RasterMode::BurkesDither) {
			const QVector<DitherTap> taps = {
				{1, 0, 8}, {2, 0, 4},
				{-2, 1, 2}, {-1, 1, 4}, {0, 1, 8}, {1, 1, 4}, {2, 1, 2},
			};
			runErrorDiffusion(taps, 32.0, invertFlag);
		}
	} else if (mode == RasterMode::Bayer4x4Halftone || mode == RasterMode::Bayer8x8Halftone || mode == RasterMode::DotScreenHalftone) {
		// Ordered dither (halftone) with a 4x4 Bayer matrix.
		// Values in [0..15]; threshold = (v + 0.5) / 16.
		static const int bayer4[4][4] = {
			{0, 8, 2, 10},
			{12, 4, 14, 6},
			{3, 11, 1, 9},
			{15, 7, 13, 5},
		};
		static const int bayer8[8][8] = {
			{0, 48, 12, 60, 3, 51, 15, 63},
			{32, 16, 44, 28, 35, 19, 47, 31},
			{8, 56, 4, 52, 11, 59, 7, 55},
			{40, 24, 36, 20, 43, 27, 39, 23},
			{2, 50, 14, 62, 1, 49, 13, 61},
			{34, 18, 46, 30, 33, 17, 45, 29},
			{10, 58, 6, 54, 9, 57, 5, 53},
			{42, 26, 38, 22, 41, 25, 37, 21},
		};
		const double dotMax = std::sqrt(2.0) * 3.5;
		for (int y = 0; y < img.height(); ++y) {
			for (int x = 0; x < img.width(); ++x) {
				const QRgb px = img.pixel(x, y);
				const int a = qAlpha(px);
				if (a <= 8) {
					power[y][x] = 0;
					continue;
				}
				const int g = grayWithMask(px);
				const double lum = double(g) / 255.0;
				double t = 0.0;
				if (mode == RasterMode::Bayer8x8Halftone) {
					t = (double(bayer8[y & 7][x & 7]) + 0.5) / 64.0;
				} else if (mode == RasterMode::DotScreenHalftone) {
					const double dx = double((x & 7)) - 3.5;
					const double dy = double((y & 7)) - 3.5;
					const double dist = std::sqrt(dx * dx + dy * dy);
					t = std::clamp(dist / dotMax, 0.0, 1.0);
				} else {
					t = (double(bayer4[y & 3][x & 3]) + 0.5) / 16.0;
				}
				const int outGray = (lum >= t) ? 255 : 0;
				power[y][x] = quantizePower(outGray);
			}
		}
	} else if (mode == RasterMode::AdaptiveThreshold) {
		const int w = img.width();
		const int h = img.height();
		QVector<int> lum(w * h, 255);
		for (int y = 0; y < h; ++y) {
			for (int x = 0; x < w; ++x) {
				lum[y * w + x] = grayWithMask(img.pixel(x, y));
			}
		}
		QVector<qint64> integral((w + 1) * (h + 1), 0);
		for (int y = 1; y <= h; ++y) {
			qint64 rowSum = 0;
			for (int x = 1; x <= w; ++x) {
				rowSum += lum[(y - 1) * w + (x - 1)];
				integral[y * (w + 1) + x] = integral[(y - 1) * (w + 1) + x] + rowSum;
			}
		}
		const int radius = 7;
		const double bias = (double(std::clamp(gs.rasterThresholdValue, 0, 255)) - 128.0) / 2.0;
		for (int y = 0; y < h; ++y) {
			for (int x = 0; x < w; ++x) {
				const int x0 = std::max(0, x - radius);
				const int y0 = std::max(0, y - radius);
				const int x1 = std::min(w - 1, x + radius);
				const int y1 = std::min(h - 1, y + radius);
				const int ia = (y0) * (w + 1) + (x0);
				const int ib = (y0) * (w + 1) + (x1 + 1);
				const int ic = (y1 + 1) * (w + 1) + (x0);
				const int id = (y1 + 1) * (w + 1) + (x1 + 1);
				const qint64 sum = integral[id] - integral[ib] - integral[ic] + integral[ia];
				const int area = (x1 - x0 + 1) * (y1 - y0 + 1);
				const double mean = (area > 0) ? double(sum) / double(area) : 255.0;
				const double thr = std::clamp(mean + bias, 0.0, 255.0);
				const int g = lum[y * w + x];
				const int outGray = (double(g) >= thr) ? 255 : 0;
				power[y][x] = quantizePower(outGray);
			}
		}
	} else if (mode == RasterMode::EdgeDetect) {
		const int w = img.width();
		const int h = img.height();
		QVector<int> lum(w * h, 255);
		for (int y = 0; y < h; ++y) {
			for (int x = 0; x < w; ++x) {
				lum[y * w + x] = grayWithMask(img.pixel(x, y));
			}
		}
		const int thr = std::clamp(gs.rasterThresholdValue, 0, 255);
		for (int y = 0; y < h; ++y) {
			for (int x = 0; x < w; ++x) {
				if (x == 0 || y == 0 || x == w - 1 || y == h - 1) {
					power[y][x] = 0;
					continue;
				}
				const int p00 = lum[(y - 1) * w + (x - 1)];
				const int p10 = lum[(y - 1) * w + x];
				const int p20 = lum[(y - 1) * w + (x + 1)];
				const int p01 = lum[y * w + (x - 1)];
				const int p21 = lum[y * w + (x + 1)];
				const int p02 = lum[(y + 1) * w + (x - 1)];
				const int p12 = lum[(y + 1) * w + x];
				const int p22 = lum[(y + 1) * w + (x + 1)];
				const int gx = (p20 + 2 * p21 + p22) - (p00 + 2 * p01 + p02);
				const int gy = (p02 + 2 * p12 + p22) - (p00 + 2 * p10 + p20);
				const int mag = std::clamp(int(std::hypot(double(gx), double(gy)) / 4.0), 0, 255);
				const int outGray = (mag >= thr) ? 0 : 255;
				power[y][x] = quantizePower(outGray);
			}
		}
	} else if (mode == RasterMode::GrayscaleFixedPower) {
		const int thr = gs.rasterThresholdEnabled ? std::clamp(gs.rasterThresholdValue, 0, 255) : 128;
		for (int y = 0; y < img.height(); ++y) {
			for (int x = 0; x < img.width(); ++x) {
				const QRgb px = img.pixel(x, y);
				const int a = qAlpha(px);
				if (a <= 8) {
					power[y][x] = 0;
					continue;
				}
				const int g = grayWithMask(px);
				const int outGray = (g >= thr) ? 255 : 0;
				power[y][x] = quantizePower(outGray);
			}
		}
	} else if (mode == RasterMode::NewsprintHalftone) {
		const int cellSize = 6;
		for (int y = 0; y < img.height(); ++y) {
			for (int x = 0; x < img.width(); ++x) {
				const QRgb px = img.pixel(x, y);
				const int a = qAlpha(px);
				if (a <= 8) {
					power[y][x] = 0;
					continue;
				}
				const double lum = double(grayWithMask(px)) / 255.0;
				const int cx = x % cellSize;
				const int cy = y % cellSize;
				const double dx = double(cx) - double(cellSize - 1) / 2.0;
				const double dy = double(cy) - double(cellSize - 1) / 2.0;
				const double dist = std::sqrt(dx * dx + dy * dy);
				const double maxDist = double(cellSize) / 2.0 * std::sqrt(2.0);
				const double dotRadius = (1.0 - lum) * maxDist;
				const int outGray = (dist <= dotRadius) ? 0 : 255;
				power[y][x] = quantizePower(outGray);
			}
		}
	} else if (mode == RasterMode::CrossHatch) {
		const int w = img.width();
		const int h = img.height();
		QVector<int> lum(w * h, 255);
		for (int y = 0; y < h; ++y) {
			for (int x = 0; x < w; ++x) {
				lum[y * w + x] = grayWithMask(img.pixel(x, y));
			}
		}
		for (int y = 0; y < h; ++y) {
			for (int x = 0; x < w; ++x) {
				const int gray = lum[y * w + x];
				bool hatch = false;
				if (gray < 64 && ((x + y) % 3 == 0)) hatch = true;
				if (gray < 128 && ((x - y + 1000) % 4 == 0)) hatch = true;
				if (gray < 192 && (y % 5 == 0)) hatch = true;
				if (gray < 224 && (x % 6 == 0)) hatch = true;
				power[y][x] = quantizePower(hatch ? 0 : 255);
			}
		}
	} else if (mode == RasterMode::Posterize) {
		const int levels = std::clamp(gs.rasterPowerLevels, 2, 16);
		const double step = 255.0 / double(levels - 1);
		for (int y = 0; y < img.height(); ++y) {
			for (int x = 0; x < img.width(); ++x) {
				const QRgb px = img.pixel(x, y);
				const int a = qAlpha(px);
				if (a <= 8) {
					power[y][x] = 0;
					continue;
				}
				const int gray = grayWithMask(px);
				const int level = int(std::round(double(gray) / 255.0 * double(levels - 1)));
				const int out = std::clamp(int(std::round(double(level) * step)), 0, 255);
				power[y][x] = quantizePower(out);
			}
		}
	} else if (mode == RasterMode::Sketch) {
		const int w = img.width();
		const int h = img.height();
		if (w < 3 || h < 3) {
			for (int y = 0; y < h; ++y)
				for (int x = 0; x < w; ++x)
					power[y][x] = 0;
		} else {
			QVector<int> lum(w * h, 255);
			for (int y = 0; y < h; ++y) {
				for (int x = 0; x < w; ++x) {
					lum[y * w + x] = grayWithMask(img.pixel(x, y));
				}
			}
			for (int y = 0; y < h; ++y) {
				for (int x = 0; x < w; ++x) {
					if (x == 0 || y == 0 || x == w - 1 || y == h - 1) {
						power[y][x] = 0;
						continue;
					}
					const int p00 = lum[(y - 1) * w + (x - 1)];
					const int p10 = lum[(y - 1) * w + x];
					const int p20 = lum[(y - 1) * w + (x + 1)];
					const int p01 = lum[y * w + (x - 1)];
					const int p11 = lum[y * w + x];
					const int p21 = lum[y * w + (x + 1)];
					const int p02 = lum[(y + 1) * w + (x - 1)];
					const int p12 = lum[(y + 1) * w + x];
					const int p22 = lum[(y + 1) * w + (x + 1)];
					const int gx = (p20 + 2 * p21 + p22) - (p00 + 2 * p01 + p02);
					const int gy = (p02 + 2 * p12 + p22) - (p00 + 2 * p10 + p20);
					int edge = std::clamp(int(std::hypot(double(gx), double(gy)) / 2.0), 0, 255);
					const int invOrig = 255 - p11;
					const int sketch = std::clamp(255 - std::max(edge, invOrig / 2), 0, 255);
					power[y][x] = quantizePower(sketch);
				}
			}
		}
	} else if (mode == RasterMode::LineArt) {
		// Pure black outlines on white (coloring book style)
		const int w = img.width();
		const int h = img.height();
		if (w < 3 || h < 3) {
			for (int y = 0; y < h; ++y)
				for (int x = 0; x < w; ++x)
					power[y][x] = 0;
		} else {
			QVector<int> lum(w * h, 255);
			for (int y = 0; y < h; ++y) {
				for (int x = 0; x < w; ++x) {
					lum[y * w + x] = grayWithMask(img.pixel(x, y));
				}
			}
			const int lowThreshold = 20;
			const int highThreshold = 50;
			for (int y = 0; y < h; ++y) {
				for (int x = 0; x < w; ++x) {
					if (x == 0 || y == 0 || x == w - 1 || y == h - 1) {
						power[y][x] = 0;
						continue;
					}
					const int p00 = lum[(y - 1) * w + (x - 1)];
					const int p10 = lum[(y - 1) * w + x];
					const int p20 = lum[(y - 1) * w + (x + 1)];
					const int p01 = lum[y * w + (x - 1)];
					const int p21 = lum[y * w + (x + 1)];
					const int p02 = lum[(y + 1) * w + (x - 1)];
					const int p12 = lum[(y + 1) * w + x];
					const int p22 = lum[(y + 1) * w + (x + 1)];
					const int gx = (p20 + 2 * p21 + p22) - (p00 + 2 * p01 + p02);
					const int gy = (p02 + 2 * p12 + p22) - (p00 + 2 * p10 + p20);
					const int mag = int(std::hypot(double(gx), double(gy)) / 4.0);
					const int out = (mag >= highThreshold) ? 0 : 
					               ((mag >= lowThreshold) ? 128 : 255);
					const int final = (out < 192) ? 0 : 255;
					power[y][x] = quantizePower(final);
				}
			}
		}
	} else if (mode == RasterMode::Cartoon) {
		// Bold outlines with flat posterized fills
		const int w = img.width();
		const int h = img.height();
		if (w < 3 || h < 3) {
			for (int y = 0; y < h; ++y)
				for (int x = 0; x < w; ++x)
					power[y][x] = 0;
		} else {
			QVector<int> lum(w * h, 255);
			for (int y = 0; y < h; ++y) {
				for (int x = 0; x < w; ++x) {
					lum[y * w + x] = grayWithMask(img.pixel(x, y));
				}
			}
			// Posterize to 4 levels
			const int levels = 4;
			const double step = 255.0 / double(levels - 1);
			QVector<int> poster(w * h, 255);
			for (int i = 0; i < w * h; ++i) {
				const int level = int(std::round(double(lum[i]) / 255.0 * double(levels - 1)));
				poster[i] = std::clamp(int(std::round(double(level) * step)), 0, 255);
			}
			const int edgeThreshold = 30;
			for (int y = 0; y < h; ++y) {
				for (int x = 0; x < w; ++x) {
					if (x == 0 || y == 0 || x == w - 1 || y == h - 1) {
						power[y][x] = quantizePower(poster[y * w + x]);
						continue;
					}
					const int p00 = lum[(y - 1) * w + (x - 1)];
					const int p10 = lum[(y - 1) * w + x];
					const int p20 = lum[(y - 1) * w + (x + 1)];
					const int p01 = lum[y * w + (x - 1)];
					const int p21 = lum[y * w + (x + 1)];
					const int p02 = lum[(y + 1) * w + (x - 1)];
					const int p12 = lum[(y + 1) * w + x];
					const int p22 = lum[(y + 1) * w + (x + 1)];
					const int gx = (p20 + 2 * p21 + p22) - (p00 + 2 * p01 + p02);
					const int gy = (p02 + 2 * p12 + p22) - (p00 + 2 * p10 + p20);
					const int mag = int(std::hypot(double(gx), double(gy)) / 4.0);
					const int out = (mag >= edgeThreshold) ? 0 : poster[y * w + x];
					power[y][x] = quantizePower(out);
				}
			}
		}
	} else {
		// Grayscale: variable power per pixel.
		for (int y = 0; y < img.height(); ++y) {
			for (int x = 0; x < img.width(); ++x) {
				const QRgb px = img.pixel(x, y);
				const int a = qAlpha(px);
				if (a <= 8) {
					power[y][x] = 0;
					continue;
				}
				power[y][x] = quantizePower(grayWithMask(px));
			}
		}
	}

	// Optionally auto-split the raster image into components and mask out
	// pixels outside the components to avoid emitting scanlines over empty
	// regions (reduces travel across blank areas).
	const bool autoSplitAllowed = (mode == RasterMode::GrayscalePower || mode == RasterMode::GrayscaleFixedPower);
	if (gs.rasterAutoSplit && autoSplitAllowed) {
		QVector<SplitComponent> comps = autoSplitImage(img, 64, 24);
		if (!comps.isEmpty()) {
			const int w = img.width();
			const int h = img.height();
			QVector<uint8_t> keep(w * h);
			keep.fill(0);
			for (const SplitComponent &c : comps) {
				const QRect &bb = c.bbox;
				for (int yy = 0; yy < c.mask.height(); ++yy) {
					const QRgb *mrow = reinterpret_cast<const QRgb *>(c.mask.constScanLine(yy));
					for (int xx = 0; xx < c.mask.width(); ++xx) {
						if (mrow[xx] != 0) {
							const int gx = bb.left() + xx;
							const int gy = bb.top() + yy;
							if (gx >= 0 && gx < w && gy >= 0 && gy < h) {
								keep[gy * w + gx] = 1;
							}
						}
					}
				}
			}
			for (int y = 0; y < h; ++y) {
				for (int x = 0; x < w; ++x) {
					if (!keep[y * w + x]) power[y][x] = 0;
				}
			}

			// Emit per-component raster passes limited to each component bbox so
			// the head doesn't traverse empty regions across the whole image.
			for (const SplitComponent &c : comps) {
				const QRect &bb = c.bbox;
				// Skip tiny components
				if (bb.width() <= 0 || bb.height() <= 0) continue;

				// Local emit similar to emitRasterPass but restricted to bbox
				lines.push_back(QString("; image raster component bbox %1,%2 %3x%4")
								.arg(bb.left()).arg(bb.top()).arg(bb.width()).arg(bb.height()));
				lines.push_back(useM4 ? QString("M4 S0") : QString("M3 S0"));
				const double maxOnSec = std::max(0.0, s.maxContinuousLaserOnSec);
				double onAccumSec = 0.0;

				// Precompute which rows inside this component bbox have any "on" pixels
				const int bh = bb.height();
				QVector<char> localRowHasOn(bh, 0);
				for (int yy = 0; yy < bh; ++yy) {
					const int gy = bb.top() + yy;
					for (int gx = bb.left(); gx < bb.left() + bb.width(); ++gx) {
						if (power[gy][gx] > 0) { localRowHasOn[yy] = 1; break; }
					}
				}

				for (int y = bb.top(); y < bb.top() + bb.height(); ++y) {
					if (!localRowHasOn[y - bb.top()]) continue;
					const bool leftToRight = bidirectional ? ((y % 2) == 0) : true;
					const double yLocal = r.top() + (y + 0.5) * dy;

					// Compute leftmost/rightmost non-empty pixels inside bbox
					int leftMostLocal = -1, rightMostLocal = -1;
					for (int xx = bb.left(); xx < bb.left() + bb.width(); ++xx) {
						if (power[y][xx] > 0) {
							if (leftMostLocal < 0) leftMostLocal = xx;
							rightMostLocal = xx;
						}
					}
					if (leftMostLocal < 0) continue;
					const int firstLocal = leftToRight ? leftMostLocal : rightMostLocal;
					const int lastLocal = leftToRight ? rightMostLocal : leftMostLocal;

					const double xCenter = r.left() + (firstLocal + 0.5) * dx;
					QPointF startSvg = mapImageLocalToSvgScene(shape, QPointF(xCenter, yLocal));
					QPointF startMm = svgToMachine(startSvg, vbUse, gs);
					appendMove(lines, curMm, startMm, rapid, absolute);
					onAccumSec = 0.0;

					const int x0 = firstLocal;
					const int xEndExclusive = leftToRight ? (lastLocal + 1) : (lastLocal - 1);
					const int step = leftToRight ? 1 : -1;

					int runPower = power[y][x0];
					int runLast = x0;
					for (int x = x0; x != xEndExclusive; x += step) {
						const int p = power[y][x];
						const bool isFirst = (x == x0);
						if (isFirst) { runPower = p; runLast = x; continue; }
						if (p == runPower) { runLast = x; continue; }

						double xBoundary;
						if (leftToRight) {
							xBoundary = r.left() + (runLast + 1) * dx;
						} else {
							xBoundary = r.left() + (runLast) * dx;
						}
						QPointF endSvg = mapImageLocalToSvgScene(shape, QPointF(xBoundary, yLocal));
						QPointF endMm = svgToMachine(endSvg, vbUse, gs);
						if (runPower <= 0) {
							if (maxOnSec > 0.0) onAccumSec = 0.0;
							appendMove(lines, curMm, endMm, rapid, absolute);
						} else {
							QPointF target = endMm;
							while (true) {
								const double segSec = segmentTimeSec(curMm, target, feed);
								if (maxOnSec <= 0.0) {
									appendCutLineWithS(lines, curMm, target, feed, runPower, absolute);
									break;
								}
								double remaining = maxOnSec - onAccumSec;
								if (remaining <= 1e-9) {
									enforceMaxLaserOnIfNeeded(lines, useM4, onAccumSec, maxOnSec);
									remaining = maxOnSec;
								}
								if (segSec <= remaining + 1e-9) {
									appendCutLineWithS(lines, curMm, target, feed, runPower, absolute);
									onAccumSec += segSec;
									break;
								}
								const double t = (segSec > 1e-12) ? (remaining / segSec) : 1.0;
								const QPointF mid(curMm.x() + (target.x() - curMm.x()) * t,
												curMm.y() + (target.y() - curMm.y()) * t);
								appendCutLineWithS(lines, curMm, mid, feed, runPower, absolute);
								onAccumSec += remaining;
								enforceMaxLaserOnIfNeeded(lines, useM4, onAccumSec, maxOnSec);
							}
						}

						runPower = p;
						runLast = x;
					}

					// Final run to the row's last non-empty pixel within the bbox
					double xBoundaryFinal;
					if (leftToRight) {
						xBoundaryFinal = r.left() + (lastLocal + 1) * dx;
					} else {
						xBoundaryFinal = r.left() + (lastLocal) * dx;
					}
					QPointF endSvg = mapImageLocalToSvgScene(shape, QPointF(xBoundaryFinal, yLocal));
					QPointF endMm = svgToMachine(endSvg, vbUse, gs);
					if (runPower <= 0) {
						if (maxOnSec > 0.0) onAccumSec = 0.0;
						appendMove(lines, curMm, endMm, rapid, absolute);
					} else {
						QPointF target = endMm;
						while (true) {
							const double segSec = segmentTimeSec(curMm, target, feed);
							if (maxOnSec <= 0.0) {
								appendCutLineWithS(lines, curMm, target, feed, runPower, absolute);
								break;
							}
							double remaining = maxOnSec - onAccumSec;
							if (remaining <= 1e-9) {
								enforceMaxLaserOnIfNeeded(lines, useM4, onAccumSec, maxOnSec);
								remaining = maxOnSec;
							}
							if (segSec <= remaining + 1e-9) {
								appendCutLineWithS(lines, curMm, target, feed, runPower, absolute);
								onAccumSec += segSec;
								break;
							}
							const double t = (segSec > 1e-12) ? (remaining / segSec) : 1.0;
							const QPointF mid(curMm.x() + (target.x() - curMm.x()) * t,
											curMm.y() + (target.y() - curMm.y()) * t);
							appendCutLineWithS(lines, curMm, mid, feed, runPower, absolute);
							onAccumSec += remaining;
							enforceMaxLaserOnIfNeeded(lines, useM4, onAccumSec, maxOnSec);
						}
					}
				}
				lines.push_back("M5");
			}
			return;
		}
	} else if (gs.rasterAutoSplit && !autoSplitAllowed) {
		warnings.push_back("Auto-split disabled for this raster mode to avoid dropping fine details.");
	}

	// Fallback: emit full-image raster pass
	emitRasterPass(power, QString(), /*useZPass=*/false, /*passDepthMm=*/0.0);
}

static void emitPolylineLaser(QStringList &lines,
						 const QPolygonF &poly,
						 double rapid,
						 double feed,
						 int powerS,
						 bool emitPower,
						 bool useM4,
						 bool absolute,
						 QPointF &curMm,
						 double leadInMm,
						 double leadOutMm,
						 double dashOnMm,
						 double dashOffMm,
						 double cornerRampMm,
						 int cornerPowerS,
						 double cornerFeedScale) {
	if (poly.size() < 2) {
		return;
	}
	QPolygonF work = poly;
	const bool closed = (poly.size() >= 4 && poly.first() == poly.last());
	if (!closed && (leadInMm > 1e-6 || leadOutMm > 1e-6) && poly.size() >= 2) {
		if (leadInMm > 1e-6) {
			QPointF d = poly[1] - poly[0];
			const double len = std::hypot(d.x(), d.y());
			if (len > 1e-9) {
				d /= len;
				work.prepend(poly[0] - d * leadInMm);
			}
		}
		if (leadOutMm > 1e-6) {
			const int n = poly.size();
			QPointF d = poly[n - 1] - poly[n - 2];
			const double len = std::hypot(d.x(), d.y());
			if (len > 1e-9) {
				d /= len;
				work.append(poly[n - 1] + d * leadOutMm);
			}
		}
	}

	const bool useDash = emitPower && (dashOnMm > 1e-6 && dashOffMm > 1e-6);
	if (useDash) {
		appendMove(lines, curMm, work[0], rapid, absolute);
		bool laserOn = false;
		bool on = true;
		double remOn = dashOnMm;
		double remOff = dashOffMm;
		for (int i = 1; i < work.size(); ++i) {
			QPointF a = work[i - 1];
			QPointF b = work[i];
			QPointF v = b - a;
			double segLen = std::hypot(v.x(), v.y());
			if (segLen < 1e-9) continue;
			QPointF dir = v / segLen;
			QPointF pos = a;
			while (segLen > 1e-9) {
				double step = on ? remOn : remOff;
				if (step <= 1e-9) {
					on = !on;
					remOn = dashOnMm;
					remOff = dashOffMm;
					continue;
				}
				if (step > segLen) step = segLen;
				QPointF next = pos + dir * step;
				if (on) {
					if (!laserOn) {
						lines.push_back(useM4 ? QString("M4 S%1").arg(powerS) : QString("M3 S%1").arg(powerS));
						laserOn = true;
					}
					appendCutLine(lines, curMm, next, feed, absolute);
					remOn -= step;
				} else {
					if (laserOn) {
						lines.push_back("M5");
						laserOn = false;
					}
					appendCutLine(lines, curMm, next, feed, absolute);
					remOff -= step;
				}
				segLen -= step;
				pos = next;
				if (remOn <= 1e-9 && on) { on = false; remOff = dashOffMm; }
				if (remOff <= 1e-9 && !on) { on = true; remOn = dashOnMm; }
			}
		}
		if (laserOn) lines.push_back("M5");
		return;
	}
	// If running in absolute mode and the current machine position is the origin
	// (top-left 0,0), start the laser and cut from (0,0) directly to the first
	// vertex so the toolpath shows a powered move from 0,0 to the shape.
	if (absolute && qFuzzyIsNull(curMm.x()) && qFuzzyIsNull(curMm.y())) {
		// Move to the first vertex with laser OFF, then enable laser (move shown in toolpath section).
		appendMove(lines, curMm, work[0], rapid, absolute);
		if (emitPower) {
			lines.push_back(useM4 ? QString("M4 S%1").arg(powerS) : QString("M3 S%1").arg(powerS));
		}
	} else {
		appendMove(lines, curMm, work[0], rapid, absolute);
		if (emitPower) {
			lines.push_back(useM4 ? QString("M4 S%1").arg(powerS) : QString("M3 S%1").arg(powerS));
		}
	}
	const double rampLen = std::max(0.0, cornerRampMm);
	const double rampFeed = std::clamp(cornerFeedScale, 0.05, 1.0) * feed;
	const int rampPower = (cornerPowerS >= 0) ? cornerPowerS : powerS;
	auto emitSegment = [&](const QPointF &target, double useFeed, int usePower) {
		if (emitPower) {
			appendCutLineWithS(lines, curMm, target, useFeed, usePower, absolute);
		} else {
			appendCutLine(lines, curMm, target, useFeed, absolute);
		}
	};
	auto emitRampSegment = [&](const QPointF &from, const QPointF &to, double useFeed, int startPower, int endPower) {
		const double len = QLineF(from, to).length();
		if (len < 1e-9) return;
		if (!emitPower || startPower == endPower) {
			emitSegment(to, useFeed, startPower);
			return;
		}
		int steps = std::clamp(int(std::ceil(len / 0.5)), 1, 6);
		if (startPower != endPower && steps < 2) steps = 2;
		const QPointF dir = (to - from) / len;
		for (int i = 1; i <= steps; ++i) {
			const double t = double(i) / double(steps);
			const QPointF pt = from + dir * (len * t);
			const int s = int(std::lround(double(startPower) + (double(endPower - startPower) * t)));
			emitSegment(pt, useFeed, s);
		}
	};
	for (int i = 1; i < work.size(); ++i) {
		const QPointF a = work[i - 1];
		const QPointF b = work[i];
		const double segLen = QLineF(a, b).length();
		if (rampLen > 1e-6 && segLen > rampLen + 1e-9) {
			const QPointF dir = (b - a) / segLen;
			const QPointF mid = a + dir * rampLen;
			emitRampSegment(a, mid, rampFeed, rampPower, powerS);
			emitSegment(b, feed, powerS);
		} else {
			emitSegment(b, feed, powerS);
		}
	}
	if (emitPower) {
		lines.push_back("M5");
	}
}

static void emitPolylineLaserWithMaxOnTime(QStringList &lines,
						 const QPolygonF &poly,
						 double rapid,
						 double feed,
						 int powerS,
						 bool emitPower,
						 bool useM4,
						 double maxOnSec,
						 bool absolute,
						 QPointF &curMm,
						 double leadInMm,
						 double leadOutMm,
						 double dashOnMm,
						 double dashOffMm,
						 double cornerRampMm,
						 int cornerPowerS,
						 double cornerFeedScale) {
	if (poly.size() < 2) {
		return;
	}
	if (emitPower && dashOnMm > 1e-6 && dashOffMm > 1e-6) {
		emitPolylineLaser(lines, poly, rapid, feed, powerS, emitPower, useM4, absolute, curMm, leadInMm, leadOutMm, dashOnMm, dashOffMm, cornerRampMm, cornerPowerS, cornerFeedScale);
		return;
	}
	// Handle initial move: if absolute and at origin, cut to first vertex with
	// laser on and account for max-on-time splitting as needed.
	QPolygonF work = poly;
	const bool closed = (poly.size() >= 4 && poly.first() == poly.last());
	if (!closed && (leadInMm > 1e-6 || leadOutMm > 1e-6) && poly.size() >= 2) {
		if (leadInMm > 1e-6) {
			QPointF d = poly[1] - poly[0];
			const double len = std::hypot(d.x(), d.y());
			if (len > 1e-9) {
				d /= len;
				work.prepend(poly[0] - d * leadInMm);
			}
		}
		if (leadOutMm > 1e-6) {
			const int n = poly.size();
			QPointF d = poly[n - 1] - poly[n - 2];
			const double len = std::hypot(d.x(), d.y());
			if (len > 1e-9) {
				d /= len;
				work.append(poly[n - 1] + d * leadOutMm);
			}
		}
	}
	QPointF cur = work[0];
	double onAccumSec = 0.0;
	if (absolute && qFuzzyIsNull(curMm.x()) && qFuzzyIsNull(curMm.y())) {
		// Move to the first vertex with laser OFF so the move appears under toolpath.
		appendMove(lines, curMm, work[0], rapid, absolute);
		if (emitPower) {
			lines.push_back(useM4 ? QString("M4 S%1").arg(powerS) : QString("M3 S%1").arg(powerS));
		}
	} else {
		appendMove(lines, curMm, work[0], rapid, absolute);
		if (emitPower) {
			lines.push_back(useM4 ? QString("M4 S%1").arg(powerS) : QString("M3 S%1").arg(powerS));
		}
	}
	// Emit the rest of the polyline, splitting as needed by maxOnSec.
	const double rampLen = std::max(0.0, cornerRampMm);
	const double rampFeed = std::clamp(cornerFeedScale, 0.05, 1.0) * feed;
	const int rampPower = (cornerPowerS >= 0) ? cornerPowerS : powerS;
	auto emitSegment = [&](const QPointF &target, double useFeed, int usePower) {
		appendCutLineWithMaxOnTime(lines, curMm, cur, target, useFeed, emitPower, useM4, usePower, onAccumSec, maxOnSec, absolute);
	};
	auto emitRampSegment = [&](const QPointF &from, const QPointF &to, double useFeed, int startPower, int endPower) {
		const double len = QLineF(from, to).length();
		if (len < 1e-9) return;
		if (!emitPower || startPower == endPower) {
			emitSegment(to, useFeed, startPower);
			return;
		}
		int steps = std::clamp(int(std::ceil(len / 0.5)), 1, 6);
		if (startPower != endPower && steps < 2) steps = 2;
		const QPointF dir = (to - from) / len;
		for (int i = 1; i <= steps; ++i) {
			const double t = double(i) / double(steps);
			const QPointF pt = from + dir * (len * t);
			const int s = int(std::lround(double(startPower) + (double(endPower - startPower) * t)));
			emitSegment(pt, useFeed, s);
		}
	};
	// Emit the rest of the polyline, splitting as needed by maxOnSec.
	for (int i = 1; i < work.size(); ++i) {
		const QPointF a = work[i - 1];
		const QPointF b = work[i];
		const double segLen = QLineF(a, b).length();
		if (rampLen > 1e-6 && segLen > rampLen + 1e-9) {
			const QPointF dir = (b - a) / segLen;
			const QPointF mid = a + dir * rampLen;
			emitRampSegment(a, mid, rampFeed, rampPower, powerS);
			emitSegment(b, feed, powerS);
		} else {
			emitSegment(b, feed, powerS);
		}
	}
	if (emitPower) {
		lines.push_back("M5");
	}
}

static void emitPolylineSpindle(QStringList &lines, const QPolygonF &poly, const GcodeSettings &s, bool absolute, QPointF &curMm) {
	// Spindle is assumed already on.
	if (poly.size() < 2) {
		return;
	}
	appendMove(lines, curMm, poly[0], s.rapidRateMmPerMin, absolute);
	for (int i = 1; i < poly.size(); ++i) {
		appendCutLine(lines, curMm, poly[i], s.feedRateMmPerMin, absolute);
	}
}

static void emitPolylineSpindleWithFeed(QStringList &lines, const QPolygonF &poly, double rapid, double feed, bool absolute, QPointF &curMm) {
	// Spindle is assumed already on.
	if (poly.size() < 2) {
		return;
	}
	appendMove(lines, curMm, poly[0], rapid, absolute);
	for (int i = 1; i < poly.size(); ++i) {
		appendCutLine(lines, curMm, poly[i], feed, absolute);
	}
}

static QPainterPath shapeToScenePath(const SvgShape &shape) {
	QPainterPath local;
	switch (shape.type) {
		case SvgShapeType::Rect:
			local.addRect(shape.rect);
			break;
		case SvgShapeType::Circle: {
			const qreal r = shape.rect.width();
			local.addEllipse(shape.p1, r, r);
			break;
		}
		case SvgShapeType::Ellipse:
			local.addEllipse(shape.p1, shape.rect.width(), shape.rect.height());
			break;
		case SvgShapeType::Line:
			local.moveTo(shape.p1);
			local.lineTo(shape.p2);
			break;
		case SvgShapeType::Polyline:
		case SvgShapeType::Polygon: {
			if (!shape.points.isEmpty()) {
				local.moveTo(shape.points[0]);
				for (int i = 1; i < shape.points.size(); ++i) {
					local.lineTo(shape.points[i]);
				}
				if (shape.type == SvgShapeType::Polygon) {
					local.closeSubpath();
				}
			}
			break;
		}
		case SvgShapeType::Path:
			local = shape.path;
			// Preserve semantic fill rule for compound paths (e.g., outer boundary + holes).
			if (local.fillRule() != shape.style.fillRule) {
				local.setFillRule(shape.style.fillRule);
			}
			break;
		case SvgShapeType::Text: {
			if (shape.text.trimmed().isEmpty()) {
				break;
			}
			QFont font;
			if (!shape.fontFamily.trimmed().isEmpty()) {
				font.setFamily(shape.fontFamily.trimmed());
			}
			font.setPointSizeF((shape.fontSize > 0.0) ? shape.fontSize : 24.0);

			if (qFuzzyIsNull(shape.textArcRadius)) {
				// SVG <text x,y> uses (x,y) as the baseline start.
				local.addText(shape.p1.x(), shape.p1.y(), font, shape.text);
			} else {
				const double R = shape.textArcRadius;
				if (std::abs(R) < 1e-9) {
					local.addText(shape.p1.x(), shape.p1.y(), font, shape.text);
					break;
				}
				const QPointF center = shape.hasTextArcCenter ? shape.textArcCenter : QPointF(shape.p1.x(), shape.p1.y() + R);
				QFontMetricsF fm(font);
				double sAlong = 0.0;
				const double startTheta = -M_PI_2;
				for (qsizetype ci = 0; ci < shape.text.size(); ++ci) {
					const QString ch = shape.text.mid(ci, 1);
					const double adv = fm.horizontalAdvance(ch);
					const double midS = sAlong + adv * 0.5;
					const double theta = startTheta + (midS / R);
					const QPointF pt(center.x() + R * std::cos(theta), center.y() + R * std::sin(theta));
					const double rot = theta + M_PI_2;
					QPainterPath glyph;
					glyph.addText(0.0, 0.0, font, ch);
					if (!glyph.isEmpty()) {
						QTransform tr;
						tr.translate(pt.x(), pt.y());
						tr.rotateRadians(rot);
						tr.translate(-adv * 0.5, 0.0);
						local.addPath(tr.map(glyph));
					}
					sAlong += adv;
				}
			}
			break;
		}
		case SvgShapeType::Image:
			break;
	}
	if (!local.isEmpty() && shape.type != SvgShapeType::Path) {
		local.setFillRule(shape.style.fillRule);
	}
	const bool noTranslate = qFuzzyIsNull(shape.translate.x()) && qFuzzyIsNull(shape.translate.y());
	if (noTranslate && shape.transform.isIdentity()) {
		return local;
	}
	// SvgShape semantics: p' = transform(p) + translate.
	// QTransform composition: (A * B).map(p) == A.map(B.map(p)), so apply transform first, then translate.
	const QTransform translateM = QTransform::fromTranslate(shape.translate.x(), shape.translate.y());
	const QTransform combined = translateM * shape.transform;
	return combined.map(local);
}

static double signedAreaPoly(const QPolygonF &polyClosed) {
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

static bool pointJustInsideClosedRing(const QPolygonF &polyClosed, QPointF &out) {
	QPolygonF poly = polyClosed;
	if (poly.size() >= 2 && poly.first() == poly.last()) {
		poly.removeLast();
	}
	if (poly.size() < 3) {
		return false;
	}
	const double area = signedAreaPoly(poly);
	const double orient = (area >= 0.0) ? 1.0 : -1.0; // +1 = CCW

	// Pick a point slightly inside the polygon by stepping from an edge midpoint
	// along the inward normal.
	static const double epsList[] = { 1e-3, 1e-4, 1e-2 };
	for (double eps : epsList) {
		for (int i = 0; i < poly.size(); ++i) {
			const QPointF a = poly[i];
			const QPointF b = poly[(i + 1) % poly.size()];
			QPointF e = b - a;
			const double len = std::hypot(e.x(), e.y());
			if (len < 1e-9) {
				continue;
			}
			e /= len;
			// Left normal is inward for CCW; flip for CW.
			QPointF n(-e.y(), e.x());
			n *= orient;
			const QPointF mid = (a + b) * 0.5;
			const QPointF test = mid + n * eps;
			if (polyClosed.containsPoint(test, Qt::OddEvenFill)) {
				out = test;
				return true;
			}
		}
	}
	return false;
}


static void emitPathAsPolylinesLaserWithSettings(QStringList &lines,
										const QPainterPath &pathSvgScene,
										const ViewBox &vb,
										const GcodeSettings &s,
										double rapid,
										double feed,
										int powerS,
									bool useM4,
									bool emitPower,
										double simplifyEps,
									double kerfOffsetMm,
									double leadInMm,
									double leadOutMm,
									double dashOnMm,
									double dashOffMm,
									double cornerRampMm,
									int cornerPowerS,
									double cornerFeedScale,
										bool reverse,
										bool absolute,
										QPointF &curMm) {
	QList<QPolygonF> subpathsSvg = pathPolygonsPreferFill(pathSvgScene);
	if (reverse) {
		std::reverse(subpathsSvg.begin(), subpathsSvg.end());
	}

	// Map subpaths to machine space.
	QVector<QPolygonF> subpathsMm;
	subpathsMm.reserve(subpathsSvg.size());
	for (QPolygonF svgPoly : subpathsSvg) {
		if (reverse) {
			std::reverse(svgPoly.begin(), svgPoly.end());
		}
		QPolygonF mmPoly;
		mmPoly.reserve(svgPoly.size());
		for (const QPointF &pSvg : svgPoly) {
			mmPoly.push_back(svgToMachine(pSvg, vb, s));
		}
		subpathsMm.push_back(mmPoly);
	}

	// For odd-even compound paths, Qt can decompose the boundary into many disjoint rings
	// (e.g., one per tooth) when using toSubpathPolygons(). For cut/line operations we
	// instead derive contours from the filled region via toFillPolygons(), then union them
	// with Clipper2 to recover continuous outer + hole boundaries.
	if (pathSvgScene.fillRule() == Qt::OddEvenFill) {
		QVector<QPolygonF> open;
		open.reserve(subpathsMm.size());
		for (const QPolygonF &p : subpathsMm) {
			const bool isClosed = (p.size() >= 4 && p.first() == p.last());
			if (!isClosed) open.push_back(p);
		}

		const QList<QPolygonF> fillPolysSvg = pathSvgScene.toFillPolygons();
		using namespace Clipper2Lib;
		constexpr double kScale = 10000.0;
		Paths64 subj;
		subj.reserve(fillPolysSvg.size());
		for (QPolygonF svgPoly : fillPolysSvg) {
			if (svgPoly.size() < 3) continue;
			QPolygonF mmPoly;
			mmPoly.reserve(svgPoly.size());
			for (const QPointF &pSvg : svgPoly) {
				mmPoly.push_back(svgToMachine(pSvg, vb, s));
			}
			if (mmPoly.size() >= 3 && mmPoly.first() != mmPoly.last()) {
				mmPoly.push_back(mmPoly.first());
			}
			if (mmPoly.size() < 4) continue;
			mmPoly.removeLast();
			Path64 path;
			path.reserve(mmPoly.size());
			for (const QPointF &pt : mmPoly) {
				path.push_back(Point64((int64_t)std::llround(pt.x() * kScale), (int64_t)std::llround(pt.y() * kScale)));
			}
			subj.push_back(std::move(path));
		}

		if (!subj.empty()) {
			Clipper64 cu;
			cu.AddSubject(subj);
			Paths64 solution;
			cu.Execute(ClipType::Union, FillRule::EvenOdd, solution);
			QVector<QPolygonF> normalized;
			normalized.reserve(int(solution.size()) + open.size());
			for (const Path64 &path : solution) {
				if (path.size() < 3) continue;
				QPolygonF poly;
				poly.reserve(int(path.size()) + 1);
				for (const Point64 &ip : path) {
					poly.push_back(QPointF(double(ip.x) / kScale, double(ip.y) / kScale));
				}
				poly.push_back(poly.first());
				normalized.push_back(std::move(poly));
			}
			for (const QPolygonF &p : open) {
				normalized.push_back(p);
			}
			if (!normalized.isEmpty()) {
				if (reverse) {
					std::reverse(normalized.begin(), normalized.end());
				}
				subpathsMm = std::move(normalized);
			}
		}
	}

	// Classify closed rings as outer vs hole via nesting count.
	QVector<bool> isHole;
	isHole.resize(subpathsMm.size());
	for (int i = 0; i < subpathsMm.size(); ++i) {
		const QPolygonF &polyI = subpathsMm[i];
		const bool isClosedI = (polyI.size() >= 4 && polyI.first() == polyI.last());
		if (!isClosedI) { isHole[i] = false; continue; }
		QPointF testPt;
		if (!pointJustInsideClosedRing(polyI, testPt)) {
			testPt = polyI.boundingRect().center();
		}
		int containCount = 0;
		for (int j = 0; j < subpathsMm.size(); ++j) {
			if (j == i) continue;
			const QPolygonF &polyJ = subpathsMm[j];
			const bool isClosedJ = (polyJ.size() >= 4 && polyJ.first() == polyJ.last());
			if (!isClosedJ) continue;
			if (polyJ.containsPoint(testPt, Qt::OddEvenFill)) {
				++containCount;
			}
		}
		isHole[i] = ((containCount % 2) == 1);
	}

	// Emit polylines with per-ring kerf direction.
	for (int i = 0; i < subpathsMm.size(); ++i) {
		QPolygonF mmPoly = subpathsMm[i];
		double subKerf = 0.0;
		if (std::abs(kerfOffsetMm) > 1e-12 && mmPoly.size() >= 4 && mmPoly.first() == mmPoly.last()) {
			// Global mode mapped to per-ring sign.
			if (s.kerfMode == KerfMode::Outside) {
				subKerf = isHole[i] ? (-std::abs(kerfOffsetMm)) : (std::abs(kerfOffsetMm));
			} else if (s.kerfMode == KerfMode::Inside) {
				subKerf = isHole[i] ? (std::abs(kerfOffsetMm)) : (-std::abs(kerfOffsetMm));
			} else {
				subKerf = 0.0;
			}
			if (std::abs(subKerf) > 1e-12) {
				QPolygonF off = offsetClosedPolygonMiter(mmPoly, subKerf);
				if (!off.isEmpty()) {
					off.push_back(off.first());
					mmPoly = off;
				}
			}
		}
		const QPolygonF simplified = simplifyPolyline(mmPoly, simplifyEps);
		if (s.maxContinuousLaserOnSec > 0.0) {
			emitPolylineLaserWithMaxOnTime(lines, simplified, rapid, feed, powerS, emitPower, useM4, s.maxContinuousLaserOnSec, absolute, curMm, leadInMm, leadOutMm, dashOnMm, dashOffMm, cornerRampMm, cornerPowerS, cornerFeedScale);
		} else {
			emitPolylineLaser(lines, simplified, rapid, feed, powerS, emitPower, useM4, absolute, curMm, leadInMm, leadOutMm, dashOnMm, dashOffMm, cornerRampMm, cornerPowerS, cornerFeedScale);
		}
	}
}

static void appendSpindleMode(QStringList &lines, bool useM4, int sVal) {
	lines.push_back(useM4 ? QString("M4 S%1").arg(sVal) : QString("M3 S%1").arg(sVal));
}

static int clampPowerS(int powerS, int minPowerS, int maxPowerS) {
	int out = powerS;
	if (minPowerS >= 0) out = std::max(out, minPowerS);
	if (maxPowerS >= 0) out = std::min(out, maxPowerS);
	return out;
}

static bool anyClosedSubpath(const QPainterPath &pathSvgScene) {
	const QList<QPolygonF> subpaths = pathPolygonsPreferFill(pathSvgScene);
	for (const QPolygonF &p : subpaths) {
		if (p.size() >= 4 && p.first() == p.last()) {
			return true;
		}
	}
	return false;
}

static void collectScanlineIntersections(const QPolygonF &polyClosed, double y, QVector<double> &xs) {
	if (polyClosed.size() < 2) {
		return;
	}
	const int n = polyClosed.size();
	for (int i = 0; i < n; ++i) {
		const QPointF a = polyClosed[i];
		const QPointF b = polyClosed[(i + 1) % n];
		const double y0 = a.y();
		const double y1 = b.y();
		// Skip horizontal edges.
		if (std::abs(y1 - y0) < 1e-12) {
			continue;
		}
		// Half-open rule to avoid double-counting vertices.
		const bool crosses = ((y0 < y && y1 >= y) || (y1 < y && y0 >= y));
		if (!crosses) {
			continue;
		}
		const double t = (y - y0) / (y1 - y0);
		const double x = a.x() + t * (b.x() - a.x());
		xs.push_back(x);
	}
}

static void emitPathAsFillLaserWithSettings(QStringList &lines,
								const QPainterPath &pathSvgScene,
								const ViewBox &vb,
								const GcodeSettings &s,
								double rapid,
								double feed,
								int powerS,
								bool useM4,
								bool bidirectional,
									double hatchSpacingMm,
									bool gradientEnabled,
									double gradientStartS,
									double gradientEndS,
									bool emitPower,
									bool absolute,
									QPointF &curMm) {
	// Hatch-fill the filled area of the path using even-odd scanline pairing.
	const QList<QPolygonF> fillPolysSvg = pathSvgScene.toFillPolygons();
	if (fillPolysSvg.isEmpty()) {
		return;
	}

	QVector<QPolygonF> fillPolysMm;
	fillPolysMm.reserve(fillPolysSvg.size());
	QRectF bounds;
	bool any = false;
	for (const QPolygonF &svgPoly : fillPolysSvg) {
		if (svgPoly.size() < 3) {
			continue;
		}
		QPolygonF mm;
		mm.reserve(svgPoly.size());
		for (const QPointF &pSvg : svgPoly) {
			mm.push_back(svgToMachine(pSvg, vb, s));
		}
		fillPolysMm.push_back(mm);
		const QRectF b = mm.boundingRect();
		bounds = any ? (bounds | b) : b;
		any = true;
	}
	if (!any || !bounds.isValid()) {
		return;
	}

	const double angleDegRaw = s.fillScanAngleDeg;
	const double angleDeg = std::abs(angleDegRaw) < 1e-6 ? 0.0 : angleDegRaw;
	const double angRad = (angleDeg == 0.0) ? 0.0 : qDegreesToRadians(angleDeg);
	const QPointF rotCenter = bounds.center();
	auto rotPoint = [&](const QPointF &p, double ang) -> QPointF {
		const double ca = std::cos(ang);
		const double sa = std::sin(ang);
		const double x = p.x() - rotCenter.x();
		const double y = p.y() - rotCenter.y();
		return QPointF(x * ca - y * sa + rotCenter.x(), x * sa + y * ca + rotCenter.y());
	};

	QVector<QPolygonF> scanPolysMm = fillPolysMm;
	QRectF scanBounds = bounds;
	if (angRad != 0.0) {
		scanPolysMm.clear();
		scanPolysMm.reserve(fillPolysMm.size());
		scanBounds = QRectF();
		bool anyRot = false;
		for (const QPolygonF &poly : fillPolysMm) {
			QPolygonF rot;
			rot.reserve(poly.size());
			for (const QPointF &p : poly) {
				rot.push_back(rotPoint(p, angRad));
			}
			scanPolysMm.push_back(rot);
			const QRectF b = rot.boundingRect();
			scanBounds = anyRot ? (scanBounds | b) : b;
			anyRot = true;
		}
		if (!anyRot || !scanBounds.isValid()) {
			return;
		}
	}

	const double step = std::max(0.01, hatchSpacingMm);
	const double yMin = scanBounds.top();
	const double yMax = scanBounds.bottom();
	if (yMax - yMin < 1e-9) {
		return;
	}

	// Prefer keeping the laser enabled and modulating S.
	if (emitPower) {
		appendSpindleMode(lines, useM4, 0);
	}

	int rowIdx = 0;
	for (double y = yMin + step * 0.5; y <= yMax - step * 0.5 + 1e-9; y += step, ++rowIdx) {
		int rowPowerS = powerS;
		if (gradientEnabled) {
			const double t = (yMax - yMin > 1e-9) ? ((y - yMin) / (yMax - yMin)) : 0.0;
			const double raw = gradientStartS + (gradientEndS - gradientStartS) * t;
			rowPowerS = std::clamp((int)std::lround(raw), 0, 1000);
		}
		QVector<double> xs;
		xs.reserve(256);
		for (const QPolygonF &mmPoly : scanPolysMm) {
			collectScanlineIntersections(mmPoly, y, xs);
		}
		if (xs.size() < 2) {
			continue;
		}
		std::sort(xs.begin(), xs.end());
		if ((xs.size() % 2) == 1) {
			xs.pop_back();
		}

		const bool leftToRight = bidirectional ? ((rowIdx % 2) == 0) : true;
		if (!leftToRight) {
			std::reverse(xs.begin(), xs.end());
		}

		for (int i = 0; i + 1 < xs.size(); i += 2) {
			double x0 = xs[i];
			double x1 = xs[i + 1];
			// In reversed mode, xs are descending; normalize segment endpoints.
			QPointF a(x0, y);
			QPointF b(x1, y);
			if (angRad != 0.0) {
				a = rotPoint(a, -angRad);
				b = rotPoint(b, -angRad);
			}
			if (QLineF(a, b).length() < 1e-6) {
				continue;
			}
			appendMove(lines, curMm, a, rapid, absolute);
			if (emitPower) {
				appendCutLineWithS(lines, curMm, b, feed, rowPowerS, absolute);
				// Ensure laser is off between segments.
				lines.push_back("S0");
			} else {
				appendCutLine(lines, curMm, b, feed, absolute);
			}
		}
	}

	if (emitPower) {
		lines.push_back("M5");
	}
}

static void emitPathAsPolylinesSpindleWithSettings(QStringList &lines,
									 const QPainterPath &pathSvgScene,
									 const ViewBox &vb,
									 const GcodeSettings &s,
									 double rapid,
									 double feed,
									 double simplifyEps,
											 double kerfOffsetMm,
											 bool reverse,
											 bool absolute,
											 QPointF &curMm) {
	QList<QPolygonF> subpathsSvg = pathPolygonsPreferFill(pathSvgScene);
	if (reverse) {
		std::reverse(subpathsSvg.begin(), subpathsSvg.end());
	}
	QVector<QPolygonF> subpathsMm;
	subpathsMm.reserve(subpathsSvg.size());
	for (QPolygonF svgPoly : subpathsSvg) {
		if (reverse) {
			std::reverse(svgPoly.begin(), svgPoly.end());
		}
		QPolygonF mmPoly;
		mmPoly.reserve(svgPoly.size());
		for (const QPointF &pSvg : svgPoly) {
			mmPoly.push_back(svgToMachine(pSvg, vb, s));
		}
		subpathsMm.push_back(mmPoly);
	}

	if (pathSvgScene.fillRule() == Qt::OddEvenFill) {
		QVector<QPolygonF> open;
		open.reserve(subpathsMm.size());
		for (const QPolygonF &p : subpathsMm) {
			const bool isClosed = (p.size() >= 4 && p.first() == p.last());
			if (!isClosed) open.push_back(p);
		}

		const QList<QPolygonF> fillPolysSvg = pathSvgScene.toFillPolygons();
		using namespace Clipper2Lib;
		constexpr double kScale = 10000.0;
		Paths64 subj;
		subj.reserve(fillPolysSvg.size());
		for (QPolygonF svgPoly : fillPolysSvg) {
			if (svgPoly.size() < 3) continue;
			QPolygonF mmPoly;
			mmPoly.reserve(svgPoly.size());
			for (const QPointF &pSvg : svgPoly) {
				mmPoly.push_back(svgToMachine(pSvg, vb, s));
			}
			if (mmPoly.size() >= 3 && mmPoly.first() != mmPoly.last()) {
				mmPoly.push_back(mmPoly.first());
			}
			if (mmPoly.size() < 4) continue;
			mmPoly.removeLast();
			Path64 path;
			path.reserve(mmPoly.size());
			for (const QPointF &pt : mmPoly) {
				path.push_back(Point64((int64_t)std::llround(pt.x() * kScale), (int64_t)std::llround(pt.y() * kScale)));
			}
			subj.push_back(std::move(path));
		}

		if (!subj.empty()) {
			Clipper64 cu;
			cu.AddSubject(subj);
			Paths64 solution;
			cu.Execute(ClipType::Union, FillRule::EvenOdd, solution);
			QVector<QPolygonF> normalized;
			normalized.reserve(int(solution.size()) + open.size());
			for (const Path64 &path : solution) {
				if (path.size() < 3) continue;
				QPolygonF poly;
				poly.reserve(int(path.size()) + 1);
				for (const Point64 &ip : path) {
					poly.push_back(QPointF(double(ip.x) / kScale, double(ip.y) / kScale));
				}
				poly.push_back(poly.first());
				normalized.push_back(std::move(poly));
			}
			for (const QPolygonF &p : open) {
				normalized.push_back(p);
			}
			if (!normalized.isEmpty()) {
				if (reverse) {
					std::reverse(normalized.begin(), normalized.end());
				}
				subpathsMm = std::move(normalized);
			}
		}
	}

	QVector<bool> isHole;
	isHole.resize(subpathsMm.size());
	for (int i = 0; i < subpathsMm.size(); ++i) {
		const QPolygonF &polyI = subpathsMm[i];
		const bool isClosedI = (polyI.size() >= 4 && polyI.first() == polyI.last());
		if (!isClosedI) { isHole[i] = false; continue; }
		QPointF testPt;
		if (!pointJustInsideClosedRing(polyI, testPt)) {
			testPt = polyI.boundingRect().center();
		}
		int containCount = 0;
		for (int j = 0; j < subpathsMm.size(); ++j) {
			if (j == i) continue;
			const QPolygonF &polyJ = subpathsMm[j];
			const bool isClosedJ = (polyJ.size() >= 4 && polyJ.first() == polyJ.last());
			if (!isClosedJ) continue;
			if (polyJ.containsPoint(testPt, Qt::OddEvenFill)) {
				++containCount;
			}
		}
		isHole[i] = ((containCount % 2) == 1);
	}

	for (int i = 0; i < subpathsMm.size(); ++i) {
		QPolygonF mmPoly = subpathsMm[i];
		double subKerf = 0.0;
		if (std::abs(kerfOffsetMm) > 1e-12 && mmPoly.size() >= 4 && mmPoly.first() == mmPoly.last()) {
			if (s.kerfMode == KerfMode::Outside) {
				subKerf = isHole[i] ? (-std::abs(kerfOffsetMm)) : (std::abs(kerfOffsetMm));
			} else if (s.kerfMode == KerfMode::Inside) {
				subKerf = isHole[i] ? (std::abs(kerfOffsetMm)) : (-std::abs(kerfOffsetMm));
			} else {
				subKerf = 0.0;
			}
			if (std::abs(subKerf) > 1e-12) {
				QPolygonF off = offsetClosedPolygonMiter(mmPoly, subKerf);
				if (!off.isEmpty()) {
					off.push_back(off.first());
					mmPoly = off;
				}
			}
		}
		const QPolygonF simplified = simplifyPolyline(mmPoly, simplifyEps);
		emitPolylineSpindleWithFeed(lines, simplified, rapid, feed, absolute, curMm);
	}
}

} // namespace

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

	// Optional greedy path-order optimization (reduces travel between shapes).
	auto computeEntryExit = [&](const SvgShape *shapePtr, QPointF &entryMm, QPointF &exitMm) {
		entryMm = QPointF(0, 0);
		exitMm = QPointF(0, 0);
		if (!shapePtr) return;
		if (shapePtr->type == SvgShapeType::Image) {
			const QRectF r = shapePtr->rect.normalized();
			const QPointF cLocal = r.center();
			const QPointF cSvg = mapImageLocalToSvgScene(*shapePtr, cLocal);
			const QPointF cMm = svgToMachine(cSvg, vb, s);
			entryMm = cMm;
			exitMm = cMm;
			return;
		}
		QPainterPath scenePath = shapeToScenePath(*shapePtr);
		if (scenePath.isEmpty()) return;
		const QList<QPolygonF> subpaths = pathPolygonsPreferFill(scenePath);
		bool any = false;
		for (const QPolygonF &poly : subpaths) {
			if (poly.isEmpty()) continue;
			QPointF firstMm = svgToMachine(poly.first(), vb, s);
			QPointF lastMm = svgToMachine(poly.last(), vb, s);
			if (!any) {
				entryMm = firstMm;
				any = true;
			}
			exitMm = lastMm;
		}
	};

	auto endpointDist2 = [&](const QPointF &a, const QPointF &b) -> double {
		const double dx = a.x() - b.x();
		const double dy = a.y() - b.y();
		return dx * dx + dy * dy;
	};

	auto edgeCost2 = [&](const SvgShape *aShape, const SvgShape *bShape) -> double {
		// Symmetric edge cost between shapes based on their endpoints.
		// If reversing is allowed, use the closest endpoint-to-endpoint connection.
		QPointF a0, a1, b0, b1;
		computeEntryExit(aShape, a0, a1);
		computeEntryExit(bShape, b0, b1);
		if (!s.optimizeAllowReverse) {
			return endpointDist2(a1, b0);
		}
		double best = endpointDist2(a0, b0);
		best = std::min(best, endpointDist2(a0, b1));
		best = std::min(best, endpointDist2(a1, b0));
		best = std::min(best, endpointDist2(a1, b1));
		return best;
	};

	auto refineTwoOpt = [&](QVector<const SvgShape *> &order) {
		// Standard 2-opt for node ordering (symmetric edge costs). O(n^2) per pass.
		const int n = order.size();
		if (n < 4) return;
		const int maxPasses = 8; // keep it bounded
		for (int pass = 0; pass < maxPasses; ++pass) {
			bool improved = false;
			for (int i = 0; i < n - 3; ++i) {
				for (int k = i + 1; k < n - 1; ++k) {
					const SvgShape *a = order[i];
					const SvgShape *b = order[i + 1];
					const SvgShape *c = order[k];
					const SvgShape *d = order[k + 1];
					const double before = edgeCost2(a, b) + edgeCost2(c, d);
					const double after = edgeCost2(a, c) + edgeCost2(b, d);
					if (after + 1e-9 < before) {
						std::reverse(order.begin() + (i + 1), order.begin() + (k + 1));
						improved = true;
					}
				}
			}
			if (!improved) break;
		}
	};

	struct ShapePlan {
		const SvgShape *shape = nullptr;
		bool reverse = false;
		int nestingLevel = 0; // 0 = outermost, 1 = hole in outer, 2 = island in hole, etc.
	};
	
	// Helper: Convert shape to closed polygons for nesting detection
	auto shapeToPolygons = [&](const SvgShape *sp) -> QVector<QPolygonF> {
		QVector<QPolygonF> result;
		if (!sp) return result;
		
		QPainterPath path = shapeToScenePath(*sp);
		QList<QPolygonF> subpaths = pathPolygonsPreferFill(path);
		for (const QPolygonF &poly : subpaths) {
			if (poly.size() >= 3) {
				result.push_back(poly);
			}
		}
		return result;
	};
	
	// Helper: Detect nesting level for shapes
	auto computeNestingLevels = [&](const QVector<const SvgShape *> &shapes) -> QVector<int> {
		QVector<int> levels(shapes.size(), 0);
		QVector<QVector<QPolygonF>> allPolys(shapes.size());
		
		// Extract all polygons
		for (int i = 0; i < shapes.size(); ++i) {
			allPolys[i] = shapeToPolygons(shapes[i]);
		}
		
		// For each shape, count how many other shapes contain it
		for (int i = 0; i < shapes.size(); ++i) {
			if (allPolys[i].isEmpty()) continue;
			
			// Use first point of first polygon as test point
			QPointF testPt = allPolys[i][0].isEmpty() ? QPointF(0, 0) : allPolys[i][0][0];
			
			int containCount = 0;
			for (int j = 0; j < shapes.size(); ++j) {
				if (i == j) continue;
				for (const QPolygonF &poly : allPolys[j]) {
					if (poly.size() >= 3 && poly.containsPoint(testPt, Qt::OddEvenFill)) {
						containCount++;
						break; // Only count each shape once
					}
				}
			}
			
			levels[i] = containCount;
		}
		
		return levels;
	};
	
	QVector<QVector<ShapePlan>> plansByLayer;
	plansByLayer.resize(layers.size());
	for (int li = 0; li < layers.size(); ++li) {
		plansByLayer[li].reserve(shapesByLayer[li].size());
		
		// Compute nesting levels if inner-before-outer is enabled
		QVector<int> nestingLevels;
		if (s.optimizeInnerBeforeOuter && layers[li].opType == LayerOperationType::Cut) {
			nestingLevels = computeNestingLevels(shapesByLayer[li]);
		}
		
		for (int i = 0; i < shapesByLayer[li].size(); ++i) {
			const SvgShape *sp = shapesByLayer[li][i];
			ShapePlan p;
			p.shape = sp;
			p.reverse = false;
			p.nestingLevel = (nestingLevels.isEmpty()) ? 0 : nestingLevels[i];
			plansByLayer[li].push_back(p);
		}
	}

	auto shouldOptimize = [&]() {
		return s.pathOptimizeMode != PathOptimizeMode::Off;
	};
	auto wantsTwoOpt = [&]() {
		return s.pathOptimizeMode == PathOptimizeMode::GreedyTwoOpt
			|| s.pathOptimizeMode == PathOptimizeMode::MultiStartTwoOpt;
	};

	auto assignDirectionsFromCursor = [&](const QVector<const SvgShape *> &order) {
		QVector<ShapePlan> out;
		out.reserve(order.size());
		QPointF cursor(0, 0);
		for (const SvgShape *sp : order) {
			ShapePlan p;
			p.shape = sp;
			p.reverse = false;
			if (s.optimizeAllowReverse && sp && sp->type != SvgShapeType::Image) {
				QPointF entryMm, exitMm;
				computeEntryExit(sp, entryMm, exitMm);
				const double dEntry = endpointDist2(cursor, entryMm);
				const double dExit = endpointDist2(cursor, exitMm);
				if (dExit + 1e-9 < dEntry) {
					p.reverse = true;
					cursor = entryMm;
				} else {
					cursor = exitMm;
				}
			} else {
				QPointF entryMm, exitMm;
				computeEntryExit(sp, entryMm, exitMm);
				cursor = exitMm;
			}
			out.push_back(p);
		}
		return out;
	};

	auto travelCost = [&](const QVector<ShapePlan> &plan) -> double {
		// Approx travel cost (uses Euclidean distances). Lower is better.
		double total = 0.0;
		QPointF cursor(0, 0);
		for (const auto &p : plan) {
			if (!p.shape) continue;
			QPointF entryMm, exitMm;
			computeEntryExit(p.shape, entryMm, exitMm);
			const QPointF start = p.reverse ? exitMm : entryMm;
			const QPointF end = p.reverse ? entryMm : exitMm;
			total += std::hypot(start.x() - cursor.x(), start.y() - cursor.y());
			cursor = end;
		}
		return total;
	};

	// Calculate optimization statistics
	PathOptimizationStats stats;
	stats.wasOptimized = shouldOptimize();
	
	if (shouldOptimize()) {
		// Calculate baseline travel distance (unoptimized order)
		double baselineTravelMm = 0.0;
		int totalShapes = 0;
		int maxNestingLevel = 0;
		for (int li = 0; li < plansByLayer.size(); ++li) {
			baselineTravelMm += travelCost(plansByLayer[li]);
			totalShapes += plansByLayer[li].size();
			for (const auto &p : plansByLayer[li]) {
				maxNestingLevel = std::max(maxNestingLevel, p.nestingLevel);
			}
		}
		stats.travelDistanceBeforeMm = baselineTravelMm;
		stats.shapeCount = totalShapes;
		stats.nestingLevels = maxNestingLevel + 1;
		
		// Determine optimization method name
		switch (s.pathOptimizeMode) {
			case PathOptimizeMode::Greedy:
				stats.method = "Greedy";
				break;
			case PathOptimizeMode::GreedyTwoOpt:
				stats.method = "Greedy + 2-opt";
				break;
			case PathOptimizeMode::MultiStartTwoOpt:
				stats.method = QString("Multi-start (%1) + 2-opt").arg(s.pathOptimizeMultiStarts);
				break;
			case PathOptimizeMode::ExactTsp:
				stats.method = "Exact TSP";
				break;
			default:
				stats.method = "Unknown";
		}
		if (s.optimizeInnerBeforeOuter && maxNestingLevel > 0) {
			stats.method += " + Inner-first";
		}
		
		for (int li = 0; li < plansByLayer.size(); ++li) {
			// If inner-before-outer is enabled for cut layers, group by nesting level
			bool useNestingPriority = s.optimizeInnerBeforeOuter 
				&& li < layers.size() 
				&& layers[li].opType == LayerOperationType::Cut;
			
			if (useNestingPriority) {
				// Group shapes by nesting level
				QMap<int, QVector<int>> shapesByNesting; // nestingLevel -> indices in plansByLayer[li]
				int maxNesting = 0;
				for (int i = 0; i < plansByLayer[li].size(); ++i) {
					const int level = plansByLayer[li][i].nestingLevel;
					shapesByNesting[level].push_back(i);
					maxNesting = std::max(maxNesting, level);
				}
				
				// Build optimized plan: process highest nesting first (innermost holes)
				QVector<ShapePlan> finalPlan;
				finalPlan.reserve(plansByLayer[li].size());
				QPointF cursor(0, 0);
				
				for (int nestLevel = maxNesting; nestLevel >= 0; --nestLevel) {
					if (!shapesByNesting.contains(nestLevel)) continue;
					
					const QVector<int> &indices = shapesByNesting[nestLevel];
					if (indices.isEmpty()) continue;
					
					// Extract shapes at this nesting level
					QVector<const SvgShape *> levelShapes;
					QVector<int> levelIndices;
					for (int idx : indices) {
						if (plansByLayer[li][idx].shape) {
							levelShapes.push_back(plansByLayer[li][idx].shape);
							levelIndices.push_back(idx);
						}
					}
					
					if (levelShapes.isEmpty()) continue;
					
					// Optimize within this nesting level using greedy nearest-neighbor
					QVector<bool> used(levelShapes.size(), false);
					for (int picked = 0; picked < levelShapes.size(); ++picked) {
						int bestIdx = -1;
						double bestD2 = std::numeric_limits<double>::infinity();
						
						for (int i = 0; i < levelShapes.size(); ++i) {
							if (used[i]) continue;
							QPointF entryMm, exitMm;
							computeEntryExit(levelShapes[i], entryMm, exitMm);
							double d2 = endpointDist2(cursor, entryMm);
							if (s.optimizeAllowReverse && levelShapes[i]->type != SvgShapeType::Image) {
								d2 = std::min(d2, endpointDist2(cursor, exitMm));
							}
							if (d2 < bestD2) {
								bestD2 = d2;
								bestIdx = i;
							}
						}
						
						if (bestIdx < 0) break;
						used[bestIdx] = true;
						
						const SvgShape *sp = levelShapes[bestIdx];
						ShapePlan p;
						p.shape = sp;
						p.nestingLevel = nestLevel;
						p.reverse = false;
						
						if (s.optimizeAllowReverse && sp && sp->type != SvgShapeType::Image) {
							QPointF entryMm, exitMm;
							computeEntryExit(sp, entryMm, exitMm);
							const double dEntry = endpointDist2(cursor, entryMm);
							const double dExit = endpointDist2(cursor, exitMm);
							if (dExit + 1e-9 < dEntry) {
								p.reverse = true;
								cursor = entryMm;
							} else {
								cursor = exitMm;
							}
						} else {
							QPointF entryMm, exitMm;
							computeEntryExit(sp, entryMm, exitMm);
							cursor = exitMm;
						}
						
						finalPlan.push_back(p);
					}
				}
				
				plansByLayer[li] = finalPlan;
				continue; // Skip standard optimization for this layer
			}
			
			// Standard optimization (no nesting priority)
			QVector<const SvgShape *> shapes;
			shapes.reserve(plansByLayer[li].size());
			for (const auto &p : plansByLayer[li]) {
				if (p.shape) shapes.push_back(p.shape);
			}
			if (shapes.isEmpty()) continue;

			auto greedyFromStart = [&](int startIdx) {
				QVector<const SvgShape *> remaining;
				remaining.reserve(shapes.size());
				for (int i = 0; i < shapes.size(); ++i) {
					if (i == startIdx) continue;
					remaining.push_back(shapes[i]);
				}
				QVector<const SvgShape *> order;
				order.reserve(shapes.size());
				order.push_back(shapes[startIdx]);
				QPointF cursor(0, 0);
				// Set cursor after first pick based on direction choice.
				{
					QPointF entryMm, exitMm;
					computeEntryExit(shapes[startIdx], entryMm, exitMm);
					if (s.optimizeAllowReverse && shapes[startIdx]->type != SvgShapeType::Image) {
						cursor = (endpointDist2(cursor, exitMm) + 1e-9 < endpointDist2(cursor, entryMm)) ? entryMm : exitMm;
					} else {
						cursor = exitMm;
					}
				}
				while (!remaining.isEmpty()) {
					int bestIdx = 0;
					double bestD2 = std::numeric_limits<double>::infinity();
					for (int i = 0; i < remaining.size(); ++i) {
						QPointF entryMm, exitMm;
						computeEntryExit(remaining[i], entryMm, exitMm);
						double d2 = endpointDist2(cursor, entryMm);
						if (s.optimizeAllowReverse && remaining[i]->type != SvgShapeType::Image) {
							d2 = std::min(d2, endpointDist2(cursor, exitMm));
						}
						if (d2 < bestD2) {
							bestD2 = d2;
							bestIdx = i;
						}
					}
					const SvgShape *picked = remaining.takeAt(bestIdx);
					order.push_back(picked);
					QPointF entryMm, exitMm;
					computeEntryExit(picked, entryMm, exitMm);
					cursor = exitMm;
				}
				return order;
			};

			QVector<const SvgShape *> bestOrder;
			double bestCost = std::numeric_limits<double>::infinity();

			if (s.pathOptimizeMode == PathOptimizeMode::ExactTsp && shapes.size() <= std::max(4, s.pathOptimizeExactMaxShapes)) {
				// Held-Karp shortest Hamiltonian path from origin node to any end node.
				const int n = shapes.size();
				const int N = n + 1; // include origin as 0
				QVector<QVector<double>> dist;
				dist.resize(N);
				for (int i = 0; i < N; ++i) dist[i].resize(N);
				// origin -> shape
				for (int i = 0; i < n; ++i) {
					QPointF entryMm, exitMm;
					computeEntryExit(shapes[i], entryMm, exitMm);
					dist[0][i + 1] = std::sqrt(std::min(endpointDist2(QPointF(0, 0), entryMm), endpointDist2(QPointF(0, 0), exitMm)));
					dist[i + 1][0] = dist[0][i + 1];
				}
				for (int i = 0; i < n; ++i) {
					dist[i + 1][i + 1] = 0.0;
					for (int j = i + 1; j < n; ++j) {
						const double d = std::sqrt(edgeCost2(shapes[i], shapes[j]));
						dist[i + 1][j + 1] = d;
						dist[j + 1][i + 1] = d;
					}
				}

				const int FULL = (1 << n);
				QVector<QVector<double>> dp(FULL, QVector<double>(n, std::numeric_limits<double>::infinity()));
				QVector<QVector<int>> parent(FULL, QVector<int>(n, -1));
				for (int i = 0; i < n; ++i) {
					dp[1 << i][i] = dist[0][i + 1];
				}
				for (int mask = 1; mask < FULL; ++mask) {
					for (int last = 0; last < n; ++last) {
						if (!(mask & (1 << last))) continue;
						const double curCost = dp[mask][last];
						if (!std::isfinite(curCost)) continue;
						for (int nxt = 0; nxt < n; ++nxt) {
							if (mask & (1 << nxt)) continue;
							const int nmask = mask | (1 << nxt);
							const double cand = curCost + dist[last + 1][nxt + 1];
							if (cand + 1e-12 < dp[nmask][nxt]) {
								dp[nmask][nxt] = cand;
								parent[nmask][nxt] = last;
							}
						}
					}
				}
				int bestLast = 0;
				double best = std::numeric_limits<double>::infinity();
				const int fullMask = FULL - 1;
				for (int last = 0; last < n; ++last) {
					if (dp[fullMask][last] < best) {
						best = dp[fullMask][last];
						bestLast = last;
					}
				}
				QVector<const SvgShape *> order;
				order.reserve(n);
				int mask = fullMask;
				int last = bestLast;
				while (last >= 0) {
					order.push_back(shapes[last]);
					const int prev = parent[mask][last];
					mask &= ~(1 << last);
					last = prev;
				}
				std::reverse(order.begin(), order.end());
				bestOrder = order;
			} else if (s.pathOptimizeMode == PathOptimizeMode::MultiStartTwoOpt) {
				const int n = shapes.size();
				const int tries = std::clamp(s.pathOptimizeMultiStarts, 1, std::min(64, n));
				for (int t = 0; t < tries; ++t) {
					const int startIdx = (t * n) / tries;
					QVector<const SvgShape *> order = greedyFromStart(startIdx);
					if (wantsTwoOpt()) refineTwoOpt(order);
					QVector<ShapePlan> plan = assignDirectionsFromCursor(order);
					const double cost = travelCost(plan);
					if (cost + 1e-9 < bestCost) {
						bestCost = cost;
						bestOrder = order;
					}
				}
			} else {
				// Greedy variants
				bestOrder = greedyFromStart(0);
				if (wantsTwoOpt()) refineTwoOpt(bestOrder);
			}

			// Finalize per-shape direction choices for the selected order.
			plansByLayer[li] = assignDirectionsFromCursor(bestOrder);
		}
	}

	// (2-opt refinement is now handled by pathOptimizeMode)

	// Calculate optimized travel distance
	if (shouldOptimize()) {
		double optimizedTravelMm = 0.0;
		for (int li = 0; li < plansByLayer.size(); ++li) {
			optimizedTravelMm += travelCost(plansByLayer[li]);
		}
		stats.travelDistanceAfterMm = optimizedTravelMm;
		
		// Calculate time saved based on rapid speed
		const double distanceSavedMm = stats.travelDistanceBeforeMm - stats.travelDistanceAfterMm;
		if (distanceSavedMm > 0.0 && s.rapidRateMmPerMin > 0.0) {
			stats.timeSavedSeconds = (distanceSavedMm / s.rapidRateMmPerMin) * 60.0;
		}
	}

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

	for (int li = 0; li < layers.size(); ++li) {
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

	lines.push_back("M5");
	if (absolute) {
		appendMove(lines, curMm, QPointF(0.0, 0.0), s.rapidRateMmPerMin, absolute);
	}
	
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
	out.warnings = warnings.join('\n');
	out.optimizationStats = stats;
	return out;
}

} // namespace laserapp
