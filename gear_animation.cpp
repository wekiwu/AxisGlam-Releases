// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "gear_animation.h"
#include "gear_material.h"
#include <QPainter>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QResizeEvent>
#include <QPolygonF>
#include <algorithm>
#include <cmath>

GearAnimationWidget::GearAnimationWidget(QWidget *parent)
	: QWidget(parent)
	, timer_(new QTimer(this)) {
	setMinimumSize(400, 400);
	setStyleSheet("background-color: #1e1e1e;");
	setFocusPolicy(Qt::StrongFocus);

	connect(timer_, &QTimer::timeout, this, &GearAnimationWidget::updateFrame);
	
	// Default configuration
	gearA_.type = GearType::External;
	gearA_.teeth = 30;
	gearA_.moduleMm = 2.0;
	gearA_.pressureAngleDeg = 20.0;
	gearA_.posX = -40;
	gearA_.posY = 0;

	gearB_.type = GearType::External;
	gearB_.teeth = 20;
	gearB_.moduleMm = 2.0;
	gearB_.pressureAngleDeg = 20.0;
	gearB_.posX = 40;
	gearB_.posY = 0;

	calculateGearGeometry();
}

GearAnimationWidget::~GearAnimationWidget() {
	// timer_ is owned by this widget via Qt parent relationship
}

void GearAnimationWidget::setGearA(const GearConfig &config) {
	hasMechanism_ = false;
	gearA_ = config;
	calculateGearGeometry();
	update();
}

void GearAnimationWidget::setGearB(const GearConfig &config) {
	hasMechanism_ = false;
	gearB_ = config;
	calculateGearGeometry();
	update();
}

void GearAnimationWidget::setGearC(const GearConfig &config) {
	hasMechanism_ = false;
	gearC_ = config;
	hasGearC_ = (gearC_.teeth > 0);
	calculateGearGeometry();
	update();
}

void GearAnimationWidget::clearGearC() {
	hasGearC_ = false;
	gearC_ = GearConfig{};
	dataC_ = InternalGearData{};
	calculateGearGeometry();
	update();
}

void GearAnimationWidget::setPlanetCount(int count) {
	planetCount_ = std::clamp(count, 1, 12);
	update();
}

void GearAnimationWidget::setPlanetaryLockMode(PlanetaryLock mode) {
	planetaryLock_ = mode;
	update();
}

void GearAnimationWidget::setGearTrainConfig(const GearTrainConfig &config) {
	hasMechanism_ = false;
	gearTrain_ = config;
	hasGearTrain_ = true;

	trainData1_ = generateGearProfile(gearTrain_.gear1);
	trainData2_ = generateGearProfile(gearTrain_.gear2);
	if (gearTrain_.gear3.teeth > 0) {
		trainData3_ = generateGearProfile(gearTrain_.gear3);
	} else {
		trainData3_ = InternalGearData{};
	}
	if (gearTrain_.gear4.teeth > 0) {
		trainData4_ = generateGearProfile(gearTrain_.gear4);
	} else {
		trainData4_ = InternalGearData{};
	}

	trainBranchData_.clear();
	trainBranchData_.reserve(gearTrain_.branches.size());
	for (const auto &b : gearTrain_.branches) {
		if (b.driven.teeth > 0) {
			trainBranchData_.push_back(generateGearProfile(b.driven));
		} else {
			trainBranchData_.push_back(InternalGearData{});
		}
	}

	calculateContactPoints();
	fitViewToGears();
	update();
}

void GearAnimationWidget::clearGearTrainConfig() {
	hasGearTrain_ = false;
	gearTrain_ = GearTrainConfig{};
	trainData1_ = InternalGearData{};
	trainData2_ = InternalGearData{};
	trainData3_ = InternalGearData{};
	trainData4_ = InternalGearData{};
	trainBranchData_.clear();
	calculateContactPoints();
	fitViewToGears();
	update();
}

void GearAnimationWidget::setMechanismConfig(const MechanismConfig &config) {
	mechanism_ = config;
	hasMechanism_ = true;

	const int n = mechanism_.nodes.size();
	mechanismData_.clear();
	mechanismCenters_.clear();
	mechanismOmegaScale_.clear();
	mechanismData_.reserve(n);
	mechanismCenters_.resize(n);
	mechanismOmegaScale_.resize(n);

	for (int i = 0; i < n; ++i) {
		const auto &node = mechanism_.nodes[i];
		switch (node.type) {
		case MechanismConfig::NodeType::Pulley:
			mechanismData_.push_back(generatePulleyProfile(node.gear));
			break;
		case MechanismConfig::NodeType::Ratchet:
			mechanismData_.push_back(generateRatchetProfile(node.gear));
			break;
		case MechanismConfig::NodeType::Rack:
		case MechanismConfig::NodeType::Gear:
		default:
			mechanismData_.push_back(generateGearProfile(node.gear));
			break;
		}
		mechanismCenters_[i] = QPointF(node.x, node.y);
		mechanismOmegaScale_[i] = 0.0;
	}

	auto nodePitchRadius = [&](int idx) -> double {
		if (idx < 0 || idx >= n) return 0.0;
		const auto &nd = mechanism_.nodes[idx];
		if (nd.type == MechanismConfig::NodeType::Rack) return 0.0;
		const int z = std::max(1, nd.gear.teeth);
		return 0.5 * nd.gear.moduleMm * double(z);
	};

	// Auto-layout (MVP): BFS from drive node, placing "to" around "from" using edge angle.
	const int drive = std::clamp(mechanism_.driveNode, 0, std::max(0, n - 1));
	if (n > 0 && mechanism_.autoLayout) {
		QVector<char> visited(n, 0);
		QVector<int> queue;
		queue.reserve(n);
		visited[drive] = 1;
		queue.push_back(drive);
		if (!mechanism_.nodes[drive].lockPosition) {
			mechanismCenters_[drive] = QPointF(0.0, 0.0);
		}
		for (int qi = 0; qi < queue.size(); ++qi) {
			const int from = queue[qi];
			const double rpFrom = nodePitchRadius(from);
			for (const auto &e : mechanism_.edges) {
				if (e.from != from) continue;
				const int to = std::clamp(e.to, 0, n - 1);
				if (to == from) continue;
				if (visited[to]) continue;
				if (mechanism_.nodes[to].lockPosition) {
					visited[to] = 1;
					queue.push_back(to);
					continue;
				}

				const double rpTo = nodePitchRadius(to);
				double dist = rpFrom + rpTo;
				if (e.type == MechanismConfig::EdgeType::InternalMesh) {
					dist = std::abs(rpFrom - rpTo);
				} else if (e.type == MechanismConfig::EdgeType::RigidCouple || e.type == MechanismConfig::EdgeType::OneWayCouple) {
					dist = 0.0;
				}
				const double a = e.angleDeg * (M_PI / 180.0);
				mechanismCenters_[to] = mechanismCenters_[from] + QPointF(dist * std::cos(a), dist * std::sin(a));
				visited[to] = 1;
				queue.push_back(to);
			}
		}
	}

	// Kinematics (MVP): propagate omega scale from drive node; ignore cycles.
	if (n > 0) {
		QVector<char> visited(n, 0);
		QVector<int> queue;
		queue.reserve(n);
		mechanismOmegaScale_[drive] = 1.0;
		visited[drive] = 1;
		queue.push_back(drive);
		for (int qi = 0; qi < queue.size(); ++qi) {
			const int from = queue[qi];
			const auto &fromNode = mechanism_.nodes[from];
			const int zFrom = std::max(1, fromNode.gear.teeth);
			for (const auto &e : mechanism_.edges) {
				// propagate both directions for convenience (except for one-way)
				int a = e.from;
				int b = e.to;
				if (e.type == MechanismConfig::EdgeType::OneWayCouple) {
					if (from != e.from) continue;
					a = e.from;
					b = e.to;
				} else {
					if (a != from) {
						if (b != from) continue;
						std::swap(a, b);
					}
				}
				const int to = std::clamp(b, 0, n - 1);
				if (to == from) continue;
				if (visited[to]) continue;
				const auto &toNode = mechanism_.nodes[to];
				const int zTo = std::max(1, toNode.gear.teeth);
				double rel = 1.0;
				switch (e.type) {
				case MechanismConfig::EdgeType::ExternalMesh:
					rel = -double(zFrom) / double(zTo);
					break;
				case MechanismConfig::EdgeType::InternalMesh:
					rel = double(zFrom) / double(zTo);
					break;
				case MechanismConfig::EdgeType::RigidCouple:
					rel = 1.0;
					break;
				case MechanismConfig::EdgeType::Belt:
					rel = double(zFrom) / double(zTo);
					break;
				case MechanismConfig::EdgeType::OneWayCouple:
					rel = 1.0;
					break;
				case MechanismConfig::EdgeType::RackPinion:
				default:
					rel = 0.0;
					break;
				}
				mechanismOmegaScale_[to] = mechanismOmegaScale_[from] * rel;
				visited[to] = 1;
				queue.push_back(to);
			}
		}
	}

	calculateContactPoints();
	fitViewToGears();
	update();
}

