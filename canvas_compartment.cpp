// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "canvas_compartment.h"
#include <QFrame>
#include <QGraphicsDropShadowEffect>
#include <QLabel>
#include <QShowEvent>

CanvasCompartment::CanvasCompartment(QWidget *parent)
	: QWidget(parent) {
	initializeBase();
}

void CanvasCompartment::initializeBase() {
	setAttribute(Qt::WA_StyledBackground, true);
	setStyleSheet("QWidget { background: transparent; }");
	setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Maximum);
	
	rootLayout_ = new QVBoxLayout(this);
	rootLayout_->setContentsMargins(0, 0, 0, 0);
	rootLayout_->setSpacing(0);
	
	contentWidget_ = new QWidget(this);
	contentWidget_->setAttribute(Qt::WA_StyledBackground, true);
	contentLayout_ = new QVBoxLayout(contentWidget_);
#ifdef Q_OS_ANDROID
	contentLayout_->setContentsMargins(2, 1, 2, 2);
#else
	contentLayout_->setContentsMargins(2, 2, 2, 2);
#endif
	contentLayout_->setSpacing(1);
	
	rootLayout_->addWidget(contentWidget_);
}

void CanvasCompartment::setCompartmentStyle(const QString &title,
											 const QColor &accentColor,
											 int width,
											 int maxHeight) {
	setFixedWidth(width);
	maxHeight_ = maxHeight;
	if (maxHeight > 0) {
		setMaximumHeight(maxHeight);
	}
	
	int r = accentColor.red();
	int g = accentColor.green();
	int b = accentColor.blue();
	
	// Panel background + border + form-level widget styling.
	// Title label uses its own explicit stylesheet via object name so it
	// is NOT affected by the QLabel rule here (which targets form labels).
	const QString styleSheet = QString(
		"QWidget#ContentWidget { "
		"  background: qlineargradient(x1:0, y1:0, x2:0, y2:1, "
		"    stop:0 rgba(20,24,34,0.96), stop:0.5 rgba(14,18,26,0.94), "
		"    stop:1 rgba(10,12,20,0.92)); "
		"  border: 1px solid rgba(%1,%2,%3,0.22); "
		"  border-top: 1px solid rgba(%1,%2,%3,0.30); "
#ifdef Q_OS_ANDROID
		"  border-radius: 8px; "
#else
		"  border-radius: 14px; "
#endif
		"} "
		// Form labels — readable, calm, NOT the accent-colored bold title style
		"QLabel { color: rgba(200,210,225,0.85); font-size: 10px; font-weight: 400; "
		"  letter-spacing: 0.2px; background: transparent; border: none; } "
		// Input controls — polished with focus/hover states
		"QComboBox, QSpinBox, QDoubleSpinBox { "
		"  color: rgba(210,218,230,0.95); "
		"  background: rgba(0,0,0,0.25); "
		"  border: 1px solid rgba(%1,%2,%3,0.22); "
		"  border-radius: 5px; "
		"  padding: 3px 4px; "
		"  min-height: 20px; "
		"} "
		"QComboBox:hover, QSpinBox:hover, QDoubleSpinBox:hover { "
		"  border-color: rgba(%1,%2,%3,0.40); "
		"  background: rgba(0,0,0,0.32); "
		"} "
		"QComboBox:focus, QSpinBox:focus, QDoubleSpinBox:focus { "
		"  border-color: rgba(%1,%2,%3,0.55); "
		"} "
		// ComboBox dropdown arrow area
		"QComboBox::drop-down { "
		"  border: none; width: 18px; "
		"} "
		"QComboBox::down-arrow { "
		"  image: none; "
		"  border-left: 4px solid transparent; "
		"  border-right: 4px solid transparent; "
		"  border-top: 5px solid rgba(%1,%2,%3,0.50); "
		"} "
		// Spinbox up/down buttons
		"QSpinBox::up-button, QDoubleSpinBox::up-button, "
		"QSpinBox::down-button, QDoubleSpinBox::down-button { "
		"  background: transparent; border: none; width: 16px; "
		"} "
		"QSpinBox::up-arrow, QDoubleSpinBox::up-arrow { "
		"  image: none; "
		"  border-left: 3px solid transparent; "
		"  border-right: 3px solid transparent; "
		"  border-bottom: 4px solid rgba(%1,%2,%3,0.45); "
		"} "
		"QSpinBox::down-arrow, QDoubleSpinBox::down-arrow { "
		"  image: none; "
		"  border-left: 3px solid transparent; "
		"  border-right: 3px solid transparent; "
		"  border-top: 4px solid rgba(%1,%2,%3,0.45); "
		"} "
		// Checkbox — clean modern toggle
		"QCheckBox { color: rgba(200,210,225,0.85); font-size: 10px; spacing: 6px; } "
		"QCheckBox::indicator { "
		"  width: 14px; height: 14px; border-radius: 3px; "
		"  border: 1px solid rgba(%1,%2,%3,0.30); "
		"  background: rgba(0,0,0,0.25); "
		"} "
		"QCheckBox::indicator:hover { "
		"  border-color: rgba(%1,%2,%3,0.50); "
		"} "
		"QCheckBox::indicator:checked { "
		"  background: rgba(%1,%2,%3,0.35); "
		"  border-color: rgba(%1,%2,%3,0.55); "
		"} "
		// Push buttons
		"QPushButton { color: rgba(200,210,225,0.90); font-size: 10px; } "
	).arg(r).arg(g).arg(b);
	
	contentWidget_->setObjectName("ContentWidget");
	contentWidget_->setStyleSheet(styleSheet);
	
	applyDropShadow(accentColor);
	
	// Title label — accent-colored, prominent header
	if (!title.isEmpty()) {
		auto *titleLabel = new QLabel(title, contentWidget_);
		titleLabel->setObjectName("CompartmentTitle");
		titleLabel->setStyleSheet(
			QString("QLabel#CompartmentTitle { "
					"  color: rgba(%1,%2,%3,0.92); "
					"  font-size: 11px; font-weight: 700; "
					"  letter-spacing: 1.8px; "
					"  background: transparent; border: none; "
					"  padding: 2px 0px 4px 0px; "
					"}")
			.arg(r).arg(g).arg(b));
		contentLayout_->insertWidget(0, titleLabel);

		// Thin accent-colored separator line below the title
		auto *sep = new QFrame(contentWidget_);
		sep->setFrameShape(QFrame::HLine);
		sep->setFixedHeight(1);
		sep->setStyleSheet(
			QString("QFrame { background: rgba(%1,%2,%3,0.18); border: none; "
					"margin: 0px 2px 2px 2px; }")
			.arg(r).arg(g).arg(b));
		contentLayout_->insertWidget(1, sep);
	}
}

