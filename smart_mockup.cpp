// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "smart_mockup.h"
#include "main_helpers.h"

#include <QJsonArray>
#include <QPainter>
#include <QPainterPath>
#include <cmath>

namespace laserapp {

// ═══════════════════════════════════════════════════════════════
//  Category string helpers
// ═══════════════════════════════════════════════════════════════

static QString categoryToString(MockupCategory c) {
    switch (c) {
    case MockupCategory::Phone:        return QStringLiteral("Phone");
    case MockupCategory::Tablet:       return QStringLiteral("Tablet");
    case MockupCategory::Laptop:       return QStringLiteral("Laptop");
    case MockupCategory::Desktop:      return QStringLiteral("Desktop");
    case MockupCategory::Watch:        return QStringLiteral("Watch");
    case MockupCategory::TV:           return QStringLiteral("TV");
    case MockupCategory::Poster:       return QStringLiteral("Poster");
    case MockupCategory::Billboard:    return QStringLiteral("Billboard");
    case MockupCategory::BookCover:    return QStringLiteral("BookCover");
    case MockupCategory::TShirt:       return QStringLiteral("TShirt");
    case MockupCategory::Mug:          return QStringLiteral("Mug");
    case MockupCategory::BusinessCard: return QStringLiteral("BusinessCard");
    case MockupCategory::Packaging:    return QStringLiteral("Packaging");
    case MockupCategory::SocialFrame:  return QStringLiteral("SocialFrame");
    case MockupCategory::Custom:       return QStringLiteral("Custom");
    }
    return QStringLiteral("Custom");
}

static MockupCategory categoryFromString(const QString &s) {
    static const QHash<QString, MockupCategory> map = {
        {QStringLiteral("Phone"),        MockupCategory::Phone},
        {QStringLiteral("Tablet"),       MockupCategory::Tablet},
        {QStringLiteral("Laptop"),       MockupCategory::Laptop},
        {QStringLiteral("Desktop"),      MockupCategory::Desktop},
        {QStringLiteral("Watch"),        MockupCategory::Watch},
        {QStringLiteral("TV"),           MockupCategory::TV},
        {QStringLiteral("Poster"),       MockupCategory::Poster},
        {QStringLiteral("Billboard"),    MockupCategory::Billboard},
        {QStringLiteral("BookCover"),    MockupCategory::BookCover},
        {QStringLiteral("TShirt"),       MockupCategory::TShirt},
        {QStringLiteral("Mug"),          MockupCategory::Mug},
        {QStringLiteral("BusinessCard"), MockupCategory::BusinessCard},
        {QStringLiteral("Packaging"),    MockupCategory::Packaging},
        {QStringLiteral("SocialFrame"),  MockupCategory::SocialFrame},
    };
    return map.value(s, MockupCategory::Custom);
}

// ═══════════════════════════════════════════════════════════════
//  PerspectiveQuad
// ═══════════════════════════════════════════════════════════════

double PerspectiveQuad::area() const {
    // Shoelace formula for the quad
    auto cross = [](const QPointF &a, const QPointF &b) {
        return a.x() * b.y() - a.y() * b.x();
    };
    return 0.5 * std::abs(cross(topLeft, topRight) +
                           cross(topRight, bottomRight) +
                           cross(bottomRight, bottomLeft) +
                           cross(bottomLeft, topLeft));
}

QTransform PerspectiveQuad::transformFromRect(const QRectF &src) const {
    // Solve the 8-parameter projective transform:
    // Maps src corners → quad corners
    // Using Qt's QTransform::quadToQuad
    QPolygonF srcPoly;
    srcPoly << src.topLeft() << src.topRight()
            << src.bottomRight() << src.bottomLeft();
    QPolygonF dstPoly;
    dstPoly << topLeft << topRight << bottomRight << bottomLeft;

    QTransform t;
    QTransform::quadToQuad(srcPoly, dstPoly, t);
    return t;
}

QJsonObject PerspectiveQuad::toJson() const {
    QJsonObject obj;
    auto ptToArr = [](const QPointF &p) {
        QJsonArray a; a.append(p.x()); a.append(p.y()); return a;
    };
    obj[QStringLiteral("tl")] = ptToArr(topLeft);
    obj[QStringLiteral("tr")] = ptToArr(topRight);
    obj[QStringLiteral("br")] = ptToArr(bottomRight);
    obj[QStringLiteral("bl")] = ptToArr(bottomLeft);
    return obj;
}

PerspectiveQuad PerspectiveQuad::fromJson(const QJsonObject &obj) {
    auto ptFrom = [](const QJsonArray &a) -> QPointF {
        if (a.size() >= 2) return {a[0].toDouble(), a[1].toDouble()};
        return {};
    };
    PerspectiveQuad q;
    q.topLeft     = ptFrom(obj[QStringLiteral("tl")].toArray());
    q.topRight    = ptFrom(obj[QStringLiteral("tr")].toArray());
    q.bottomRight = ptFrom(obj[QStringLiteral("br")].toArray());
    q.bottomLeft  = ptFrom(obj[QStringLiteral("bl")].toArray());
    return q;
}

// ═══════════════════════════════════════════════════════════════
//  MockupTemplate serialization
// ═══════════════════════════════════════════════════════════════

QJsonObject MockupTemplate::toJson() const {
    QJsonObject obj;
    obj[QStringLiteral("id")]       = id;
    obj[QStringLiteral("name")]     = name;
    obj[QStringLiteral("category")] = categoryToString(category);
    obj[QStringLiteral("frame")]    = framePath;
    obj[QStringLiteral("frameW")]   = frameSize.width();
    obj[QStringLiteral("frameH")]   = frameSize.height();
    obj[QStringLiteral("screen")]   = screenQuad.toJson();
    obj[QStringLiteral("cornerR")]  = screenCornerRadius;
    obj[QStringLiteral("scale")]    = defaultScale;
    obj[QStringLiteral("author")]   = author;
    obj[QStringLiteral("tags")]     = QJsonArray::fromStringList(tags);
    return obj;
}

MockupTemplate MockupTemplate::fromJson(const QJsonObject &obj) {
    MockupTemplate t;
    t.id       = obj[QStringLiteral("id")].toString();
    t.name     = obj[QStringLiteral("name")].toString();
    t.category = categoryFromString(obj[QStringLiteral("category")].toString());
    t.framePath = obj[QStringLiteral("frame")].toString();
    t.frameSize = {obj[QStringLiteral("frameW")].toDouble(),
                   obj[QStringLiteral("frameH")].toDouble()};
    t.screenQuad = PerspectiveQuad::fromJson(
        obj[QStringLiteral("screen")].toObject());
    t.screenCornerRadius = obj[QStringLiteral("cornerR")].toDouble();
    t.defaultScale = obj[QStringLiteral("scale")].toDouble(1.0);
    t.author = obj[QStringLiteral("author")].toString();
    for (const auto &v : obj[QStringLiteral("tags")].toArray())
        t.tags.append(v.toString());
    return t;
}

// ═══════════════════════════════════════════════════════════════
//  MockupRenderSettings serialization
// ═══════════════════════════════════════════════════════════════

QJsonObject MockupRenderSettings::toJson() const {
    QJsonObject obj;
    obj[QStringLiteral("bgColor")]       = backgroundColor.name(QColor::HexArgb);
    obj[QStringLiteral("outW")]          = outputSize.width();
    obj[QStringLiteral("outH")]          = outputSize.height();
    obj[QStringLiteral("frameScale")]    = frameScale;
    obj[QStringLiteral("frameOffX")]     = frameOffset.x();
    obj[QStringLiteral("frameOffY")]     = frameOffset.y();
    obj[QStringLiteral("shadowOp")]      = shadowOpacity;
    obj[QStringLiteral("reflOp")]        = reflectionOpacity;
    obj[QStringLiteral("bgBlur")]        = backgroundBlurRadius;
    obj[QStringLiteral("showShadow")]    = showShadow;
    obj[QStringLiteral("showRefl")]      = showReflection;
    obj[QStringLiteral("fitDesign")]     = fitDesignToScreen;
    obj[QStringLiteral("designScale")]   = designScale;
    obj[QStringLiteral("designOffX")]    = designOffset.x();
    obj[QStringLiteral("designOffY")]    = designOffset.y();
    return obj;
}

MockupRenderSettings MockupRenderSettings::fromJson(const QJsonObject &obj) {
    MockupRenderSettings s;
    s.backgroundColor = QColor(obj[QStringLiteral("bgColor")].toString());
    s.outputSize      = {obj[QStringLiteral("outW")].toDouble(1920),
                         obj[QStringLiteral("outH")].toDouble(1080)};
    s.frameScale      = obj[QStringLiteral("frameScale")].toDouble(1.0);
    s.frameOffset     = {obj[QStringLiteral("frameOffX")].toDouble(),
                         obj[QStringLiteral("frameOffY")].toDouble()};
    s.shadowOpacity   = obj[QStringLiteral("shadowOp")].toDouble(0.6);
    s.reflectionOpacity = obj[QStringLiteral("reflOp")].toDouble(0.2);
    s.backgroundBlurRadius = obj[QStringLiteral("bgBlur")].toInt();
    s.showShadow      = obj[QStringLiteral("showShadow")].toBool(true);
    s.showReflection   = obj[QStringLiteral("showRefl")].toBool(true);
    s.fitDesignToScreen = obj[QStringLiteral("fitDesign")].toBool(true);
    s.designScale      = obj[QStringLiteral("designScale")].toDouble(1.0);
    s.designOffset     = {obj[QStringLiteral("designOffX")].toDouble(),
                          obj[QStringLiteral("designOffY")].toDouble()};
    return s;
}

// ═══════════════════════════════════════════════════════════════
//  SmartMockupEngine implementation
// ═══════════════════════════════════════════════════════════════

SmartMockupEngine::SmartMockupEngine(QObject *parent) : QObject(parent) {}
SmartMockupEngine::~SmartMockupEngine() = default;

void SmartMockupEngine::addTemplate(const MockupTemplate &tmpl) {
    templates_.append(tmpl);
    emit templateAdded(tmpl.id);
}

bool SmartMockupEngine::removeTemplate(const QString &id) {
    for (int i = 0; i < templates_.size(); ++i) {
        if (templates_[i].id == id) {
            templates_.removeAt(i);
            emit templateRemoved(id);
            return true;
        }
    }
    return false;
}

MockupTemplate *SmartMockupEngine::templateById(const QString &id) {
    for (auto &t : templates_)
        if (t.id == id) return &t;
    return nullptr;
}

const MockupTemplate *SmartMockupEngine::templateById(const QString &id) const {
    for (const auto &t : templates_)
        if (t.id == id) return &t;
    return nullptr;
}

QVector<MockupTemplate> SmartMockupEngine::allTemplates() const {
    return templates_;
}

QVector<MockupTemplate> SmartMockupEngine::templatesByCategory(
    MockupCategory cat) const
{
    QVector<MockupTemplate> result;
    for (const auto &t : templates_)
        if (t.category == cat)
            result.append(t);
    return result;
}

QVector<MockupTemplate> SmartMockupEngine::searchTemplates(
    const QString &query) const
{
    QVector<MockupTemplate> result;
    const QString q = query.toLower();
    for (const auto &t : templates_) {
        if (t.name.toLower().contains(q) || t.id.toLower().contains(q) ||
            t.author.toLower().contains(q)) {
            result.append(t);
            continue;
        }
        for (const auto &tag : t.tags) {
            if (tag.toLower().contains(q)) {
                result.append(t);
                break;
            }
        }
    }
    return result;
}

void SmartMockupEngine::loadBuiltInTemplates() {
    // Built-in procedural templates (no external PNG required).
    // Real frame images would be loaded from resources in production.
    auto addBuiltIn = [this](const QString &id, const QString &name,
                              MockupCategory cat, const QSizeF &frameSize,
                              const PerspectiveQuad &quad, double cornerR) {
        MockupTemplate t;
        t.id = id;
        t.name = name;
        t.category = cat;
        t.frameSize = frameSize;
        t.screenQuad = quad;
        t.screenCornerRadius = cornerR;
        t.author = QStringLiteral("AxisGlam");
        templates_.append(t);
    };

    // Phone (iPhone-like proportions)
    addBuiltIn(QStringLiteral("phone-portrait"),
               QStringLiteral("Phone Portrait"),
               MockupCategory::Phone, {400, 800},
               {{50, 80}, {350, 80}, {350, 720}, {50, 720}}, 20);

    addBuiltIn(QStringLiteral("phone-landscape"),
               QStringLiteral("Phone Landscape"),
               MockupCategory::Phone, {800, 400},
               {{80, 50}, {720, 50}, {720, 350}, {80, 350}}, 20);

    // Tablet
    addBuiltIn(QStringLiteral("tablet-portrait"),
               QStringLiteral("Tablet Portrait"),
               MockupCategory::Tablet, {600, 800},
               {{40, 60}, {560, 60}, {560, 740}, {40, 740}}, 12);

    // Laptop
    addBuiltIn(QStringLiteral("laptop-front"),
               QStringLiteral("Laptop Front View"),
               MockupCategory::Laptop, {1200, 750},
               {{160, 40}, {1040, 40}, {1040, 620}, {160, 620}}, 8);

    // Desktop monitor
    addBuiltIn(QStringLiteral("desktop-monitor"),
               QStringLiteral("Desktop Monitor"),
               MockupCategory::Desktop, {1400, 900},
               {{100, 40}, {1300, 40}, {1300, 780}, {100, 780}}, 4);

    // Business card
    addBuiltIn(QStringLiteral("business-card"),
               QStringLiteral("Business Card"),
               MockupCategory::BusinessCard, {700, 400},
               {{50, 50}, {650, 50}, {650, 350}, {50, 350}}, 6);

    // Poster (slight perspective)
    addBuiltIn(QStringLiteral("poster-wall"),
               QStringLiteral("Wall Poster"),
               MockupCategory::Poster, {800, 1100},
               {{80, 60}, {720, 70}, {715, 1040}, {85, 1030}}, 0);

    // T-shirt
    addBuiltIn(QStringLiteral("tshirt-front"),
               QStringLiteral("T-Shirt Front"),
               MockupCategory::TShirt, {800, 900},
               {{250, 200}, {550, 200}, {560, 550}, {240, 550}}, 0);

    // Mug
    addBuiltIn(QStringLiteral("mug-classic"),
               QStringLiteral("Classic Mug"),
               MockupCategory::Mug, {600, 500},
               {{140, 100}, {460, 100}, {470, 400}, {130, 400}}, 0);
}

// ── Rendering ─────────────────────────────────────────────────

QImage SmartMockupEngine::applyRoundedCornerMask(const QImage &image,
                                                  double radius) {
    if (radius <= 0.0 || image.isNull())
        return image;

    QImage masked(image.size(), QImage::Format_ARGB32_Premultiplied);
    masked.fill(Qt::transparent);

    QPainter p(&masked);
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath clip;
    clip.addRoundedRect(QRectF(image.rect()), radius, radius);
    p.setClipPath(clip);
    p.drawImage(0, 0, image);
    return masked;
}

QImage SmartMockupEngine::perspectiveWarp(const QImage &source,
                                           const QRectF &sourceRect,
                                           const PerspectiveQuad &destQuad,
                                           const QSizeF &canvasSize) {
    if (source.isNull())
        return {};

    QImage canvas(canvasSize.toSize(), QImage::Format_ARGB32_Premultiplied);
    canvas.fill(Qt::transparent);

    QTransform t = destQuad.transformFromRect(sourceRect);

    QPainter p(&canvas);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.setTransform(t);
    p.drawImage(sourceRect.topLeft(), source);
    return canvas;
}

QImage SmartMockupEngine::compositeLayered(const QImage &background,
                                            const QImage &frame,
                                            const QImage &designWarped,
                                            const QImage &shadow,
                                            const QImage &reflection,
                                            const MockupRenderSettings &s) {
    const QSize sz = s.outputSize.toSize();
    QImage result(sz, QImage::Format_ARGB32_Premultiplied);
    result.fill(s.backgroundColor);

    QPainter p(&result);
    p.setRenderHint(QPainter::SmoothPixmapTransform);

    // Center offset
    const QPointF center(sz.width() / 2.0, sz.height() / 2.0);

    // Shadow layer (behind frame)
    if (s.showShadow && !shadow.isNull()) {
        p.setOpacity(s.shadowOpacity);
        QSizeF scaledSz = shadow.size() * s.frameScale;
        QPointF pos = center - QPointF(scaledSz.width() / 2.0,
                                        scaledSz.height() / 2.0) + s.frameOffset;
        p.drawImage(QRectF(pos, scaledSz), shadow);
        p.setOpacity(1.0);
    }

    // Design layer (behind frame, clipped to screen)
    if (!designWarped.isNull()) {
        QSizeF scaledSz = designWarped.size() * s.frameScale;
        QPointF pos = center - QPointF(scaledSz.width() / 2.0,
                                        scaledSz.height() / 2.0) + s.frameOffset;
        p.drawImage(QRectF(pos, scaledSz), designWarped);
    }

    // Frame layer (on top of design)
    if (!frame.isNull()) {
        QSizeF scaledSz = frame.size() * s.frameScale;
        QPointF pos = center - QPointF(scaledSz.width() / 2.0,
                                        scaledSz.height() / 2.0) + s.frameOffset;
        p.drawImage(QRectF(pos, scaledSz), frame);
    }

    // Reflection/glare overlay
    if (s.showReflection && !reflection.isNull()) {
        p.setOpacity(s.reflectionOpacity);
        QSizeF scaledSz = reflection.size() * s.frameScale;
        QPointF pos = center - QPointF(scaledSz.width() / 2.0,
                                        scaledSz.height() / 2.0) + s.frameOffset;
        p.drawImage(QRectF(pos, scaledSz), reflection);
    }

    return result;
}

MockupResult SmartMockupEngine::render(const QString &templateId,
                                        const QImage &designImage,
                                        const MockupRenderSettings &settings) const {
    MockupResult result;
    const auto *tmpl = templateById(templateId);
    if (!tmpl) {
        result.error = QStringLiteral("Template not found: %1").arg(templateId);
        return result;
    }
    if (designImage.isNull()) {
        result.error = QStringLiteral("Design image is null");
        return result;
    }

    // Load frame image (from path or use empty frame)
    QImage frameImg;
    if (!tmpl->framePath.isEmpty())
        frameImg.load(tmpl->framePath);

    // If no frame image, create a procedural one
    if (frameImg.isNull()) {
        frameImg = QImage(tmpl->frameSize.toSize(),
                          QImage::Format_ARGB32_Premultiplied);
        frameImg.fill(Qt::transparent);
        QPainter fp(&frameImg);
        fp.setRenderHint(QPainter::Antialiasing);
        fp.setPen(QPen(QColor(60, 60, 60), 3));
        fp.setBrush(QColor(30, 30, 30, 200));
        QPainterPath border;
        border.addRoundedRect(QRectF(QPointF(0, 0), tmpl->frameSize), 16, 16);
        // Cut out the screen area
        QPolygonF screenPoly;
        screenPoly << tmpl->screenQuad.topLeft << tmpl->screenQuad.topRight
                   << tmpl->screenQuad.bottomRight << tmpl->screenQuad.bottomLeft;
        QPainterPath screenPath;
        screenPath.addPolygon(screenPoly);
        screenPath.closeSubpath();
        QPainterPath framePath = main_helpers::safeDiff(border, screenPath);
        fp.drawPath(framePath);
    }

    // Warp design to screen quad
    const QRectF srcRect(QPointF(0, 0), QSizeF(designImage.size()));
    QImage designWarped = perspectiveWarp(designImage, srcRect,
                                           tmpl->screenQuad, tmpl->frameSize);

    // Apply corner radius mask
    if (tmpl->screenCornerRadius > 0.0)
        designWarped = applyRoundedCornerMask(designWarped,
                                               tmpl->screenCornerRadius);

    // Composite
    result.composited = compositeLayered(
        {}, frameImg, designWarped, tmpl->shadowLayer,
        tmpl->reflectionLayer, settings);
    result.success = !result.composited.isNull();
    return result;
}

QVector<MockupResult> SmartMockupEngine::batchRender(
    const QStringList &templateIds,
    const QImage &designImage,
    const MockupRenderSettings &settings) const
{
    QVector<MockupResult> results;
    results.reserve(templateIds.size());
    for (const auto &id : templateIds)
        results.append(render(id, designImage, settings));
    return results;
}

// ── Persistence ───────────────────────────────────────────────

QJsonObject SmartMockupEngine::toJson() const {
    QJsonArray arr;
    for (const auto &t : templates_)
        arr.append(t.toJson());
    QJsonObject obj;
    obj[QStringLiteral("templates")] = arr;
    return obj;
}

SmartMockupEngine *SmartMockupEngine::fromJson(const QJsonObject &obj,
                                                QObject *parent) {
    auto *engine = new SmartMockupEngine(parent);
    for (const auto &v : obj[QStringLiteral("templates")].toArray())
        engine->templates_.append(MockupTemplate::fromJson(v.toObject()));
    return engine;
}

} // namespace laserapp
