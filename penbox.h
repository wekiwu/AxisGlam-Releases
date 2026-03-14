// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

// penbox.h — Penbox per-pass parameter control system for laser operations.
//
// Inspired by MeerK40t's Penbox feature.  A Penbox defines how laser
// parameters change across multiple passes of the same operation.
// This enables advanced multi-pass techniques like:
//
//   - Progressive power ramp (low → high across passes)
//   - Speed reduction per pass for deeper cuts
//   - Z focus shift per pass for thick materials
//   - Frequency adjustment per pass
//   - Custom parameter curves (linear, quadratic, step)
//
// The Penbox is applied at G-code generation time: for each pass,
// the base layer parameters are modified according to the penbox rules.

#pragma once

#include <QVector>
#include <QString>
#include <QJsonObject>

namespace laserapp {

// ── Curve types for parameter interpolation ─────────────────────────────

enum class PenboxCurve {
    Linear    = 0, // linear interpolation between start and end
    EaseIn    = 1, // quadratic ease-in (slow start)
    EaseOut   = 2, // quadratic ease-out (slow end)
    EaseInOut = 3, // cubic ease-in-out (S-curve)
    Step      = 4, // constant per pass (uses startValue only)
    Custom    = 5, // uses custom per-pass values
};

// ── Per-parameter rule ──────────────────────────────────────────────────

struct PenboxRule {
    bool   enabled     = false;
    double startValue  = 0.0;   // value at first pass
    double endValue    = 0.0;   // value at last pass
    PenboxCurve curve  = PenboxCurve::Linear;

    // Custom per-pass values (used when curve == Custom)
    // Size should match pass count; extra values ignored, missing values repeat last.
    QVector<double> customValues;

    /// Interpolate the value for a given pass (0-based) out of totalPasses.
    double valueAtPass(int pass, int totalPasses) const;
};

// ── Complete Penbox definition ──────────────────────────────────────────

struct Penbox {
    QString name = "Default";

    PenboxRule power;      // power delta (percentage points, e.g., -10 to +10)
    PenboxRule speed;      // speed delta (mm/min, e.g., -100 per pass)
    PenboxRule zOffset;    // Z step per pass (mm, e.g., -0.5 per pass for deeper cut)
    PenboxRule frequency;  // frequency delta (Hz, for pulsed lasers)
    PenboxRule passOffset; // kerf/path offset delta (mm, for widening cuts)

    /// Apply this penbox to get effective values for a specific pass.
    struct PassParams {
        double powerDelta    = 0.0;
        double speedDelta    = 0.0;
        double zOffsetDelta  = 0.0;
        double frequencyDelta = 0.0;
        double passOffsetMm  = 0.0;
    };

    PassParams getPassParams(int pass, int totalPasses) const;

    // Serialization
    QJsonObject toJson() const;
    static Penbox fromJson(const QJsonObject &obj);
};

// ── Penbox library (preset collection) ──────────────────────────────────

class PenboxLibrary {
public:
    static PenboxLibrary &instance();

    void addPenbox(const Penbox &pb);
    void removePenbox(const QString &name);
    Penbox getPenbox(const QString &name) const;
    QVector<Penbox> allPenboxes() const;
    bool contains(const QString &name) const;

    // Persistence
    void loadFromSettings();
    void saveToSettings() const;

    // Built-in presets
    void loadDefaults();

private:
    PenboxLibrary();
    QVector<Penbox> penboxes_;
};

} // namespace laserapp
