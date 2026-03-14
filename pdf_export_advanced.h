// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QString>
#include <QSizeF>
#include <QMarginsF>
#include <QColor>
#include <QJsonObject>
#include <QVector>

class QPainter;
class QPdfWriter;

namespace laserapp {

struct SvgDocument;

// ══════════════════════════════════════════════════════════════
//  PDF Export Settings
// ══════════════════════════════════════════════════════════════

enum class PdfColorMode { RGB, CMYK, Grayscale };
enum class CropMarkStyle { None, Standard, Japanese };
enum class PdfPageSize {
    Custom, A3, A4, A5, Letter, Legal, Tabloid
};

struct PdfBleedSettings {
    double top    = 3.0;  // mm
    double bottom = 3.0;
    double left   = 3.0;
    double right  = 3.0;
    bool   uniform = true;

    QMarginsF toMargins() const { return {left, top, right, bottom}; }

    QJsonObject toJson() const;
    static PdfBleedSettings fromJson(const QJsonObject &obj);
};

struct PdfExportSettings {
    QString        outputPath;
    PdfPageSize    pageSize      = PdfPageSize::A4;
    QSizeF         customSizeMm;                // used when pageSize == Custom
    int            dpi           = 300;
    PdfColorMode   colorMode     = PdfColorMode::RGB;
    PdfBleedSettings bleed;
    CropMarkStyle  cropMarks     = CropMarkStyle::Standard;
    bool           registrationMarks = false;
    bool           colorBars     = false;
    bool           foldMarks     = false;
    bool           embedFonts    = true;
    bool           flattenTransparency = false;
    QString        title;
    QString        author;
    QString        subject;

    QSizeF pageSizeMm() const;

    QJsonObject toJson() const;
    static PdfExportSettings fromJson(const QJsonObject &obj);
};

// ══════════════════════════════════════════════════════════════
//  Multi-artboard support
// ══════════════════════════════════════════════════════════════

struct PdfArtboard {
    QString     name;
    SvgDocument *document = nullptr;  // non-owning
    QSizeF      overrideSize;         // {0,0} = use document size
    bool        enabled = true;
};

// ══════════════════════════════════════════════════════════════
//  PDF Export Engine
// ══════════════════════════════════════════════════════════════

class PdfExportEngine {
public:
    // ── Single-document export ─────────────────────────────
    static bool exportDocument(const SvgDocument &doc,
                               const PdfExportSettings &settings);

    // ── Multi-artboard export ──────────────────────────────
    static bool exportArtboards(const QVector<PdfArtboard> &artboards,
                                const PdfExportSettings &settings);

    // ── Printer marks ──────────────────────────────────────
    static void drawCropMarks(QPainter &painter, const QSizeF &trimSize,
                              const QMarginsF &bleed, CropMarkStyle style);
    static void drawRegistrationMarks(QPainter &painter,
                                       const QSizeF &trimSize,
                                       const QMarginsF &bleed);
    static void drawColorBars(QPainter &painter, const QSizeF &trimSize,
                              const QMarginsF &bleed);
    static void drawFoldMarks(QPainter &painter, const QSizeF &trimSize,
                              const QMarginsF &bleed);

private:
    static void renderDocumentToPage(QPainter &painter,
                                     const SvgDocument &doc,
                                     const QSizeF &trimSize,
                                     const QMarginsF &bleed);
    static QSizeF resolveTrimSize(const SvgDocument &doc,
                                  const PdfExportSettings &settings);
    static constexpr double kCropMarkLength = 8.0;   // mm
    static constexpr double kCropMarkOffset = 3.0;   // mm from trim edge
    static constexpr double kRegMarkRadius  = 5.0;   // mm
};

} // namespace laserapp
