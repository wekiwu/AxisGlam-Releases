// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QHash>
#include <QJsonObject>
#include <QString>
#include <QVector>
#include <QVector3D>

namespace laserapp {

class AssemblyDocument;

// ═══════════════════════════════════════════════════════════════════
// Motion Keyframe
// ═══════════════════════════════════════════════════════════════════

struct MotionKeyframe {
    double time = 0.0; // seconds

    QHash<int, QVector3D> componentPositions;  // componentId → position
    QHash<int, QVector3D> componentRotations;  // componentId → euler degrees

    double explosionFactor = 0.0; // 0..1 for exploded views

    enum EasingType { Linear, EaseIn, EaseOut, EaseInOut, Spring };
    EasingType easing = Linear;

    QJsonObject toJson() const;
    static MotionKeyframe fromJson(const QJsonObject &obj);
};

// ═══════════════════════════════════════════════════════════════════
// Motion Driver (continuous motion applied to joints)
// ═══════════════════════════════════════════════════════════════════

struct MotionDriver {
    enum Type { Revolution, LinearMotion, Oscillation, PathFollow };
    Type type = Revolution;

    int componentId = -1;
    int mateId = -1;             // optional linked mate constraint
    QVector3D axis{0, 0, 1};
    double speed = 1.0;          // rev/s or mm/s
    double amplitude = 0.0;     // for oscillation
    double phase = 0.0;          // starting phase offset (rad)
    double startTime = 0.0;
    double endTime = 1.0;

    QJsonObject toJson() const;
    static MotionDriver fromJson(const QJsonObject &obj);
};

// ═══════════════════════════════════════════════════════════════════
// Motion Trace (analysis output)
// ═══════════════════════════════════════════════════════════════════

struct MotionTrace {
    int componentId = -1;
    QVector<QVector3D> positions;
    QVector<double> times;
    double totalDistance = 0.0;
    QVector3D maxVelocity;
};

// ═══════════════════════════════════════════════════════════════════
// Motion Study
// ═══════════════════════════════════════════════════════════════════

class MotionStudy {
public:
    MotionStudy();

    // ── Timeline ────────────────────────────────────────────────
    void setDuration(double seconds);
    double duration() const;
    void setFrameRate(int fps);
    int frameRate() const;

    // ── Keyframes ───────────────────────────────────────────────
    int addKeyframe(const MotionKeyframe &kf);
    bool removeKeyframe(int index);
    MotionKeyframe *keyframe(int index);
    const QVector<MotionKeyframe> &keyframes() const;

    // ── Motion drivers ──────────────────────────────────────────
    int addDriver(const MotionDriver &driver);
    bool removeDriver(int index);
    const QVector<MotionDriver> &drivers() const;

    // ── Playback ────────────────────────────────────────────────
    /// Evaluate all component transforms at time t and apply to assembly
    void evaluateAtTime(double t, AssemblyDocument &assembly) const;

    /// Get interpolated positions/rotations at time t
    QHash<int, QVector3D> positionsAtTime(double t) const;
    QHash<int, QVector3D> rotationsAtTime(double t) const;

    // ── Analysis ────────────────────────────────────────────────
    /// Trace a component's path over the full duration
    MotionTrace traceComponent(int componentId, int samples = 100) const;

    // ── Serialization ───────────────────────────────────────────
    QJsonObject toJson() const;
    static MotionStudy fromJson(const QJsonObject &obj);

private:
    double duration_ = 5.0;
    int fps_ = 30;
    QVector<MotionKeyframe> keyframes_;
    QVector<MotionDriver> drivers_;

    // Interpolation helpers
    static QVector3D lerpVec(const QVector3D &a, const QVector3D &b, double t);
    static double applyEasing(double t, MotionKeyframe::EasingType easing);
    int findKeyframeBracket(double time) const;
};

} // namespace laserapp
