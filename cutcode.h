// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

// cutcode.h — CutCode intermediate representation for laser toolpaths.
//
// Inspired by MeerK40t's CutCode system.  CutCode primitives form a
// driver-agnostic intermediate layer between high-level operations (shapes,
// fills, raster) and low-level driver commands (G-code, Ruida binary, etc.).
//
// Each CutObject carries its own power, speed, and timing settings so the
// driver layer can emit optimal machine commands.

#pragma once

#include <QPointF>
#include <QVector>
#include <QString>
#include <QImage>
#include <memory>

namespace laserapp {

// ── Cut type discriminator ──────────────────────────────────────────────

enum class CutType {
    Line,       // straight cut/engrave from A to B
    Quad,       // quadratic Bézier (3 control points)
    Cubic,      // cubic Bézier (4 control points)
    Raster,     // scanline raster row (pixel power array)
    Plot,       // series of (x,y,power) tuples for variable-power cuts
    Dwell,      // stationary fire at a point for a duration
    Goto,       // rapid travel (laser off)
    Wait,       // pause for a fixed duration (no movement)
    Home,       // home axes
    SetOrigin,  // set user origin at current position
};

// ── Settings per cut ────────────────────────────────────────────────────

struct CutSettings {
    double speedMmPerMin  = 800.0;
    double powerPercent   = 100.0;   // 0..100
    double frequencyHz    = 20000.0; // for pulsed lasers / galvo
    int    passCount      = 1;
    bool   laserOn        = true;    // false for Goto/Wait/Home
    bool   bidirectional  = true;    // for raster/fill
    // Per-pass adjustments (Penbox)
    double passZStepMm    = 0.0;     // Z focus shift per pass
    double passPowerDelta = 0.0;     // power change per pass (%)
    double passSpeedDelta = 0.0;     // speed change per pass (mm/min)
};

// ── Base cut object ─────────────────────────────────────────────────────

struct CutObject {
    CutType type = CutType::Line;
    CutSettings settings;

    virtual ~CutObject() = default;

    // Bounding box start and end points (all types)
    virtual QPointF startPoint() const = 0;
    virtual QPointF endPoint()   const = 0;

    // Total path length in mm
    virtual double length() const = 0;

    // Generate point list at given resolution (mm per segment)
    virtual QVector<QPointF> toPolyline(double resolution = 0.1) const = 0;
};

using CutObjectPtr = std::shared_ptr<CutObject>;

// ── LineCut ─────────────────────────────────────────────────────────────

struct LineCut : public CutObject {
    QPointF a, b;

    LineCut() { type = CutType::Line; }
    LineCut(const QPointF &from, const QPointF &to, const CutSettings &s = {})
        : a(from), b(to) { type = CutType::Line; settings = s; }

    QPointF startPoint() const override { return a; }
    QPointF endPoint()   const override { return b; }
    double  length()     const override { return QLineF(a, b).length(); }
    QVector<QPointF> toPolyline(double /*res*/) const override { return {a, b}; }
};

// ── QuadCut (quadratic Bézier) ──────────────────────────────────────────

struct QuadCut : public CutObject {
    QPointF p0, p1, p2; // start, control, end

    QuadCut() { type = CutType::Quad; }
    QuadCut(const QPointF &start, const QPointF &ctrl, const QPointF &end,
            const CutSettings &s = {})
        : p0(start), p1(ctrl), p2(end) { type = CutType::Quad; settings = s; }

    QPointF startPoint() const override { return p0; }
    QPointF endPoint()   const override { return p2; }
    double  length()     const override;
    QVector<QPointF> toPolyline(double resolution = 0.1) const override;
};

// ── CubicCut (cubic Bézier) ─────────────────────────────────────────────

struct CubicCut : public CutObject {
    QPointF p0, p1, p2, p3; // start, ctrl1, ctrl2, end

    CubicCut() { type = CutType::Cubic; }
    CubicCut(const QPointF &start, const QPointF &c1, const QPointF &c2,
             const QPointF &end, const CutSettings &s = {})
        : p0(start), p1(c1), p2(c2), p3(end) { type = CutType::Cubic; settings = s; }

    QPointF startPoint() const override { return p0; }
    QPointF endPoint()   const override { return p3; }
    double  length()     const override;
    QVector<QPointF> toPolyline(double resolution = 0.1) const override;
};

// ── RasterCut (scanline row with pixel powers) ──────────────────────────

struct RasterCut : public CutObject {
    QPointF lineStart;
    QPointF lineEnd;
    QVector<uint16_t> pixelPowers; // per-pixel power (0..1000)
    double  pixelPitchMm = 0.1;   // distance between pixel centers

    RasterCut() { type = CutType::Raster; }

