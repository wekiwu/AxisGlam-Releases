// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "canvas_compartment.h"
#include <QVector>

class QLabel;
class QPushButton;

/// Floating overlay providing quick access to all AI operations.
/// Clicking a button emits operationRequested() so the host can open
/// the AI Tools dock with that operation pre-selected.
class AiToolsCompartment : public CanvasCompartment {
	Q_OBJECT
public:
	explicit AiToolsCompartment(QWidget *parent = nullptr);

	void setCloudStatusText(const QString &text);

	/// Enable/disable image-dependent AI operations.
	/// Call from MainWindow when image selection changes.
	void setImageSelected(bool selected);

signals:
	void operationRequested(int operationIndex);
	void generateImageRequested();
	void smartCropRequested();
	void generateSvgRequested();
	void editSvgRequested();
	void styleSvgRequested();
	void marketplaceOpenRequested();
	void marketplaceRefreshRequested();

protected:
	void createContent() override;

private:
	QLabel *cloudStatusLabel_ = nullptr;
	QVector<QPushButton *> imageOpButtons_;
};
