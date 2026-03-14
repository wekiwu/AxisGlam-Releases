// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "inspection_diagnostics_compartment.h"
#include <QPushButton>
#include <QFrame>

InspectionDiagnosticsCompartment::InspectionDiagnosticsCompartment(QWidget *parent)
	: CanvasCompartment(parent), warningCount_(0)
{
	createContent();
	// Set compartment style with orange accent for inspection/warnings
	setCompartmentStyle("INSPECTION", QColor(251, 146, 60), 280, 400);
}
	
	// Statistics section
	auto *statsFrame = new QFrame(this);
	statsFrame->setStyleSheet("QFrame { background: transparent; }");
	auto *statsLayout = new QVBoxLayout(statsFrame);
	statsLayout->setContentsMargins(0, 0, 0, 0);
	statsLayout->setSpacing(6);
	
	// Shape count
	shapeCountLabel_ = new QLabel("Shapes: 0", this);
	shapeCountLabel_->setStyleSheet("QLabel { color: rgba(255, 255, 255, 0.9); font-size: 12px; }");
	statsLayout->addWidget(shapeCountLabel_);
	
	// Path count
	pathCountLabel_ = new QLabel("Paths: 0", this);
	pathCountLabel_->setStyleSheet("QLabel { color: rgba(255, 255, 255, 0.9); font-size: 12px; }");
	statsLayout->addWidget(pathCountLabel_);
	
	// Total length
	totalLengthLabel_ = new QLabel("Length: 0.00 mm", this);
	totalLengthLabel_->setStyleSheet("QLabel { color: rgba(255, 255, 255, 0.9); font-size: 12px; }");
	statsLayout->addWidget(totalLengthLabel_);
	
	// Bounds
	boundsLabel_ = new QLabel("Bounds: 0×0 mm", this);
	boundsLabel_->setStyleSheet("QLabel { color: rgba(255, 255, 255, 0.9); font-size: 12px; }");
	statsLayout->addWidget(boundsLabel_);
	
	layout->addWidget(statsFrame);
	
	// Separator
	auto *separator = new QFrame(this);
	separator->setFrameShape(QFrame::HLine);
	separator->setStyleSheet("QFrame { background: rgba(255, 255, 255, 0.15); min-height: 1px; max-height: 1px; }");
	layout->addWidget(separator);
	
	// Warnings section
	auto *warningsFrame = new QFrame(this);
	warningsFrame->setStyleSheet("QFrame { background: transparent; }");
	auto *warningsLayout = new QVBoxLayout(warningsFrame);
	warningsLayout->setContentsMargins(0, 0, 0, 0);
	warningsLayout->setSpacing(6);
	
	warningsLabel_ = new QLabel("⚠ Warnings: 0", this);
	warningsLabel_->setStyleSheet("QLabel { color: rgba(251, 146, 60, 1.0); font-size: 12px; font-weight: bold; }");
	warningsLayout->addWidget(warningsLabel_);
	
	// Warnings detail (scrollable if needed)
	warningsDetailLabel_ = new QLabel(this);
	warningsDetailLabel_->setStyleSheet(
		"QLabel { "
		"  color: rgba(255, 255, 255, 0.8); "
		"  font-size: 11px; "
		"  padding: 4px; "
		"  background: rgba(251, 146, 60, 0.1); "
		"  border-radius: 3px; "
		"}");
	warningsDetailLabel_->setWordWrap(true);
	warningsDetailLabel_->setVisible(false);
	warningsLayout->addWidget(warningsDetailLabel_);
	
	layout->addWidget(warningsFrame);
	
	// Spacer
	layout->addStretch();
	
	// Action buttons
	auto *buttonLayout = new QHBoxLayout();
	buttonLayout->setSpacing(6);
	
	auto *inspectBtn = new QPushButton("Inspect", this);
	inspectBtn->setStyleSheet(
		"QPushButton { "
		"  background: rgba(251, 146, 60, 0.8); "
		"  color: white; "
		"  border: none; "
		"  border-radius: 3px; "
		"  padding: 6px 12px; "
		"  font-size: 11px; "
		"  font-weight: bold; "
		"} "
		"QPushButton:hover { background: rgba(251, 146, 60, 1.0); } "
		"QPushButton:pressed { background: rgba(234, 88, 12, 1.0); }");
	connect(inspectBtn, &QPushButton::clicked, this, &InspectionDiagnosticsCompartment::inspectRequested);
	buttonLayout->addWidget(inspectBtn);
	
	auto *clearBtn = new QPushButton("Clear", this);
	clearBtn->setStyleSheet(
		"QPushButton { "
		"  background: rgba(255, 255, 255, 0.1); "
		"  color: rgba(255, 255, 255, 0.7); "
		"  border: 1px solid rgba(255, 255, 255, 0.2); "
		"  border-radius: 3px; "
		"  padding: 6px 12px; "
		"  font-size: 11px; "
		"} "
		"QPushButton:hover { background: rgba(255, 255, 255, 0.15); color: white; } "
		"QPushButton:pressed { background: rgba(255, 255, 255, 0.2); }");
	connect(clearBtn, &QPushButton::clicked, this, &InspectionDiagnosticsCompartment::clearWarningsRequested);
	buttonLayout->addWidget(clearBtn);
	
	layout->addLayout(buttonLayout);
}

void InspectionDiagnosticsCompartment::updateStatistics(int shapeCount, int pathCount, 
                                                        double totalLength, const QRectF &bounds,
                                                        bool hasRasters)
{
	shapeCountLabel_->setText(QString("Shapes: %1%2").arg(shapeCount).arg(hasRasters ? " (+rasters)" : ""));
	pathCountLabel_->setText(QString("Paths: %1").arg(pathCount));
	totalLengthLabel_->setText(QString("Length: %1 mm").arg(totalLength, 0, 'f', 2));
	
	if (bounds.isValid() && !bounds.isEmpty()) {
		boundsLabel_->setText(QString("Bounds: %1×%2 mm")
			.arg(bounds.width(), 0, 'f', 2)
			.arg(bounds.height(), 0, 'f', 2));
	} else {
		boundsLabel_->setText("Bounds: —");
	}
}

void InspectionDiagnosticsCompartment::addWarning(const QString &warning)
{
	warnings_.append(warning);
	warningCount_ = warnings_.size();
	warningsLabel_->setText(QString("⚠ Warnings: %1").arg(warningCount_));
	
	// Update detail text
	if (warningCount_ > 0) {
		warningsDetailLabel_->setText(warnings_.join("\n"));
		warningsDetailLabel_->setVisible(true);
	}
}

void InspectionDiagnosticsCompartment::clearWarnings()
{
	warnings_.clear();
	warningCount_ = 0;
	warningsLabel_->setText("⚠ Warnings: 0");
	warningsDetailLabel_->clear();
	warningsDetailLabel_->setVisible(false);
}

void InspectionDiagnosticsCompartment::setWarningCount(int count)
{
	warningCount_ = count;
	warningsLabel_->setText(QString("⚠ Warnings: %1").arg(count));
	
	if (count == 0) {
		warningsDetailLabel_->clear();
		warningsDetailLabel_->setVisible(false);
	}
}
