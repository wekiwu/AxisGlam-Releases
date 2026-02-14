#include "canvas_compartment.h"
#include <QGraphicsDropShadowEffect>
#include <QLabel>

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
	if (maxHeight > 0) {
		setFixedHeight(maxHeight);
	}
	
	// Build gradient background color from accent color
	int r = accentColor.red();
	int g = accentColor.green();
	int b = accentColor.blue();
	
	// Dark blue gradient matching futuristic theme
	const QString styleSheet = QString(
		"QWidget#ContentWidget { "
		"  background: qlineargradient(x1:0, y1:0, x2:0, y2:1, "
		"    stop:0 rgba(18,22,32,0.95), stop:0.5 rgba(12,16,24,0.93), "
		"    stop:1 rgba(8,10,18,0.90)); "
		"  border: 1px solid rgba(%1,%2,%3,0.18); "
		"  border-top: 1px solid rgba(%1,%2,%3,0.25); "
#ifdef Q_OS_ANDROID
		"  border-radius: 6px; "
#else
		"  border-radius: 12px; "
#endif
		"} "
		"QLabel { color: rgba(%1,%2,%3,0.85); font-size: 9px; font-weight: 700; "
		"  letter-spacing: 1.5px; background: transparent; border: none; } "
		"QCheckBox, QPushButton { color: rgba(200,200,200,0.9); } "
		"QComboBox, QSpinBox, QDoubleSpinBox { "
		"  color: rgba(200,200,200,0.9); "
		"  background: rgba(0,0,0,0.3); "
		"  border: 1px solid rgba(%1,%2,%3,0.3); "
		"  border-radius: 4px; "
		"  padding: 2px; "
		"}"
	).arg(r).arg(g).arg(b);
	
	contentWidget_->setObjectName("ContentWidget");
	contentWidget_->setStyleSheet(styleSheet);
	
	applyDropShadow(accentColor);
	
	// Add title if provided
	if (!title.isEmpty()) {
		auto *titleLabel = new QLabel(title, contentWidget_);
		titleLabel->setObjectName("CompartmentTitle");
		titleLabel->setStyleSheet(
			QString("QLabel { color: rgba(%1,%2,%3,0.85); font-size: 9px; font-weight: 700; "
					"letter-spacing: 1.5px; background: transparent; border: none; padding: 0px; margin: 0px; }")
			.arg(r).arg(g).arg(b));
		contentLayout_->insertWidget(0, titleLabel);
		contentLayout_->insertSpacing(1, 0);
	}
}

void CanvasCompartment::applyDropShadow(const QColor &color) {
	auto *shadow = new QGraphicsDropShadowEffect(contentWidget_);
	shadow->setBlurRadius(20);
	shadow->setColor(QColor(color.red(), color.green(), color.blue(), 80));
	shadow->setOffset(0, 4);
	contentWidget_->setGraphicsEffect(shadow);
}
