// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "accessibility_checker.h"
#include "svg_structured.h"

#include <QJsonArray>
#include <cmath>
#include <algorithm>

namespace laserapp {

// ══════════════════════════════════════════════════════════════
//  WCAG 2.1 Core — Relative Luminance & Contrast Ratio
// ══════════════════════════════════════════════════════════════

double AccessibilityChecker::srgbToLinear(double channel)
{
    // channel in [0,1]
    return (channel <= 0.03928)
        ? channel / 12.92
        : std::pow((channel + 0.055) / 1.055, 2.4);
}

double AccessibilityChecker::relativeLuminance(const QColor &color)
{
    // WCAG 2.1 formula: L = 0.2126R + 0.7152G + 0.0722B
    double r = srgbToLinear(color.redF());
    double g = srgbToLinear(color.greenF());
    double b = srgbToLinear(color.blueF());
    return 0.2126 * r + 0.7152 * g + 0.0722 * b;
}

double AccessibilityChecker::contrastRatio(const QColor &fg, const QColor &bg)
{
    double l1 = relativeLuminance(fg);
    double l2 = relativeLuminance(bg);
    if (l1 < l2) std::swap(l1, l2);
    return (l1 + 0.05) / (l2 + 0.05);
}

ContrastResult AccessibilityChecker::evaluateContrast(const QColor &fg,
                                                       const QColor &bg)
{
    ContrastResult result;
    result.ratio = contrastRatio(fg, bg);
    result.passAA_normal  = (result.ratio >= 4.5);
    result.passAA_large   = (result.ratio >= 3.0);
    result.passAAA_normal = (result.ratio >= 7.0);
    result.passAAA_large  = (result.ratio >= 4.5);
    return result;
}

// ══════════════════════════════════════════════════════════════
//  Suggest accessible colors
// ══════════════════════════════════════════════════════════════

QColor AccessibilityChecker::suggestAccessibleFg(const QColor &bg,
                                                  WcagLevel level)
{
    double targetRatio = (level == WcagLevel::AAA) ? 7.0 : 4.5;
    double bgLum = relativeLuminance(bg);

    // Try black or white first
    double blackRatio = (bgLum + 0.05) / (0.0 + 0.05);
    double whiteRatio = (1.0 + 0.05) / (bgLum + 0.05);

    if (whiteRatio >= targetRatio) return Qt::white;
    if (blackRatio >= targetRatio) return Qt::black;

    // Darken/lighten the bg hue to find an accessible shade
    QColor candidate = bg;
    int h = bg.hsvHue(), s = bg.hsvSaturation();

    // Try darker shades
    for (int v = 0; v <= 255; v += 5) {
        candidate.setHsv(h, s, v);
        if (contrastRatio(candidate, bg) >= targetRatio)
            return candidate;
    }
    // Try lighter shades
    for (int v = 255; v >= 0; v -= 5) {
        candidate.setHsv(h, s, v);
        if (contrastRatio(candidate, bg) >= targetRatio)
            return candidate;
    }
    return (bgLum > 0.5) ? Qt::black : Qt::white;
}

QColor AccessibilityChecker::suggestAccessibleBg(const QColor &fg,
                                                  WcagLevel level)
{
    // Swap roles — suggest bg that is accessible against given fg
    return suggestAccessibleFg(fg, level);
}

// ══════════════════════════════════════════════════════════════
//  Color blindness simulation (Brettel 1997 / Viénot 1999)
// ══════════════════════════════════════════════════════════════

QColor AccessibilityChecker::simulateColorBlind(const QColor &color,
                                                 ColorBlindType type)
{
    double r = color.redF(), g = color.greenF(), b = color.blueF();
    double sr = r, sg = g, sb = b;

    switch (type) {
    case ColorBlindType::Protanopia:
        // Viénot 1999 protanopia simulation matrix
        sr = 0.56667 * r + 0.43333 * g + 0.00000 * b;
        sg = 0.55833 * r + 0.44167 * g + 0.00000 * b;
        sb = 0.00000 * r + 0.24167 * g + 0.75833 * b;
        break;
    case ColorBlindType::Deuteranopia:
        sr = 0.62500 * r + 0.37500 * g + 0.00000 * b;
        sg = 0.70000 * r + 0.30000 * g + 0.00000 * b;
        sb = 0.00000 * r + 0.30000 * g + 0.70000 * b;
        break;
    case ColorBlindType::Tritanopia:
        sr = 0.95000 * r + 0.05000 * g + 0.00000 * b;
        sg = 0.00000 * r + 0.43333 * g + 0.56667 * b;
        sb = 0.00000 * r + 0.47500 * g + 0.52500 * b;
        break;
    case ColorBlindType::Achromatopsia: {
        double lum = 0.2126 * r + 0.7152 * g + 0.0722 * b;
        sr = sg = sb = lum;
        break;
    }
    }

    return QColor::fromRgbF(std::clamp(sr, 0.0, 1.0),
                            std::clamp(sg, 0.0, 1.0),
                            std::clamp(sb, 0.0, 1.0),
                            color.alphaF());
}

QImage AccessibilityChecker::simulateColorBlindImage(const QImage &src,
                                                      ColorBlindType type)
{
    QImage img = src.convertToFormat(QImage::Format_ARGB32);
    for (int y = 0; y < img.height(); ++y) {
        auto *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < img.width(); ++x) {
            QColor c = simulateColorBlind(QColor::fromRgba(line[x]), type);
            line[x] = c.rgba();
        }
    }
    return img;
}

