// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "dro_widget.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFont>

namespace laserapp {

// ─── Axis color convention ──────────────────────────────────────────────────

static QColor axisColor(char axis) {
	switch (axis) {
	case 'X': return QColor(255, 80, 80);     // Red
	case 'Y': return QColor(80, 220, 80);     // Green
	case 'Z': return QColor(80, 140, 255);    // Blue
	case 'A': return QColor(255, 180, 50);    // Orange
	case 'B': return QColor(200, 80, 255);    // Purple
	case 'C': return QColor(80, 220, 220);    // Cyan
	default:  return QColor(200, 200, 210);
	}
}

// ---------------------------------------------------------------------------

DroWidget::DroWidget(QWidget *parent)
	: QWidget(parent)
{
	rebuildLayout();
}

// ---------------------------------------------------------------------------
// Configuration
// ---------------------------------------------------------------------------

void DroWidget::setVisibleAxes(const QVector<char> &axes)
{
	visibleAxes_ = axes;
	rebuildLayout();
}

void DroWidget::setCoordMode(CoordMode mode)
{
	coordMode_ = mode;
	if (modeToggleBtn_)
		modeToggleBtn_->setText(mode == CoordMode::Work
			? QStringLiteral("WCS") : QStringLiteral("MCS"));
	emit coordModeToggled(mode);
}

void DroWidget::setShowFeedRate(bool show) { showFeedRate_ = show; rebuildLayout(); }
void DroWidget::setShowSpindleSpeed(bool show) { showSpindleSpeed_ = show; rebuildLayout(); }
void DroWidget::setShowActiveWcs(bool show) { showActiveWcs_ = show; rebuildLayout(); }
void DroWidget::setShowActiveTool(bool show) { showActiveTool_ = show; rebuildLayout(); }

// ---------------------------------------------------------------------------
// Build layout
// ---------------------------------------------------------------------------

void DroWidget::rebuildLayout()
{
	// Clear existing
	if (layout()) {
		QLayoutItem *item;
		while ((item = layout()->takeAt(0)) != nullptr) {
			delete item->widget();
			delete item;
		}
		delete layout();
	}
	axisRows_.clear();

	auto *mainLayout = new QVBoxLayout(this);
	mainLayout->setContentsMargins(0, 0, 0, 0);
	mainLayout->setSpacing(3);

	// ── Header row: WCS toggle + Zero All ──
	auto *headerRow = new QHBoxLayout();
	headerRow->setContentsMargins(0, 0, 0, 2);

	modeToggleBtn_ = new QPushButton(coordMode_ == CoordMode::Work
		? QStringLiteral("WCS") : QStringLiteral("MCS"));
	modeToggleBtn_->setStyleSheet(
		QStringLiteral("QPushButton { background: rgba(80,160,255,0.18); "
		               "color: rgba(120,180,255,0.95); border: 1px solid rgba(80,160,255,0.30); "
		               "border-radius: 4px; padding: 3px 12px; font-size: 10px; "
		               "font-weight: 700; letter-spacing: 1px; } "
		               "QPushButton:hover { background: rgba(80,160,255,0.28); "
		               "border-color: rgba(80,160,255,0.50); }"));
	modeToggleBtn_->setCursor(Qt::PointingHandCursor);
	connect(modeToggleBtn_, &QPushButton::clicked, this, [this]() {
		setCoordMode(coordMode_ == CoordMode::Work ? CoordMode::Machine : CoordMode::Work);
	});

	zeroAllBtn_ = new QPushButton(QStringLiteral("Zero All"));
	zeroAllBtn_->setStyleSheet(
		QStringLiteral("QPushButton { background: rgba(255,80,80,0.12); "
		               "color: rgba(255,140,140,0.85); border: 1px solid rgba(255,80,80,0.22); "
		               "border-radius: 4px; padding: 3px 10px; font-size: 9px; font-weight: 600; } "
		               "QPushButton:hover { background: rgba(255,80,80,0.22); "
		               "color: rgba(255,160,160,0.95); border-color: rgba(255,80,80,0.40); }"));
	zeroAllBtn_->setCursor(Qt::PointingHandCursor);
	connect(zeroAllBtn_, &QPushButton::clicked, this, &DroWidget::zeroAllRequested);

	headerRow->addWidget(modeToggleBtn_);
	headerRow->addStretch();
	headerRow->addWidget(zeroAllBtn_);
	mainLayout->addLayout(headerRow);

	// ── Axis rows ──
	prevValues_.resize(visibleAxes_.size());
	for (int i = 0; i < visibleAxes_.size(); ++i) {
		const char axis = visibleAxes_[i];
		const QColor ac = axisColor(axis);
		AxisRow row;
		row.label = axis;

		// Container widget with left accent border
		auto *rowContainer = new QWidget();
		rowContainer->setStyleSheet(
			QStringLiteral("QWidget { background: rgba(0,0,0,0.20); "
			               "border-left: 3px solid rgba(%1,%2,%3,0.60); "
			               "border-radius: 4px; }")
			.arg(ac.red()).arg(ac.green()).arg(ac.blue()));

		auto *rowLayout = new QHBoxLayout(rowContainer);
		rowLayout->setContentsMargins(8, 4, 6, 4);
		rowLayout->setSpacing(6);

		// Axis label — colored, bold
		row.nameLabel = new QLabel(QString(QChar(axis)));
		row.nameLabel->setStyleSheet(
			QStringLiteral("QLabel { color: rgba(%1,%2,%3,0.90); font-family: 'Consolas'; "
			               "font-size: 14px; font-weight: bold; background: transparent; "
			               "border: none; }")
			.arg(ac.red()).arg(ac.green()).arg(ac.blue()));
		row.nameLabel->setFixedWidth(20);

		// Value display — large monospace
		row.valueLabel = new QLabel(QStringLiteral("0.000"));
		row.valueLabel->setStyleSheet(
			QStringLiteral("QLabel { color: rgba(100, 255, 140, 0.85); font-family: 'Consolas'; "
			               "font-size: 18px; font-weight: bold; background: rgba(0,0,0,0.25); "
			               "border: 1px solid rgba(100,255,140,0.10); border-radius: 3px; "
			               "padding: 2px 10px; }"));
		row.valueLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
		row.valueLabel->setMinimumWidth(140);

		// Zero button
		row.zeroBtn = new QPushButton(QStringLiteral("0"));
		row.zeroBtn->setStyleSheet(
			QStringLiteral("QPushButton { background: rgba(%1,%2,%3,0.10); "
			               "color: rgba(%1,%2,%3,0.60); "
			               "border: 1px solid rgba(%1,%2,%3,0.18); border-radius: 3px; "
			               "padding: 0px; font-size: 10px; font-weight: 700; "
			               "font-family: 'Consolas'; } "
			               "QPushButton:hover { background: rgba(%1,%2,%3,0.22); "
			               "color: rgba(%1,%2,%3,0.90); border-color: rgba(%1,%2,%3,0.40); }")
			.arg(ac.red()).arg(ac.green()).arg(ac.blue()));
		row.zeroBtn->setFixedSize(26, 26);
		row.zeroBtn->setCursor(Qt::PointingHandCursor);
		row.zeroBtn->setToolTip(QStringLiteral("Zero %1 axis").arg(QChar(axis)));
		connect(row.zeroBtn, &QPushButton::clicked, this, [this, axis]() {
			emit zeroAxisRequested(axis);
		});

		rowLayout->addWidget(row.nameLabel);
		rowLayout->addWidget(row.valueLabel, 1);
		rowLayout->addWidget(row.zeroBtn);

		mainLayout->addWidget(rowContainer);

		axisRows_.append(row);
		prevValues_[i] = 0;
	}

	// ── Info strip ──
	auto *infoContainer = new QWidget();
	infoContainer->setStyleSheet(
		QStringLiteral("QWidget { background: rgba(0,0,0,0.12); border-radius: 3px; }"));
	auto *infoLayout = new QHBoxLayout(infoContainer);
	infoLayout->setContentsMargins(8, 3, 8, 3);
	infoLayout->setSpacing(12);

	const QString infoStyle = QStringLiteral(
		"QLabel { color: rgba(200,200,210,0.55); font-size: 9px; "
		"font-family: 'Consolas'; background: transparent; border: none; }");

	bool hasInfoItems = false;

	if (showFeedRate_) {
		feedRateLabel_ = new QLabel(QStringLiteral("F: 0 mm/min"));
		feedRateLabel_->setStyleSheet(infoStyle);
		infoLayout->addWidget(feedRateLabel_);
		hasInfoItems = true;
	}
	if (showSpindleSpeed_) {
		spindleLabel_ = new QLabel(QStringLiteral("S: 0 RPM"));
		spindleLabel_->setStyleSheet(infoStyle);
		infoLayout->addWidget(spindleLabel_);
		hasInfoItems = true;
	}
	if (showActiveWcs_) {
		wcsLabel_ = new QLabel(QStringLiteral("WCS: G54"));
		wcsLabel_->setStyleSheet(infoStyle);
		infoLayout->addWidget(wcsLabel_);
		hasInfoItems = true;
	}
	if (showActiveTool_) {
		toolLabel_ = new QLabel(QStringLiteral("Tool: T1"));
		toolLabel_->setStyleSheet(infoStyle);
		infoLayout->addWidget(toolLabel_);
		hasInfoItems = true;
	}

	infoLayout->addStretch();

	if (hasInfoItems) {
		mainLayout->addSpacing(2);
		mainLayout->addWidget(infoContainer);
	} else {
		delete infoContainer;
	}
}

// ---------------------------------------------------------------------------
// Update from status
// ---------------------------------------------------------------------------

void DroWidget::updateFromStatus(const ControllerStatus &status)
{
	for (int i = 0; i < axisRows_.size(); ++i) {
		auto &row = axisRows_[i];
		double value = 0;

		// Try to get from N-axis vector first
		bool found = false;
		for (const auto &ap : status.axes) {
			if (ap.label == row.label) {
				value = (coordMode_ == CoordMode::Work) ? ap.work : ap.machine;
				found = true;
				break;
			}
		}

		// Fall back to fixed X/Y/Z fields
		if (!found) {
			if (coordMode_ == CoordMode::Work) {
				if (row.label == 'X') value = status.workX;
				else if (row.label == 'Y') value = status.workY;
				else if (row.label == 'Z') value = status.workZ;
			} else {
				if (row.label == 'X') value = status.machineX;
				else if (row.label == 'Y') value = status.machineY;
				else if (row.label == 'Z') value = status.machineZ;
			}
		}

		updateAxisValue(row, value);

		// Color feedback: bright when moving, dimmer when idle
		const bool moving = (i < prevValues_.size() && qAbs(value - prevValues_[i]) > 0.001);
		if (moving)
			row.valueLabel->setStyleSheet(
				QStringLiteral("QLabel { color: rgba(100, 255, 140, 0.95); font-family: 'Consolas'; "
				               "font-size: 18px; font-weight: bold; background: rgba(0,0,0,0.25); "
				               "border: 1px solid rgba(100,255,140,0.25); border-radius: 3px; "
				               "padding: 2px 10px; }"));
		else
			row.valueLabel->setStyleSheet(
				QStringLiteral("QLabel { color: rgba(100, 255, 140, 0.55); font-family: 'Consolas'; "
				               "font-size: 18px; font-weight: bold; background: rgba(0,0,0,0.25); "
				               "border: 1px solid rgba(100,255,140,0.08); border-radius: 3px; "
				               "padding: 2px 10px; }"));

		if (i < prevValues_.size())
			prevValues_[i] = value;
	}

	if (feedRateLabel_)
		feedRateLabel_->setText(QStringLiteral("F: %1 mm/min").arg(status.feedRate, 0, 'f', 0));
	if (spindleLabel_)
		spindleLabel_->setText(QStringLiteral("S: %1 RPM").arg(status.spindleSpeed, 0, 'f', 0));
	if (wcsLabel_)
		wcsLabel_->setText(QStringLiteral("WCS: G5%1").arg(status.activeWorkOffset + 3));
	if (toolLabel_)
		toolLabel_->setText(QStringLiteral("Tool: T%1").arg(status.activeTool));
}

void DroWidget::updateAxisValue(AxisRow &row, double value)
{
	row.valueLabel->setText(QString::number(value, 'f', 3));
}

} // namespace laserapp
