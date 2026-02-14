#pragma once

#include "material_preview_interface.h"

#if !defined(__ANDROID__)

namespace laserapp {

// Forward declaration
class MaterialPreview3DWidget;

/**
 * @brief Desktop implementation of IMaterialPreview3DWidget
 * 
 * Wraps the OpenGL-based MaterialPreview3DWidget class,
 * providing the abstract interface for 3D material preview.
 * Only available on desktop platforms (Linux, Windows, macOS).
 */
class MaterialPreview3DWidgetImpl final : public IMaterialPreview3DWidget {
public:
	explicit MaterialPreview3DWidgetImpl(QWidget *parent = nullptr);
	~MaterialPreview3DWidgetImpl() override;

	// Workpiece configuration
	void setWorkpieceSizeMm(double widthMm, double heightMm, double thicknessMm) override;

	// Material configuration
	void setMaterialType(MaterialType type) override;
	MaterialType materialType() const override;
	void setMaterialTexture(const QImage &texture) override;

	// Design rendering
	void setDesignImage(const QImage &design, const QRectF &designRectMm) override;

	// Visual effects
	void setBurnIntensity(double intensity) override;
	double burnIntensity() const override;

	// Visibility toggles
	void setShowGrid(bool show) override;
	bool showGrid() const override;

	void setShowCutLines(bool show) override;
	bool showCutLines() const override;

	// Cut path rendering
	void setCutPaths(const QVector<QVector<QPointF>> &paths) override;

	// View control
	void resetCamera() override;

	// Cleanup
	void clearAll() override;

	// Get the underlying widget
	QWidget *widget() override;

private:
	MaterialPreview3DWidget *impl_;
};

} // namespace laserapp

#endif // !defined(__ANDROID__)