void GearAnimationWidget::clearMechanismConfig() {
	hasMechanism_ = false;
	mechanism_ = MechanismConfig{};
	mechanismData_.clear();
	mechanismCenters_.clear();
	mechanismOmegaScale_.clear();
	calculateContactPoints();
	fitViewToGears();
	update();
}

void GearAnimationWidget::startAnimation() {
	if (!timer_->isActive()) {
		timer_->start(30);  // ~33 FPS
	}
}

void GearAnimationWidget::stopAnimation() {
	timer_->stop();
}

void GearAnimationWidget::setAnimationSpeed(double rpm) {
	animationSpeedRpm_ = rpm;
}

void GearAnimationWidget::setFrame(int frameNumber) {
	currentFrame_ = frameNumber;
	update();
}

void GearAnimationWidget::setShowPitchCircles(bool show) {
	showPitchCircles_ = show;
	update();
}

void GearAnimationWidget::setShowBaseCircles(bool show) {
	showBaseCircles_ = show;
	update();
}

void GearAnimationWidget::setShowTrueInvolutes(bool show) {
	showTrueInvolutes_ = show;
	update();
}

void GearAnimationWidget::setShowVelocityVectors(bool show) {
	showVelocityVectors_ = show;
	update();
}

void GearAnimationWidget::setShowContactPoints(bool show) {
	showContactPoints_ = show;
	update();
}

void GearAnimationWidget::setShowCenterMarkers(bool show) {
	showCenterMarkers_ = show;
	update();
}

void GearAnimationWidget::calculateGearGeometry() {
	dataA_ = generateGearProfile(gearA_);
	dataB_ = generateGearProfile(gearB_);
	if (hasGearC_) {
		dataC_ = generateGearProfile(gearC_);
	}
	gearRatio_ = calculateGearRatio();
	
	// Position gears so their pitch circles touch (only for external-external and internal-external)
	double rpA = 0.5 * gearA_.moduleMm * gearA_.teeth;
	double rpB = 0.5 * gearB_.moduleMm * gearB_.teeth;
	if (gearA_.type == GearType::External && gearB_.type == GearType::External) {
		gearA_.posX = -rpA;
		gearA_.posY = 0;
		gearB_.posX = rpB;
		gearB_.posY = 0;
	} else if (gearA_.type == GearType::Internal && gearB_.type == GearType::External && !hasGearC_) {
		gearA_.posX = 0.0;
		gearA_.posY = 0.0;
		gearB_.posX = rpA - rpB;
		gearB_.posY = 0.0;
	} else if (gearA_.type == GearType::Internal && gearB_.type == GearType::External && hasGearC_) {
		gearA_.posX = 0.0;
		gearA_.posY = 0.0;
		gearC_.posX = 0.0;
		gearC_.posY = 0.0;
		const double rpC = 0.5 * gearC_.moduleMm * gearC_.teeth;
		gearB_.posX = rpC + rpB;
		gearB_.posY = 0.0;
	} else if (gearA_.type == GearType::External && gearB_.type == GearType::Rack) {
		gearA_.posX = 0.0;
		gearA_.posY = 0.0;
		gearB_.posX = 0.0;
		gearB_.posY = -rpA;
	}
	
	fitViewToGears();
	calculateContactPoints();
}

// Helper: involute function inv(alpha) = tan(alpha) - alpha
static double involuteInv(double aRad) {
	return std::tan(aRad) - aRad;
}

// Helper: calculate theta angle at a given radius along the involute
static double thetaAtRadius(double r, double rb, double thetaPitchHalf, double invAtPitch) {
	if (r <= rb + 1e-9) {
		return thetaPitchHalf + invAtPitch;
	}
	const double c = std::clamp(rb / r, 0.0, 1.0);
	const double ar = std::acos(c);
	const double invr = involuteInv(ar);
	return thetaPitchHalf + (invAtPitch - invr);
}

// Helper: convert polar coordinates to cartesian
static QPointF polarPoint(double r, double anglerad) {
	return QPointF(r * std::cos(anglerad), r * std::sin(anglerad));
}

static double halfPitchDeg(int teeth) {
	teeth = std::max(1, teeth);
	return 180.0 / double(teeth);
}

static QPainterPath makeDBorePath(double boreDiameterMm, double flatOffsetMm) {
	QPainterPath p;
	const double r = std::max(0.0, 0.5 * boreDiameterMm);
	if (r <= 1e-6) return p;
	double d = flatOffsetMm;
	if (d <= 1e-9) {
		d = 0.85 * r;
	}
	d = std::clamp(d, 0.0, r - 1e-6);
	const double y = std::sqrt(std::max(0.0, r * r - d * d));
	const double theta = std::acos(std::clamp(d / std::max(r, 1e-9), 0.0, 1.0));
	const double startDeg = theta * (180.0 / M_PI);
	const double sweepDeg = 360.0 - 2.0 * startDeg;
	const QRectF rect(-r, -r, 2.0 * r, 2.0 * r);
	p.setFillRule(Qt::WindingFill);
	p.moveTo(d, y);
	p.arcTo(rect, startDeg, sweepDeg);
	p.closeSubpath();
	return p;
}