// ══════════════════════════════════════════════════════════════
//  Text readability analysis
// ══════════════════════════════════════════════════════════════

bool AccessibilityChecker::isLargeText(double fontSizePt, bool bold)
{
    // WCAG: large text = 18pt+ or 14pt+ bold
    return fontSizePt >= 18.0 || (bold && fontSizePt >= 14.0);
}

double AccessibilityChecker::textReadabilityScore(double fontSize,
                                                   double letterSpacing,
                                                   double lineHeight,
                                                   bool bold)
{
    double score = 100.0;

    // Font size penalties
    if (fontSize < 8.0)       score -= 40;
    else if (fontSize < 10.0) score -= 20;
    else if (fontSize < 12.0) score -= 5;

    // Letter spacing: too tight = bad
    if (letterSpacing < -1.0)      score -= 20;
    else if (letterSpacing < -0.5) score -= 10;

    // Line height: WCAG recommends >= 1.5 for body text
    if (lineHeight > 0 && lineHeight < 1.2) score -= 15;
    else if (lineHeight > 0 && lineHeight < 1.5) score -= 5;

    // Bold text is slightly more readable at smaller sizes
    if (bold && fontSize < 14.0) score += 5;

    return std::clamp(score, 0.0, 100.0);
}

// ══════════════════════════════════════════════════════════════
//  Shape-level checks
// ══════════════════════════════════════════════════════════════

void AccessibilityChecker::checkShapeContrast(const SvgShape &shape, int index,
                                               const QColor &docBg,
                                               WcagLevel level,
                                               QVector<AccessibilityIssue> &issues)
{
    auto checkColor = [&](const QColor &fg, const QString &colorType) {
        auto cr = evaluateContrast(fg, docBg);
        double required = (level == WcagLevel::AAA) ? 7.0 : 4.5;
        double largeReq = (level == WcagLevel::AAA) ? 4.5 : 3.0;

        bool isText = (shape.type == SvgShapeType::Text);
        bool large = isText && isLargeText(shape.fontSize, shape.fontBold);

        double target = (isText && large) ? largeReq : required;

        if (cr.ratio < target) {
            AccessibilityIssue issue;
            issue.severity = (cr.ratio < 2.0)
                ? AccessibilityIssueSeverity::Error
                : AccessibilityIssueSeverity::Warning;
            issue.category = QStringLiteral("Contrast");
            issue.shapeIndex = index;
            issue.description = QStringLiteral("%1 contrast ratio %2:1 (need %3:1)")
                .arg(colorType).arg(cr.ratio, 0, 'f', 1).arg(target, 0, 'f', 1);
            issue.suggestion = QStringLiteral("Change %1 to %2")
                .arg(colorType, suggestAccessibleFg(docBg, level).name());
            issues.append(issue);
        }
    };

    // Check stroke
    if (shape.style.stroke.alpha() > 0 && shape.style.strokeWidth > 0)
        checkColor(shape.style.stroke, QStringLiteral("Stroke"));

    // Check fill
    if (!shape.style.fillNone && shape.style.fill.alpha() > 0)
        checkColor(shape.style.fill, QStringLiteral("Fill"));
}

