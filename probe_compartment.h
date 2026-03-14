// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// probe_compartment.h — Canvas compartment for CNC probing operations.

#include "canvas_compartment.h"
#include "probe_workflow.h"
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QPushButton>
#include <QLabel>
#include <QSettings>
#include <QTextEdit>

namespace laserapp {

class LaserController;

class ProbeCompartment : public CanvasCompartment {
	Q_OBJECT

public:
	explicit ProbeCompartment(QWidget *parent = nullptr);
	~ProbeCompartment() override;

	void setController(LaserController *ctrl);

signals:
	void sendGcodeRequested(const QStringList &lines);

protected:
	void createContent() override;

private slots:
	void onProbeTypeChanged(int index);
	void onStartProbe();
	void onCancelProbe();
	void onProbeCompleted(const ProbeResult &result);
	void onProbeFailed(const QString &message);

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

	QComboBox *probeTypeCombo_ = nullptr;
	QDoubleSpinBox *seekFeedSpin_ = nullptr;
	QDoubleSpinBox *probeFeedSpin_ = nullptr;
	QDoubleSpinBox *retractSpin_ = nullptr;
	QDoubleSpinBox *maxTravelSpin_ = nullptr;
	QDoubleSpinBox *plateThickSpin_ = nullptr;
	QComboBox *targetWcsCombo_ = nullptr;

	// Grid-specific
	QWidget *gridGroup_ = nullptr;
	QSpinBox *gridRowsSpin_ = nullptr;
	QSpinBox *gridColsSpin_ = nullptr;
	QDoubleSpinBox *gridWidthSpin_ = nullptr;
	QDoubleSpinBox *gridHeightSpin_ = nullptr;

	QPushButton *startBtn_ = nullptr;
	QPushButton *cancelBtn_ = nullptr;
	QTextEdit *resultText_ = nullptr;
	QComboBox *probeCommandCombo_ = nullptr;
	QComboBox *unitCombo_ = nullptr;
	QStringList resultHistory_;
};

} // namespace laserapp
