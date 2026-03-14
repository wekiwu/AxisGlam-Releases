// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "canvas_3d_widget.h"

#include <QtMath>


namespace laserapp {

QVector3D Canvas3dWidget::transformGizmoOrigin() const {
    if (!scene_ || scene_->selectedIndices().isEmpty()) return QVector3D();
    const int idx = scene_->selectedIndices().first();
    if (idx < 0 || idx >= scene_->objectCount()) return QVector3D();
    return scene_->object(idx).position;
}

QVector3D Canvas3dWidget::transformAxisVector(GizmoAxis axis) const {
    switch (axis) {
    case GizmoAxis::X: return QVector3D(1.0f, 0.0f, 0.0f);
    case GizmoAxis::Y: return QVector3D(0.0f, 1.0f, 0.0f);
    case GizmoAxis::Z: return QVector3D(0.0f, 0.0f, 1.0f);
    default: return QVector3D();
    }
}

QPointF Canvas3dWidget::projectWorldToScreen(const QVector3D &worldPos, bool *ok) const {
    if (ok) *ok = false;
    QMatrix4x4 vp = projectionMatrix() * viewMatrix();
    QVector4D clip = vp * QVector4D(worldPos, 1.0f);
    if (std::fabs(clip.w()) < 1e-6f) return QPointF();

    const float invW = 1.0f / clip.w();
    const float ndcX = clip.x() * invW;
    const float ndcY = clip.y() * invW;
    QPointF p((ndcX * 0.5f + 0.5f) * width(),
              (1.0f - (ndcY * 0.5f + 0.5f)) * height());
    if (ok) *ok = true;
    return p;
}

static float distancePointToSegment2d(const QPointF &p, const QPointF &a, const QPointF &b) {
    const QPointF ab = b - a;
    const double ab2 = ab.x() * ab.x() + ab.y() * ab.y();
    if (ab2 < 1e-8) {
        const QPointF d = p - a;
        return std::sqrt(float(d.x() * d.x() + d.y() * d.y()));
    }

    const QPointF ap = p - a;
    const double t = qBound(0.0, (ap.x() * ab.x() + ap.y() * ab.y()) / ab2, 1.0);
    const QPointF c = a + ab * t;
    const QPointF d = p - c;
    return std::sqrt(float(d.x() * d.x() + d.y() * d.y()));
}

GizmoAxis Canvas3dWidget::pickGizmoAxis(const QPoint &screenPos) const {
    if (!scene_ || scene_->selectedIndices().isEmpty()) return GizmoAxis::None;
    if (!(activeTool_ == Tool3d::Move || activeTool_ == Tool3d::Rotate || activeTool_ == Tool3d::Scale)) {
        return GizmoAxis::None;
    }

    const QVector3D origin = transformGizmoOrigin();
    const float gizmoLen = qMax(12.0f, cameraDist_ * 0.12f);

    bool okOrigin = false;
    const QPointF sOrigin = projectWorldToScreen(origin, &okOrigin);
    if (!okOrigin) return GizmoAxis::None;

    GizmoAxis bestAxis = GizmoAxis::None;
    float bestDist = std::numeric_limits<float>::max();
    const QPointF p = screenPos;

    if (activeTool_ == Tool3d::Rotate) {
        const float radius = gizmoLen * 0.7f;
        constexpr int kSegments = 64;
        constexpr float kTau = 6.2831853071795864769f;

        auto ringDist = [&](GizmoAxis axis) -> float {
            float best = std::numeric_limits<float>::max();
            for (int i = 0; i < kSegments; ++i) {
                float a0 = (float(i) / kSegments) * kTau;
                float a1 = (float(i + 1) / kSegments) * kTau;

                QVector3D w0, w1;
                if (axis == GizmoAxis::X) {
                    w0 = origin + QVector3D(0.0f, std::cos(a0) * radius, std::sin(a0) * radius);
                    w1 = origin + QVector3D(0.0f, std::cos(a1) * radius, std::sin(a1) * radius);
                } else if (axis == GizmoAxis::Y) {
                    w0 = origin + QVector3D(std::cos(a0) * radius, 0.0f, std::sin(a0) * radius);
                    w1 = origin + QVector3D(std::cos(a1) * radius, 0.0f, std::sin(a1) * radius);
                } else {
                    w0 = origin + QVector3D(std::cos(a0) * radius, std::sin(a0) * radius, 0.0f);
                    w1 = origin + QVector3D(std::cos(a1) * radius, std::sin(a1) * radius, 0.0f);
                }

                bool ok0 = false;
                bool ok1 = false;
                QPointF s0 = projectWorldToScreen(w0, &ok0);
                QPointF s1 = projectWorldToScreen(w1, &ok1);
                if (!(ok0 && ok1)) continue;

                best = qMin(best, distancePointToSegment2d(p, s0, s1));
            }
            return best;
        };

        for (GizmoAxis axis : {GizmoAxis::X, GizmoAxis::Y, GizmoAxis::Z}) {
            float d = ringDist(axis);
            if (d < bestDist) {
                bestDist = d;
                bestAxis = axis;
            }
        }

        const float dpr = devicePixelRatioF();
        return (bestDist <= 20.0f * dpr) ? bestAxis : GizmoAxis::None;
    }

    for (GizmoAxis axis : {GizmoAxis::X, GizmoAxis::Y, GizmoAxis::Z}) {
        bool okEnd = false;
        const QPointF sEnd = projectWorldToScreen(origin + transformAxisVector(axis) * gizmoLen, &okEnd);
        if (!okEnd) continue;

        const float dEnd = std::hypot(float(p.x() - sEnd.x()), float(p.y() - sEnd.y()));
        if (dEnd < bestDist) {
            bestDist = dEnd;
            bestAxis = axis;
        }

        const float dLine = distancePointToSegment2d(p, sOrigin, sEnd);
        if (dLine < bestDist) {
            bestDist = dLine;
            bestAxis = axis;
        }
    }

    const float dpr = devicePixelRatioF();
    return (bestDist <= 16.0f * dpr) ? bestAxis : GizmoAxis::None;
}

} // namespace laserapp