GearAnimationWidget::InternalGearData GearAnimationWidget::generateGearProfile(const GearConfig &config) {
	InternalGearData data;
	
	const int teeth = std::clamp(config.teeth, 6, 600);
	const double moduleMm = std::max(0.01, config.moduleMm);
	const double alpha = std::clamp(config.pressureAngleDeg, 5.0, 35.0) * (M_PI / 180.0);
	const double pitch = M_PI * moduleMm;
	const double rp = 0.5 * moduleMm * double(teeth);

	if (config.type == GearType::Rack) {
		const int pitches = std::max(4, teeth);
		const double rackLen = double(pitches) * pitch;
		const double add = moduleMm;
		const double ded = 1.25 * moduleMm;
		const double baseY = -std::max(ded + 0.1, config.rackHeightMm);
		const double tipY = add;
		const double x0 = -0.5 * rackLen;
		const double x1 = 0.5 * rackLen;

		QPainterPath rack;
		double x = x0;
		rack.moveTo(QPointF(x0, baseY));
		rack.lineTo(QPointF(x0, -ded));
		for (int i = 0; i < pitches; ++i) {
			rack.lineTo(QPointF(x + 0.25 * pitch, -ded));
			rack.lineTo(QPointF(x + 0.25 * pitch, tipY));
			rack.lineTo(QPointF(x + 0.75 * pitch, tipY));
			rack.lineTo(QPointF(x + 0.75 * pitch, -ded));
			rack.lineTo(QPointF(x + 1.0 * pitch, -ded));
			x += pitch;
		}
		rack.lineTo(QPointF(x1, -ded));
		rack.lineTo(QPointF(x1, baseY));
		rack.closeSubpath();

		data.profile = rack;
		data.points = {};
		data.tipRadius = add;
		data.rootRadius = ded;
		data.baseRadius = 0.0;
		return data;
	}

	// Calculate basic radii
	// Pitch radius
	const double rb = rp * std::cos(alpha);            // Base radius
	const double ra = rp + moduleMm;                   // Outer radius (addendum)
	const double rf = std::max(0.1, rp - 1.25 * moduleMm);  // Root radius (dedendum)

	data.baseRadius = rb;
	data.tipRadius = ra;
	data.rootRadius = rf;

	// Calculate involute angles
	const double invAtPitch = involuteInv(alpha);
	// Half tooth thickness angle at pitch circle
	const double thetaPitchHalf = M_PI / double(2 * teeth);
	
	const double rStart = std::max(rb, rf);
	const double thetaStart = thetaAtRadius(rStart, rb, thetaPitchHalf, invAtPitch);
	const double thetaTip = thetaAtRadius(ra, rb, thetaPitchHalf, invAtPitch);
	
	// Generate complete gear outline with all teeth
	const int flankSteps = 14;
	const int tipArcSteps = 6;
	const int rootArcSteps = 6;
	
	const double step = 2.0 * M_PI / double(teeth);
	
	QVector<QPointF> outlinePts;
	outlinePts.reserve(teeth * (2 * flankSteps + tipArcSteps + rootArcSteps + 4));
	
	for (int ti = 0; ti < teeth; ++ti) {
		const double baseAng = step * double(ti);
		
		// Right flank (root -> tip)
		for (int i = 0; i <= flankSteps; ++i) {
			const double u = double(i) / double(flankSteps);
			const double r = rStart + (ra - rStart) * u;
			const double th = thetaAtRadius(r, rb, thetaPitchHalf, invAtPitch);
			outlinePts.push_back(polarPoint(r, baseAng + th));
		}
		
		// Tip arc (right tip -> left tip) along outer circle
		for (int i = 1; i < tipArcSteps; ++i) {
			const double u = double(i) / double(tipArcSteps);
			const double angStart = baseAng + thetaTip;
			const double angEnd = baseAng - thetaTip;
			const double ang = angStart + (angEnd - angStart) * u;
			outlinePts.push_back(polarPoint(ra, ang));
		}
		
		// Left flank (tip -> root)
		for (int i = flankSteps; i >= 0; --i) {
			const double u = double(i) / double(flankSteps);
			const double r = rStart + (ra - rStart) * u;
			const double th = thetaAtRadius(r, rb, thetaPitchHalf, invAtPitch);
			outlinePts.push_back(polarPoint(r, baseAng - th));
		}
		
		// Root arc (this tooth left root -> next tooth right root) along root circle
		if (rf > 0.11) {
			const double a0 = baseAng - thetaStart;
			const double a1 = (baseAng + step) + thetaStart;
			// Ensure a solid connection down to the root circle
			if (rf + 1e-6 < rStart) {
				outlinePts.push_back(polarPoint(rf, a0));
			}
			for (int i = 1; i < rootArcSteps; ++i) {
				const double u = double(i) / double(rootArcSteps);
				const double ang = a0 + (a1 - a0) * u;
				outlinePts.push_back(polarPoint(rf, ang));
			}
			outlinePts.push_back(polarPoint(rf, a1));
		}
	}
	
	// Store points and create profile path
	if (config.type == GearType::Internal) {
		QVector<QPointF> internalPts;
		internalPts.reserve(outlinePts.size());
		for (const auto &pt : outlinePts) {
			const double r = std::hypot(pt.x(), pt.y());
			const double ang = std::atan2(pt.y(), pt.x());
			const double rInv = std::max(0.1, 2.0 * rp - r);
			internalPts.push_back(polarPoint(rInv, ang));
		}
		data.points = internalPts;
		data.tipRadius = std::max(0.1, rp - moduleMm);
		data.rootRadius = rp + 1.25 * moduleMm;
		data.baseRadius = rb;
		if (!internalPts.isEmpty()) {
			data.profile.moveTo(internalPts.first());
			for (int i = 1; i < internalPts.size(); ++i) {
				data.profile.lineTo(internalPts[i]);
			}
			data.profile.closeSubpath();
		}
		return data;
	}

	data.points = outlinePts;
	if (!outlinePts.isEmpty()) {
		data.profile.moveTo(outlinePts.first());
		for (int i = 1; i < outlinePts.size(); ++i) {
			data.profile.lineTo(outlinePts[i]);
		}
		data.profile.closeSubpath();
	}

	return data;
}

GearAnimationWidget::InternalGearData GearAnimationWidget::generatePulleyProfile(const GearConfig &config) {
	InternalGearData data;
	const int teeth = std::clamp(config.teeth, 1, 600);
	const double moduleMm = std::max(0.01, config.moduleMm);
	const double rp = 0.5 * moduleMm * double(teeth);
	const double rOuter = std::max(0.5, rp);
	const int steps = 96;
	QVector<QPointF> pts;
	pts.reserve(steps);
	for (int i = 0; i < steps; ++i) {
		const double a = (2.0 * M_PI) * (double(i) / double(steps));
		pts.push_back(polarPoint(rOuter, a));
	}
	data.points = pts;
	if (!pts.isEmpty()) {
		data.profile.moveTo(pts.first());
		for (int i = 1; i < pts.size(); ++i) data.profile.lineTo(pts[i]);
		data.profile.closeSubpath();
	}
	data.baseRadius = rOuter;
	data.tipRadius = rOuter;
	data.rootRadius = rOuter;
	return data;
}

GearAnimationWidget::InternalGearData GearAnimationWidget::generateRatchetProfile(const GearConfig &config) {
	InternalGearData data;
	const int teeth = std::clamp(config.teeth, 6, 120);
	const double moduleMm = std::max(0.01, config.moduleMm);
	const double rp = 0.5 * moduleMm * double(teeth);
	const double ra = rp + 0.9 * moduleMm;
	const double rf = std::max(0.5, rp - 1.2 * moduleMm);
	const double step = (2.0 * M_PI) / double(teeth);

	QVector<QPointF> pts;
	pts.reserve(teeth * 3);
	for (int ti = 0; ti < teeth; ++ti) {
		const double baseAng = step * double(ti);
		// Asymmetric tooth: steep drop on trailing edge.
		const double aRoot0 = baseAng;
		const double aTip = baseAng + 0.22 * step;
		const double aRoot1 = baseAng + 0.92 * step;
		pts.push_back(polarPoint(rf, aRoot0));
		pts.push_back(polarPoint(ra, aTip));
		pts.push_back(polarPoint(rf, aRoot1));
	}

	data.points = pts;
	if (!pts.isEmpty()) {
		data.profile.moveTo(pts.first());
		for (int i = 1; i < pts.size(); ++i) data.profile.lineTo(pts[i]);
		data.profile.closeSubpath();
	}
	data.baseRadius = rp;
	data.tipRadius = ra;
	data.rootRadius = rf;
	return data;
}

double GearAnimationWidget::calculateGearRatio() {
	if (gearB_.teeth <= 0 || gearA_.teeth <= 0) return 1.0;
	
	return double(gearA_.teeth) / double(gearB_.teeth);
}

void GearAnimationWidget::updateFrame() {
	// Each frame is ~30ms, so frames per revolution = (60s / rpm) / 0.03s
	const double rpm = std::max(0.01, animationSpeedRpm_);
	const double framesPerRevolution = (60.0 * 1000.0 / 30.0) / rpm;
	currentFrame_++;
	if (currentFrame_ >= int(framesPerRevolution)) {
		currentFrame_ = 0;
	}
	update();
}

