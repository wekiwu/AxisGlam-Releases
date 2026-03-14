// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QByteArray>
#include <QColor>
#include <QDateTime>
#include <QJsonObject>
#include <QSizeF>
#include <QString>
#include <QVector>

namespace laserapp {

// ═══════════════════════════════════════════════════════════════════
// Color Palette
// ═══════════════════════════════════════════════════════════════════

struct ColorPalette {
    QString name;
    QString category; // "Material", "Warm", "Cool", "Custom"
    QVector<QColor> colors;
    bool isMaterialAware = false;

    QJsonObject toJson() const;
    static ColorPalette fromJson(const QJsonObject &obj);
};

// ═══════════════════════════════════════════════════════════════════
// Text Effect (shadow, outline, glow, emboss, gradient)
// ═══════════════════════════════════════════════════════════════════

struct TextEffect {
    enum Type { None, Shadow, Outline, Glow, Emboss, Gradient };
    Type type = None;
    QColor color{0, 0, 0, 128};
    double offsetX = 2.0;
    double offsetY = 2.0;
    double blur = 4.0;
    double thickness = 1.0;
    QColor gradientEnd{255, 255, 255};

    QJsonObject toJson() const;
    static TextEffect fromJson(const QJsonObject &obj);
};

// ═══════════════════════════════════════════════════════════════════
// Design Style (one-click style preset)
// ═══════════════════════════════════════════════════════════════════

struct DesignStyle {
    QString name;
    ColorPalette palette;
    double strokeWidth = 0.5;
    QColor defaultStroke{0, 0, 0};
    QColor defaultFill{Qt::transparent};
    QString fontFamily;
    double fontSize = 12.0;
    TextEffect textEffect;

    QJsonObject toJson() const;
    static DesignStyle fromJson(const QJsonObject &obj);
};

// ═══════════════════════════════════════════════════════════════════
// Brand Kit (Canva-style)
// ═══════════════════════════════════════════════════════════════════

struct BrandKit {
    QString name;
    QVector<QColor> brandColors;
    QStringList fontFamilies;
    QByteArray logoPng;
    QString logoSvg;

    QJsonObject toJson() const;
    static BrandKit fromJson(const QJsonObject &obj);
};

// ═══════════════════════════════════════════════════════════════════
// Design Template
// ═══════════════════════════════════════════════════════════════════

struct DesignTemplate {
    QString id;
    QString name;
    QString category;    // "Signs", "Jewelry", "Home Decor", etc.
    QString subcategory;
    QString description;
    QSizeF canvasSize;   // mm
    QByteArray thumbnailPng;
    QJsonObject documentSnapshot; // full SvgDocument serialized
    QStringList tags;
    QString author;
    QDateTime created;
    int usageCount = 0;

    QJsonObject toJson() const;
    static DesignTemplate fromJson(const QJsonObject &obj);
};

// ═══════════════════════════════════════════════════════════════════
// Design Template Library
// ═══════════════════════════════════════════════════════════════════

class DesignTemplateLibrary {
public:
    DesignTemplateLibrary() = default;

    // ── Template management ─────────────────────────────────────
    void addTemplate(const DesignTemplate &tmpl);
    void removeTemplate(const QString &id);
    const DesignTemplate *findTemplate(const QString &id) const;
    QVector<const DesignTemplate *> templatesByCategory(const QString &cat) const;
    QStringList categories() const;
    QVector<const DesignTemplate *> searchTemplates(const QString &query) const;
    QVector<const DesignTemplate *> recentTemplates(int count = 10) const;
    QVector<const DesignTemplate *> popularTemplates(int count = 10) const;
    int templateCount() const;

    /// Populate with starter templates
    void loadBuiltinTemplates();

    // ── Brand kit ───────────────────────────────────────────────
    void setBrandKit(const BrandKit &kit);
    const BrandKit &brandKit() const;
    bool hasBrandKit() const;

    // ── Color palettes ──────────────────────────────────────────
    void addPalette(const ColorPalette &palette);
    void removePalette(const QString &name);
    QVector<ColorPalette> palettes() const;
    void loadBuiltinPalettes();

    // ── Design styles ───────────────────────────────────────────
    void addStyle(const DesignStyle &style);
    QVector<DesignStyle> styles() const;
    void loadBuiltinStyles();

    // ── Magic resize ────────────────────────────────────────────
    /// Scale all shapes in a document snapshot proportionally to a new canvas size
    static QJsonObject resizeDocument(const QJsonObject &docJson,
                                      const QSizeF &newSize,
                                      bool maintainAspect = true);

    // ── Serialization ───────────────────────────────────────────
    QJsonObject toJson() const;
    static DesignTemplateLibrary fromJson(const QJsonObject &obj);

private:
    QVector<DesignTemplate> templates_;
    QVector<ColorPalette> palettes_;
    QVector<DesignStyle> styles_;
    BrandKit brandKit_;
    bool hasBrandKit_ = false;
    int nextId_ = 1;

    QString generateId();
};

} // namespace laserapp
