#include "material_preview_impl.h"

#if !defined(__ANDROID__)

#include "material_preview_3d.h"

namespace laserapp {

MaterialPreview3DWidgetImpl::MaterialPreview3DWidgetImpl(QWidget *parent)
	: impl_(new MaterialPreview3DWidget(parent))
{
}

MaterialPreview3DWidgetImpl::~MaterialPreview3DWidgetImpl() = default;

void MaterialPreview3DWidgetImpl::setWorkpieceSizeMm(double widthMm, double heightMm, double thicknessMm)
{
	impl_->setWorkpieceSizeMm(widthMm, heightMm, thicknessMm);
}

void MaterialPreview3DWidgetImpl::setMaterialType(MaterialType type)
{
	impl_->setMaterialType(type);
}

MaterialType MaterialPreview3DWidgetImpl::materialType() const
{
	return impl_->materialType();
}

void MaterialPreview3DWidgetImpl::setMaterialTexture(const QImage &texture)
{
	impl_->setMaterialTexture(texture);
}

void MaterialPreview3DWidgetImpl::setDesignImage(const QImage &design, const QRectF &designRectMm)
{
	impl_->setDesignImage(design, designRectMm);
}

void MaterialPreview3DWidgetImpl::setBurnIntensity(double intensity)
{
	impl_->setBurnIntensity(intensity);
}

double MaterialPreview3DWidgetImpl::burnIntensity() const
{
	return impl_->burnIntensity();
}

void MaterialPreview3DWidgetImpl::setShowGrid(bool show)
{
	impl_->setShowGrid(show);
}

bool MaterialPreview3DWidgetImpl::showGrid() const
{
	return impl_->showGrid();
}

void MaterialPreview3DWidgetImpl::setShowCutLines(bool show)
{
	impl_->setShowCutLines(show);
}

bool MaterialPreview3DWidgetImpl::showCutLines() const
{
	return impl_->showCutLines();
}

void MaterialPreview3DWidgetImpl::setCutPaths(const QVector<QVector<QPointF>> &paths)
{
	impl_->setCutPaths(paths);
}

void MaterialPreview3DWidgetImpl::resetCamera()
{
	impl_->resetCamera();
}

void MaterialPreview3DWidgetImpl::clearAll()
{
	impl_->clearAll();
}

QWidget *MaterialPreview3DWidgetImpl::widget()
{
	return impl_;
}

std::unique_ptr<IMaterialPreview3DWidget> createMaterialPreview3DWidget(QWidget *parent)
{
	return std::make_unique<MaterialPreview3DWidgetImpl>(parent);
}

} // namespace laserapp

#endif // !defined(__ANDROID__)
