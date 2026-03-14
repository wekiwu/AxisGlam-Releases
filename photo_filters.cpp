// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "photo_filters.h"

#include <QRandomGenerator>
#include <QJsonArray>
#include <QtMath>
#include <algorithm>
#include <cmath>

namespace laserapp {

// ══════════════════════════════════════════════════════════════
//  Helpers
// ══════════════════════════════════════════════════════════════

int PhotoFilterEngine::clamp255(int v) { return std::clamp(v, 0, 255); }

QImage PhotoFilterEngine::ensureArgb32(const QImage &src)
{
    if (src.format() == QImage::Format_ARGB32 ||
        src.format() == QImage::Format_ARGB32_Premultiplied)
        return src;
    return src.convertToFormat(QImage::Format_ARGB32);
}

// ══════════════════════════════════════════════════════════════
//  Adjustments
// ══════════════════════════════════════════════════════════════

QImage PhotoFilterEngine::applyBrightness(const QImage &src, double amount)
{
    QImage img = ensureArgb32(src);
    int offset = static_cast<int>(amount * 255);
    for (int y = 0; y < img.height(); ++y) {
        auto *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < img.width(); ++x) {
            int r = clamp255(qRed(line[x])   + offset);
            int g = clamp255(qGreen(line[x]) + offset);
            int b = clamp255(qBlue(line[x])  + offset);
            line[x] = qRgba(r, g, b, qAlpha(line[x]));
        }
    }
    return img;
}

QImage PhotoFilterEngine::applyContrast(const QImage &src, double amount)
{
    QImage img = ensureArgb32(src);
    double factor = (1.0 + amount);
    factor = std::clamp(factor, 0.0, 3.0);
    for (int y = 0; y < img.height(); ++y) {
        auto *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < img.width(); ++x) {
            int r = clamp255(static_cast<int>(factor * (qRed(line[x])   - 128) + 128));
            int g = clamp255(static_cast<int>(factor * (qGreen(line[x]) - 128) + 128));
            int b = clamp255(static_cast<int>(factor * (qBlue(line[x])  - 128) + 128));
            line[x] = qRgba(r, g, b, qAlpha(line[x]));
        }
    }
    return img;
}

QImage PhotoFilterEngine::applySaturation(const QImage &src, double amount)
{
    QImage img = ensureArgb32(src);
    double s = 1.0 + amount; // 0 = grayscale, 2 = double saturation
    for (int y = 0; y < img.height(); ++y) {
        auto *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < img.width(); ++x) {
            int r = qRed(line[x]), g = qGreen(line[x]), b = qBlue(line[x]);
            double lum = 0.2126 * r + 0.7152 * g + 0.0722 * b;
            r = clamp255(static_cast<int>(lum + s * (r - lum)));
            g = clamp255(static_cast<int>(lum + s * (g - lum)));
            b = clamp255(static_cast<int>(lum + s * (b - lum)));
            line[x] = qRgba(r, g, b, qAlpha(line[x]));
        }
    }
    return img;
}

QImage PhotoFilterEngine::applyHue(const QImage &src, double shiftDeg)
{
    QImage img = ensureArgb32(src);
    for (int y = 0; y < img.height(); ++y) {
        auto *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < img.width(); ++x) {
            QColor c = QColor::fromRgba(line[x]);
            int h = c.hsvHue() + static_cast<int>(shiftDeg);
            while (h < 0)   h += 360;
            while (h >= 360) h -= 360;
            c.setHsv(h, c.hsvSaturation(), c.value(), c.alpha());
            line[x] = c.rgba();
        }
    }
    return img;
}

QImage PhotoFilterEngine::applyTemperature(const QImage &src, double amount)
{
    QImage img = ensureArgb32(src);
    int rShift = static_cast<int>(amount * 30);
    int bShift = static_cast<int>(-amount * 30);
    for (int y = 0; y < img.height(); ++y) {
        auto *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < img.width(); ++x) {
            int r = clamp255(qRed(line[x])  + rShift);
            int g = qGreen(line[x]);
            int b = clamp255(qBlue(line[x]) + bShift);
            line[x] = qRgba(r, g, b, qAlpha(line[x]));
        }
    }
    return img;
}

