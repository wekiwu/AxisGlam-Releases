#include "material_preview_interface.h"

#ifdef __ANDROID__

#include <QWidget>
#include <QImage>
#include <QRectF>
#include <QVector>
#include <QPointF>

namespace laserapp {

// MaterialType is forward declared in the interface
// For the Android stub, we just return a default value using the enum value directly
constexpr MaterialType DefaultMaterialType = static_cast<MaterialType>(0);  // Assuming first enum value

/**
 * @brief Android stub implementation of IMaterialPreview3DWidget
 * 
 * Provides an empty no-op implementation of the material preview interface
 * for Android builds. Since full 3D OpenGL rendering is not available,
 * this stub allows the application to compile and run on Android
 * without the 3D preview functionality.
 */
class MaterialPreview3DWidgetStub final : public IMaterialPreview3DWidget {
public:
	explicit MaterialPreview3DWidgetStub(QWidget *parent = nullptr)
		: parent_(parent)
	{
	}

	~MaterialPreview3DWidgetStub() override = default;

	// Workpiece configuration
	void setWorkpieceSizeMm(double, double, double) override
	{
		// No-op for Android
	}

	// Material configuration
	void setMaterialType(MaterialType) override
	{
		// No-op for Android
	}

	MaterialType materialType() const override
	{
		// Return Plywood as default (first enum value)
		return (MaterialType)0;
	}

	void setMaterialTexture(const QImage &) override
	{
		// No-op for Android
	}

	// Design rendering
	void setDesignImage(const QImage &, const QRectF &) override
	{
		// No-op for Android
	}

	// Visual effects
	void setBurnIntensity(double) override
	{
		// No-op for Android
	}

	double burnIntensity() const override
	{
		return 0.7;  // Return default
	}

	// Visibility toggles
	void setShowGrid(bool) override
	{
		// No-op for Android
	}

	bool showGrid() const override
	{
		return true;  // Return default
	}

	void setShowCutLines(bool) override
	{
		// No-op for Android
	}

	bool showCutLines() const override
	{
		return true;  // Return default
	}

	// Cut path rendering
	void setCutPaths(const QVector<QVector<QPointF>> &) override
	{
		// No-op for Android
	}

	// View control
	void resetCamera() override
	{
		// No-op for Android
	}

	// Cleanup
	void clearAll() override
	{
		// No-op for Android
	}

	// Get the underlying widget
	QWidget *widget() override
	{
		return parent_;
	}

private:
	QWidget *parent_;
};

// Factory function implementation
std::unique_ptr<IMaterialPreview3DWidget> createMaterialPreview3DWidget(QWidget *parent)
{
	return std::make_unique<MaterialPreview3DWidgetStub>(parent);
}

} // namespace laserapp

#endif // __ANDROID__