void GearAnimationWidget::paintEvent(QPaintEvent *event) {
	QPainter painter(this);
	painter.setRenderHint(QPainter::Antialiasing);
	
	// Draw background
	painter.fillRect(rect(), QColor("#1e1e1e"));

	// Calculate rotations based on current frame
	const double rpm = std::max(0.01, animationSpeedRpm_);
	const double framesPerRevolution = (60.0 * 1000.0 / 30.0) / rpm;
	double rotationDegPerFrame = 360.0 / framesPerRevolution;
	double rotA = rotationDegPerFrame * currentFrame_;
	const double ratio = gearRatio_;
	int direction = 1;
	if (gearA_.type == GearType::External && gearB_.type == GearType::External) {
		direction = -1;
	} else if (gearA_.type == GearType::Internal && gearB_.type == GearType::External) {
		direction = 1;
	}
	if (gearB_.type == GearType::Rack) {
		direction = 0;
	}
	double rotB = (direction == 0) ? 0.0 : (rotA * ratio * double(direction));
	if (gearA_.type == GearType::Internal && gearB_.type == GearType::External && !hasGearC_) {
		rotA = 0.0;
		rotB = rotationDegPerFrame * currentFrame_;
	}
	if (gearB_.type == GearType::Rack) {
		rotA += 180.0 / std::max(1, gearA_.teeth);
	}

	// Static mesh phase offset so teeth consistently align at the line of centers
	if (gearA_.type == GearType::External && gearB_.type == GearType::External) {
		rotB += 180.0 - (180.0 / std::max(1, gearB_.teeth));
	} else if (gearA_.type == GearType::Internal && gearB_.type == GearType::External) {
		rotB += (180.0 / std::max(1, gearB_.teeth));
	}

	// Save painter state
	painter.save();
	painter.translate(width() / 2.0, height() / 2.0);
	painter.scale(zoomLevel_, zoomLevel_);
	painter.translate(panOffset_.x(), panOffset_.y());

	// Draw gears
	if (hasMechanism_ && !mechanism_.nodes.isEmpty() && mechanism_.nodes.size() == mechanismData_.size()) {
		// Draw constraint edges first
		QPen meshPen(QColor("#3a4452"), 1.0, Qt::DashLine);
		meshPen.setCosmetic(true);
		QPen internalPen(QColor("#a37f2b"), 1.0, Qt::DashLine);
		internalPen.setCosmetic(true);
		QPen rigidPen(QColor("#7d8590"), 1.2);
		rigidPen.setCosmetic(true);
		QPen beltPen(QColor("#2ea043"), 1.6);
		beltPen.setCosmetic(true);
		QPen oneWayPen(QColor("#f85149"), 1.6);
		oneWayPen.setCosmetic(true);

		const int mechMaxIndex = std::max(0, int(mechanismCenters_.size()) - 1);
		auto clampIndex = [mechMaxIndex](int v) {
			if (v < 0) return 0;
			if (v > mechMaxIndex) return mechMaxIndex;
			return v;
		};
		for (const auto &e : mechanism_.edges) {
			const int a = clampIndex(e.from);
			const int b = clampIndex(e.to);
			if (a == b) continue;
			const QPointF ca = mechanismCenters_[a];
			const QPointF cb = mechanismCenters_[b];
			switch (e.type) {
			case MechanismConfig::EdgeType::ExternalMesh:
				painter.setPen(meshPen);
				painter.drawLine(ca, cb);
				break;
			case MechanismConfig::EdgeType::InternalMesh:
				painter.setPen(internalPen);
				painter.drawLine(ca, cb);
				break;
			case MechanismConfig::EdgeType::RigidCouple:
				painter.setPen(rigidPen);
				painter.drawEllipse(ca, 3.0, 3.0);
				break;
			case MechanismConfig::EdgeType::Belt:
				painter.setPen(beltPen);
				painter.drawLine(ca, cb);
				break;
			case MechanismConfig::EdgeType::OneWayCouple:
			{
				painter.setPen(oneWayPen);
				painter.drawLine(ca, cb);
				// simple arrow head at 'to'
				QPointF d = cb - ca;
				const double len = std::hypot(d.x(), d.y());
				if (len > 1e-6) {
					d /= len;
					const QPointF n(-d.y(), d.x());
					const QPointF tip = cb;
					const QPointF p1 = tip - d * 8.0 + n * 4.0;
					const QPointF p2 = tip - d * 8.0 - n * 4.0;
					QPainterPath arrow;
					arrow.moveTo(tip);
					arrow.lineTo(p1);
					arrow.lineTo(p2);
					arrow.closeSubpath();
					painter.fillPath(arrow, oneWayPen.color());
				}
				break;
			}
			case MechanismConfig::EdgeType::RackPinion:
			default:
				painter.setPen(meshPen);
				painter.drawLine(ca, cb);
				break;
			}
		}

		const double inputDeg = rotationDegPerFrame * currentFrame_;
		for (int i = 0; i < mechanism_.nodes.size(); ++i) {
			GearConfig cfg = mechanism_.nodes[i].gear;
			cfg.posX = mechanismCenters_[i].x();
			cfg.posY = mechanismCenters_[i].y();
			QColor fill("#2a3038");
			QColor edge("#79c0ff");
			switch (mechanism_.nodes[i].type) {
			case MechanismConfig::NodeType::Pulley:
				edge = QColor("#2ea043");
				fill = QColor("#1f2a22");
				break;
			case MechanismConfig::NodeType::Ratchet:
				edge = QColor("#f85149");
				fill = QColor("#2b1f22");
				break;
			case MechanismConfig::NodeType::Rack:
				edge = QColor("#d29922");
				break;
			case MechanismConfig::NodeType::Gear:
			default:
				if (cfg.type == GearType::Internal) {
					edge = QColor("#e3b341");
				}
				break;
			}
			const double theta = inputDeg * ((i < mechanismOmegaScale_.size()) ? mechanismOmegaScale_[i] : 0.0);
			drawGear(&painter, cfg, mechanismData_[i], theta, &fill, &edge);
		}
	} else if (hasGearTrain_) {
		// Gear train layout: compound shaft at origin.
		// stage1: gear1 meshes gear2; stage2 (optional): gear3 meshes gear4.
		const auto &g1 = gearTrain_.gear1;
		const auto &g2 = gearTrain_.gear2;
		const auto &g3 = gearTrain_.gear3;
		const auto &g4 = gearTrain_.gear4;
		const bool twoStage = (g3.teeth > 0 && g4.teeth > 0);
		const int z1 = std::max(1, g1.teeth);
		const int z2 = std::max(1, g2.teeth);
		const int z3 = std::max(1, g3.teeth);
		const int z4 = std::max(1, g4.teeth);
		const double rp1 = 0.5 * g1.moduleMm * double(z1);
		const double rp2 = 0.5 * g2.moduleMm * double(z2);
		const double rp3 = twoStage ? (0.5 * g3.moduleMm * double(z3)) : 0.0;
		const double rp4 = twoStage ? (0.5 * g4.moduleMm * double(z4)) : 0.0;
		const QPointF shaftCenter(0.0, 0.0);
		const double stage2Y = gearTrain_.stage2OffsetYmm;
		const QPointF c1(-(rp1 + rp2), 0.0);
		const QPointF c2 = shaftCenter;
		const QPointF c3(shaftCenter.x(), shaftCenter.y() + stage2Y);
		const QPointF c4((rp3 + rp4), stage2Y);

		if (twoStage && std::abs(stage2Y) > 1e-6) {
			QPen linkPen(QColor("#3a4452"), 1.0, Qt::DashLine);
			linkPen.setCosmetic(true);
			painter.setPen(linkPen);
			painter.drawLine(QPointF(0.0, 0.0), QPointF(0.0, stage2Y));
		}

		const double inputDeg = rotationDegPerFrame * currentFrame_;
		const double const12 = 180.0 - (180.0 / double(z2));
		const double theta1 = inputDeg;
		const double theta2 = -(theta1) * (double(z1) / double(z2)) + const12;
		const double theta3 = theta2;
		const double theta4 = twoStage
			? (-(theta3) * (double(z3) / double(z4)) + (180.0 - (180.0 / double(z4))))
			: 0.0;

		GearConfig cg1 = g1;
		GearConfig cg2 = g2;
		cg1.posX = c1.x();
		cg1.posY = c1.y();
		cg2.posX = c2.x();
		cg2.posY = c2.y();
		QColor fill1("#2a3038"), edge1("#d29922");
		QColor fill2("#222831"), edge2("#79c0ff");
		drawGear(&painter, cg1, trainData1_, theta1, &fill1, &edge1);
		drawGear(&painter, cg2, trainData2_, theta2, &fill2, &edge2);

		if (twoStage) {
			GearConfig cg3 = g3;
			GearConfig cg4 = g4;
			cg3.posX = c3.x();
			cg3.posY = c3.y();
			cg4.posX = c4.x();
			cg4.posY = c4.y();
			// Gear3 shares shaft with gear2, so it uses theta3.
			QColor fill3("#1f2a33"), edge3("#a5d6ff");
			QColor fill4("#2a3038"), edge4("#e3b341");
			drawGear(&painter, cg3, trainData3_, theta3, &fill3, &edge3);
			drawGear(&painter, cg4, trainData4_, theta4, &fill4, &edge4);
		}

		// Branch outputs (each is a driven gear meshing with its source gear)
		for (int bi = 0; bi < gearTrain_.branches.size() && bi < trainBranchData_.size(); ++bi) {
			const auto &b = gearTrain_.branches[bi];
			if (b.driven.teeth <= 0) continue;
			const auto &bd = trainBranchData_[bi];

			QPointF sourceCenter;
			int zSource = 1;
			double thetaSource = 0.0;
			switch (b.source) {
			case GearTrainConfig::Branch::SourceGear::G1:
				sourceCenter = c1;
				zSource = z1;
				thetaSource = theta1;
				break;
			case GearTrainConfig::Branch::SourceGear::G2:
				sourceCenter = c2;
				zSource = z2;
				thetaSource = theta2;
				break;
			case GearTrainConfig::Branch::SourceGear::G3:
				sourceCenter = c3;
				zSource = z3;
				thetaSource = theta3;
				break;
			case GearTrainConfig::Branch::SourceGear::G4:
			default:
				sourceCenter = twoStage ? c4 : c2;
				zSource = twoStage ? z4 : z2;
				thetaSource = twoStage ? theta4 : theta2;
				break;
			}
			const int zDriven = std::max(1, b.driven.teeth);
			const double rpSrc = 0.5 * b.driven.moduleMm * double(zSource);
			const double rpDrv = 0.5 * b.driven.moduleMm * double(zDriven);
			const double aRad = b.angleDeg * (M_PI / 180.0);
			const QPointF drivenCenter = sourceCenter + QPointF((rpSrc + rpDrv) * std::cos(aRad), (rpSrc + rpDrv) * std::sin(aRad));

			const double drivenConst = 180.0 - (180.0 / double(zDriven));
			const double thetaDriven = -(thetaSource) * (double(zSource) / double(zDriven)) + drivenConst;
			GearConfig cg = b.driven;
			cg.posX = drivenCenter.x();
			cg.posY = drivenCenter.y();
			QColor bFill("#2a3038"), bEdge("#ffa657");
			drawGear(&painter, cg, bd, thetaDriven, &bFill, &bEdge);
		}
	} else if (hasGearC_ && gearA_.type == GearType::Internal && gearC_.type == GearType::External) {
		const double rpSun = 0.5 * gearC_.moduleMm * gearC_.teeth;
		const double rpPlanet = 0.5 * gearB_.moduleMm * gearB_.teeth;
		const int ringTeeth = std::max(1, gearA_.teeth);
		const int sunTeeth = std::max(1, gearC_.teeth);
		const int planetTeeth = std::max(1, gearB_.teeth);
		const int count = std::max(1, planetCount_);

		const double inputAngle = rotationDegPerFrame * currentFrame_;
		const double ringTeethD = std::max(1.0, double(ringTeeth));
		const double sunTeethD = std::max(1.0, double(sunTeeth));
		const double planetTeethD = std::max(1.0, double(planetTeeth));

		double omegaSun = 0.0;
		double omegaRing = 0.0;
		double omegaCarrier = 0.0;
		switch (planetaryLock_) {
		case PlanetaryLock::RingFixed:
			omegaSun = inputAngle;
			omegaRing = 0.0;
			omegaCarrier = inputAngle * (sunTeethD / (sunTeethD + ringTeethD));
			break;
		case PlanetaryLock::SunFixed:
			omegaSun = 0.0;
			omegaRing = inputAngle;
			omegaCarrier = inputAngle * (ringTeethD / (sunTeethD + ringTeethD));
			break;
		case PlanetaryLock::CarrierFixed:
		default:
			omegaCarrier = 0.0;
			omegaSun = inputAngle;
			omegaRing = -inputAngle * (sunTeethD / ringTeethD);
			break;
		}

		const double omegaPlanet = omegaCarrier - (omegaSun - omegaCarrier) * (sunTeethD / planetTeethD);

		// Phase alignment to match generator preview.
		const double sunPhase = -halfPitchDeg(sunTeeth);
		const double ringPhase = -halfPitchDeg(ringTeeth);

		drawGear(&painter, gearA_, dataA_, ringPhase + omegaRing);
		drawGear(&painter, gearC_, dataC_, sunPhase + omegaSun);

		for (int i = 0; i < count; ++i) {
			const double a = (2.0 * M_PI) * (double(i) / double(count));
			const double aDeg = a * (180.0 / M_PI);
			const double carrierDeg = omegaCarrier + aDeg;
			const double carrierRad = carrierDeg * (M_PI / 180.0);
			const QPointF planetPos((rpSun + rpPlanet) * std::cos(carrierRad), (rpSun + rpPlanet) * std::sin(carrierRad));

			GearConfig planetCfg = gearB_;
			planetCfg.posX = planetPos.x();
			planetCfg.posY = planetPos.y();
			const double planetPhase = aDeg + 180.0;
			drawGear(&painter, planetCfg, dataB_, omegaPlanet + planetPhase);
		}
	} else {
		drawGear(&painter, gearA_, dataA_, rotA);
		if (gearB_.type == GearType::Rack) {
			const double rpA = 0.5 * gearA_.moduleMm * gearA_.teeth;
			const double pitch = M_PI * gearA_.moduleMm;
			const double travel = (rotA * M_PI / 180.0) * rpA;
			GearConfig rackCfg = gearB_;
			rackCfg.posX = gearB_.posX - travel + 0.5 * pitch;
			rackCfg.posY = gearB_.posY;
			drawGear(&painter, rackCfg, dataB_, 0.0);
		} else {
			drawGear(&painter, gearB_, dataB_, rotB);
		}
	}

	// Draw contact analysis
	if (showContactPoints_) {
		drawContactAnalysis(&painter);
	}

	painter.restore();

	// Draw info text
	QPen textPen(QColor("#80ff00"));
	painter.setPen(textPen);
	painter.setFont(QFont("Courier", 10));
	
	QString info = QString("Gear A: %1 teeth | Gear B: %2 teeth | Ratio: 1:%3 | Frame: %4 | Speed: %5 RPM")
		.arg(gearA_.teeth)
		.arg(gearB_.teeth)
		.arg(QString::number(gearRatio_, 'f', 3))
		.arg(currentFrame_)
		.arg(QString::number(animationSpeedRpm_, 'f', 1));
	if (hasGearTrain_) {
		const int z1 = std::max(1, gearTrain_.gear1.teeth);
		const int z2 = std::max(1, gearTrain_.gear2.teeth);
		const bool twoStage = (gearTrain_.gear3.teeth > 0 && gearTrain_.gear4.teeth > 0);
		double reduction = double(z2) / double(z1);
		QString stageText;
		if (twoStage) {
			const int z3 = std::max(1, gearTrain_.gear3.teeth);
			const int z4 = std::max(1, gearTrain_.gear4.teeth);
			reduction *= double(z4) / double(z3);
			stageText = QString(" | %1/%2 & %3/%4")
				.arg(z2).arg(z1).arg(z4).arg(z3);
		}
		info = QString("Gear Train: G1 %1 -> G2 %2%3 | Reduction: %4:1 | Frame: %5 | Speed: %6 RPM")
			.arg(z1)
			.arg(z2)
			.arg(stageText)
			.arg(QString::number(reduction, 'f', 3))
			.arg(currentFrame_)
			.arg(QString::number(animationSpeedRpm_, 'f', 1));
	}
	
	painter.drawText(10, height() - 10, info);
}

