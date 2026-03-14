// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "motion_study.h"
#include "assembly_document.h"

#include <QJsonArray>
#include <algorithm>
#include <cmath>

namespace laserapp {

// ═══════════════════════════════════════════════════════════════════
// Helper: QVector3D ↔ JSON
// ═══════════════════════════════════════════════════════════════════

static QJsonArray vec3ToJson(const QVector3D &v)
{
    return QJsonArray{v.x(), v.y(), v.z()};
}

static QVector3D vec3FromJson(const QJsonArray &arr)
{
    if (arr.size() < 3) return {};
    return QVector3D(arr[0].toDouble(), arr[1].toDouble(), arr[2].toDouble());
}

// ═══════════════════════════════════════════════════════════════════
// MotionKeyframe serialization
// ═══════════════════════════════════════════════════════════════════

QJsonObject MotionKeyframe::toJson() const
{
    QJsonObject obj;
    obj[QStringLiteral("time")] = time;
    obj[QStringLiteral("easing")] = static_cast<int>(easing);
    obj[QStringLiteral("explosionFactor")] = explosionFactor;

    QJsonObject posObj;
    for (auto it = componentPositions.constBegin();
         it != componentPositions.constEnd(); ++it)
        posObj[QString::number(it.key())] = QJsonArray{
            it.value().x(), it.value().y(), it.value().z()};
    obj[QStringLiteral("positions")] = posObj;

    QJsonObject rotObj;
    for (auto it = componentRotations.constBegin();
         it != componentRotations.constEnd(); ++it)
        rotObj[QString::number(it.key())] = QJsonArray{
            it.value().x(), it.value().y(), it.value().z()};
    obj[QStringLiteral("rotations")] = rotObj;

    return obj;
}

MotionKeyframe MotionKeyframe::fromJson(const QJsonObject &obj)
{
    MotionKeyframe kf;
    kf.time = obj[QStringLiteral("time")].toDouble();
    kf.easing = static_cast<EasingType>(obj[QStringLiteral("easing")].toInt());
    kf.explosionFactor = obj[QStringLiteral("explosionFactor")].toDouble();

    const auto posObj = obj[QStringLiteral("positions")].toObject();
    for (auto it = posObj.constBegin(); it != posObj.constEnd(); ++it)
        kf.componentPositions[it.key().toInt()] =
            vec3FromJson(it.value().toArray());

    const auto rotObj = obj[QStringLiteral("rotations")].toObject();
    for (auto it = rotObj.constBegin(); it != rotObj.constEnd(); ++it)
        kf.componentRotations[it.key().toInt()] =
            vec3FromJson(it.value().toArray());

    return kf;
}

// ═══════════════════════════════════════════════════════════════════
// MotionDriver serialization
// ═══════════════════════════════════════════════════════════════════

QJsonObject MotionDriver::toJson() const
{
    QJsonObject obj;
    obj[QStringLiteral("type")] = static_cast<int>(type);
    obj[QStringLiteral("componentId")] = componentId;
    obj[QStringLiteral("mateId")] = mateId;
    obj[QStringLiteral("axis")] = vec3ToJson(axis);
    obj[QStringLiteral("speed")] = speed;
    obj[QStringLiteral("amplitude")] = amplitude;
    obj[QStringLiteral("phase")] = phase;
    obj[QStringLiteral("startTime")] = startTime;
    obj[QStringLiteral("endTime")] = endTime;
    return obj;
}

MotionDriver MotionDriver::fromJson(const QJsonObject &obj)
{
    MotionDriver d;
    d.type = static_cast<Type>(obj[QStringLiteral("type")].toInt());
    d.componentId = obj[QStringLiteral("componentId")].toInt(-1);
    d.mateId = obj[QStringLiteral("mateId")].toInt(-1);
    d.axis = vec3FromJson(obj[QStringLiteral("axis")].toArray());
    d.speed = obj[QStringLiteral("speed")].toDouble(1.0);
    d.amplitude = obj[QStringLiteral("amplitude")].toDouble();
    d.phase = obj[QStringLiteral("phase")].toDouble();
    d.startTime = obj[QStringLiteral("startTime")].toDouble();
    d.endTime = obj[QStringLiteral("endTime")].toDouble(1.0);
    return d;
}

// ═══════════════════════════════════════════════════════════════════
// MotionStudy
// ═══════════════════════════════════════════════════════════════════

MotionStudy::MotionStudy() {}

void MotionStudy::setDuration(double seconds) { duration_ = seconds; }
double MotionStudy::duration() const { return duration_; }
void MotionStudy::setFrameRate(int fps) { fps_ = fps; }
int MotionStudy::frameRate() const { return fps_; }

// ── Keyframes ───────────────────────────────────────────────────

int MotionStudy::addKeyframe(const MotionKeyframe &kf)
{
    // Insert sorted by time
    int idx = 0;
    while (idx < keyframes_.size() && keyframes_[idx].time < kf.time)
        ++idx;
    keyframes_.insert(idx, kf);
    return idx;
}

bool MotionStudy::removeKeyframe(int index)
{
    if (index < 0 || index >= keyframes_.size()) return false;
    keyframes_.removeAt(index);
    return true;
}

MotionKeyframe *MotionStudy::keyframe(int index)
{
    if (index < 0 || index >= keyframes_.size()) return nullptr;
    return &keyframes_[index];
}

const QVector<MotionKeyframe> &MotionStudy::keyframes() const
{
    return keyframes_;
}

// ── Motion drivers ──────────────────────────────────────────────

int MotionStudy::addDriver(const MotionDriver &driver)
{
    drivers_.append(driver);
    return drivers_.size() - 1;
}

bool MotionStudy::removeDriver(int index)
{
    if (index < 0 || index >= drivers_.size()) return false;
    drivers_.removeAt(index);
    return true;
}

const QVector<MotionDriver> &MotionStudy::drivers() const
{
    return drivers_;
}

// ── Easing ──────────────────────────────────────────────────────

double MotionStudy::applyEasing(double t, MotionKeyframe::EasingType easing)
{
    t = std::clamp(t, 0.0, 1.0);
    switch (easing) {
    case MotionKeyframe::EaseIn:
        return t * t;
    case MotionKeyframe::EaseOut:
        return 1.0 - (1.0 - t) * (1.0 - t);
    case MotionKeyframe::EaseInOut:
        return t < 0.5 ? 2.0 * t * t : 1.0 - (-2.0 * t + 2.0) * (-2.0 * t + 2.0) / 2.0;
    case MotionKeyframe::Spring: {
        // Damped spring: overshoot then settle
        const double decay = std::exp(-4.0 * t);
        return 1.0 - decay * std::cos(6.0 * M_PI * t);
    }
    default: // Linear
        return t;
    }
}

QVector3D MotionStudy::lerpVec(const QVector3D &a, const QVector3D &b, double t)
{
    return a + static_cast<float>(t) * (b - a);
}

int MotionStudy::findKeyframeBracket(double time) const
{
    // Returns index i such that keyframes_[i].time <= time < keyframes_[i+1].time
    // Returns -1 if time is before all keyframes
    for (int i = keyframes_.size() - 1; i >= 0; --i) {
        if (keyframes_[i].time <= time)
            return i;
    }
    return -1;
}

// ── Playback ────────────────────────────────────────────────────

QHash<int, QVector3D> MotionStudy::positionsAtTime(double t) const
{
    QHash<int, QVector3D> result;

    // Start with keyframe interpolation
    if (!keyframes_.isEmpty()) {
        const int bracket = findKeyframeBracket(t);
        if (bracket < 0) {
            // Before first keyframe: use first keyframe positions
            result = keyframes_.first().componentPositions;
        } else if (bracket >= keyframes_.size() - 1) {
            // After last keyframe: use last keyframe positions
            result = keyframes_.last().componentPositions;
        } else {
            // Interpolate between bracket and bracket+1
            const auto &kf0 = keyframes_[bracket];
            const auto &kf1 = keyframes_[bracket + 1];
            const double dt = kf1.time - kf0.time;
            double frac = (dt > 1e-10) ? (t - kf0.time) / dt : 0.0;
            frac = applyEasing(frac, kf1.easing);

            // Union of component IDs from both keyframes
            QSet<int> ids;
            for (auto it = kf0.componentPositions.constBegin();
                 it != kf0.componentPositions.constEnd(); ++it)
                ids.insert(it.key());
            for (auto it = kf1.componentPositions.constBegin();
                 it != kf1.componentPositions.constEnd(); ++it)
                ids.insert(it.key());

            for (int id : ids) {
                const auto p0 = kf0.componentPositions.value(id, QVector3D{});
                const auto p1 = kf1.componentPositions.value(id, QVector3D{});
                result[id] = lerpVec(p0, p1, frac);
            }
        }
    }

    // Apply motion drivers
    for (const auto &driver : drivers_) {
        if (t < driver.startTime || t > driver.endTime) continue;

        const double localT = t - driver.startTime;
        QVector3D offset;

        switch (driver.type) {
        case MotionDriver::Revolution: {
            // Circular motion around axis
            const double angle = 2.0 * M_PI * driver.speed * localT + driver.phase;
            // Displacement perpendicular to axis
            QVector3D perp(1, 0, 0);
            if (std::abs(QVector3D::dotProduct(perp, driver.axis)) > 0.9f)
                perp = QVector3D(0, 1, 0);
            perp = QVector3D::crossProduct(driver.axis, perp).normalized();
            const QVector3D perp2 =
                QVector3D::crossProduct(driver.axis, perp).normalized();
            offset = static_cast<float>(driver.amplitude * std::cos(angle)) * perp +
                     static_cast<float>(driver.amplitude * std::sin(angle)) * perp2;
            break;
        }
        case MotionDriver::LinearMotion:
            offset = driver.axis.normalized() *
                     static_cast<float>(driver.speed * localT);
            break;
        case MotionDriver::Oscillation: {
            const double disp = driver.amplitude *
                                std::sin(2.0 * M_PI * driver.speed * localT +
                                         driver.phase);
            offset = driver.axis.normalized() * static_cast<float>(disp);
            break;
        }
        default:
            break;
        }

        result[driver.componentId] =
            result.value(driver.componentId, QVector3D{}) + offset;
    }

    return result;
}

QHash<int, QVector3D> MotionStudy::rotationsAtTime(double t) const
{
    QHash<int, QVector3D> result;

    if (!keyframes_.isEmpty()) {
        const int bracket = findKeyframeBracket(t);
        if (bracket < 0) {
            result = keyframes_.first().componentRotations;
        } else if (bracket >= keyframes_.size() - 1) {
            result = keyframes_.last().componentRotations;
        } else {
            const auto &kf0 = keyframes_[bracket];
            const auto &kf1 = keyframes_[bracket + 1];
            const double dt = kf1.time - kf0.time;
            double frac = (dt > 1e-10) ? (t - kf0.time) / dt : 0.0;
            frac = applyEasing(frac, kf1.easing);

            QSet<int> ids;
            for (auto it = kf0.componentRotations.constBegin();
                 it != kf0.componentRotations.constEnd(); ++it)
                ids.insert(it.key());
            for (auto it = kf1.componentRotations.constBegin();
                 it != kf1.componentRotations.constEnd(); ++it)
                ids.insert(it.key());

            for (int id : ids) {
                const auto r0 = kf0.componentRotations.value(id, QVector3D{});
                const auto r1 = kf1.componentRotations.value(id, QVector3D{});
                result[id] = lerpVec(r0, r1, frac);
            }
        }
    }

    // Apply rotation drivers
    for (const auto &driver : drivers_) {
        if (t < driver.startTime || t > driver.endTime) continue;
        if (driver.type != MotionDriver::Revolution) continue;

        const double localT = t - driver.startTime;
        const double angleDeg =
            360.0 * driver.speed * localT + driver.phase * 180.0 / M_PI;
        const QVector3D rotContrib = driver.axis.normalized() *
                                     static_cast<float>(angleDeg);
        result[driver.componentId] =
            result.value(driver.componentId, QVector3D{}) + rotContrib;
    }

    return result;
}

void MotionStudy::evaluateAtTime(double t, AssemblyDocument &assembly) const
{
    const auto positions = positionsAtTime(t);
    const auto rotations = rotationsAtTime(t);

    for (auto it = positions.constBegin(); it != positions.constEnd(); ++it) {
        auto *comp = assembly.component(it.key());
        if (comp) comp->position = it.value();
    }

    for (auto it = rotations.constBegin(); it != rotations.constEnd(); ++it) {
        auto *comp = assembly.component(it.key());
        if (comp) comp->rotation = it.value();
    }
}

// ── Analysis ────────────────────────────────────────────────────

MotionTrace MotionStudy::traceComponent(int componentId, int samples) const
{
    MotionTrace trace;
    trace.componentId = componentId;

    if (samples < 2) samples = 2;
    const double dt = duration_ / (samples - 1);

    QVector3D maxVel;
    double maxSpeed = 0.0;

    for (int i = 0; i < samples; ++i) {
        const double t = dt * i;
        trace.times.append(t);

        const auto positions = positionsAtTime(t);
        const QVector3D pos = positions.value(componentId, QVector3D{});
        trace.positions.append(pos);

        if (i > 0) {
            const QVector3D delta = pos - trace.positions[i - 1];
            trace.totalDistance += delta.length();

            const QVector3D vel = delta / static_cast<float>(dt);
            if (vel.length() > maxSpeed) {
                maxSpeed = vel.length();
                maxVel = vel;
            }
        }
    }

    trace.maxVelocity = maxVel;
    return trace;
}

// ── Serialization ───────────────────────────────────────────────

QJsonObject MotionStudy::toJson() const
{
    QJsonObject obj;
    obj[QStringLiteral("duration")] = duration_;
    obj[QStringLiteral("fps")] = fps_;

    QJsonArray kfArr;
    for (const auto &kf : keyframes_)
        kfArr.append(kf.toJson());
    obj[QStringLiteral("keyframes")] = kfArr;

    QJsonArray drArr;
    for (const auto &d : drivers_)
        drArr.append(d.toJson());
    obj[QStringLiteral("drivers")] = drArr;

    return obj;
}

MotionStudy MotionStudy::fromJson(const QJsonObject &obj)
{
    MotionStudy study;
    study.duration_ = obj[QStringLiteral("duration")].toDouble(5.0);
    study.fps_ = obj[QStringLiteral("fps")].toInt(30);

    const auto kfArr = obj[QStringLiteral("keyframes")].toArray();
    for (const auto &val : kfArr)
        study.keyframes_.append(MotionKeyframe::fromJson(val.toObject()));

    const auto drArr = obj[QStringLiteral("drivers")].toArray();
    for (const auto &val : drArr)
        study.drivers_.append(MotionDriver::fromJson(val.toObject()));

    return study;
}

} // namespace laserapp
