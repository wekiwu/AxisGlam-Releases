// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "generator_overlay.h"
#include "svg_view.h"

#include <QFormLayout>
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

	scrollArea_ = new QScrollArea(getContentWidget());
	scrollArea_->setWidgetResizable(true);
	scrollArea_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	scrollArea_->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
	scrollArea_->setFrameShape(QFrame::NoFrame);
	scrollArea_->setStyleSheet(
		QStringLiteral("QScrollArea { background: transparent; border: none; }"
					   "QScrollBar:vertical { background: rgba(255,255,255,0.03); width: 6px; border-radius: 3px; }"
					   "QScrollBar::handle:vertical { background: rgba(64,180,255,0.25); min-height: 20px; border-radius: 3px; }"
					   "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }"));

	auto *formWidget = new QWidget(scrollArea_);
	formWidget->setStyleSheet(QStringLiteral("background: transparent;"));
	form_ = new QFormLayout(formWidget);
	form_->setContentsMargins(4, 2, 4, 2);
	form_->setSpacing(4);
	form_->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
	form_->setLabelAlignment(Qt::AlignLeft);

	scrollArea_->setWidget(formWidget);
	contentLayout()->addWidget(scrollArea_);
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