void GearAnimationWidget::drawGear(QPainter *painter, const GearConfig &config,
									const InternalGearData &data, double rotation,
									const QColor *fillOverride, const QColor *edgeOverride) {
	painter->save();
	painter->translate(config.posX, config.posY);
	if (config.type != GearType::Rack) {
		painter->rotate(rotation);
	}

	// Draw pitch circle (reference)
	if (showPitchCircles_) {
		double pitchR = 0.5 * config.moduleMm * config.teeth;
		QPen pitchPen(QColor("#444444"), 1, Qt::DashLine);
		painter->setPen(pitchPen);
		painter->drawEllipse(QPointF(0, 0), pitchR, pitchR);
	}

	// Draw base circle
	if (showBaseCircles_) {
		QPen basePen(QColor("#333333"), 1, Qt::DotLine);
		painter->setPen(basePen);
		painter->drawEllipse(QPointF(0, 0), data.baseRadius, data.baseRadius);
	}

	// Draw complete gear profile (all teeth are already in the profile path)
	QColor fillColor = (config.type == GearType::Internal) ? QColor("#222831") : QColor("#2a3038");
	QColor edgeColor = QColor("#b8a35a");
	if (fillOverride) {
		fillColor = *fillOverride;
	}
	if (edgeOverride) {
		edgeColor = *edgeOverride;
	}
	QPen toothPen(edgeColor, 0.9);
	toothPen.setCosmetic(true);
	toothPen.setJoinStyle(Qt::RoundJoin);
	toothPen.setCapStyle(Qt::RoundCap);
	painter->setPen(toothPen);
	QPainterPath cutouts;
	cutouts.setFillRule(Qt::WindingFill);
	const double boreR = std::max(0.0, 0.5 * config.boreMm);
	if (config.boreMm > 1e-6) {
		if (config.boreShape == GearAnimationWidget::BoreShape::DFlat) {
			cutouts.addPath(makeDBorePath(config.boreMm, config.dFlatOffsetMm));
		} else {
			cutouts.addEllipse(QPointF(0, 0), boreR, boreR);
		}
		if (config.keywayEnabled && config.keyWidthMm > 1e-6 && config.keyDepthMm > 1e-6) {
			QPainterPath key;
			const double halfW = 0.5 * config.keyWidthMm;
			key.moveTo(boreR, -halfW);
			key.lineTo(boreR + config.keyDepthMm, -halfW);
			key.lineTo(boreR + config.keyDepthMm, halfW);
			key.lineTo(boreR, halfW);
			key.closeSubpath();
			if (std::abs(config.keyAngleDeg) > 1e-6) {
				QTransform r;
				r.rotate(config.keyAngleDeg);
				key = r.map(key);
			}
			cutouts.addPath(key);
		}
	}

	if (config.holesEnabled && config.holesCount > 0) {
		const int count = std::clamp(config.holesCount, 1, 64);
		const double rp = 0.5 * config.moduleMm * double(std::max(1, config.teeth));
		const double rf = std::max(0.1, rp - 1.25 * config.moduleMm);
		double boltR = 0.5 * config.holesBcdMm;
		if (!(boltR > 1e-6)) {
			boltR = 0.5 * (boreR + rf);
		}
		double holeR = 0.5 * config.holesDiaMm;
		if (!(holeR > 1e-6)) {
			holeR = 0.25 * std::max(0.0, rf - boreR);
		}
		for (int i = 0; i < count; ++i) {
			const double a = (2.0 * M_PI) * (double(i) / double(count));
			cutouts.addEllipse(polarPoint(boltR, a), holeR, holeR);
		}
	}

	if (config.slotsEnabled && config.slotsCount > 1 && config.slotsWidthMm > 0.1) {
		const int count = std::clamp(config.slotsCount, 2, 24);
		const double pitchR = 0.5 * config.moduleMm * double(std::max(1, config.teeth));
		const double rf = std::max(0.1, pitchR - 1.25 * config.moduleMm);
		const double margin = std::max(0.5, 0.1 * config.moduleMm);
		double innerR = boreR + std::max(1.0, 1.5 * config.moduleMm);
		if (config.hubEnabled && config.hubOuterMm > 1e-6) {
			innerR = std::max(innerR, 0.5 * config.hubOuterMm + margin);
		}
		const double outerR = std::max(innerR + margin, rf - margin);
		const double w = std::max(0.5, config.slotsWidthMm);
		QPainterPath slot;
		slot.addRoundedRect(QRectF(innerR, -0.5 * w, outerR - innerR, w), 0.5 * w, 0.5 * w);
		for (int i = 0; i < count; ++i) {
			QTransform r;
			r.rotate(double(i) * (360.0 / double(count)));
			cutouts.addPath(r.map(slot));
		}
	}

	if (config.type == GearType::Internal) {
		const double rim = std::max(6.0, 2.5 * config.moduleMm);
		const double outerR = data.rootRadius + rim;
		QPainterPath ring;
		ring.setFillRule(Qt::OddEvenFill);
		ring.addEllipse(QPointF(0, 0), outerR, outerR);
		ring.addPath(data.profile);
		ring.addPath(cutouts);
		painter->setBrush(QColor("#1f252d"));
		painter->drawPath(ring);
	} else if (config.type == GearType::Rack) {
		QPainterPath rack = data.profile;
		rack.setFillRule(Qt::OddEvenFill);
		if (config.rackHolesEnabled && config.rackHoleDiaMm > 1e-6 && config.rackHolesCount > 0) {
			const double holeR = 0.5 * config.rackHoleDiaMm;
			const double pitch = M_PI * config.moduleMm;
			const double rackLenMm = double(std::max(4, config.teeth)) * pitch;
			const double baseY = -std::max((1.25 * config.moduleMm) + 0.1, config.rackHeightMm);
			const double holeY = baseY + 0.5 * config.rackHeightMm;
			const double edge = std::max(0.0, config.rackEdgeOffsetMm);
			const int count = std::clamp(config.rackHolesCount, 1, 64);
			double xStart = -0.5 * rackLenMm + edge;
			double xEnd = 0.5 * rackLenMm - edge;
			if (count == 1) {
				xStart = 0.0;
				xEnd = 0.0;
			}
			const double step = (count > 1) ? ((xEnd - xStart) / double(count - 1)) : 0.0;
			for (int i = 0; i < count; ++i) {
				const double x = xStart + double(i) * step;
				rack.addEllipse(QPointF(x, holeY), holeR, holeR);
			}
		}
		painter->setBrush(QColor("#1f252d"));
		painter->drawPath(rack);
	} else {
		QPainterPath body = data.profile;
		body.setFillRule(Qt::OddEvenFill);
		body.addPath(cutouts);
		painter->setBrush(fillColor);
		painter->drawPath(body);
	}

	// Hub ring (no spokes)
	if (config.type == GearType::External && config.hubEnabled) {
		const double pitchR = 0.5 * config.moduleMm * config.teeth;
		const double hubR = std::max(3.5, pitchR * 0.18);
		const double hubOuter = (config.hubOuterMm > 1e-6) ? (0.5 * config.hubOuterMm) : hubR;
		const QColor hubCol = showCenterMarkers_ ? QColor("#c76f22") : QColor("#2b3139");
		QPen hubPen(hubCol, 1.6);
		painter->setPen(hubPen);
		painter->setBrush(QColor("#1d2229"));
		painter->drawEllipse(QPointF(0, 0), hubOuter, hubOuter);
	}

	// Draw center bore
	if (config.type == GearType::External && showCenterMarkers_) {
		QPen borePen(QColor("#b85f18"), 1.2);
		painter->setPen(borePen);
		painter->drawEllipse(QPointF(0, 0), 3, 3);
	}

	// Solid spokes overlay (visual only)
	if (config.type == GearType::External && config.solidSpokesEnabled && config.solidSpokesCount > 1) {
		const int count = std::clamp(config.solidSpokesCount, 2, 24);
		const double pitchR = 0.5 * config.moduleMm * double(std::max(1, config.teeth));
		const double rf = std::max(0.1, pitchR - 1.25 * config.moduleMm);
		const double margin = std::max(0.5, 0.1 * config.moduleMm);
		double innerR = std::max(0.0, 0.5 * config.boreMm) + std::max(1.0, 1.5 * config.moduleMm);
		if (config.hubEnabled && config.hubOuterMm > 1e-6) {
			innerR = std::max(innerR, 0.5 * config.hubOuterMm + margin);
		}
		const double outerR = std::max(innerR + margin, rf - margin);
		const double w = std::max(0.5, config.solidSpokesWidthMm);
		const QColor spokeFill = QColor("#2f3742");
		QPen spokePen(QColor("#3a424e"), 0.8);
		spokePen.setCosmetic(true);
		painter->setPen(spokePen);
		painter->setBrush(spokeFill);
		for (int i = 0; i < count; ++i) {
			const double ang = (2.0 * M_PI * double(i)) / double(count);
			const QPointF dir(std::cos(ang), std::sin(ang));
			const QPointF perp(-dir.y(), dir.x());
			const double innerHalf = 0.4 * w;
			const double outerHalf = 0.6 * w;
			const QPointF a = dir * innerR;
			const QPointF b = dir * outerR;
			QPainterPath spoke;
			spoke.moveTo(a + perp * innerHalf);
			spoke.lineTo(b + perp * outerHalf);
			spoke.lineTo(b - perp * outerHalf);
			spoke.lineTo(a - perp * innerHalf);
			spoke.closeSubpath();
			painter->drawPath(spoke);
		}
	}

	painter->restore();
}

