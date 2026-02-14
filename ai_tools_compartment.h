#ifndef AI_TOOLS_COMPARTMENT_H
#define AI_TOOLS_COMPARTMENT_H

#include "canvas_compartment.h"
#include <QPushButton>

/**
 * @brief Floating overlay for AI-powered image enhancement tools.
 * 
 * Provides quick access to background removal, upscaling, and enhancement
 * when working with raster images. Positioned near the raster tools bar
 * for convenient access during image editing workflow.
 */
class AiToolsCompartment : public CanvasCompartment {
	Q_OBJECT
public:
	explicit AiToolsCompartment(QWidget *parent = nullptr);

signals:
	/// Emitted when user requests background removal
	void removeBackgroundRequested();
	
	/// Emitted when user requests 2x upscaling
	void upscale2xRequested();
	
	/// Emitted when user requests 4x upscaling
	void upscale4xRequested();
	
	/// Emitted when user requests auto enhancement
	void autoEnhanceRequested();

protected:
	void createContent() override;

private:
	QPushButton *removeBgButton_ = nullptr;
	QPushButton *upscale2xButton_ = nullptr;
	QPushButton *upscale4xButton_ = nullptr;
	QPushButton *enhanceButton_ = nullptr;
};

#endif // AI_TOOLS_COMPARTMENT_H
