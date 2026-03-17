// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// probe_compartment.h — Canvas compartment for CNC probing operations.

#include "canvas_compartment.h"
#include "probe_workflow.h"
#include "height_map.h"
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QSpinBox>
#include <QPushButton>
#include <QLabel>
#include <QSettings>
#include <QPlainTextEdit>

class SvgView;

namespace laserapp {

class LaserController;

class ProbeCompartment : public CanvasCompartment {
	Q_OBJECT

public:
	explicit ProbeCompartment(QWidget *parent = nullptr);
	~ProbeCompartment() override;

	void setController(LaserController *ctrl);
	void setSvgView(SvgView *view);  // for canvas probe markers

signals:
	void sendGcodeRequested(const QStringList &lines);
	void setOriginFromProbeRequested(double x_mm, double y_mm);  // user wants doc origin = probe position
	void gridProbeCompleted(const laserapp::HeightMap &map);     // grid/3-pt probe collected full map

protected:
	void createContent() override;

private slots:
	void onProbeTypeChanged(int index);
	void onStartProbe();
	void onCancelProbe();
	void onProbeCompleted(const ProbeResult &result);
	void onProbeFailed(const QString &message);
	void onProbeTriggered(double x, double y, double z);  // live contact feedback

private:
	void setupProbeTypeRow();
	void setupConfigFields();
	void setupResultArea();
	void updateVisibleFields();
	ProbeConfig buildConfig() const;
	void onUnitChanged(int index);
	void appendResult(const QString &line);

	LaserController *controller_ = nullptr;
	ProbeWorkflow *workflow_ = nullptr;

	QFormLayout *configForm_ = nullptr;    // kept to allow setRowVisible calls

	QComboBox *probeTypeCombo_ = nullptr;
	QDoubleSpinBox *seekFeedSpin_ = nullptr;
	QDoubleSpinBox *probeFeedSpin_ = nullptr;
	QDoubleSpinBox *retractSpin_ = nullptr;
	QDoubleSpinBox *maxTravelSpin_ = nullptr;
	QDoubleSpinBox *plateThickSpin_ = nullptr;
	QDoubleSpinBox *edgeApproachSpin_ = nullptr;   // mm to move toward edge
	QDoubleSpinBox *safeHeightSpin_ = nullptr;     // Z clearance between probes
	QComboBox *xDirCombo_ = nullptr;               // X probe direction (+/-)
	QComboBox *yDirCombo_ = nullptr;               // Y probe direction (+/-)
	QComboBox *targetWcsCombo_ = nullptr;

	// Grid-specific
	QWidget *gridGroup_ = nullptr;
	QSpinBox *gridRowsSpin_ = nullptr;
	QSpinBox *gridColsSpin_ = nullptr;
	QDoubleSpinBox *gridWidthSpin_ = nullptr;
	QDoubleSpinBox *gridHeightSpin_ = nullptr;

	QPushButton *startBtn_ = nullptr;
	QPushButton *cancelBtn_ = nullptr;
	QPushButton *setOriginBtn_ = nullptr;  // enabled after edge/corner/center probe
	QPlainTextEdit *resultText_ = nullptr;
	QComboBox *probeCommandCombo_ = nullptr;
	QComboBox *unitCombo_ = nullptr;
	double cornerEdgeX_ = 0.0;  // X-edge contact X saved during CornerFinder

	// Canvas probe marker overlay
	SvgView *svgView_ = nullptr;
	QVector<QPainterPath> probeMarkerPaths_;

	// Last XY contact position (used by Set Origin button)
	double lastProbeX_ = 0.0;
	double lastProbeY_ = 0.0;
	bool hasProbeXY_ = false;

	// Grid/3-pt Z accumulation
	int probeCycleCount_ = 0;   // total PRB signals received this cycle
	QVector<double> gridProbeZ_; // one entry per slow probe hit (grid/3-pt types)
	QVector<QPointF> centerContacts_; // slow contacts for CenterFinder (X, Y)

	// Progress indicator for multi-step probe sequences
	QLabel *progressLabel_ = nullptr;
};

} // namespace laserapp
