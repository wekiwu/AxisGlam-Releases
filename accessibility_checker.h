// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QColor>
#include <QString>
#include <QVector>
#include <QJsonObject>
#include <QImage>

namespace laserapp {

struct SvgDocument;
struct SvgShape;

// ══════════════════════════════════════════════════════════════
//  WCAG 2.1 Accessibility Types
// ══════════════════════════════════════════════════════════════

enum class WcagLevel { A, AA, AAA };

enum class AccessibilityIssueSeverity { Error, Warning, Info };

enum class ColorBlindType {
    Protanopia,     // no red cones
    Deuteranopia,   // no green cones
    Tritanopia,     // no blue cones
    Achromatopsia,  // total color blindness
};

struct ContrastResult {
    double ratio = 0;       // contrast ratio (1:1 to 21:1)
    bool   passAA_normal  = false;  // >= 4.5:1 for normal text
    bool   passAA_large   = false;  // >= 3:1 for large text (>=18pt or >=14pt bold)
    bool   passAAA_normal = false;  // >= 7:1
    bool   passAAA_large  = false;  // >= 4.5:1
};

struct AccessibilityIssue {
    AccessibilityIssueSeverity severity = AccessibilityIssueSeverity::Warning;
    QString category;      // "Contrast", "Text", "Color", "Structure"
    QString description;
    int     shapeIndex = -1;
    QString suggestion;    // recommended fix
};

struct AccessibilityReport {
    int totalShapes     = 0;
    int shapesChecked   = 0;
    int issueCount      = 0;
    int errorCount      = 0;
    int warningCount    = 0;
    double overallScore = 0; // 0..100
    QVector<AccessibilityIssue> issues;

    QJsonObject toJson() const;
};

// ══════════════════════════════════════════════════════════════
//  Accessibility Checker Engine
// ══════════════════════════════════════════════════════════════

class AccessibilityChecker {
public:
    // ── WCAG contrast ratio (core formula) ─────────────────
    static double relativeLuminance(const QColor &color);
    static double contrastRatio(const QColor &fg, const QColor &bg);
    static ContrastResult evaluateContrast(const QColor &fg, const QColor &bg);

    // ── Suggest accessible colors ──────────────────────────
    static QColor suggestAccessibleFg(const QColor &bg,
                                      WcagLevel level = WcagLevel::AA);
    static QColor suggestAccessibleBg(const QColor &fg,
                                      WcagLevel level = WcagLevel::AA);

    // ── Color blindness simulation ─────────────────────────
    static QColor simulateColorBlind(const QColor &color, ColorBlindType type);
    static QImage simulateColorBlindImage(const QImage &src, ColorBlindType type);

    // ── Text readability ───────────────────────────────────
    static bool isLargeText(double fontSizePt, bool bold);
    static double textReadabilityScore(double fontSize, double letterSpacing,
                                       double lineHeight, bool bold);

    // ── Full-document audit ────────────────────────────────
    static AccessibilityReport auditDocument(const SvgDocument &doc,
                                              WcagLevel level = WcagLevel::AA);

private:
    static double srgbToLinear(double channel);
    static void checkShapeContrast(const SvgShape &shape, int index,
                                   const QColor &docBg, WcagLevel level,
                                   QVector<AccessibilityIssue> &issues);
    static void checkTextReadability(const SvgShape &shape, int index,
                                     QVector<AccessibilityIssue> &issues);
};

} // namespace laserapp
