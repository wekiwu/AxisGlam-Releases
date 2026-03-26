// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "generator_overlay.h"
#include "svg_view.h"

#include <QFormLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

GeneratorOverlay::GeneratorOverlay(GeneratorOverlayHost *host,
								   QWidget *canvasContainer,
								   QWidget *parent)
	: CanvasCompartment(parent ? parent : canvasContainer)
	, host_(host)
	, canvasContainer_(canvasContainer) {
	previewTimer_ = new QTimer(this);
	previewTimer_->setSingleShot(true);
	connect(previewTimer_, &QTimer::timeout, this, &GeneratorOverlay::onPreviewTimerFired);
}

GeneratorOverlay::~GeneratorOverlay() {
	clearLivePreview();
}

// ---------- CanvasCompartment override ----------

void GeneratorOverlay::createContent() {
	setupOverlay();
}

void GeneratorOverlay::initOverlay() {
	createContent();
}

// ---------- Overlay setup ----------

void GeneratorOverlay::setupOverlay() {
	setCompartmentStyle(generatorTitle(), accentColor(), overlayWidth(), overlayMaxHeight());
	setFocusPolicy(Qt::StrongFocus);

	// Generators need more breathing room than the default base margins
#ifdef Q_OS_ANDROID
	contentLayout()->setContentsMargins(6, 4, 6, 6);
#else
	contentLayout()->setContentsMargins(10, 8, 10, 10);
#endif
	contentLayout()->setSpacing(4);

	const QColor ac = accentColor();
	const int ar = ac.red(), ag = ac.green(), ab = ac.blue();

	scrollArea_ = new QScrollArea(getContentWidget());
	scrollArea_->setWidgetResizable(true);
	scrollArea_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	scrollArea_->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
	scrollArea_->setFrameShape(QFrame::NoFrame);
	scrollArea_->setStyleSheet(
		QString("QScrollArea { background: transparent; border: none; }"
				"QScrollBar:vertical { background: rgba(255,255,255,0.03); width: 6px; border-radius: 3px; }"
				"QScrollBar::handle:vertical { background: rgba(%1,%2,%3,0.25); min-height: 20px; border-radius: 3px; }"
				"QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }")
		.arg(ar).arg(ag).arg(ab));

	auto *formWidget = new QWidget(scrollArea_);
	formWidget->setStyleSheet(QStringLiteral("background: transparent;"));
	form_ = new QFormLayout(formWidget);
	form_->setContentsMargins(2, 4, 2, 4);
	form_->setSpacing(6);
	form_->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
	form_->setLabelAlignment(Qt::AlignLeft);

	scrollArea_->setWidget(formWidget);
	contentLayout()->addWidget(scrollArea_);

	// --- Apply / Cancel button bar ---
	auto *btnBar = new QHBoxLayout;
	btnBar->setContentsMargins(0, 4, 0, 0);
	btnBar->setSpacing(6);

	cancelBtn_ = new QPushButton(QStringLiteral("Cancel"), getContentWidget());
	cancelBtn_->setObjectName("GenCancelBtn");
	cancelBtn_->setCursor(Qt::PointingHandCursor);
	cancelBtn_->setStyleSheet(
		QString("QPushButton#GenCancelBtn {"
				"  background: rgba(255,255,255,0.06);"
				"  color: rgba(180,190,210,0.85);"
				"  border: 1px solid rgba(255,255,255,0.10);"
				"  border-radius: 6px; font-size: 10px; font-weight: 500;"
				"  padding: 4px 0px; min-height: 22px; }"
				"QPushButton#GenCancelBtn:hover {"
				"  background: rgba(255,80,60,0.14);"
				"  color: rgba(255,120,100,1.0);"
				"  border-color: rgba(255,80,60,0.30); }"
				"QPushButton#GenCancelBtn:pressed {"
				"  background: rgba(255,80,60,0.25); }"));

	applyBtn_ = new QPushButton(QStringLiteral("Apply"), getContentWidget());
	applyBtn_->setObjectName("GenApplyBtn");
	applyBtn_->setCursor(Qt::PointingHandCursor);
	applyBtn_->setStyleSheet(
		QString("QPushButton#GenApplyBtn {"
				"  background: rgba(%1,%2,%3,0.18);"
				"  color: rgba(%1,%2,%3,0.92);"
				"  border: 1px solid rgba(%1,%2,%3,0.30);"
				"  border-radius: 6px; font-size: 10px; font-weight: 600;"
				"  padding: 4px 0px; min-height: 22px; }"
				"QPushButton#GenApplyBtn:hover {"
				"  background: rgba(%1,%2,%3,0.28);"
				"  border-color: rgba(%1,%2,%3,0.50); }"
				"QPushButton#GenApplyBtn:pressed {"
				"  background: rgba(%1,%2,%3,0.38); }")
		.arg(ar).arg(ag).arg(ab));

	btnBar->addWidget(cancelBtn_, 1);
	btnBar->addWidget(applyBtn_, 1);
	contentLayout()->addLayout(btnBar);

	connect(cancelBtn_, &QPushButton::clicked, this, &GeneratorOverlay::deactivate);
	connect(applyBtn_, &QPushButton::clicked, this, &GeneratorOverlay::commitAndClose);
}