void AccessibilityChecker::checkTextReadability(const SvgShape &shape, int index,
                                                 QVector<AccessibilityIssue> &issues)
{
    if (shape.type != SvgShapeType::Text) return;

    double score = textReadabilityScore(shape.fontSize, shape.letterSpacing,
                                         shape.lineHeight, shape.fontBold);

    if (score < 60) {
        AccessibilityIssue issue;
        issue.severity = (score < 40)
            ? AccessibilityIssueSeverity::Error
            : AccessibilityIssueSeverity::Warning;
        issue.category = QStringLiteral("Text");
        issue.shapeIndex = index;
        issue.description = QStringLiteral("Text readability score %1/100").arg(score, 0, 'f', 0);

        QStringList suggestions;
        if (shape.fontSize < 12.0)
            suggestions << QStringLiteral("Increase font size to at least 12pt");
        if (shape.letterSpacing < -0.5)
            suggestions << QStringLiteral("Increase letter spacing");
        if (shape.lineHeight > 0 && shape.lineHeight < 1.5)
            suggestions << QStringLiteral("Increase line height to at least 1.5");
        issue.suggestion = suggestions.join(QStringLiteral("; "));
        issues.append(issue);
    }

    // Check for very small text
    if (shape.fontSize < 6.0) {
        AccessibilityIssue issue;
        issue.severity = AccessibilityIssueSeverity::Error;
        issue.category = QStringLiteral("Text");
        issue.shapeIndex = index;
        issue.description = QStringLiteral("Text too small (%1pt)").arg(shape.fontSize, 0, 'f', 1);
        issue.suggestion = QStringLiteral("Minimum recommended size is 8pt");
        issues.append(issue);
    }
}

// ══════════════════════════════════════════════════════════════
//  Full-document audit
// ══════════════════════════════════════════════════════════════

AccessibilityReport AccessibilityChecker::auditDocument(const SvgDocument &doc,
                                                         WcagLevel level)
{
    AccessibilityReport report;
    report.totalShapes = doc.shapes.size();

    // Assume white background if not specified
    QColor bgColor = Qt::white;

    for (int i = 0; i < doc.shapes.size(); ++i) {
        const auto &shape = doc.shapes[i];
        ++report.shapesChecked;

        checkShapeContrast(shape, i, bgColor, level, report.issues);
        checkTextReadability(shape, i, report.issues);
    }

    // Count severity levels
    for (const auto &issue : report.issues) {
        switch (issue.severity) {
        case AccessibilityIssueSeverity::Error:   ++report.errorCount;   break;
        case AccessibilityIssueSeverity::Warning: ++report.warningCount; break;
        default: break;
        }
    }
    report.issueCount = report.issues.size();

    // Overall score: 100 minus weighted penalties
    double penalty = report.errorCount * 15.0 + report.warningCount * 5.0;
    report.overallScore = std::clamp(100.0 - penalty, 0.0, 100.0);

    return report;
}

// ══════════════════════════════════════════════════════════════
//  Report serialization
// ══════════════════════════════════════════════════════════════

QJsonObject AccessibilityReport::toJson() const
{
    QJsonArray issueArr;
    for (const auto &issue : issues) {
        issueArr.append(QJsonObject{
            {QStringLiteral("sev"),   static_cast<int>(issue.severity)},
            {QStringLiteral("cat"),   issue.category},
            {QStringLiteral("desc"),  issue.description},
            {QStringLiteral("shape"), issue.shapeIndex},
            {QStringLiteral("fix"),   issue.suggestion},
        });
    }
    return QJsonObject{
        {QStringLiteral("total"),    totalShapes},
        {QStringLiteral("checked"),  shapesChecked},
        {QStringLiteral("issues"),   issueCount},
        {QStringLiteral("errors"),   errorCount},
        {QStringLiteral("warnings"), warningCount},
        {QStringLiteral("score"),    overallScore},
        {QStringLiteral("details"),  issueArr},
    };
}

} // namespace laserapp