QImage PhotoFilterEngine::applyExposure(const QImage &src, double stops)
{
    QImage img = ensureArgb32(src);
    double factor = std::pow(2.0, stops);
    for (int y = 0; y < img.height(); ++y) {
        auto *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < img.width(); ++x) {
            int r = clamp255(static_cast<int>(qRed(line[x])   * factor));
            int g = clamp255(static_cast<int>(qGreen(line[x]) * factor));
            int b = clamp255(static_cast<int>(qBlue(line[x])  * factor));
            line[x] = qRgba(r, g, b, qAlpha(line[x]));
        }
    }
    return img;
}

QImage PhotoFilterEngine::applyGamma(const QImage &src, double gamma)
{
    QImage img = ensureArgb32(src);
    if (gamma <= 0) gamma = 0.1;
    double invGamma = 1.0 / gamma;
    // Build LUT
    uint8_t lut[256];
    for (int i = 0; i < 256; ++i)
        lut[i] = clamp255(static_cast<int>(255.0 * std::pow(i / 255.0, invGamma)));
    for (int y = 0; y < img.height(); ++y) {
        auto *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < img.width(); ++x) {
            line[x] = qRgba(lut[qRed(line[x])], lut[qGreen(line[x])],
                             lut[qBlue(line[x])], qAlpha(line[x]));
        }
    }
    return img;
}

QImage PhotoFilterEngine::applyHighlights(const QImage &src, double amount)
{
    QImage img = ensureArgb32(src);
    for (int y = 0; y < img.height(); ++y) {
        auto *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < img.width(); ++x) {
            int r = qRed(line[x]), g = qGreen(line[x]), b = qBlue(line[x]);
            double lum = (r + g + b) / 3.0 / 255.0;
            if (lum > 0.5) {
                double t = (lum - 0.5) * 2.0; // 0..1 for highlights
                double adj = amount * t * 60;
                r = clamp255(r + static_cast<int>(adj));
                g = clamp255(g + static_cast<int>(adj));
                b = clamp255(b + static_cast<int>(adj));
            }
            line[x] = qRgba(r, g, b, qAlpha(line[x]));
        }
    }
    return img;
}

QImage PhotoFilterEngine::applyShadows(const QImage &src, double amount)
{
    QImage img = ensureArgb32(src);
    for (int y = 0; y < img.height(); ++y) {
        auto *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < img.width(); ++x) {
            int r = qRed(line[x]), g = qGreen(line[x]), b = qBlue(line[x]);
            double lum = (r + g + b) / 3.0 / 255.0;
            if (lum < 0.5) {
                double t = (0.5 - lum) * 2.0;
                double adj = amount * t * 60;
                r = clamp255(r + static_cast<int>(adj));
                g = clamp255(g + static_cast<int>(adj));
                b = clamp255(b + static_cast<int>(adj));
            }
            line[x] = qRgba(r, g, b, qAlpha(line[x]));
        }
    }
    return img;
}

QImage PhotoFilterEngine::applyLevels(const QImage &src, int blackPt,
                                       int whitePt, double midtone)
{
    QImage img = ensureArgb32(src);
    if (whitePt <= blackPt) whitePt = blackPt + 1;
    double range = whitePt - blackPt;
    double invGamma = 1.0 / std::max(0.01, midtone);
    uint8_t lut[256];
    for (int i = 0; i < 256; ++i) {
        double v = std::clamp((i - blackPt) / range, 0.0, 1.0);
        v = std::pow(v, invGamma);
        lut[i] = clamp255(static_cast<int>(v * 255));
    }
    for (int y = 0; y < img.height(); ++y) {
        auto *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < img.width(); ++x) {
            line[x] = qRgba(lut[qRed(line[x])], lut[qGreen(line[x])],
                             lut[qBlue(line[x])], qAlpha(line[x]));
        }
    }
    return img;
}

// ══════════════════════════════════════════════════════════════
//  Color effects
// ══════════════════════════════════════════════════════════════

QImage PhotoFilterEngine::applyGrayscale(const QImage &src)
{
    QImage img = ensureArgb32(src);
    for (int y = 0; y < img.height(); ++y) {
        auto *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < img.width(); ++x) {
            int gray = static_cast<int>(0.2126 * qRed(line[x]) +
                                         0.7152 * qGreen(line[x]) +
                                         0.0722 * qBlue(line[x]));
            line[x] = qRgba(gray, gray, gray, qAlpha(line[x]));
        }
    }
    return img;
}

