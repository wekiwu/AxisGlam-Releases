// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QImage>
#include <QString>
#include <QColor>
#include <QJsonObject>
#include <QVector>
#include <functional>

namespace laserapp {

// ══════════════════════════════════════════════════════════════
//  Filter parameter & catalog types
// ══════════════════════════════════════════════════════════════

enum class FilterId {
    // Adjustments
    Brightness, Contrast, Saturation, Hue, Temperature, Tint,
    Exposure, Highlights, Shadows, Gamma, Levels, Curves,

    // Color effects
    Grayscale, Sepia, Invert, Posterize, Threshold, Duotone,
    ColorBalance, ChannelMixer, SelectiveColor,

    // Blur / sharpen
    GaussianBlur, BoxBlur, MotionBlur,
    Sharpen, UnsharpMask,

    // Stylize
    Vignette, Grain, Pixelate, Halftone,
    OilPaint, Emboss, EdgeDetect,

    // Lens / distortion
    Tilt, ChromaticAberration,
};

struct FilterParam {
    QString name;          // display name
    double  value  = 0.0;  // current value
    double  minVal = -1.0;
    double  maxVal = 1.0;
    double  step   = 0.01;
};

struct FilterPreset {
    QString id;
    QString displayName;
    QString category;      // "Portrait", "Landscape", "Vintage", "B&W", etc.
    QVector<QPair<FilterId, double>> adjustments;

    QJsonObject toJson() const;
    static FilterPreset fromJson(const QJsonObject &obj);
};

// ══════════════════════════════════════════════════════════════
//  Photo Filter Engine (QImage-based, no OpenCV)
// ══════════════════════════════════════════════════════════════

class PhotoFilterEngine {
public:
    // ── Single-filter application ──────────────────────────
    static QImage applyBrightness(const QImage &src, double amount);  // –1..+1
    static QImage applyContrast(const QImage &src, double amount);    // –1..+1
    static QImage applySaturation(const QImage &src, double amount);  // –1..+1
    static QImage applyHue(const QImage &src, double shiftDeg);       // –180..+180
    static QImage applyTemperature(const QImage &src, double amount); // –1..+1
    static QImage applyExposure(const QImage &src, double stops);     // –3..+3
    static QImage applyGamma(const QImage &src, double gamma);        // 0.1..5.0
    static QImage applyHighlights(const QImage &src, double amount);  // –1..+1
    static QImage applyShadows(const QImage &src, double amount);     // –1..+1
    static QImage applyLevels(const QImage &src, int blackPt, int whitePt,
                              double midtone);                        // 0-255, 0.1-5
    static QImage applyGrayscale(const QImage &src);
    static QImage applySepia(const QImage &src, double intensity);    // 0..1
    static QImage applyInvert(const QImage &src);
    static QImage applyPosterize(const QImage &src, int levels);      // 2..32
    static QImage applyThreshold(const QImage &src, int threshold);   // 0..255
    static QImage applyDuotone(const QImage &src,
                               const QColor &dark, const QColor &light);

    // ── Blur / sharpen ─────────────────────────────────────
    static QImage applyGaussianBlur(const QImage &src, double radius);
    static QImage applyBoxBlur(const QImage &src, int radius);
    static QImage applySharpen(const QImage &src, double amount);
    static QImage applyUnsharpMask(const QImage &src, double radius,
                                   double amount, int threshold);

    // ── Stylize ────────────────────────────────────────────
    static QImage applyVignette(const QImage &src, double strength,
                                double radius);
    static QImage applyGrain(const QImage &src, double amount);
    static QImage applyPixelate(const QImage &src, int blockSize);
    static QImage applyHalftone(const QImage &src, double dotSize,
                                double angle);
    static QImage applyEmboss(const QImage &src, double strength);
    static QImage applyEdgeDetect(const QImage &src);

    // ── Multi-filter pipeline ──────────────────────────────
    static QImage applyPreset(const QImage &src, const FilterPreset &preset);

    // ── Built-in presets ───────────────────────────────────
    static QVector<FilterPreset> builtInPresets();

private:
    static QImage ensureArgb32(const QImage &src);
    static int clamp255(int v);
};

} // namespace laserapp
