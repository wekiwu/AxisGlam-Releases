// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "onboarding_tour.h"
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPainter>
#include <QPainterPath>
#include <QApplication>
#include <QEvent>
#include <QResizeEvent>

OnboardingTour::OnboardingTour(QWidget *parent)
	: QWidget(parent)
{
	setAttribute(Qt::WA_TransparentForMouseEvents, false);
	setAttribute(Qt::WA_DeleteOnClose);
	setWindowFlags(Qt::FramelessWindowHint);

	// Semi-transparent overlay covering the parent
	setStyleSheet(QStringLiteral("background: transparent;"));

	// Tooltip widget
	tooltipWidget_ = new QWidget(this);
	tooltipWidget_->setStyleSheet(
		QStringLiteral("QWidget { background: #2d2d3d; border: 2px solid #4CAF50; "
		"border-radius: 12px; }")
	);
	auto *tl = new QVBoxLayout(tooltipWidget_);
	tl->setContentsMargins(16, 12, 16, 12);
	tl->setSpacing(8);

	titleLabel_ = new QLabel(tooltipWidget_);
	QFont tf = titleLabel_->font();
	tf.setBold(true);
	tf.setPointSizeF(tf.pointSizeF() * 1.3);
	titleLabel_->setFont(tf);
	titleLabel_->setStyleSheet(QStringLiteral("color: #4CAF50; background: transparent; border: none;"));
	tl->addWidget(titleLabel_);

	descLabel_ = new QLabel(tooltipWidget_);
	descLabel_->setWordWrap(true);
	descLabel_->setStyleSheet(QStringLiteral("color: #ccc; background: transparent; border: none;"));
	tl->addWidget(descLabel_);

	auto *btnRow = new QHBoxLayout();
	btnRow->setSpacing(8);

	stepLabel_ = new QLabel(tooltipWidget_);
	stepLabel_->setStyleSheet(QStringLiteral("color: #666; font-size: 10pt; background: transparent; border: none;"));
	btnRow->addWidget(stepLabel_);
	btnRow->addStretch();

	skipBtn_ = new QPushButton(QStringLiteral("Skip Tour"), tooltipWidget_);
	skipBtn_->setStyleSheet(
		QStringLiteral("QPushButton { background: transparent; color: #888; border: none; padding: 6px 12px; } "
		"QPushButton:hover { color: white; }")
	);
	skipBtn_->setCursor(Qt::PointingHandCursor);
	btnRow->addWidget(skipBtn_);

	nextBtn_ = new QPushButton(QStringLiteral("Next →"), tooltipWidget_);
	nextBtn_->setStyleSheet(
		QStringLiteral("QPushButton { background: #4CAF50; color: white; font-weight: bold; "
		"padding: 8px 20px; border-radius: 6px; border: none; } "
		"QPushButton:hover { background: #66BB6A; }")
	);
	nextBtn_->setCursor(Qt::PointingHandCursor);
	btnRow->addWidget(nextBtn_);
	tl->addLayout(btnRow);

	const int maxTooltipWidth = parentWidget() ? qMin(340, int(parentWidget()->width() * 0.8)) : 340;
	tooltipWidget_->setFixedWidth(maxTooltipWidth);
	tooltipWidget_->hide();

	connect(nextBtn_, &QPushButton::clicked, this, [this] {
		if (currentStep_ + 1 < steps_.size())
			showStep(currentStep_ + 1);
		else
			finish();
	});
	connect(skipBtn_, &QPushButton::clicked, this, [this] { finish(); });

	if (parent) {
		parent->installEventFilter(this);
	}
}

void OnboardingTour::setSteps(const QVector<Step> &steps) {
	steps_ = steps;
}

void OnboardingTour::start() {
	if (steps_.isEmpty()) { finish(); return; }
	if (parentWidget()) {
		resize(parentWidget()->size());
		raise();
	}
	show();
	showStep(0);
}