QImage PhotoFilterEngine::applySepia(const QImage &src, double intensity)
{
    QImage img = ensureArgb32(src);
    for (int y = 0; y < img.height(); ++y) {
        auto *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < img.width(); ++x) {
            int r = qRed(line[x]), g = qGreen(line[x]), b = qBlue(line[x]);
            int sr = clamp255(static_cast<int>(r * 0.393 + g * 0.769 + b * 0.189));
            int sg = clamp255(static_cast<int>(r * 0.349 + g * 0.686 + b * 0.168));
            int sb = clamp255(static_cast<int>(r * 0.272 + g * 0.534 + b * 0.131));
            r = static_cast<int>(r + (sr - r) * intensity);
            g = static_cast<int>(g + (sg - g) * intensity);
            b = static_cast<int>(b + (sb - b) * intensity);
            line[x] = qRgba(clamp255(r), clamp255(g), clamp255(b), qAlpha(line[x]));
        }
    }
    return img;
}

QImage PhotoFilterEngine::applyInvert(const QImage &src)
{
    QImage img = ensureArgb32(src);
    for (int y = 0; y < img.height(); ++y) {
        auto *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < img.width(); ++x)
            line[x] = qRgba(255 - qRed(line[x]), 255 - qGreen(line[x]),
                             255 - qBlue(line[x]), qAlpha(line[x]));
    }
    return img;
}

QImage PhotoFilterEngine::applyPosterize(const QImage &src, int levels)
{
    QImage img = ensureArgb32(src);
    levels = std::clamp(levels, 2, 32);
    double step = 255.0 / (levels - 1);
    for (int y = 0; y < img.height(); ++y) {
        auto *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < img.width(); ++x) {
            int r = clamp255(static_cast<int>(std::round(qRed(line[x])   / step) * step));
            int g = clamp255(static_cast<int>(std::round(qGreen(line[x]) / step) * step));
            int b = clamp255(static_cast<int>(std::round(qBlue(line[x])  / step) * step));
            line[x] = qRgba(r, g, b, qAlpha(line[x]));
        }
    }
    return img;
}

QImage PhotoFilterEngine::applyThreshold(const QImage &src, int threshold)
{
    QImage img = ensureArgb32(src);
    for (int y = 0; y < img.height(); ++y) {
        auto *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < img.width(); ++x) {
            int lum = static_cast<int>(0.2126 * qRed(line[x]) +
                                        0.7152 * qGreen(line[x]) +
                                        0.0722 * qBlue(line[x]));
            int v = (lum >= threshold) ? 255 : 0;
            line[x] = qRgba(v, v, v, qAlpha(line[x]));
        }
    }
    return img;
}

QImage PhotoFilterEngine::applyDuotone(const QImage &src,
                                        const QColor &dark, const QColor &light)
{
    QImage img = applyGrayscale(src);
    for (int y = 0; y < img.height(); ++y) {
        auto *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < img.width(); ++x) {
            double t = qRed(line[x]) / 255.0;
            int r = clamp255(static_cast<int>(dark.red()   + t * (light.red()   - dark.red())));
            int g = clamp255(static_cast<int>(dark.green() + t * (light.green() - dark.green())));
            int b = clamp255(static_cast<int>(dark.blue()  + t * (light.blue()  - dark.blue())));
            line[x] = qRgba(r, g, b, qAlpha(line[x]));
        }
    }
    return img;
}

// ══════════════════════════════════════════════════════════════
//  Blur / Sharpen
// ══════════════════════════════════════════════════════════════

