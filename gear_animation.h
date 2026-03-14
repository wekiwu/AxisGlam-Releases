// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QWidget>
#include <QTimer>
#include <QVector>
#include <QPointF>
#include <QPainterPath>
#include <memory>

/**
 * @brief Interactive 2D visualization of gear meshing and animation.
 * 
 * Renders real-time gear animations with support for:
 * - Spur gears (external-external, internal-external configurations)
 * - Rack & pinion assemblies
 * - Helical gears with helix angle visualization
 * - Bevel gears at various cone angles
 * - Worm & worm gear assemblies
 * 
 * Features:
 * - Smooth 33 FPS animation at adjustable speeds (10-1000 RPM)
 * - Zoom and pan controls for detailed inspection
 * - Visual overlays: pitch circles, base circles, contact points
 * - Mesh efficiency and contact ratio analysis display
 * - Real-time parameter adjustment without restart
 * 
 * Usage:
 * @code
 * GearAnimationWidget widget;
 * widget.setGear1Config({...});
 * widget.setGear2Config({...});
 * widget.startAnimation(500); // 500 RPM
 * @endcode
 * 
 * @see GearGeneratorDialog for interactive parameter control
 */
class GearAnimationWidget : public QWidget {
	Q_OBJECT
public:
	enum class GearType {
		External,      // Standard external gear
		Internal,      // Internal gear (teeth point inward)
		Rack,          // Linear rack
	};

	enum class PlanetaryLock {
		RingFixed,
		SunFixed,
		CarrierFixed,
	};

	enum class BoreShape {
		Round = 0,
		DFlat = 1,
	};

	struct GearConfig {
		GearType type = GearType::External;
		int teeth = 20;
		double moduleMm = 2.0;
		double pressureAngleDeg = 20.0;
		double posX = 0.0;
		double posY = 0.0;
		double rotationDeg = 0.0;

		double boreMm = 0.0;
		BoreShape boreShape = BoreShape::Round;
		double dFlatOffsetMm = 0.0;
		bool keywayEnabled = false;
		double keyWidthMm = 0.0;
		double keyDepthMm = 0.0;
		double keyAngleDeg = 0.0;
		bool hubEnabled = false;
		double hubOuterMm = 0.0;
		bool holesEnabled = false;
		int holesCount = 6;
		double holesBcdMm = 0.0;
		double holesDiaMm = 0.0;
		bool slotsEnabled = false;
		int slotsCount = 4;
		double slotsWidthMm = 3.0;
		bool solidSpokesEnabled = false;
		int solidSpokesCount = 4;
		double solidSpokesWidthMm = 3.0;

		double rackHeightMm = 20.0;
		bool rackHolesEnabled = false;
		int rackHolesCount = 4;
		double rackHoleDiaMm = 3.0;
		double rackEdgeOffsetMm = 6.0;
	};

	// Optional: compound gear train preview (1–2 stages, up to 4 external gears).
	// Convention: gear1 meshes with gear2; gear2 is rigidly attached to gear3;
	// gear3 meshes with gear4. A single-stage train uses only gear1/gear2.
	struct GearTrainConfig {
		struct Branch {
			// Driven gear is placed at the given angle around the source gear center.
			// It meshes with the source gear.
			enum class SourceGear {
				G1 = 1,
				G2 = 2,
				G3 = 3,
				G4 = 4,
			};
			SourceGear source = SourceGear::G4;
			GearConfig driven; // teeth must be set
			double angleDeg = 0.0; // placement angle around source center
		};

		GearConfig gear1;
		GearConfig gear2;
		GearConfig gear3; // teeth<=0 => unused
		GearConfig gear4; // teeth<=0 => unused
		double stage2OffsetYmm = 0.0; // visual-only (anim preview)
		QVector<Branch> branches;
	};

	// Mechanism graph (MVP): arbitrary nodes + constraints.
	// This is the foundation for mixed trains (external/internal, rack, planetary, pulleys, etc.).
	struct MechanismConfig {
		enum class NodeType {
			Gear,
			Rack,
			Pulley,
			Ratchet,
		};
		enum class EdgeType {
			ExternalMesh,  // gear <-> gear (opposite direction)
			InternalMesh,  // gear <-> internal ring (same direction)
			RigidCouple,   // same shaft
			RackPinion,    // rack <-> gear (MVP: layout-only)
			Belt,          // pulley <-> pulley (same direction)
			OneWayCouple,  // directional one-way clutch/coupler (from -> to only)
		};
		struct Node {
			NodeType type = NodeType::Gear;
			GearConfig gear; // for Gear and Rack (type field must match)
			bool lockPosition = false;
			double x = 0.0;
			double y = 0.0;
		};
		struct Edge {
			EdgeType type = EdgeType::ExternalMesh;
			int from = 0;
			int to = 0;
			// Preferred placement direction for auto-layout: angle from 'from' center to 'to' center.
			double angleDeg = 0.0;
		};

