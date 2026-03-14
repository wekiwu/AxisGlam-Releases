// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#ifndef AI_TOOLS_COMPARTMENT_H
#define AI_TOOLS_COMPARTMENT_H

#include "canvas_compartment.h"

class QLabel;

/**
 * @brief Floating overlay for AI-powered image tools.
 *
 * Provides quick access to all AI operations. Clicking a button
 * emits operationRequested() so the host can open the full AI Tools
 * dock with that operation pre-selected.
 */
class AiToolsCompartment : public CanvasCompartment {
	Q_OBJECT
public:
	explicit AiToolsCompartment(QWidget *parent = nullptr);
	void setCloudStatusText(const QString &text);

signals:
	/// Emitted when user clicks any AI operation button.
	/// @param operationIndex  Matches AiToolsPanel::Operation enum value.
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
};

#endif // AI_TOOLS_COMPARTMENT_H