QImage PhotoFilterEngine::applyBoxBlur(const QImage &src, int radius)
{
    QImage img = ensureArgb32(src);
    if (radius < 1) return img;
    int w = img.width(), h = img.height();
    QImage temp(w, h, QImage::Format_ARGB32);

    // Horizontal pass
    for (int y = 0; y < h; ++y) {
        const auto *srcLine = reinterpret_cast<const QRgb *>(img.constScanLine(y));
        auto *dstLine = reinterpret_cast<QRgb *>(temp.scanLine(y));
        for (int x = 0; x < w; ++x) {
            int rSum = 0, gSum = 0, bSum = 0, count = 0;
            for (int k = -radius; k <= radius; ++k) {
                int sx = std::clamp(x + k, 0, w - 1);
                rSum += qRed(srcLine[sx]);
                gSum += qGreen(srcLine[sx]);
                bSum += qBlue(srcLine[sx]);
                ++count;
            }
            dstLine[x] = qRgba(rSum / count, gSum / count, bSum / count,
                                qAlpha(srcLine[x]));
        }
    }
    // Vertical pass
    QImage result(w, h, QImage::Format_ARGB32);
    for (int x = 0; x < w; ++x) {
        for (int y = 0; y < h; ++y) {
            int rSum = 0, gSum = 0, bSum = 0, count = 0;
            for (int k = -radius; k <= radius; ++k) {
                int sy = std::clamp(y + k, 0, h - 1);
                QRgb px = reinterpret_cast<const QRgb *>(temp.constScanLine(sy))[x];
                rSum += qRed(px); gSum += qGreen(px); bSum += qBlue(px);
                ++count;
            }
            QRgb alpha = reinterpret_cast<const QRgb *>(temp.constScanLine(y))[x];
            reinterpret_cast<QRgb *>(result.scanLine(y))[x] =
                qRgba(rSum / count, gSum / count, bSum / count, qAlpha(alpha));
        }
    }
    return result;
}

QImage PhotoFilterEngine::applyGaussianBlur(const QImage &src, double radius)
{
    // Approximate via 3 box-blur passes (Box–Müller approximation)
    int r = std::max(1, static_cast<int>(radius));
    QImage result = applyBoxBlur(src, r);
    result = applyBoxBlur(result, r);
    result = applyBoxBlur(result, r);
    return result;
}

QImage PhotoFilterEngine::applySharpen(const QImage &src, double amount)
{
    QImage blurred = applyGaussianBlur(src, 1.0);
    QImage img = ensureArgb32(src);
    int w = img.width(), h = img.height();
    for (int y = 0; y < h; ++y) {
        auto *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        const auto *blurLine = reinterpret_cast<const QRgb *>(blurred.constScanLine(y));
        for (int x = 0; x < w; ++x) {
            int r = clamp255(static_cast<int>(qRed(line[x])   + amount * (qRed(line[x])   - qRed(blurLine[x]))));
            int g = clamp255(static_cast<int>(qGreen(line[x]) + amount * (qGreen(line[x]) - qGreen(blurLine[x]))));
            int b = clamp255(static_cast<int>(qBlue(line[x])  + amount * (qBlue(line[x])  - qBlue(blurLine[x]))));
            line[x] = qRgba(r, g, b, qAlpha(line[x]));
        }
    }
    return img;
}

QImage PhotoFilterEngine::applyUnsharpMask(const QImage &src, double radius,
                                            double amount, int threshold)
{
    QImage blurred = applyGaussianBlur(src, radius);
    QImage img = ensureArgb32(src);
    int w = img.width(), h = img.height();
    for (int y = 0; y < h; ++y) {
        auto *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        const auto *blurLine = reinterpret_cast<const QRgb *>(blurred.constScanLine(y));
        for (int x = 0; x < w; ++x) {
            int dr = qRed(line[x])   - qRed(blurLine[x]);
            int dg = qGreen(line[x]) - qGreen(blurLine[x]);
            int db = qBlue(line[x])  - qBlue(blurLine[x]);
            if (std::abs(dr) < threshold && std::abs(dg) < threshold &&
                std::abs(db) < threshold)
                continue;
            int r = clamp255(qRed(line[x])   + static_cast<int>(amount * dr));
            int g = clamp255(qGreen(line[x]) + static_cast<int>(amount * dg));
            int b = clamp255(qBlue(line[x])  + static_cast<int>(amount * db));
            line[x] = qRgba(r, g, b, qAlpha(line[x]));
        }
    }
    return img;
}

// ══════════════════════════════════════════════════════════════
//  Stylize
// ══════════════════════════════════════════════════════════════

QImage PhotoFilterEngine::applyVignette(const QImage &src, double strength,
                                         double radius)
{
    QImage img = ensureArgb32(src);
    int w = img.width(), h = img.height();
    double cx = w * 0.5, cy = h * 0.5;
    double maxDist = std::sqrt(cx * cx + cy * cy) * radius;
    if (maxDist < 1) maxDist = 1;
    for (int y = 0; y < h; ++y) {
        auto *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < w; ++x) {
            double dx = x - cx, dy = y - cy;
            double dist = std::sqrt(dx * dx + dy * dy);
            double factor = 1.0 - strength * std::clamp(dist / maxDist, 0.0, 1.0);
            factor = std::max(0.0, factor);
            int r = clamp255(static_cast<int>(qRed(line[x])   * factor));
            int g = clamp255(static_cast<int>(qGreen(line[x]) * factor));
            int b = clamp255(static_cast<int>(qBlue(line[x])  * factor));
            line[x] = qRgba(r, g, b, qAlpha(line[x]));
        }
    }
    return img;
}

