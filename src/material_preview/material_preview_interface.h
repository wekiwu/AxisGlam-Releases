#pragma once

#include <QWidget>
#include <QImage>
#include <QRectF>
#include <QVector>
#include <QPointF>
#include <memory>

// Forward declarations
namespace laserapp {
enum class MaterialType;
}

namespace laserapp {

/**
 * @brief Pure abstract interface for 3D material preview widget
 * 
 * This interface defines all functionality for rendering a 3D preview
 * of laser designs on material workpieces. It abstracts away the
 * underlying implementation to allow for platform-specific variants
 * (desktop OpenGL, Android stub, etc.).
 */
class IMaterialPreview3DWidget {
public:
	virtual ~IMaterialPreview3DWidget() = default;

	// Workpiece configuration
	virtual void setWorkpieceSizeMm(double widthMm, double heightMm, double thicknessMm) = 0;

	// Material configuration
	virtual void setMaterialType(MaterialType type) = 0;
	virtual MaterialType materialType() const = 0;
	virtual void setMaterialTexture(const QImage &texture) = 0;

	// Design rendering
	virtual void setDesignImage(const QImage &design, const QRectF &designRectMm) = 0;

	// Visual effects
	virtual void setBurnIntensity(double intensity) = 0;
	virtual double burnIntensity() const = 0;

	// Visibility toggles
	virtual void setShowGrid(bool show) = 0;
	virtual bool showGrid() const = 0;

	virtual void setShowCutLines(bool show) = 0;
	virtual bool showCutLines() const = 0;

	// Cut path rendering
	virtual void setCutPaths(const QVector<QVector<QPointF>> &paths) = 0;

	// View control
	virtual void resetCamera() = 0;

	// Cleanup
	virtual void clearAll() = 0;

	// Get the underlying widget (for layout purposes)
	virtual QWidget *widget() = 0;
};

/**
 * @brief Factory function to create a material preview widget
 * 
 * Creates the appropriate implementation based on the platform:
 * - Desktop: wraps laserapp::MaterialPreview3DWidget
 * - Android: returns a stub implementation
 * 
 * @param parent Optional parent widget
 * @return Unique pointer to IMaterialPreview3DWidget implementation
 */
std::unique_ptr<IMaterialPreview3DWidget> createMaterialPreview3DWidget(QWidget *parent = nullptr);

} // namespace laserapp
