// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
#include <QImage>
#include <QJsonObject>
#include <QObject>
#include <QPointF>
#include <QRectF>
#include <QSizeF>
#include <QString>
#include <QTransform>
#include <QVector>

namespace laserapp {

// ═══════════════════════════════════════════════════════════════
//  Smart Mockup — device/product frame compositor
//    (Canva Smartmockups parity)
// ═══════════════════════════════════════════════════════════════

/// Device/frame category.
enum class MockupCategory {
    Phone,
    Tablet,
    Laptop,
    Desktop,
    Watch,
    TV,
    Poster,
    Billboard,
    BookCover,
    TShirt,
    Mug,
    BusinessCard,
    Packaging,
    SocialFrame,
    Custom
};

/// Perspective mapping for placing design into mockup.
struct PerspectiveQuad {
    QPointF topLeft;
    QPointF topRight;
    QPointF bottomRight;
    QPointF bottomLeft;

    /// Area of the quad (for sorting / validation).
    double area() const;

    /// Compute the projective transform from a rectangle to this quad.
    QTransform transformFromRect(const QRectF &sourceRect) const;

    QJsonObject toJson() const;
    static PerspectiveQuad fromJson(const QJsonObject &obj);
};

/// A mockup template definition.
struct MockupTemplate {
    QString       id;
    QString       name;
    MockupCategory category = MockupCategory::Phone;
    QString       framePath;        ///< Path to device frame PNG
    QSizeF        frameSize;        ///< Frame image dimensions
    PerspectiveQuad screenQuad;     ///< Where the design maps onto the frame
    double        screenCornerRadius = 0.0; ///< Rounded corner mask
    QImage        shadowLayer;      ///< Optional drop shadow image
    QImage        reflectionLayer;  ///< Optional screen glare overlay
    double        defaultScale = 1.0;
    QString       author;
    QStringList   tags;

    QJsonObject toJson() const;
    static MockupTemplate fromJson(const QJsonObject &obj);
};

/// Compositing settings for a mockup render.
struct MockupRenderSettings {
    QColor  backgroundColor = Qt::white;
    QSizeF  outputSize{1920, 1080};  ///< Final render resolution
    double  frameScale = 1.0;
    QPointF frameOffset{0, 0};       ///< Offset from center
    double  shadowOpacity = 0.6;
    double  reflectionOpacity = 0.2;
    int     backgroundBlurRadius = 0;
    bool    showShadow     = true;
    bool    showReflection = true;
    bool    fitDesignToScreen = true;
    double  designScale    = 1.0;   ///< Additional scale if !fitDesignToScreen
    QPointF designOffset{0, 0};

    QJsonObject toJson() const;
    static MockupRenderSettings fromJson(const QJsonObject &obj);
};

/// Holds the result of a mockup render.
struct MockupResult {
    QImage composited;   ///< Final rendered image
    bool   success = false;
    QString error;
};

/// The mockup composition engine.
class SmartMockupEngine : public QObject {
    Q_OBJECT
public:
    explicit SmartMockupEngine(QObject *parent = nullptr);
    ~SmartMockupEngine() override;

    // ── Template library ──────────────────────────────────────
    void addTemplate(const MockupTemplate &tmpl);
    bool removeTemplate(const QString &id);
    MockupTemplate *templateById(const QString &id);
    const MockupTemplate *templateById(const QString &id) const;
    QVector<MockupTemplate> allTemplates() const;
    QVector<MockupTemplate> templatesByCategory(MockupCategory cat) const;
    QVector<MockupTemplate> searchTemplates(const QString &query) const;

    // ── Built-in templates ────────────────────────────────────
    void loadBuiltInTemplates();

    // ── Rendering ─────────────────────────────────────────────
    /// Render a design image onto a mockup template.
    MockupResult render(const QString &templateId,
                        const QImage &designImage,
                        const MockupRenderSettings &settings = {}) const;

    /// Render without a physical frame — just perspective-warp the design.
    static QImage perspectiveWarp(const QImage &source,
                                   const QRectF &sourceRect,
                                   const PerspectiveQuad &destQuad,
                                   const QSizeF &canvasSize);

    /// Batch render one design onto multiple templates.
    QVector<MockupResult> batchRender(
        const QStringList &templateIds,
        const QImage &designImage,
        const MockupRenderSettings &settings = {}) const;

    // ── Persistence ───────────────────────────────────────────
    QJsonObject toJson() const;
    static SmartMockupEngine *fromJson(const QJsonObject &obj,
                                        QObject *parent = nullptr);

signals:
    void templateAdded(const QString &id);
    void templateRemoved(const QString &id);
    void renderComplete(const QString &templateId);

private:
    static QImage applyRoundedCornerMask(const QImage &image, double radius);
    static QImage compositeLayered(const QImage &background,
                                    const QImage &frame,
                                    const QImage &designWarped,
                                    const QImage &shadow,
                                    const QImage &reflection,
                                    const MockupRenderSettings &settings);

    QVector<MockupTemplate> templates_;
};

} // namespace laserapp