QImage PhotoFilterEngine::applyGrain(const QImage &src, double amount)
{
    QImage img = ensureArgb32(src);
    int w = img.width(), h = img.height();
    auto *rng = QRandomGenerator::global();
    int range = static_cast<int>(amount * 80);
    for (int y = 0; y < h; ++y) {
        auto *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < w; ++x) {
            int noise = static_cast<int>(rng->bounded(range * 2 + 1)) - range;
            int r = clamp255(qRed(line[x])   + noise);
            int g = clamp255(qGreen(line[x]) + noise);
            int b = clamp255(qBlue(line[x])  + noise);
            line[x] = qRgba(r, g, b, qAlpha(line[x]));
        }
    }
    return img;
}

QImage PhotoFilterEngine::applyPixelate(const QImage &src, int blockSize)
{
    QImage img = ensureArgb32(src);
    if (blockSize < 2) return img;
    int w = img.width(), h = img.height();
    for (int by = 0; by < h; by += blockSize) {
        for (int bx = 0; bx < w; bx += blockSize) {
            int rSum = 0, gSum = 0, bSum = 0, count = 0;
            int endY = std::min(by + blockSize, h);
            int endX = std::min(bx + blockSize, w);
            for (int y = by; y < endY; ++y) {
                const auto *line = reinterpret_cast<const QRgb *>(img.constScanLine(y));
                for (int x = bx; x < endX; ++x) {
                    rSum += qRed(line[x]);
                    gSum += qGreen(line[x]);
                    bSum += qBlue(line[x]);
                    ++count;
                }
            }
            int avgR = rSum / count, avgG = gSum / count, avgB = bSum / count;
            for (int y = by; y < endY; ++y) {
                auto *line = reinterpret_cast<QRgb *>(img.scanLine(y));
                for (int x = bx; x < endX; ++x)
                    line[x] = qRgba(avgR, avgG, avgB, qAlpha(line[x]));
            }
        }
    }
    return img;
}

QImage PhotoFilterEngine::applyHalftone(const QImage &src, double dotSize,
                                         double angle)
{
    QImage gray = applyGrayscale(src);
    QImage img = ensureArgb32(src);
    int w = img.width(), h = img.height();
    int step = std::max(2, static_cast<int>(dotSize));
    double rad = qDegreesToRadians(angle);
    double cosA = std::cos(rad), sinA = std::sin(rad);

    for (int y = 0; y < h; y += step) {
        for (int x = 0; x < w; x += step) {
            // Sample center
            int cx = std::min(x + step / 2, w - 1);
            int cy = std::min(y + step / 2, h - 1);
            int lum = qRed(reinterpret_cast<const QRgb *>(gray.constScanLine(cy))[cx]);
            double radius = (1.0 - lum / 255.0) * step * 0.5;
            int endY = std::min(y + step, h);
            int endX = std::min(x + step, w);
            for (int py = y; py < endY; ++py) {
                auto *line = reinterpret_cast<QRgb *>(img.scanLine(py));
                for (int px = x; px < endX; ++px) {
                    double dx = px - cx, dy = py - cy;
                    // Rotate
                    double rx = dx * cosA + dy * sinA;
                    double ry = -dx * sinA + dy * cosA;
                    double dist = std::sqrt(rx * rx + ry * ry);
                    if (dist <= radius)
                        line[px] = qRgba(0, 0, 0, qAlpha(line[px]));
                    else
                        line[px] = qRgba(255, 255, 255, qAlpha(line[px]));
                }
            }
        }
    }
    return img;
}