void GearAnimationWidget::drawContactAnalysis(QPainter *painter) {
	// Draw contact points as small circles
	QPen contactPen(QColor("#ff0080"), 2);
	painter->setPen(contactPen);
	painter->setBrush(QColor("#ff0080"));

	for (const auto &pt : contactPoints_) {
		painter->drawEllipse(pt, 2, 2);
	}
}

void GearAnimationWidget::calculateContactPoints() {
	contactPoints_.clear();
	if (hasMechanism_) {
		return;
	}
	if (hasGearTrain_) {
		const auto &g1 = gearTrain_.gear1;
		const auto &g2 = gearTrain_.gear2;
		const auto &g3 = gearTrain_.gear3;
		const auto &g4 = gearTrain_.gear4;
		const bool twoStage = (g3.teeth > 0 && g4.teeth > 0);
		const double rp1 = 0.5 * g1.moduleMm * g1.teeth;
		const double rp2 = 0.5 * g2.moduleMm * g2.teeth;
		const QPointF c1(-(rp1 + rp2), 0.0);
		const QPointF c2(0.0, 0.0);
		if (std::hypot(c2.x() - c1.x(), c2.y() - c1.y()) > 1e-6) {
			const double t = rp1 / std::max(1e-9, (rp1 + rp2));
			contactPoints_.push_back(QPointF(c1.x() + t * (c2.x() - c1.x()), c1.y() + t * (c2.y() - c1.y())));
		}
		if (twoStage) {
			const double stage2Y = gearTrain_.stage2OffsetYmm;
			const double rp3 = 0.5 * g3.moduleMm * g3.teeth;
			const double rp4 = 0.5 * g4.moduleMm * g4.teeth;
			const QPointF c3(0.0, stage2Y);
			const QPointF c4((rp3 + rp4), stage2Y);
			if (std::hypot(c4.x() - c3.x(), c4.y() - c3.y()) > 1e-6) {
				const double t = rp3 / std::max(1e-9, (rp3 + rp4));
				contactPoints_.push_back(QPointF(c3.x() + t * (c4.x() - c3.x()), c3.y() + t * (c4.y() - c3.y())));
			}
		}

		for (const auto &b : gearTrain_.branches) {
			if (b.driven.teeth <= 0) continue;
			QPointF sourceCenter;
			int zSource = 1;
			switch (b.source) {
			case GearTrainConfig::Branch::SourceGear::G1:
				sourceCenter = c1;
				zSource = std::max(1, g1.teeth);
				break;
			case GearTrainConfig::Branch::SourceGear::G2:
				sourceCenter = c2;
				zSource = std::max(1, g2.teeth);
				break;
			case GearTrainConfig::Branch::SourceGear::G3:
				sourceCenter = QPointF(0.0, gearTrain_.stage2OffsetYmm);
				zSource = std::max(1, g3.teeth);
				break;
			case GearTrainConfig::Branch::SourceGear::G4:
			default:
				sourceCenter = twoStage ? QPointF((0.5 * g3.moduleMm * g3.teeth) + (0.5 * g4.moduleMm * g4.teeth), gearTrain_.stage2OffsetYmm) : c2;
				zSource = std::max(1, twoStage ? g4.teeth : g2.teeth);
				break;
			}
			const int zDriven = std::max(1, b.driven.teeth);
			const double rpSrc = 0.5 * b.driven.moduleMm * double(zSource);
			const double rpDrv = 0.5 * b.driven.moduleMm * double(zDriven);
			const double aRad = b.angleDeg * (M_PI / 180.0);
			const QPointF drivenCenter = sourceCenter + QPointF((rpSrc + rpDrv) * std::cos(aRad), (rpSrc + rpDrv) * std::sin(aRad));
			const double t = rpSrc / std::max(1e-9, (rpSrc + rpDrv));
			contactPoints_.push_back(QPointF(sourceCenter.x() + t * (drivenCenter.x() - sourceCenter.x()), sourceCenter.y() + t * (drivenCenter.y() - sourceCenter.y())));
		}
		return;
	}
	
	// For now, just mark the pitch point between the two gears
	// A more advanced implementation would calculate actual involute contact
	double rpA = 0.5 * gearA_.moduleMm * gearA_.teeth;
	double rpB = 0.5 * gearB_.moduleMm * gearB_.teeth;
	if (gearB_.type == GearType::Rack) {
		QPointF contact(gearA_.posX, gearB_.posY);
		contactPoints_.push_back(contact);
		return;
	}

	// Contact point is along the line of centers
	double lineDist = std::hypot(gearB_.posX - gearA_.posX, gearB_.posY - gearA_.posY);
	if (lineDist > 0.001) {
		double t = rpA / (rpA + rpB);
		QPointF contact(
			gearA_.posX + t * (gearB_.posX - gearA_.posX),
			gearA_.posY + t * (gearB_.posY - gearA_.posY)
		);
		contactPoints_.push_back(contact);
	}
}