// ---------- Keyboard shortcuts ----------

void GeneratorOverlay::keyPressEvent(QKeyEvent *event) {
	if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
		commitAndClose();
		event->accept();
		return;
	}
	if (event->key() == Qt::Key_Escape) {
		deactivate();
		event->accept();
		return;
	}
	CanvasCompartment::keyPressEvent(event);
}

// ---------- Lifecycle ----------

void GeneratorOverlay::activate() {
	if (!host_ || !canvasContainer_) return;

	if (!host_->ensureStructuredForGenerator(generatorTitle())) return;

	// Build form on first activation
	if (!formBuilt_) {
		buildForm(form_);
		formBuilt_ = true;
	}

	loadSettings(settings_);
	active_ = true;

	// Position at bottom-center of canvas
	adjustSize();
	const int margin = 10;
	const int processButtonWidth = 160;
	const int w = width();
	const int h = height();
	const int x = (canvasContainer_->width() - w - processButtonWidth) / 2;
	const int y = canvasContainer_->height() - h - margin;
	move(x, y);
	setVisible(true);
	raise();

	updateLivePreview();
}

void GeneratorOverlay::deactivate() {
	active_ = false;
	previewTimer_->stop();
	clearLivePreview();
	setVisible(false);
	emit cancelled();
	emit closed();
}

void GeneratorOverlay::commitAndClose() {
	if (!active_) return;
	saveSettings(settings_);
	commitToCanvas();
	active_ = false;
	previewTimer_->stop();
	clearLivePreview();
	setVisible(false);
	emit committed();
	emit closed();
}

// ---------- Preview management ----------

void GeneratorOverlay::schedulePreviewUpdate() {
	if (!active_) return;
	if (previewDebounceMs_ > 0) {
		previewTimer_->start(previewDebounceMs_);
	} else {
		updateLivePreview();
	}
}

void GeneratorOverlay::setPreviewDebounceMs(int ms) {
	previewDebounceMs_ = qMax(0, ms);
}

void GeneratorOverlay::onPreviewTimerFired() {
	if (active_) updateLivePreview();
}

void GeneratorOverlay::updateLivePreview() {
	if (!active_ || !host_) return;
	auto *preview = host_->canvasPreview();
	if (!preview) return;

	QVector<QPainterPath> paths = generatePreviewPaths();
	if (paths.isEmpty()) {
		preview->clearExternalPreview(this, previewId());
		return;
	}

	preview->setExternalPreview(this, previewId(), paths, previewColors(), previewFill());
}

void GeneratorOverlay::clearLivePreview() {
	if (!host_) return;
	auto *preview = host_->canvasPreview();
	if (preview) {
		preview->clearExternalPreview(this, previewId());
	}
}

// ---------- Default implementations ----------

QVector<QColor> GeneratorOverlay::previewColors() const {
	QColor c = accentColor();
	c.setAlpha(220);
	return {c};
}

QString GeneratorOverlay::previewId() const {
	return generatorTitle().toLower().replace(' ', '-');
}

// ---------- Utility helpers ----------

QPainterPath GeneratorOverlay::centerInWorkArea(const QPainterPath &path) const {
	if (!host_ || path.isEmpty()) return path;
	const QRectF wa = host_->hostWorkAreaRect();
	const QRectF bounds = path.boundingRect();
	if (bounds.isNull()) return path;
	const QPointF delta(wa.center().x() - bounds.center().x(),
						wa.center().y() - bounds.center().y());
	return QTransform::fromTranslate(delta.x(), delta.y()).map(path);
}

QPainterPath GeneratorOverlay::shapesToPreviewPath(
	const QVector<laserapp::SvgShape> &shapes) const {
	QPainterPath pp;
	QRectF bounds;
	for (const auto &s : shapes) {
		QPainterPath sp;
		if (s.type == laserapp::SvgShapeType::Path) {
			sp = QTransform::fromTranslate(s.translate.x(), s.translate.y()).map(s.path);
		} else if (s.type == laserapp::SvgShapeType::Rect) {
			sp.addRect(s.rect);
			if (!s.translate.isNull())
				sp = QTransform::fromTranslate(s.translate.x(), s.translate.y()).map(sp);
		} else if (s.type == laserapp::SvgShapeType::Circle) {
			const double r = s.rect.width();
			sp.addEllipse(s.p1, r, r);
			if (!s.translate.isNull())
				sp = QTransform::fromTranslate(s.translate.x(), s.translate.y()).map(sp);
		} else if (s.type == laserapp::SvgShapeType::Ellipse) {
			sp.addEllipse(s.rect);
			if (!s.translate.isNull())
				sp = QTransform::fromTranslate(s.translate.x(), s.translate.y()).map(sp);
		}
		if (!sp.isEmpty()) {
			bounds = bounds.isNull() ? sp.boundingRect() : bounds.united(sp.boundingRect());
			pp.addPath(sp);
		}
	}
	return centerInWorkArea(pp);
}