void CanvasCompartment::applyDropShadow(const QColor &color) {
	auto *shadow = new QGraphicsDropShadowEffect(contentWidget_);
	shadow->setBlurRadius(28);
	shadow->setColor(QColor(color.red(), color.green(), color.blue(), 60));
	shadow->setOffset(0, 6);
	contentWidget_->setGraphicsEffect(shadow);
}

int CanvasCompartment::computeContentHeight() const {
	if (!contentLayout_) return 100;

	int totalHeight = 0;
	int visibleItems = 0;

	for (int i = 0; i < contentLayout_->count(); ++i) {
		QLayoutItem *item = contentLayout_->itemAt(i);
		int itemHeight = 0;

		if (auto *w = item->widget()) {
			if (!w->isHidden()) {
				int sh = w->sizeHint().height();
				int maxH = w->maximumHeight();
				itemHeight = (maxH < QWIDGETSIZE_MAX) ? qMin(sh, maxH) : sh;
				visibleItems++;
			}
		} else if (auto *spacer = item->spacerItem()) {
			if (spacer->expandingDirections() & Qt::Vertical)
				continue;
			itemHeight = spacer->sizeHint().height();
			visibleItems++;
		} else if (auto *subLayout = item->layout()) {
			itemHeight = subLayout->sizeHint().height();
			visibleItems++;
		}

		totalHeight += itemHeight;
	}

	if (visibleItems > 1)
		totalHeight += (visibleItems - 1) * contentLayout_->spacing();

	auto margins = contentLayout_->contentsMargins();
	totalHeight += margins.top() + margins.bottom();

	if (rootLayout_ && rootLayout_ != contentLayout_) {
		auto rootMargins = rootLayout_->contentsMargins();
		totalHeight += rootMargins.top() + rootMargins.bottom();
	}

	return totalHeight;
}

void CanvasCompartment::showEvent(QShowEvent *event) {
	int h = computeContentHeight();
	if (maxHeight_ > 0)
		h = qMin(h, maxHeight_);
	if (h > 0)
		setFixedHeight(h);
	QWidget::showEvent(event);
}
