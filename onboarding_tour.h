// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QWidget>
#include <QVector>
#include <QString>
#include <QRect>
#include <functional>

class QLabel;
class QPushButton;

/// A lightweight onboarding tour that shows semi-transparent tooltip popovers
/// anchored to specific UI widgets. Steps progress via Next/Skip buttons.
class OnboardingTour : public QWidget {
	Q_OBJECT
public:
	struct Step {
		QString title;
		QString description;
		QWidget *anchor = nullptr;   ///< Widget to highlight (can be null for centered)
		Qt::Edge arrowEdge = Qt::BottomEdge; ///< Which edge of the anchor to attach to
	};

	explicit OnboardingTour(QWidget *parent = nullptr);

	void setSteps(const QVector<Step> &steps);
	void start();

signals:
	void tourFinished();

protected:
	void paintEvent(QPaintEvent *event) override;
	bool eventFilter(QObject *obj, QEvent *event) override;

private:
	void showStep(int index);
	void positionTooltip();
	void finish();

	QVector<Step> steps_;
	int currentStep_ = -1;
	QWidget *tooltipWidget_ = nullptr;
	QLabel *titleLabel_ = nullptr;
	QLabel *descLabel_ = nullptr;
	QLabel *stepLabel_ = nullptr;
	QPushButton *nextBtn_ = nullptr;
	QPushButton *skipBtn_ = nullptr;
};