		QVector<Node> nodes;
		QVector<Edge> edges;
		int driveNode = 0;
		bool autoLayout = true;
	};

	explicit GearAnimationWidget(QWidget *parent = nullptr);
	~GearAnimationWidget();

	// Configure the gears to animate
	void setGearA(const GearConfig &config);
	void setGearB(const GearConfig &config);
	void setGearC(const GearConfig &config);
	void clearGearC();
	void setPlanetCount(int count);
	void setPlanetaryLockMode(PlanetaryLock mode);
	void setGearTrainConfig(const GearTrainConfig &config);
	void clearGearTrainConfig();
	void setMechanismConfig(const MechanismConfig &config);
	void clearMechanismConfig();
	
	// Animation control
	void startAnimation();
	void stopAnimation();
	void setAnimationSpeed(double rpm);   // Revolutions per minute for primary gear
	void setFrame(int frameNumber);        // Set specific frame

	// Visualization options
	void setShowPitchCircles(bool show);
	void setShowBaseCircles(bool show);
	void setShowTrueInvolutes(bool show);
	void setShowVelocityVectors(bool show);
	void setShowContactPoints(bool show);
	void setShowCenterMarkers(bool show);

	// Get info
	int animationFrame() const { return currentFrame_; }
	double gearRatio() const { return gearRatio_; }
	bool isAnimating() const { return timer_->isActive(); }

public:
	// Noise and vibration analysis
	struct NoiseAnalysis {
		double transmissionErrorDb = 0.0;    // Transmission error in dB
		double meshFrequencyHz = 0.0;        // Mesh frequency
		double noiseLevelDb = 0.0;           // Estimated noise level
		QVector<double> vibrationSpectrum;   // Vibration frequency spectrum
		QString recommendations;             // Design recommendations
	};

	NoiseAnalysis analyzeNoiseAndVibration(const QString &materialA = QString(),
											const QString &materialB = QString()) const;

protected:
	void paintEvent(QPaintEvent *event) override;
	void resizeEvent(QResizeEvent *event) override;
	void wheelEvent(QWheelEvent *event) override;
	void mousePressEvent(QMouseEvent *event) override;
	void mouseMoveEvent(QMouseEvent *event) override;

private:
	struct InternalGearData {
		QPainterPath profile;    // The gear tooth profile
		QVector<QPointF> points; // Discrete points along the involute
		double tipRadius = 0.0;
		double rootRadius = 0.0;
		double baseRadius = 0.0;
	};

	// Gear calculations
	void calculateGearGeometry();
	InternalGearData generateGearProfile(const GearConfig &config);
	InternalGearData generatePulleyProfile(const GearConfig &config);
	InternalGearData generateRatchetProfile(const GearConfig &config);
	QPainterPath createInvoluteProfile(const GearConfig &config, double startAngle, double endAngle);
	
	// Animation frame updates
	void updateFrame();
	void drawGear(QPainter *painter, const GearConfig &config, const InternalGearData &data, double rotation,
				 const QColor *fillOverride = nullptr, const QColor *edgeOverride = nullptr);
	void drawContactAnalysis(QPainter *painter);

	// Meshing analysis
	void calculateContactPoints();
	double calculateGearRatio();

	// View transforms
	void fitViewToGears();
	QPointF sceneToView(QPointF scenePos);
	QPointF viewToScene(QPointF viewPos);

	GearConfig gearA_, gearB_, gearC_;
	InternalGearData dataA_, dataB_, dataC_;
	bool hasGearC_ = false;

	bool hasGearTrain_ = false;
	GearTrainConfig gearTrain_;
	InternalGearData trainData1_, trainData2_, trainData3_, trainData4_;
	QVector<InternalGearData> trainBranchData_;

	bool hasMechanism_ = false;
	MechanismConfig mechanism_;
	QVector<InternalGearData> mechanismData_;
	QVector<QPointF> mechanismCenters_;
	QVector<double> mechanismOmegaScale_; // relative to drive node
	int planetCount_ = 3;
	PlanetaryLock planetaryLock_ = PlanetaryLock::RingFixed;

	QTimer *timer_;
	int currentFrame_ = 0;
	double animationSpeedRpm_ = 100.0;    // RPM of primary gear
	double gearRatio_ = 1.0;

	// Visualization options
	bool showPitchCircles_ = true;
	bool showBaseCircles_ = false;
	bool showTrueInvolutes_ = false;
	bool showVelocityVectors_ = false;
	bool showContactPoints_ = true;
	bool showCenterMarkers_ = true;

	// View
	double zoomLevel_ = 1.0;
	QPointF panOffset_;
	QPointF viewCenter_;

	// Contact analysis
	QVector<QPointF> contactPoints_;
};