    QPointF startPoint() const override { return lineStart; }
    QPointF endPoint()   const override { return lineEnd; }
    double  length()     const override { return QLineF(lineStart, lineEnd).length(); }
    QVector<QPointF> toPolyline(double /*res*/) const override { return {lineStart, lineEnd}; }
};

// ── PlotCut (variable-power polyline) ───────────────────────────────────

struct PlotPoint {
    QPointF pos;
    double  power; // 0..100 %
};

struct PlotCut : public CutObject {
    QVector<PlotPoint> points;

    PlotCut() { type = CutType::Plot; }

    QPointF startPoint() const override {
        return points.isEmpty() ? QPointF() : points.first().pos;
    }
    QPointF endPoint() const override {
        return points.isEmpty() ? QPointF() : points.last().pos;
    }
    double length() const override;
    QVector<QPointF> toPolyline(double /*res*/) const override;
};

// ── DwellCut (stationary fire) ──────────────────────────────────────────

struct DwellCut : public CutObject {
    QPointF pos;
    double  durationMs = 100.0;

    DwellCut() { type = CutType::Dwell; }
    DwellCut(const QPointF &p, double ms, const CutSettings &s = {})
        : pos(p), durationMs(ms) { type = CutType::Dwell; settings = s; }

    QPointF startPoint() const override { return pos; }
    QPointF endPoint()   const override { return pos; }
    double  length()     const override { return 0.0; }
    QVector<QPointF> toPolyline(double /*res*/) const override { return {pos}; }
};

// ── GotoCut (rapid travel, laser off) ───────────────────────────────────

struct GotoCut : public CutObject {
    QPointF from, to;

    GotoCut() { type = CutType::Goto; settings.laserOn = false; }
    GotoCut(const QPointF &f, const QPointF &t)
        : from(f), to(t) { type = CutType::Goto; settings.laserOn = false; }

    QPointF startPoint() const override { return from; }
    QPointF endPoint()   const override { return to; }
    double  length()     const override { return QLineF(from, to).length(); }
    QVector<QPointF> toPolyline(double /*res*/) const override { return {from, to}; }
};

// ── WaitCut (timed pause) ───────────────────────────────────────────────

struct WaitCut : public CutObject {
    double durationMs = 0.0;

    WaitCut() { type = CutType::Wait; settings.laserOn = false; }
    WaitCut(double ms) : durationMs(ms) { type = CutType::Wait; settings.laserOn = false; }

    QPointF startPoint() const override { return {}; }
    QPointF endPoint()   const override { return {}; }
    double  length()     const override { return 0.0; }
    QVector<QPointF> toPolyline(double /*res*/) const override { return {}; }
};

// ── HomeCut ─────────────────────────────────────────────────────────────

struct HomeCut : public CutObject {
    HomeCut() { type = CutType::Home; settings.laserOn = false; }

    QPointF startPoint() const override { return {}; }
    QPointF endPoint()   const override { return {}; }
    double  length()     const override { return 0.0; }
    QVector<QPointF> toPolyline(double /*res*/) const override { return {}; }
};

// ── SetOriginCut ────────────────────────────────────────────────────────

struct SetOriginCut : public CutObject {
    QPointF pos;

    SetOriginCut() { type = CutType::SetOrigin; settings.laserOn = false; }
    SetOriginCut(const QPointF &p) : pos(p) { type = CutType::SetOrigin; settings.laserOn = false; }

    QPointF startPoint() const override { return pos; }
    QPointF endPoint()   const override { return pos; }
    double  length()     const override { return 0.0; }
    QVector<QPointF> toPolyline(double /*res*/) const override { return {pos}; }
};

// ── CutCode container ──────────────────────────────────────────────────

class CutCode {
public:
    void append(CutObjectPtr obj) { objects_.push_back(std::move(obj)); }

    template <typename T, typename... Args>
    std::shared_ptr<T> add(Args&&... args) {
        auto obj = std::make_shared<T>(std::forward<Args>(args)...);
        objects_.push_back(obj);
        return obj;
    }

    int size() const { return static_cast<int>(objects_.size()); }
    bool isEmpty() const { return objects_.empty(); }
    void clear() { objects_.clear(); }

    CutObjectPtr at(int i) const { return objects_.at(i); }
    CutObjectPtr operator[](int i) const { return objects_[i]; }

    const QVector<CutObjectPtr> &objects() const { return objects_; }

    // Total cutting length (excludes travels)
    double totalCutLength() const;
    // Total travel length (Goto only)
    double totalTravelLength() const;
    // Total estimated time in seconds
    double estimatedTimeSeconds() const;

private:
    QVector<CutObjectPtr> objects_;
};

} // namespace laserapp
