// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// dro_widget.h — N-axis Digital Readout (DRO) display widget.
//
// Shows machine/work coordinates for configurable axes with monospace
// font, color-coded movement, and click-to-zero per axis.

#include <QWidget>
#include <QVector>
#include <QLabel>
#include <QPushButton>
#include <QTimer>

#include "laser_controller.h"

namespace laserapp {

// ---------------------------------------------------------------------------
// DroWidget — shows live position readout for multiple axes.
// ---------------------------------------------------------------------------
class DroWidget : public QWidget {
	Q_OBJECT

public:
	explicit DroWidget(QWidget *parent = nullptr);

	// Configure which axes to show (e.g. {'X','Y','Z'} or {'X','Y','Z','A','B','C'})
	void setVisibleAxes(const QVector<char> &axes);

	// Update from controller status
	void updateFromStatus(const ControllerStatus &status);

	// Toggle machine/work coordinate display
	enum class CoordMode { Work, Machine };
	void setCoordMode(CoordMode mode);
	CoordMode coordMode() const { return coordMode_; }

	// Show/hide extra info rows
	void setShowFeedRate(bool show);
	void setShowSpindleSpeed(bool show);
	void setShowActiveWcs(bool show);
	void setShowActiveTool(bool show);

signals:
	void zeroAxisRequested(char axis);
	void zeroAllRequested();
	void coordModeToggled(CoordMode mode);

private:
	struct AxisRow {
		char label;
		QLabel *nameLabel = nullptr;
		QLabel *valueLabel = nullptr;
		QPushButton *zeroBtn = nullptr;
	};

	void rebuildLayout();
	void updateAxisValue(AxisRow &row, double value);

	QVector<char> visibleAxes_ = {'X', 'Y', 'Z'};
	QVector<AxisRow> axisRows_;
	CoordMode coordMode_ = CoordMode::Work;

	// Info labels
	QLabel *feedRateLabel_ = nullptr;
	QLabel *spindleLabel_ = nullptr;
	QLabel *wcsLabel_ = nullptr;
	QLabel *toolLabel_ = nullptr;
	QPushButton *modeToggleBtn_ = nullptr;
	QPushButton *zeroAllBtn_ = nullptr;

	bool showFeedRate_ = true;
	bool showSpindleSpeed_ = false;
	bool showActiveWcs_ = false;
	bool showActiveTool_ = false;

	// Track previous values for movement detection
	QVector<double> prevValues_;
};

} // namespace laserapp
