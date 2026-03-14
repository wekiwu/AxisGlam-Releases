// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
#include "svg_structured.h"
#include <QHash>
#include <QJsonObject>
#include <QRectF>
#include <QSizeF>
#include <QString>
#include <QVector>

namespace laserapp {

// ═══════════════════════════════════════════════════════════════
//  Magic Resize — auto-adapt designs to multiple format presets
// ═══════════════════════════════════════════════════════════════

/// A target output format (e.g. "Instagram Post 1080×1080").
struct ResizePreset {
    QString id;               ///< Unique slug ("instagram_post", "a4_portrait", etc.)
    QString category;         ///< "Social Media", "Print", "Presentation", "Ad", "Custom"
    QString displayName;      ///< Human-readable label
    double widthMm  = 0.0;   ///< Target width in mm (0 = pixel-only preset)
    double heightMm = 0.0;   ///< Target height in mm
    int    widthPx  = 0;     ///< Target width in px (for screen formats)
    int    heightPx = 0;     ///< Target height in px
    double dpi      = 96.0;  ///< Output resolution
    bool   landscape = false; ///< If true, interpret width > height
};

/// How a shape should respond to canvas resizing.
enum class ResizeBehavior {
    ScaleProportional,  ///< Scale uniformly relative to canvas
    ScaleToFit,         ///< Stretch to fill new canvas
    Anchor,             ///< Stay at same absolute position & size
    FlowReposition,     ///< Move to maintain relative position (% of canvas)
    Hide,               ///< Drop this shape when canvas becomes too small
};

/// Per-shape override for resize behavior.
struct ShapeResizeRule {
    int shapeIndex = -1;
    ResizeBehavior behavior = ResizeBehavior::FlowReposition;
    double minVisibleWidthMm  = 0.0;  ///< Hide shape if canvas < this width
    double minVisibleHeightMm = 0.0;
    double anchorMarginLeft   = 0.0;  ///< Anchor offsets (mm from edge)
    double anchorMarginTop    = 0.0;
    double anchorMarginRight  = 0.0;
    double anchorMarginBottom = 0.0;

    QJsonObject toJson() const;
    static ShapeResizeRule fromJson(const QJsonObject &obj);
};

/// Result of resizing a document to a preset.
struct ResizeResult {
    SvgDocument document;     ///< Resized copy
    ResizePreset preset;      ///< Preset used
    QVector<int> hiddenShapes;///< Shapes hidden due to size constraints
    bool success = false;
};

/// Engine that produces multiple format variants from one master design.
class MagicResizeEngine {
public:
    MagicResizeEngine() = default;

    // ── Preset library ─────────────────────────────────────────
    static QVector<ResizePreset> builtInPresets();
    void addCustomPreset(const ResizePreset &preset);
    void removeCustomPreset(const QString &id);
    QVector<ResizePreset> allPresets() const;
    const ResizePreset *preset(const QString &id) const;

    // ── Per-shape rules ────────────────────────────────────────
    void setShapeRule(int shapeIndex, const ShapeResizeRule &rule);
    void removeShapeRule(int shapeIndex);
    ShapeResizeRule shapeRule(int shapeIndex) const;

    // ── Resize operations ──────────────────────────────────────
    /// Resize a document to a single preset. Non-destructive (returns copy).
    ResizeResult resize(const SvgDocument &source, const QString &presetId) const;

    /// Batch-resize to multiple presets at once.
    QVector<ResizeResult> resizeBatch(const SvgDocument &source,
                                      const QVector<QString> &presetIds) const;

    /// Infer best resize behavior for each shape based on its role.
    void autoAssignBehaviors(const SvgDocument &doc);

    // ── Serialization ──────────────────────────────────────────
    QJsonObject toJson() const;
    static MagicResizeEngine fromJson(const QJsonObject &obj);

private:
    QVector<ResizePreset> customPresets_;
    QHash<int, ShapeResizeRule> shapeRules_;

    static QSizeF presetSizeMm(const ResizePreset &p);
    static void repositionShape(SvgShape &shape, const QSizeF &oldSize,
                                const QSizeF &newSize,
                                const ShapeResizeRule &rule);
};

} // namespace laserapp
