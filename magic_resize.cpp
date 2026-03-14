// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "magic_resize.h"
#include "svg_structured.h"

#include <QJsonArray>
#include <algorithm>
#include <cmath>

namespace laserapp {

// ═══════════════════════════════════════════════════════════════
//  ShapeResizeRule serialization
// ═══════════════════════════════════════════════════════════════

QJsonObject ShapeResizeRule::toJson() const
{
    return QJsonObject{
        {QStringLiteral("shapeIndex"), shapeIndex},
        {QStringLiteral("behavior"), static_cast<int>(behavior)},
        {QStringLiteral("minVisibleW"), minVisibleWidthMm},
        {QStringLiteral("minVisibleH"), minVisibleHeightMm},
        {QStringLiteral("marginL"), anchorMarginLeft},
        {QStringLiteral("marginT"), anchorMarginTop},
        {QStringLiteral("marginR"), anchorMarginRight},
        {QStringLiteral("marginB"), anchorMarginBottom},
    };
}

ShapeResizeRule ShapeResizeRule::fromJson(const QJsonObject &obj)
{
    ShapeResizeRule r;
    r.shapeIndex          = obj[QStringLiteral("shapeIndex")].toInt(-1);
    r.behavior            = static_cast<ResizeBehavior>(obj[QStringLiteral("behavior")].toInt(3));
    r.minVisibleWidthMm   = obj[QStringLiteral("minVisibleW")].toDouble();
    r.minVisibleHeightMm  = obj[QStringLiteral("minVisibleH")].toDouble();
    r.anchorMarginLeft    = obj[QStringLiteral("marginL")].toDouble();
    r.anchorMarginTop     = obj[QStringLiteral("marginT")].toDouble();
    r.anchorMarginRight   = obj[QStringLiteral("marginR")].toDouble();
    r.anchorMarginBottom  = obj[QStringLiteral("marginB")].toDouble();
    return r;
}

// ═══════════════════════════════════════════════════════════════
//  Built-in presets
// ═══════════════════════════════════════════════════════════════

QVector<ResizePreset> MagicResizeEngine::builtInPresets()
{
    return {
        // Social Media (pixels @ 96 dpi)
        {QStringLiteral("instagram_post"),    QStringLiteral("Social Media"),  QStringLiteral("Instagram Post"),       0, 0, 1080, 1080, 96, false},
        {QStringLiteral("instagram_story"),   QStringLiteral("Social Media"),  QStringLiteral("Instagram Story"),      0, 0, 1080, 1920, 96, false},
        {QStringLiteral("facebook_post"),     QStringLiteral("Social Media"),  QStringLiteral("Facebook Post"),        0, 0, 1200,  630, 96, true},
        {QStringLiteral("facebook_cover"),    QStringLiteral("Social Media"),  QStringLiteral("Facebook Cover"),       0, 0,  820,  312, 96, true},
        {QStringLiteral("twitter_post"),      QStringLiteral("Social Media"),  QStringLiteral("X / Twitter Post"),     0, 0, 1200,  675, 96, true},
        {QStringLiteral("linkedin_post"),     QStringLiteral("Social Media"),  QStringLiteral("LinkedIn Post"),        0, 0, 1200,  627, 96, true},
        {QStringLiteral("youtube_thumbnail"), QStringLiteral("Social Media"),  QStringLiteral("YouTube Thumbnail"),    0, 0, 1280,  720, 96, true},
        {QStringLiteral("pinterest_pin"),     QStringLiteral("Social Media"),  QStringLiteral("Pinterest Pin"),        0, 0, 1000, 1500, 96, false},
        {QStringLiteral("tiktok_video"),      QStringLiteral("Social Media"),  QStringLiteral("TikTok / Reels"),       0, 0, 1080, 1920, 96, false},

        // Presentation
        {QStringLiteral("presentation_16_9"), QStringLiteral("Presentation"), QStringLiteral("Presentation 16:9"),    0, 0, 1920, 1080, 96, true},
        {QStringLiteral("presentation_4_3"),  QStringLiteral("Presentation"), QStringLiteral("Presentation 4:3"),     0, 0, 1024,  768, 96, true},

        // Print (mm @ 300 dpi)
        {QStringLiteral("a4_portrait"),    QStringLiteral("Print"), QStringLiteral("A4 Portrait"),         210, 297, 0, 0, 300, false},
        {QStringLiteral("a4_landscape"),   QStringLiteral("Print"), QStringLiteral("A4 Landscape"),        297, 210, 0, 0, 300, true},
        {QStringLiteral("a3_portrait"),    QStringLiteral("Print"), QStringLiteral("A3 Portrait"),         297, 420, 0, 0, 300, false},
        {QStringLiteral("a5_portrait"),    QStringLiteral("Print"), QStringLiteral("A5 Portrait"),         148, 210, 0, 0, 300, false},
        {QStringLiteral("letter_portrait"),QStringLiteral("Print"), QStringLiteral("US Letter Portrait"),  215.9, 279.4, 0, 0, 300, false},
        {QStringLiteral("letter_landscape"),QStringLiteral("Print"),QStringLiteral("US Letter Landscape"), 279.4, 215.9, 0, 0, 300, true},
        {QStringLiteral("business_card"),  QStringLiteral("Print"), QStringLiteral("Business Card"),       88.9,  50.8, 0, 0, 300, true},
        {QStringLiteral("postcard"),       QStringLiteral("Print"), QStringLiteral("Postcard"),            152.4, 101.6, 0, 0, 300, true},

        // Ad formats
        {QStringLiteral("web_banner_728"), QStringLiteral("Ad"), QStringLiteral("Leaderboard 728×90"),     0, 0, 728,  90, 96, true},
        {QStringLiteral("web_banner_300"), QStringLiteral("Ad"), QStringLiteral("Medium Rectangle 300×250"),0, 0, 300, 250, 96, false},
        {QStringLiteral("web_banner_160"), QStringLiteral("Ad"), QStringLiteral("Wide Skyscraper 160×600"),0, 0, 160, 600, 96, false},

        // Laser cutter bed sizes
        {QStringLiteral("laser_k40"),      QStringLiteral("Laser"), QStringLiteral("K40 (300 × 200 mm)"),  300, 200, 0, 0, 96, true},
        {QStringLiteral("laser_60w"),      QStringLiteral("Laser"), QStringLiteral("60W CO2 (600 × 400)"), 600, 400, 0, 0, 96, true},
        {QStringLiteral("laser_100w"),     QStringLiteral("Laser"), QStringLiteral("100W CO2 (900 × 600)"),900, 600, 0, 0, 96, true},
    };
}

// ═══════════════════════════════════════════════════════════════
//  Preset management
// ═══════════════════════════════════════════════════════════════

void MagicResizeEngine::addCustomPreset(const ResizePreset &preset)
{
    for (auto &p : customPresets_) {
        if (p.id == preset.id) { p = preset; return; }
    }
    customPresets_.append(preset);
}

void MagicResizeEngine::removeCustomPreset(const QString &id)
{
    customPresets_.removeIf([&](const ResizePreset &p) { return p.id == id; });
}

QVector<ResizePreset> MagicResizeEngine::allPresets() const
{
    auto all = builtInPresets();
    all.append(customPresets_);
    return all;
}

const ResizePreset *MagicResizeEngine::preset(const QString &id) const
{
    for (const auto &p : customPresets_)
        if (p.id == id) return &p;
    static const auto builtin = builtInPresets();
    for (const auto &p : builtin)
        if (p.id == id) return &p;
    return nullptr;
}

// ═══════════════════════════════════════════════════════════════
//  Per-shape rules
// ═══════════════════════════════════════════════════════════════

void MagicResizeEngine::setShapeRule(int shapeIndex, const ShapeResizeRule &rule)
{
    shapeRules_[shapeIndex] = rule;
}

void MagicResizeEngine::removeShapeRule(int shapeIndex)
{
    shapeRules_.remove(shapeIndex);
}

ShapeResizeRule MagicResizeEngine::shapeRule(int shapeIndex) const
{
    return shapeRules_.value(shapeIndex);
}

// ═══════════════════════════════════════════════════════════════
//  Core resize engine
// ═══════════════════════════════════════════════════════════════

QSizeF MagicResizeEngine::presetSizeMm(const ResizePreset &p)
{
    if (p.widthMm > 0 && p.heightMm > 0)
        return {p.widthMm, p.heightMm};
    // Convert pixels to mm at given DPI
    const double mmPerInch = 25.4;
    double dpi = std::max(1.0, p.dpi);
    return {p.widthPx * mmPerInch / dpi, p.heightPx * mmPerInch / dpi};
}

void MagicResizeEngine::repositionShape(SvgShape &shape, const QSizeF &oldSize,
                                        const QSizeF &newSize,
                                        const ShapeResizeRule &rule)
{
    if (oldSize.width() < 1e-6 || oldSize.height() < 1e-6) return;

    const double scaleX = newSize.width() / oldSize.width();
    const double scaleY = newSize.height() / oldSize.height();
    const double uniformScale = std::min(scaleX, scaleY);

    switch (rule.behavior) {
    case ResizeBehavior::ScaleProportional: {
        // Scale shape position and size uniformly
        shape.rect = QRectF(shape.rect.x() * uniformScale,
                            shape.rect.y() * uniformScale,
                            shape.rect.width() * uniformScale,
                            shape.rect.height() * uniformScale);
        shape.p1 *= uniformScale;
        shape.p2 *= uniformScale;
        for (auto &pt : shape.points)
            pt *= uniformScale;
        if (!shape.path.isEmpty()) {
            QTransform t;
            t.scale(uniformScale, uniformScale);
            shape.path = t.map(shape.path);
        }
        shape.translate *= uniformScale;
        shape.fontSize *= uniformScale;
        break;
    }
    case ResizeBehavior::ScaleToFit: {
        shape.rect = QRectF(shape.rect.x() * scaleX,
                            shape.rect.y() * scaleY,
                            shape.rect.width() * scaleX,
                            shape.rect.height() * scaleY);
        shape.p1 = QPointF(shape.p1.x() * scaleX, shape.p1.y() * scaleY);
        shape.p2 = QPointF(shape.p2.x() * scaleX, shape.p2.y() * scaleY);
        for (auto &pt : shape.points)
            pt = QPointF(pt.x() * scaleX, pt.y() * scaleY);
        if (!shape.path.isEmpty()) {
            QTransform t;
            t.scale(scaleX, scaleY);
            shape.path = t.map(shape.path);
        }
        shape.translate = QPointF(shape.translate.x() * scaleX,
                                  shape.translate.y() * scaleY);
        break;
    }
    case ResizeBehavior::Anchor:
        // Keep shape at same absolute position & size — no change
        break;
    case ResizeBehavior::FlowReposition: {
        // Maintain relative position (percentage of canvas)
        double relX = shape.rect.x() / oldSize.width();
        double relY = shape.rect.y() / oldSize.height();
        shape.rect.moveLeft(relX * newSize.width());
        shape.rect.moveTop(relY * newSize.height());
        // Scale size proportionally to smaller dimension
        shape.rect.setWidth(shape.rect.width() * uniformScale);
        shape.rect.setHeight(shape.rect.height() * uniformScale);
        shape.translate = QPointF(shape.translate.x() * scaleX,
                                  shape.translate.y() * scaleY);
        shape.fontSize *= uniformScale;
        break;
    }
    case ResizeBehavior::Hide:
        // Handled by the caller (shape removed from output)
        break;
    }
}

ResizeResult MagicResizeEngine::resize(const SvgDocument &source,
                                        const QString &presetId) const
{
    ResizeResult result;
    const ResizePreset *p = preset(presetId);
    if (!p) return result;

    result.preset = *p;
    result.document = source; // deep copy

    QSizeF oldSize(source.width.toDouble(), source.height.toDouble());
    QSizeF newSize = presetSizeMm(*p);

    if (oldSize.width() < 1e-6 || oldSize.height() < 1e-6) return result;

    // Update document dimensions
    result.document.width  = QString::number(newSize.width());
    result.document.height = QString::number(newSize.height());
    result.document.viewBox = QStringLiteral("0 0 %1 %2")
        .arg(newSize.width()).arg(newSize.height());

    // Process each shape
    for (int i = 0; i < result.document.shapes.size(); ++i) {
        auto &shape = result.document.shapes[i];
        ShapeResizeRule rule = shapeRules_.value(i);
        if (rule.shapeIndex < 0) {
            rule.shapeIndex = i;
            rule.behavior = ResizeBehavior::FlowReposition;
        }

        // Check visibility thresholds
        if (rule.behavior == ResizeBehavior::Hide ||
            (rule.minVisibleWidthMm > 0 && newSize.width() < rule.minVisibleWidthMm) ||
            (rule.minVisibleHeightMm > 0 && newSize.height() < rule.minVisibleHeightMm))
        {
            result.hiddenShapes.append(i);
            continue;
        }

        repositionShape(shape, oldSize, newSize, rule);
    }

    // Remove hidden shapes (reverse order to preserve indices)
    std::sort(result.hiddenShapes.begin(), result.hiddenShapes.end(), std::greater<int>());
    for (int idx : result.hiddenShapes)
        result.document.shapes.removeAt(idx);

    result.success = true;
    return result;
}

QVector<ResizeResult> MagicResizeEngine::resizeBatch(
    const SvgDocument &source, const QVector<QString> &presetIds) const
{
    QVector<ResizeResult> results;
    results.reserve(presetIds.size());
    for (const auto &id : presetIds)
        results.append(resize(source, id));
    return results;
}

// ═══════════════════════════════════════════════════════════════
//  Auto-assign behaviors
// ═══════════════════════════════════════════════════════════════

void MagicResizeEngine::autoAssignBehaviors(const SvgDocument &doc)
{
    for (int i = 0; i < doc.shapes.size(); ++i) {
        const auto &shape = doc.shapes[i];
        ShapeResizeRule rule;
        rule.shapeIndex = i;

        switch (shape.type) {
        case SvgShapeType::Image:
            // Images: scale proportionally (preserve aspect)
            rule.behavior = ResizeBehavior::ScaleProportional;
            break;
        case SvgShapeType::Text:
            // Text: reposition, scale font size
            rule.behavior = ResizeBehavior::FlowReposition;
            break;
        case SvgShapeType::Rect:
        case SvgShapeType::Circle:
        case SvgShapeType::Ellipse: {
            // Background shapes (large, behind everything) → scale to fit
            double shapeArea = shape.rect.width() * shape.rect.height();
            double docArea = doc.width.toDouble() * doc.height.toDouble();
            if (docArea > 0 && shapeArea / docArea > 0.7)
                rule.behavior = ResizeBehavior::ScaleToFit;
            else
                rule.behavior = ResizeBehavior::FlowReposition;
            break;
        }
        default:
            rule.behavior = ResizeBehavior::FlowReposition;
            break;
        }

        shapeRules_[i] = rule;
    }
}

// ═══════════════════════════════════════════════════════════════
//  Serialization
// ═══════════════════════════════════════════════════════════════

QJsonObject MagicResizeEngine::toJson() const
{
    QJsonArray presetArr;
    for (const auto &p : customPresets_) {
        presetArr.append(QJsonObject{
            {QStringLiteral("id"), p.id},
            {QStringLiteral("category"), p.category},
            {QStringLiteral("name"), p.displayName},
            {QStringLiteral("wMm"), p.widthMm},
            {QStringLiteral("hMm"), p.heightMm},
            {QStringLiteral("wPx"), p.widthPx},
            {QStringLiteral("hPx"), p.heightPx},
            {QStringLiteral("dpi"), p.dpi},
            {QStringLiteral("landscape"), p.landscape},
        });
    }
    QJsonArray rulesArr;
    for (auto it = shapeRules_.begin(); it != shapeRules_.end(); ++it)
        rulesArr.append(it.value().toJson());

    return QJsonObject{
        {QStringLiteral("customPresets"), presetArr},
        {QStringLiteral("shapeRules"), rulesArr},
    };
}

MagicResizeEngine MagicResizeEngine::fromJson(const QJsonObject &obj)
{
    MagicResizeEngine engine;
    for (const auto &val : obj[QStringLiteral("customPresets")].toArray()) {
        auto o = val.toObject();
        ResizePreset p;
        p.id          = o[QStringLiteral("id")].toString();
        p.category    = o[QStringLiteral("category")].toString();
        p.displayName = o[QStringLiteral("name")].toString();
        p.widthMm     = o[QStringLiteral("wMm")].toDouble();
        p.heightMm    = o[QStringLiteral("hMm")].toDouble();
        p.widthPx     = o[QStringLiteral("wPx")].toInt();
        p.heightPx    = o[QStringLiteral("hPx")].toInt();
        p.dpi         = o[QStringLiteral("dpi")].toDouble(96.0);
        p.landscape   = o[QStringLiteral("landscape")].toBool();
        engine.customPresets_.append(p);
    }
    for (const auto &val : obj[QStringLiteral("shapeRules")].toArray()) {
        auto r = ShapeResizeRule::fromJson(val.toObject());
        if (r.shapeIndex >= 0) engine.shapeRules_[r.shapeIndex] = r;
    }
    return engine;
}

} // namespace laserapp