void GearAnimationWidget::fitViewToGears() {
	if (hasMechanism_ && !mechanismData_.isEmpty() && mechanismData_.size() == mechanismCenters_.size()) {
		QRectF bounds;
		for (int i = 0; i < mechanismData_.size(); ++i) {
			const QRectF b = mechanismData_[i].profile.boundingRect().translated(mechanismCenters_[i]);
			bounds = (i == 0) ? b : bounds.united(b);
		}
		if (!bounds.isNull() && bounds.width() > 1e-6 && bounds.height() > 1e-6) {
			const double maxDim = std::max(bounds.width(), bounds.height());
			const double margin = std::max(10.0, maxDim * 0.12);
			const double viewSize = maxDim + 2.0 * margin;
			zoomLevel_ = std::min(width(), height()) / viewSize;
			panOffset_ = -bounds.center();
			if (zoomLevel_ > 0) zoomLevel_ *= 0.92;
			return;
		}
	}
	if (hasGearTrain_) {
		const auto &g1 = gearTrain_.gear1;
		const auto &g2 = gearTrain_.gear2;
		const auto &g3 = gearTrain_.gear3;
		const auto &g4 = gearTrain_.gear4;
		const bool twoStage = (g3.teeth > 0 && g4.teeth > 0);
		const int z1 = std::max(1, g1.teeth);
		const int z2 = std::max(1, g2.teeth);
		const int z3 = std::max(1, g3.teeth);
		const int z4 = std::max(1, g4.teeth);
		const double rp1 = 0.5 * g1.moduleMm * double(z1);
		const double rp2 = 0.5 * g2.moduleMm * double(z2);
		const double stage2Y = gearTrain_.stage2OffsetYmm;
		const QPointF c1(-(rp1 + rp2), 0.0);
		const QPointF c2(0.0, 0.0);
		const QPointF c3(0.0, stage2Y);
		QPointF c4(0.0, stage2Y);
		QRectF bounds = trainData1_.profile.boundingRect().translated(c1);
		bounds = bounds.united(trainData2_.profile.boundingRect().translated(c2));
		if (twoStage) {
			const double rp3 = 0.5 * g3.moduleMm * double(z3);
			const double rp4 = 0.5 * g4.moduleMm * double(z4);
			c4 = QPointF((rp3 + rp4), stage2Y);
			bounds = bounds.united(trainData3_.profile.boundingRect().translated(c3));
			bounds = bounds.united(trainData4_.profile.boundingRect().translated(c4));
		}
		for (int bi = 0; bi < gearTrain_.branches.size() && bi < trainBranchData_.size(); ++bi) {
			const auto &b = gearTrain_.branches[bi];
			if (b.driven.teeth <= 0) continue;
			QPointF sourceCenter;
			int zSource = 1;
			switch (b.source) {
			case GearTrainConfig::Branch::SourceGear::G1:
				sourceCenter = c1;
				zSource = z1;
				break;
			case GearTrainConfig::Branch::SourceGear::G2:
				sourceCenter = c2;
				zSource = z2;
				break;
			case GearTrainConfig::Branch::SourceGear::G3:
				sourceCenter = twoStage ? c3 : c2;
				zSource = twoStage ? z3 : z2;
				break;
			case GearTrainConfig::Branch::SourceGear::G4:
			default:
				sourceCenter = twoStage ? c4 : c2;
				zSource = twoStage ? z4 : z2;
				break;
			}
			const int zDriven = std::max(1, b.driven.teeth);
			const double rpSrc = 0.5 * b.driven.moduleMm * double(zSource);
			const double rpDrv = 0.5 * b.driven.moduleMm * double(zDriven);
			const double aRad = b.angleDeg * (M_PI / 180.0);
			const QPointF drivenCenter = sourceCenter + QPointF((rpSrc + rpDrv) * std::cos(aRad), (rpSrc + rpDrv) * std::sin(aRad));
			bounds = bounds.united(trainBranchData_[bi].profile.boundingRect().translated(drivenCenter));
		}
		if (bounds.isNull() || bounds.width() < 1e-6 || bounds.height() < 1e-6) {
			const double maxR = std::max(trainData1_.tipRadius, trainData2_.tipRadius) + 5;
			const double viewSize = maxR * 2.5;
			zoomLevel_ = std::min(width(), height()) / viewSize;
			panOffset_ = QPointF(0, 0);
		} else {
			const double maxDim = std::max(bounds.width(), bounds.height());
			const double margin = std::max(10.0, maxDim * 0.12);
			const double viewSize = maxDim + 2.0 * margin;
			zoomLevel_ = std::min(width(), height()) / viewSize;
			panOffset_ = -bounds.center();
		}
		if (zoomLevel_ > 0) {
			zoomLevel_ *= 0.92;
		}
		return;
	}
	QRectF boundsA = dataA_.profile.boundingRect().translated(gearA_.posX, gearA_.posY);
	QRectF boundsB = dataB_.profile.boundingRect().translated(gearB_.posX, gearB_.posY);
	QRectF bounds = boundsA.united(boundsB);
	if (hasGearC_) {
		QRectF boundsC = dataC_.profile.boundingRect().translated(gearC_.posX, gearC_.posY);
		bounds = bounds.united(boundsC);
		if (gearA_.type == GearType::Internal && gearC_.type == GearType::External && gearB_.type == GearType::External) {
			const double rpSun = 0.5 * gearC_.moduleMm * gearC_.teeth;
			const double rpPlanet = 0.5 * gearB_.moduleMm * gearB_.teeth;
			const double maxR = rpSun + rpPlanet + dataB_.tipRadius;
			QRectF planetBounds(-maxR, -maxR, 2.0 * maxR, 2.0 * maxR);
			bounds = bounds.united(planetBounds);
		}
	}
	if (bounds.isNull() || bounds.width() < 1e-6 || bounds.height() < 1e-6) {
		const double maxR = std::max(dataA_.tipRadius, dataB_.tipRadius) + 5;
		const double viewSize = maxR * 2.5;
		zoomLevel_ = std::min(width(), height()) / viewSize;
		panOffset_ = QPointF(0, 0);
	} else {
		const double maxDim = std::max(bounds.width(), bounds.height());
		const double margin = std::max(10.0, maxDim * 0.12);
		const double viewSize = maxDim + 2.0 * margin;
		zoomLevel_ = std::min(width(), height()) / viewSize;
		panOffset_ = -bounds.center();
	}
	if (zoomLevel_ > 0) {
		zoomLevel_ *= 0.92;  // Leave some margin
	}
}