QImage PhotoFilterEngine::applyEmboss(const QImage &src, double strength)
{
    QImage img = ensureArgb32(src);
    QImage result = img;
    int w = img.width(), h = img.height();
    for (int y = 1; y < h - 1; ++y) {
        const auto *prev = reinterpret_cast<const QRgb *>(img.constScanLine(y - 1));
        const auto *next = reinterpret_cast<const QRgb *>(img.constScanLine(y + 1));
        auto *dst = reinterpret_cast<QRgb *>(result.scanLine(y));
        for (int x = 1; x < w - 1; ++x) {
            int r = clamp255(128 + static_cast<int>(strength * (qRed(next[x + 1])   - qRed(prev[x - 1]))));
            int g = clamp255(128 + static_cast<int>(strength * (qGreen(next[x + 1]) - qGreen(prev[x - 1]))));
            int b = clamp255(128 + static_cast<int>(strength * (qBlue(next[x + 1])  - qBlue(prev[x - 1]))));
            dst[x] = qRgba(r, g, b, qAlpha(dst[x]));
        }
    }
    return result;
}

QImage PhotoFilterEngine::applyEdgeDetect(const QImage &src)
{
    QImage gray = applyGrayscale(ensureArgb32(src));
    QImage result(gray.size(), QImage::Format_ARGB32);
    result.fill(Qt::black);
    int w = gray.width(), h = gray.height();
    for (int y = 1; y < h - 1; ++y) {
        const auto *p = reinterpret_cast<const QRgb *>(gray.constScanLine(y - 1));
        const auto *c = reinterpret_cast<const QRgb *>(gray.constScanLine(y));
        const auto *n = reinterpret_cast<const QRgb *>(gray.constScanLine(y + 1));
        auto *dst = reinterpret_cast<QRgb *>(result.scanLine(y));
        for (int x = 1; x < w - 1; ++x) {
            // Sobel
            int gx = -qRed(p[x-1]) + qRed(p[x+1])
                     -2*qRed(c[x-1]) + 2*qRed(c[x+1])
                     -qRed(n[x-1]) + qRed(n[x+1]);
            int gy = -qRed(p[x-1]) - 2*qRed(p[x]) - qRed(p[x+1])
                     +qRed(n[x-1]) + 2*qRed(n[x]) + qRed(n[x+1]);
            int mag = clamp255(static_cast<int>(std::sqrt(gx*gx + gy*gy)));
            dst[x] = qRgba(mag, mag, mag, 255);
        }
    }
    return result;
}

// ══════════════════════════════════════════════════════════════
//  Multi-filter pipeline
// ══════════════════════════════════════════════════════════════

QImage PhotoFilterEngine::applyPreset(const QImage &src,
                                       const FilterPreset &preset)
{
    QImage result = src;
    for (const auto &[filterId, value] : preset.adjustments) {
        switch (filterId) {
        case FilterId::Brightness:    result = applyBrightness(result, value);   break;
        case FilterId::Contrast:      result = applyContrast(result, value);     break;
        case FilterId::Saturation:    result = applySaturation(result, value);   break;
        case FilterId::Hue:           result = applyHue(result, value);          break;
        case FilterId::Temperature:   result = applyTemperature(result, value);  break;
        case FilterId::Exposure:      result = applyExposure(result, value);     break;
        case FilterId::Gamma:         result = applyGamma(result, value);        break;
        case FilterId::Highlights:    result = applyHighlights(result, value);   break;
        case FilterId::Shadows:       result = applyShadows(result, value);      break;
        case FilterId::Grayscale:     result = applyGrayscale(result);           break;
        case FilterId::Sepia:         result = applySepia(result, value);        break;
        case FilterId::Invert:        result = applyInvert(result);             break;
        case FilterId::Posterize:     result = applyPosterize(result, static_cast<int>(value)); break;
        case FilterId::Threshold:     result = applyThreshold(result, static_cast<int>(value)); break;
        case FilterId::GaussianBlur:  result = applyGaussianBlur(result, value); break;
        case FilterId::Sharpen:       result = applySharpen(result, value);      break;
        case FilterId::Vignette:      result = applyVignette(result, value, 0.8); break;
        case FilterId::Grain:         result = applyGrain(result, value);        break;
        case FilterId::Pixelate:      result = applyPixelate(result, static_cast<int>(value)); break;
        case FilterId::Emboss:        result = applyEmboss(result, value);       break;
        case FilterId::EdgeDetect:    result = applyEdgeDetect(result);          break;
        default: break;
        }
    }
    return result;
}

// ══════════════════════════════════════════════════════════════
//  Built-in presets
// ══════════════════════════════════════════════════════════════

