// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "pdf_export_advanced.h"
#include "svg_structured.h"

#include <QPdfWriter>
#include <QPainter>
#include <QPen>
#include <QPageSize>
#include <QJsonArray>
#include <cmath>

namespace laserapp {

// ══════════════════════════════════════════════════════════════
//  PdfBleedSettings serialization
// ══════════════════════════════════════════════════════════════

QJsonObject PdfBleedSettings::toJson() const
{
    return QJsonObject{
        {QStringLiteral("t"), top},    {QStringLiteral("b"), bottom},
        {QStringLiteral("l"), left},   {QStringLiteral("r"), right},
        {QStringLiteral("u"), uniform},
    };
}

PdfBleedSettings PdfBleedSettings::fromJson(const QJsonObject &obj)
{
    PdfBleedSettings s;
    s.top     = obj[QStringLiteral("t")].toDouble(3);
    s.bottom  = obj[QStringLiteral("b")].toDouble(3);
    s.left    = obj[QStringLiteral("l")].toDouble(3);
    s.right   = obj[QStringLiteral("r")].toDouble(3);
    s.uniform = obj[QStringLiteral("u")].toBool(true);
    return s;
}

// ══════════════════════════════════════════════════════════════
//  PdfExportSettings
// ══════════════════════════════════════════════════════════════

QSizeF PdfExportSettings::pageSizeMm() const
{
    switch (pageSize) {
    case PdfPageSize::A3:      return {297, 420};
    case PdfPageSize::A4:      return {210, 297};
    case PdfPageSize::A5:      return {148, 210};
    case PdfPageSize::Letter:  return {215.9, 279.4};
    case PdfPageSize::Legal:   return {215.9, 355.6};
    case PdfPageSize::Tabloid: return {279.4, 431.8};
    case PdfPageSize::Custom:  return customSizeMm;
    }
    return {210, 297};
}

QJsonObject PdfExportSettings::toJson() const
{
    return QJsonObject{
        {QStringLiteral("path"),     outputPath},
        {QStringLiteral("pageSize"), static_cast<int>(pageSize)},
        {QStringLiteral("cwMm"),     customSizeMm.width()},
        {QStringLiteral("chMm"),     customSizeMm.height()},
        {QStringLiteral("dpi"),      dpi},
        {QStringLiteral("color"),    static_cast<int>(colorMode)},
        {QStringLiteral("bleed"),    bleed.toJson()},
        {QStringLiteral("crops"),    static_cast<int>(cropMarks)},
        {QStringLiteral("reg"),      registrationMarks},
        {QStringLiteral("bars"),     colorBars},
        {QStringLiteral("fold"),     foldMarks},
        {QStringLiteral("fonts"),    embedFonts},
        {QStringLiteral("flatten"),  flattenTransparency},
        {QStringLiteral("title"),    title},
        {QStringLiteral("author"),   author},
    };
}

PdfExportSettings PdfExportSettings::fromJson(const QJsonObject &obj)
{
    PdfExportSettings s;
    s.outputPath   = obj[QStringLiteral("path")].toString();
    s.pageSize     = static_cast<PdfPageSize>(obj[QStringLiteral("pageSize")].toInt());
    s.customSizeMm = QSizeF(obj[QStringLiteral("cwMm")].toDouble(),
                             obj[QStringLiteral("chMm")].toDouble());
    s.dpi          = obj[QStringLiteral("dpi")].toInt(300);
    s.colorMode    = static_cast<PdfColorMode>(obj[QStringLiteral("color")].toInt());
    s.bleed        = PdfBleedSettings::fromJson(obj[QStringLiteral("bleed")].toObject());
    s.cropMarks    = static_cast<CropMarkStyle>(obj[QStringLiteral("crops")].toInt());
    s.registrationMarks = obj[QStringLiteral("reg")].toBool();
    s.colorBars    = obj[QStringLiteral("bars")].toBool();
    s.foldMarks    = obj[QStringLiteral("fold")].toBool();
    s.embedFonts   = obj[QStringLiteral("fonts")].toBool(true);
    s.flattenTransparency = obj[QStringLiteral("flatten")].toBool();
    s.title        = obj[QStringLiteral("title")].toString();
    s.author       = obj[QStringLiteral("author")].toString();
    return s;
}

// ══════════════════════════════════════════════════════════════
//  Resolve trim size from document
// ══════════════════════════════════════════════════════════════

QSizeF PdfExportEngine::resolveTrimSize(const SvgDocument &doc,
                                         const PdfExportSettings &settings)
{
    if (settings.pageSize != PdfPageSize::Custom)
        return settings.pageSizeMm();

    double w = doc.width.toDouble();
    double h = doc.height.toDouble();
    if (w > 0 && h > 0) return {w, h};
    return settings.pageSizeMm();
}

// ══════════════════════════════════════════════════════════════
//  Document rendering onto a PDF page
// ══════════════════════════════════════════════════════════════

void PdfExportEngine::renderDocumentToPage(QPainter &painter,
                                            const SvgDocument &doc,
                                            const QSizeF &trimSize,
                                            const QMarginsF &bleed)
{
    // Transform so that (0,0) is the trim box origin (inside bleed margin)
    painter.save();

    // Scale from mm to device units
    // QPdfWriter uses its own coordinate system; we work in mm via setPageSizeMM
    painter.translate(bleed.left(), bleed.top());

    // Compute scale from doc coords to trim size
    double docW = doc.width.toDouble();
    double docH = doc.height.toDouble();
    if (docW > 0 && docH > 0) {
        double sx = trimSize.width()  / docW;
        double sy = trimSize.height() / docH;
        painter.scale(sx, sy);
    }

    // Render each shape
    for (const auto &shape : doc.shapes) {
        painter.save();

        // Apply shape transform
        if (shape.rotationDeg != 0)
            painter.rotate(shape.rotationDeg);
        if (!shape.translate.isNull())
            painter.translate(shape.translate);

        QPen pen(shape.style.stroke);
        pen.setWidthF(shape.style.strokeWidth);
        pen.setStyle(shape.style.strokeStyle);
        painter.setPen(pen);

        if (!shape.style.fillNone)
            painter.setBrush(QBrush(shape.style.fill));
        else
            painter.setBrush(Qt::NoBrush);

        switch (shape.type) {
        case SvgShapeType::Rect:
            painter.drawRect(shape.rect);
            break;
        case SvgShapeType::Circle:
        case SvgShapeType::Ellipse:
            painter.drawEllipse(shape.rect);
            break;
        case SvgShapeType::Line:
            painter.drawLine(shape.p1, shape.p2);
            break;
        case SvgShapeType::Polyline:
            if (!shape.points.isEmpty())
                painter.drawPolyline(shape.points.constData(), shape.points.size());
            break;
        case SvgShapeType::Polygon:
            if (!shape.points.isEmpty())
                painter.drawPolygon(shape.points.constData(), shape.points.size());
            break;
        case SvgShapeType::Path:
            painter.drawPath(shape.path);
            break;
        case SvgShapeType::Text: {
            QFont font(shape.fontFamily, static_cast<int>(shape.fontSize));
            font.setBold(shape.fontBold);
            font.setItalic(shape.fontItalic);
            if (shape.letterSpacing != 0)
                font.setLetterSpacing(QFont::AbsoluteSpacing, shape.letterSpacing);
            painter.setFont(font);
            painter.drawText(shape.rect, Qt::AlignLeft | Qt::TextWordWrap, shape.text);
            break;
        }
        case SvgShapeType::Image:
            if (!shape.href.isEmpty()) {
                QImage img;
                if (shape.href.startsWith(QStringLiteral("data:")))
                    img.loadFromData(QByteArray::fromBase64(
                        shape.href.mid(shape.href.indexOf(QLatin1Char(',')) + 1).toLatin1()));
                else
                    img.load(shape.href);
                if (!img.isNull())
                    painter.drawImage(shape.rect, img);
            }
            break;
        }
        painter.restore();
    }

    painter.restore();
}

// ══════════════════════════════════════════════════════════════
//  Crop marks
// ══════════════════════════════════════════════════════════════

void PdfExportEngine::drawCropMarks(QPainter &painter, const QSizeF &trimSize,
                                     const QMarginsF &bleed, CropMarkStyle style)
{
    if (style == CropMarkStyle::None) return;

    painter.save();
    QPen pen(Qt::black);
    pen.setWidthF(0.25); // 0.25mm = standard crop mark weight
    painter.setPen(pen);
    painter.setBrush(Qt::NoBrush);

    double x0 = bleed.left();           // trim left
    double y0 = bleed.top();            // trim top
    double x1 = x0 + trimSize.width();  // trim right
    double y1 = y0 + trimSize.height(); // trim bottom
    double len = kCropMarkLength;
    double off = kCropMarkOffset;

    // Top-left
    painter.drawLine(QPointF(x0, y0 - off), QPointF(x0, y0 - off - len));
    painter.drawLine(QPointF(x0 - off, y0), QPointF(x0 - off - len, y0));
    // Top-right
    painter.drawLine(QPointF(x1, y0 - off), QPointF(x1, y0 - off - len));
    painter.drawLine(QPointF(x1 + off, y0), QPointF(x1 + off + len, y0));
    // Bottom-left
    painter.drawLine(QPointF(x0, y1 + off), QPointF(x0, y1 + off + len));
    painter.drawLine(QPointF(x0 - off, y1), QPointF(x0 - off - len, y1));
    // Bottom-right
    painter.drawLine(QPointF(x1, y1 + off), QPointF(x1, y1 + off + len));
    painter.drawLine(QPointF(x1 + off, y1), QPointF(x1 + off + len, y1));

    if (style == CropMarkStyle::Japanese) {
        // Japanese marks add center marks on each edge
        double cx = x0 + trimSize.width() * 0.5;
        double cy = y0 + trimSize.height() * 0.5;
        painter.drawLine(QPointF(cx, y0 - off), QPointF(cx, y0 - off - len));
        painter.drawLine(QPointF(cx, y1 + off), QPointF(cx, y1 + off + len));
        painter.drawLine(QPointF(x0 - off, cy), QPointF(x0 - off - len, cy));
        painter.drawLine(QPointF(x1 + off, cy), QPointF(x1 + off + len, cy));
    }

    painter.restore();
}

// ══════════════════════════════════════════════════════════════
//  Registration marks
// ══════════════════════════════════════════════════════════════

void PdfExportEngine::drawRegistrationMarks(QPainter &painter,
                                              const QSizeF &trimSize,
                                              const QMarginsF &bleed)
{
    painter.save();
    QPen pen(Qt::black);
    pen.setWidthF(0.25);
    painter.setPen(pen);
    painter.setBrush(Qt::NoBrush);

    double x0 = bleed.left(), y0 = bleed.top();
    double cx = x0 + trimSize.width() * 0.5;
    double cy = y0 + trimSize.height() * 0.5;
    double r = kRegMarkRadius;

    // Standard registration mark: circle + crosshair
    auto drawRegMark = [&](double mx, double my) {
        painter.drawEllipse(QPointF(mx, my), r, r);
        painter.drawLine(QPointF(mx - r * 1.5, my), QPointF(mx + r * 1.5, my));
        painter.drawLine(QPointF(mx, my - r * 1.5), QPointF(mx, my + r * 1.5));
    };

    double offset = bleed.top() * 0.5;
    drawRegMark(cx, y0 - offset);                              // top center
    drawRegMark(cx, y0 + trimSize.height() + offset);          // bottom center
    drawRegMark(x0 - bleed.left() * 0.5, cy);                 // left center
    drawRegMark(x0 + trimSize.width() + bleed.right() * 0.5, cy); // right center

    painter.restore();
}

// ══════════════════════════════════════════════════════════════
//  Color bars
// ══════════════════════════════════════════════════════════════

void PdfExportEngine::drawColorBars(QPainter &painter, const QSizeF &trimSize,
                                     const QMarginsF &bleed)
{
    painter.save();
    painter.setPen(Qt::NoPen);

    double x0 = bleed.left();
    double y  = bleed.top() - bleed.top() * 0.5 - 2; // above trim
    double barW = 4.0, barH = 4.0;

    // CMYK process bar
    QColor bars[] = {Qt::cyan, Qt::magenta, Qt::yellow, Qt::black,
                     Qt::red, Qt::green, Qt::blue, Qt::white};
    for (int i = 0; i < 8; ++i) {
        painter.setBrush(bars[i]);
        painter.drawRect(QRectF(x0 + i * (barW + 1), y, barW, barH));
    }

    // Grayscale ramp
    double gx = x0 + trimSize.width() - 11 * (barW + 1);
    for (int i = 0; i <= 10; ++i) {
        int v = i * 25;
        painter.setBrush(QColor(v, v, v));
        painter.drawRect(QRectF(gx + i * (barW + 1), y, barW, barH));
    }

    painter.restore();
}

// ══════════════════════════════════════════════════════════════
//  Fold marks
// ══════════════════════════════════════════════════════════════

void PdfExportEngine::drawFoldMarks(QPainter &painter, const QSizeF &trimSize,
                                     const QMarginsF &bleed)
{
    painter.save();
    QPen pen(Qt::black);
    pen.setWidthF(0.15);
    pen.setStyle(Qt::DashLine);
    painter.setPen(pen);

    double x0 = bleed.left(), y0 = bleed.top();
    double halfW = trimSize.width() * 0.5;
    double halfH = trimSize.height() * 0.5;

    // Vertical center fold
    painter.drawLine(QPointF(x0 + halfW, y0 - 4), QPointF(x0 + halfW, y0));
    painter.drawLine(QPointF(x0 + halfW, y0 + trimSize.height()),
                     QPointF(x0 + halfW, y0 + trimSize.height() + 4));
    // Horizontal center fold
    painter.drawLine(QPointF(x0 - 4, y0 + halfH), QPointF(x0, y0 + halfH));
    painter.drawLine(QPointF(x0 + trimSize.width(), y0 + halfH),
                     QPointF(x0 + trimSize.width() + 4, y0 + halfH));

    painter.restore();
}

// ══════════════════════════════════════════════════════════════
//  Single-document PDF export
// ══════════════════════════════════════════════════════════════

bool PdfExportEngine::exportDocument(const SvgDocument &doc,
                                      const PdfExportSettings &settings)
{
    QSizeF trimSize = resolveTrimSize(doc, settings);
    QMarginsF bleedM = settings.bleed.toMargins();

    // Total page size = trim + bleed + margin for marks
    double markMargin = (settings.cropMarks != CropMarkStyle::None ||
                         settings.registrationMarks) ? 15.0 : 0.0;
    QSizeF fullPage(trimSize.width()  + bleedM.left() + bleedM.right()  + markMargin * 2,
                    trimSize.height() + bleedM.top()  + bleedM.bottom() + markMargin * 2);

    QPdfWriter writer(settings.outputPath);
    writer.setPageSize(QPageSize(fullPage, QPageSize::Millimeter));
    writer.setResolution(settings.dpi);
    writer.setTitle(settings.title);
    writer.setCreator(QStringLiteral("AxisGlam"));

    // Set margins to zero — we manage our own bleed
    writer.setPageMargins(QMarginsF(0, 0, 0, 0));

    QPainter painter;
    if (!painter.begin(&writer)) return false;

    // Scale painter: QPdfWriter units are in device pixels at DPI
    double scale = settings.dpi / 25.4; // pixels per mm
    painter.scale(scale, scale);

    // Offset for mark margin
    painter.translate(markMargin, markMargin);

    // Render document content (with bleed overflow)
    renderDocumentToPage(painter, doc, trimSize, bleedM);

    // Draw printer marks
    drawCropMarks(painter, trimSize, bleedM, settings.cropMarks);
    if (settings.registrationMarks)
        drawRegistrationMarks(painter, trimSize, bleedM);
    if (settings.colorBars)
        drawColorBars(painter, trimSize, bleedM);
    if (settings.foldMarks)
        drawFoldMarks(painter, trimSize, bleedM);

    painter.end();
    return true;
}

// ══════════════════════════════════════════════════════════════
//  Multi-artboard PDF export
// ══════════════════════════════════════════════════════════════

bool PdfExportEngine::exportArtboards(const QVector<PdfArtboard> &artboards,
                                       const PdfExportSettings &settings)
{
    if (artboards.isEmpty()) return false;

    // Find first enabled artboard
    int firstIdx = -1;
    for (int i = 0; i < artboards.size(); ++i) {
        if (artboards[i].enabled && artboards[i].document) {
            firstIdx = i; break;
        }
    }
    if (firstIdx < 0) return false;

    const auto &first = artboards[firstIdx];
    QSizeF trimSize = first.overrideSize.isValid()
        ? first.overrideSize
        : resolveTrimSize(*first.document, settings);
    QMarginsF bleedM = settings.bleed.toMargins();
    double markMargin = (settings.cropMarks != CropMarkStyle::None) ? 15.0 : 0.0;
    QSizeF fullPage(trimSize.width()  + bleedM.left() + bleedM.right()  + markMargin * 2,
                    trimSize.height() + bleedM.top()  + bleedM.bottom() + markMargin * 2);

    QPdfWriter writer(settings.outputPath);
    writer.setPageSize(QPageSize(fullPage, QPageSize::Millimeter));
    writer.setResolution(settings.dpi);
    writer.setTitle(settings.title);
    writer.setCreator(QStringLiteral("AxisGlam"));
    writer.setPageMargins(QMarginsF(0, 0, 0, 0));

    QPainter painter;
    if (!painter.begin(&writer)) return false;

    double scale = settings.dpi / 25.4;
    bool firstPage = true;

    for (const auto &ab : artboards) {
        if (!ab.enabled || !ab.document) continue;

        if (!firstPage) {
            // Recalculate page size for this artboard
            QSizeF abTrim = ab.overrideSize.isValid()
                ? ab.overrideSize
                : resolveTrimSize(*ab.document, settings);
            QSizeF abFull(abTrim.width()  + bleedM.left() + bleedM.right()  + markMargin * 2,
                          abTrim.height() + bleedM.top()  + bleedM.bottom() + markMargin * 2);
            writer.setPageSize(QPageSize(abFull, QPageSize::Millimeter));
            writer.newPage();
            trimSize = abTrim;
        }
        firstPage = false;

        painter.save();
        painter.scale(scale, scale);
        painter.translate(markMargin, markMargin);

        renderDocumentToPage(painter, *ab.document, trimSize, bleedM);
        drawCropMarks(painter, trimSize, bleedM, settings.cropMarks);
        if (settings.registrationMarks)
            drawRegistrationMarks(painter, trimSize, bleedM);
        if (settings.colorBars)
            drawColorBars(painter, trimSize, bleedM);
        if (settings.foldMarks)
            drawFoldMarks(painter, trimSize, bleedM);

        painter.restore();
    }

    painter.end();
    return true;
}

} // namespace laserapp