QPointF GearAnimationWidget::sceneToView(QPointF scenePos) {
	return QPointF(width() / 2.0, height() / 2.0) + (scenePos + panOffset_) * zoomLevel_;
}

QPointF GearAnimationWidget::viewToScene(QPointF viewPos) {
	return ((viewPos - QPointF(width() / 2.0, height() / 2.0)) / zoomLevel_) - panOffset_;
}

void GearAnimationWidget::resizeEvent(QResizeEvent *event) {
	QWidget::resizeEvent(event);
	fitViewToGears();
}

void GearAnimationWidget::wheelEvent(QWheelEvent *event) {
	double factor = 1.1;
	if (event->angleDelta().y() > 0) {
		zoomLevel_ *= factor;
	} else {
		zoomLevel_ /= factor;
	}
	zoomLevel_ = std::clamp(zoomLevel_, 0.1, 10.0);
	update();
}

void GearAnimationWidget::mousePressEvent(QMouseEvent *event) {
	if (event->button() == Qt::MiddleButton) {
		// Start panning
		setProperty("__panStart", event->pos());
	}
}

void GearAnimationWidget::mouseMoveEvent(QMouseEvent *event) {
	if (event->buttons() & Qt::MiddleButton) {
		QPoint prevPos = property("__panStart").toPoint();
		QPoint delta = event->pos() - prevPos;
		panOffset_ += QPointF(delta.x() / zoomLevel_, delta.y() / zoomLevel_);
		setProperty("__panStart", event->pos());
		update();
	}
}

GearAnimationWidget::NoiseAnalysis GearAnimationWidget::analyzeNoiseAndVibration(
	const QString &materialA, const QString &materialB) const {

	NoiseAnalysis analysis;

	// Get material properties (use defaults if not specified)
	auto &matDb = geargen::GearMaterialDatabase::instance();
	geargen::GearMaterial matA = materialA.isEmpty() ?
		matDb.materialByName("1045 Carbon Steel") : matDb.materialByName(materialA);
	geargen::GearMaterial matB = materialB.isEmpty() ?
		matDb.materialByName("1045 Carbon Steel") : matDb.materialByName(materialB);

	// Calculate mesh frequency
	// Mesh frequency = teeth per gear * RPM / 60
	// For gear pair, use the pinion (smaller gear) as reference
	int pinionTeeth = std::min(gearA_.teeth, gearB_.teeth);
	analysis.meshFrequencyHz = pinionTeeth * animationSpeedRpm_ / 60.0;

	// Estimate transmission error based on gear quality and materials
	// Higher quality gears have lower transmission error
	// Plastics have higher damping, reducing noise
	double qualityFactor = 0.001; // Base transmission error (mm)
	if (matA.name.contains("Plastic") || matB.name.contains("Plastic")) {
		qualityFactor *= 0.5; // Plastics damp vibration better
	}
	if (matA.name.contains("Cast Iron") || matB.name.contains("Cast Iron")) {
		qualityFactor *= 0.7; // Cast iron has good damping
	}

	// Convert transmission error to dB
	// TE_dB = 20 * log10(TE_mm / reference_TE)
	analysis.transmissionErrorDb = 20.0 * std::log10(qualityFactor / 0.0001);

	// Estimate noise level based on transmission error and materials
	// Base noise level for typical gears is around 80-100 dB
	analysis.noiseLevelDb = 85.0 - std::abs(analysis.transmissionErrorDb) * 0.1;

	// Adjust for material damping properties
	if (matA.name.contains("Plastic") || matB.name.contains("Plastic")) {
		analysis.noiseLevelDb -= 5.0; // Plastics are quieter
	}
	if (matA.name.contains("Cast Iron") || matB.name.contains("Cast Iron")) {
		analysis.noiseLevelDb -= 3.0; // Cast iron damps vibration
	}
	if (matA.name.contains("Aluminum") || matB.name.contains("Aluminum")) {
		analysis.noiseLevelDb += 2.0; // Aluminum transmits vibration better
	}

	// Generate vibration spectrum (simplified model)
	// Main mesh frequency and harmonics
	analysis.vibrationSpectrum.clear();
	analysis.vibrationSpectrum.reserve(10);
	for (int harmonic = 1; harmonic <= 10; ++harmonic) {
		double freq = analysis.meshFrequencyHz * harmonic;
		// Amplitude decreases with harmonic number
		double amplitude = 1.0 / harmonic;
		// Add some material-specific damping
		if (matA.name.contains("Plastic") || matB.name.contains("Plastic")) {
			amplitude *= 0.6;
		}
		analysis.vibrationSpectrum.append(amplitude);
	}

	// Generate recommendations
	analysis.recommendations = "Gear Analysis:\n";
	analysis.recommendations += QString("• Mesh frequency: %.1f Hz\n").arg(analysis.meshFrequencyHz);
	analysis.recommendations += QString("• Transmission error: %.2f dB\n").arg(analysis.transmissionErrorDb);
	analysis.recommendations += QString("• Estimated noise: %.1f dB\n").arg(analysis.noiseLevelDb);

	if (analysis.noiseLevelDb > 90.0) {
		analysis.recommendations += "• High noise level - consider:\n";
		analysis.recommendations += "  - Using plastic gears for quieter operation\n";
		analysis.recommendations += "  - Cast iron for better damping\n";
		analysis.recommendations += "  - Profile modifications to reduce transmission error\n";
	} else if (analysis.noiseLevelDb < 75.0) {
		analysis.recommendations += "• Low noise design - good choice for quiet applications\n";
	}

	// Material-specific recommendations
	if (matA.name.contains("Steel") && matB.name.contains("Steel")) {
		analysis.recommendations += "• Steel-on-steel contact - consider lubrication for reduced wear\n";
	}
	if (matA.name.contains("Plastic") || matB.name.contains("Plastic")) {
		analysis.recommendations += "• Plastic gears - ensure operating temperature within limits\n";
	}

	return analysis;
}