QVector<FilterPreset> PhotoFilterEngine::builtInPresets()
{
    return {
        {QStringLiteral("vivid"), QStringLiteral("Vivid"), QStringLiteral("Color"),
         {{FilterId::Saturation, 0.4}, {FilterId::Contrast, 0.15}, {FilterId::Exposure, 0.1}}},

        {QStringLiteral("warm_tone"), QStringLiteral("Warm Tone"), QStringLiteral("Color"),
         {{FilterId::Temperature, 0.3}, {FilterId::Brightness, 0.05}}},

        {QStringLiteral("cool_tone"), QStringLiteral("Cool Tone"), QStringLiteral("Color"),
         {{FilterId::Temperature, -0.3}, {FilterId::Contrast, 0.1}}},

        {QStringLiteral("vintage"), QStringLiteral("Vintage"), QStringLiteral("Vintage"),
         {{FilterId::Sepia, 0.3}, {FilterId::Contrast, -0.1}, {FilterId::Grain, 0.15},
          {FilterId::Vignette, 0.4}}},

        {QStringLiteral("retro_fade"), QStringLiteral("Retro Fade"), QStringLiteral("Vintage"),
         {{FilterId::Contrast, -0.15}, {FilterId::Saturation, -0.3},
          {FilterId::Brightness, 0.1}, {FilterId::Grain, 0.2}}},

        {QStringLiteral("noir"), QStringLiteral("Film Noir"), QStringLiteral("B&W"),
         {{FilterId::Grayscale, 0}, {FilterId::Contrast, 0.4},
          {FilterId::Vignette, 0.6}}},

        {QStringLiteral("high_key"), QStringLiteral("High Key"), QStringLiteral("Portrait"),
         {{FilterId::Brightness, 0.2}, {FilterId::Contrast, -0.1},
          {FilterId::Shadows, 0.3}}},

        {QStringLiteral("dramatic"), QStringLiteral("Dramatic"), QStringLiteral("Landscape"),
         {{FilterId::Contrast, 0.35}, {FilterId::Highlights, -0.2},
          {FilterId::Shadows, -0.15}, {FilterId::Sharpen, 0.5}}},

        {QStringLiteral("soft_glow"), QStringLiteral("Soft Glow"), QStringLiteral("Portrait"),
         {{FilterId::GaussianBlur, 1.0}, {FilterId::Brightness, 0.1},
          {FilterId::Saturation, 0.1}}},

        {QStringLiteral("laser_ready"), QStringLiteral("Laser Ready"), QStringLiteral("Laser"),
         {{FilterId::Grayscale, 0}, {FilterId::Contrast, 0.3},
          {FilterId::Sharpen, 0.8}}},

        {QStringLiteral("engrave_optimized"), QStringLiteral("Engrave Optimized"), QStringLiteral("Laser"),
         {{FilterId::Grayscale, 0}, {FilterId::Gamma, 1.4},
          {FilterId::Sharpen, 1.0}, {FilterId::Contrast, 0.2}}},

        {QStringLiteral("pop_art"), QStringLiteral("Pop Art"), QStringLiteral("Creative"),
         {{FilterId::Posterize, 4}, {FilterId::Saturation, 0.5},
          {FilterId::Contrast, 0.3}}},
    };
}

// ══════════════════════════════════════════════════════════════
//  FilterPreset serialization
// ══════════════════════════════════════════════════════════════

QJsonObject FilterPreset::toJson() const
{
    QJsonArray adj;
    for (const auto &[fid, val] : adjustments)
        adj.append(QJsonObject{{QStringLiteral("f"), static_cast<int>(fid)},
                                {QStringLiteral("v"), val}});
    return QJsonObject{
        {QStringLiteral("id"), id},
        {QStringLiteral("name"), displayName},
        {QStringLiteral("cat"), category},
        {QStringLiteral("adj"), adj},
    };
}

FilterPreset FilterPreset::fromJson(const QJsonObject &obj)
{
    FilterPreset p;
    p.id          = obj[QStringLiteral("id")].toString();
    p.displayName = obj[QStringLiteral("name")].toString();
    p.category    = obj[QStringLiteral("cat")].toString();
    for (const auto &v : obj[QStringLiteral("adj")].toArray()) {
        auto o = v.toObject();
        p.adjustments.append({static_cast<FilterId>(o[QStringLiteral("f")].toInt()),
                              o[QStringLiteral("v")].toDouble()});
    }
    return p;
}

} // namespace laserapp