void OnboardingTour::paintEvent(QPaintEvent *) {
	QPainter p(this);
	// Semi-transparent dark overlay
	p.fillRect(rect(), QColor(0, 0, 0, 140));

	// Cut out the anchor widget area if visible
	if (currentStep_ >= 0 && currentStep_ < steps_.size()) {
		QWidget *anchor = steps_[currentStep_].anchor;
		if (anchor && anchor->isVisible()) {
			const QRect ar = QRect(anchor->mapTo(this, QPoint(0, 0)), anchor->size());
			const QRect highlight = ar.adjusted(-4, -4, 4, 4);
			p.setCompositionMode(QPainter::CompositionMode_Clear);
			QPainterPath path;
			path.addRoundedRect(highlight, 8, 8);
			p.fillPath(path, Qt::transparent);
			p.setCompositionMode(QPainter::CompositionMode_SourceOver);
			// Draw highlight border
			p.setPen(QPen(QColor(76, 175, 80, 200), 2));
			p.drawRoundedRect(highlight, 8, 8);
		}
	}
}

bool OnboardingTour::eventFilter(QObject *obj, QEvent *event) {
	if (obj == parentWidget() && event->type() == QEvent::Resize) {
		resize(parentWidget()->size());
		positionTooltip();
	}
	return QWidget::eventFilter(obj, event);
}

void OnboardingTour::showStep(int index) {
	currentStep_ = index;
	const auto &step = steps_[index];
	titleLabel_->setText(step.title);
	descLabel_->setText(step.description);
	stepLabel_->setText(QStringLiteral("%1 / %2").arg(index + 1).arg(steps_.size()));

	if (index + 1 >= steps_.size())
		nextBtn_->setText(QStringLiteral("Done ✓"));
	else
		nextBtn_->setText(QStringLiteral("Next →"));

	tooltipWidget_->adjustSize();
	tooltipWidget_->show();
	positionTooltip();
	update(); // repaint overlay
}

void OnboardingTour::positionTooltip() {
	if (currentStep_ < 0 || currentStep_ >= steps_.size()) return;
	const auto &step = steps_[currentStep_];

	const int availableW = qMax(240, width() - 16);
	tooltipWidget_->setFixedWidth(qMin(360, availableW));
	tooltipWidget_->setMaximumHeight(qMax(180, height() - 16));
	tooltipWidget_->adjustSize();

	if (!step.anchor || !step.anchor->isVisible()) {
		// Center in parent
		const int x = (width() - tooltipWidget_->width()) / 2;
		const int y = (height() - tooltipWidget_->height()) / 2;
		tooltipWidget_->move(x, y);
		return;
	}

	const QRect ar = QRect(step.anchor->mapTo(this, QPoint(0, 0)), step.anchor->size());
	int x = 0, y = 0;
	constexpr int kMargin = 12;

	switch (step.arrowEdge) {
	case Qt::BottomEdge:
		x = ar.center().x() - tooltipWidget_->width() / 2;
		y = ar.bottom() + kMargin;
		break;
	case Qt::TopEdge:
		x = ar.center().x() - tooltipWidget_->width() / 2;
		y = ar.top() - tooltipWidget_->height() - kMargin;
		break;
	case Qt::LeftEdge:
		x = ar.left() - tooltipWidget_->width() - kMargin;
		y = ar.center().y() - tooltipWidget_->height() / 2;
		break;
	case Qt::RightEdge:
		x = ar.right() + kMargin;
		y = ar.center().y() - tooltipWidget_->height() / 2;
		break;
	}

	// Clamp to parent bounds
	x = qBound(8, x, width() - tooltipWidget_->width() - 8);
	y = qBound(8, y, height() - tooltipWidget_->height() - 8);
	tooltipWidget_->move(x, y);
}

void OnboardingTour::finish() {
	QSettings s;
	s.setValue(QStringLiteral("Onboarding/tourCompleted"), true);
	emit tourFinished();
	close();
}
