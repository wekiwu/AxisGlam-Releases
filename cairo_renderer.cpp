// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "cairo_renderer.h"

#include <QtCore/QDebug>

#if defined(LASERAPP_USE_LIBRSVG)
#include <cairo/cairo.h>

// Avoid pulling in the full GLib / librsvg headers here (these headers
// sometimes conflict with MSVC/C++ build flags). Declare minimal
// types and the subset of functions we use with C linkage instead.
extern "C" {
typedef unsigned char guint8;
typedef size_t gsize;
typedef int gboolean;
typedef struct _GError { char *message; } GError;
typedef struct _RsvgHandle RsvgHandle;
typedef struct { int width; int height; } RsvgDimensionData;

RsvgHandle* rsvg_handle_new_from_data(const guint8* data, gsize len, GError** error);
void rsvg_handle_get_dimensions(RsvgHandle* handle, RsvgDimensionData* dim);
gboolean rsvg_handle_render_cairo(RsvgHandle* handle, cairo_t* cr);
void g_error_free(GError* error);
void g_object_unref(void* object);
}
#endif

namespace laserapp {

bool renderSvgBytesWithCairo(const QByteArray &svgBytes, QImage &outImage, const QSize &targetPx)
{
#if defined(LASERAPP_USE_LIBRSVG)
    if (svgBytes.isEmpty()) {
        qWarning() << "cairo_renderer: empty svgBytes";
        return false;
    }

    // libglib >= 2.32 initializes threading and type system automatically
    // so explicit thread init is not required here.

    GError *gerr = nullptr;
    RsvgHandle *handle = rsvg_handle_new_from_data(reinterpret_cast<const guint8*>(svgBytes.constData()), (gsize)svgBytes.size(), &gerr);
    if (!handle) {
        qWarning() << "cairo_renderer: rsvg_handle_new_from_data failed:" << (gerr ? gerr->message : "(null)");
        if (gerr) g_error_free(gerr);
        return false;
    }

    RsvgDimensionData dim;
    rsvg_handle_get_dimensions(handle, &dim);
    int svg_w = dim.width > 0 ? dim.width : 1;
    int svg_h = dim.height > 0 ? dim.height : 1;

    int w = targetPx.width() > 0 ? targetPx.width() : svg_w;
    int h = targetPx.height() > 0 ? targetPx.height() : svg_h;

    cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
    if (!surface) {
        qWarning() << "cairo_renderer: failed to create cairo surface";
        g_object_unref(handle);
        return false;
    }

    cairo_t *cr = cairo_create(surface);
    if (!cr) {
        qWarning() << "cairo_renderer: failed to create cairo context";
        cairo_surface_destroy(surface);
        g_object_unref(handle);
        return false;
    }

    // Scale SVG to target size
    double sx = double(w) / double(svg_w);
    double sy = double(h) / double(svg_h);
    cairo_scale(cr, sx, sy);

    // Render SVG into the cairo context
    if (!rsvg_handle_render_cairo(handle, cr)) {
        qWarning() << "cairo_renderer: rsvg_handle_render_cairo failed";
        cairo_destroy(cr);
        cairo_surface_destroy(surface);
        g_object_unref(handle);
        return false;
    }

    cairo_destroy(cr);

    unsigned char *data = cairo_image_surface_get_data(surface);
    int stride = cairo_image_surface_get_stride(surface);
    int surf_w = cairo_image_surface_get_width(surface);
    int surf_h = cairo_image_surface_get_height(surface);

    // Copy into QImage (Format_ARGB32_Premultiplied)
    QImage img(surf_w, surf_h, QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < surf_h; ++y) {
        memcpy(img.scanLine(y), data + y * stride, surf_w * 4);
    }

    cairo_surface_destroy(surface);
    g_object_unref(handle);

    outImage = std::move(img);
    return true;
#else
    Q_UNUSED(svgBytes);
    Q_UNUSED(outImage);
    Q_UNUSED(targetPx);
    qWarning() << "cairo_renderer: stub renderer called. librsvg/cairo not enabled at build time.";
    return false;
#endif
}

} // namespace laserapp
