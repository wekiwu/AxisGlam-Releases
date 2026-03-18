// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "shape_library.h"
#include <QPainter>
#include <QPixmap>
#include <QDir>
#include <QFile>
#include <QTextStream>
#include <cmath>
#include "clipper2/clipper.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace laserapp {

// ────────────────────────────────────────────────────────────
// Helper: build paths for common shapes (centered ~50,50 in 100x100)
// ────────────────────────────────────────────────────────────
static QPainterPath makeHeart() {
    QPainterPath p;
    const int N = 80;
    for (int i = 0; i <= N; ++i) {
        double t = 2.0 * M_PI * i / N;
        double x = 16.0 * std::pow(std::sin(t), 3);
        double y = -(13.0 * std::cos(t) - 5.0 * std::cos(2*t) - 2.0 * std::cos(3*t) - std::cos(4*t));
        double px = 50.0 + x * 2.8;
        double py = 48.0 + y * 2.8;
        if (i == 0) p.moveTo(px, py);
        else p.lineTo(px, py);
    }
    p.closeSubpath();
    return p;
}

static QPainterPath makeStar(int points = 5, double innerRatio = 0.38) {
    QPainterPath p;
    const double cx = 50, cy = 50, R = 45;
    for (int i = 0; i < points * 2; ++i) {
        double a = M_PI * i / points - M_PI / 2.0;
        double r = (i % 2 == 0) ? R : R * innerRatio;
        double x = cx + r * std::cos(a);
        double y = cy + r * std::sin(a);
        if (i == 0) p.moveTo(x, y);
        else p.lineTo(x, y);
    }
    p.closeSubpath();
    return p;
}

static QPainterPath makeArrowRight() {
    QPainterPath p;
    p.moveTo(10, 35); p.lineTo(60, 35);
    p.lineTo(60, 15); p.lineTo(90, 50);
    p.lineTo(60, 85); p.lineTo(60, 65);
    p.lineTo(10, 65); p.closeSubpath();
    return p;
}

static QPainterPath makeArrowUp() {
    QPainterPath p;
    p.moveTo(35, 90); p.lineTo(35, 40);
    p.lineTo(15, 40); p.lineTo(50, 10);
    p.lineTo(85, 40); p.lineTo(65, 40);
    p.lineTo(65, 90); p.closeSubpath();
    return p;
}

static QPainterPath makeCurvedArrow();

// ────────────────────────────────────────────────────────────
// Clipper2 helpers — safe replacements for QPainterPath::simplified(),
// subtracted(), etc. which crash on Windows Qt 6 with bezier curves.
// ────────────────────────────────────────────────────────────
static constexpr double kSlCl2Scale = 1000.0;

static Clipper2Lib::Paths64 slPathToCl2(const QPainterPath &path)
{
    using namespace Clipper2Lib;
    Paths64 result;
    const QList<QPolygonF> polys = path.toSubpathPolygons();
    result.reserve(polys.size());
    for (const QPolygonF &poly : polys) {
        int last = poly.size();
        // Clipper2 paths must NOT repeat the first point at the end.
        if (last >= 2 &&
            std::abs(poly[0].x() - poly[last - 1].x()) < 1e-9 &&
            std::abs(poly[0].y() - poly[last - 1].y()) < 1e-9)
            --last;
        if (last < 3) continue;
        Path64 p;
        p.reserve(last);
        for (int i = 0; i < last; ++i)
            p.push_back(Point64(static_cast<int64_t>(poly[i].x() * kSlCl2Scale),
                                static_cast<int64_t>(poly[i].y() * kSlCl2Scale)));
        result.push_back(std::move(p));
    }
    return result;
}

static QPainterPath slCl2ToPath(const Clipper2Lib::Paths64 &paths)
{
    QPainterPath result;
    for (const Clipper2Lib::Path64 &p : paths) {
        if (p.empty()) continue;
        result.moveTo(p[0].x / kSlCl2Scale, p[0].y / kSlCl2Scale);
        for (size_t i = 1; i < p.size(); ++i)
            result.lineTo(p[i].x / kSlCl2Scale, p[i].y / kSlCl2Scale);
        result.closeSubpath();
    }
    return result;
}

// Safe replacement for path.simplified() when path contains bezier subpaths.
static QPainterPath slUnion(const QPainterPath &path)
{
    using namespace Clipper2Lib;
    return slCl2ToPath(Union(slPathToCl2(path), FillRule::NonZero));
}

// Safe replacement for subject.subtracted(clip).
static QPainterPath slDiff(const QPainterPath &subject, const QPainterPath &clip)
{
    using namespace Clipper2Lib;
    return slCl2ToPath(Difference(slPathToCl2(subject), slPathToCl2(clip), FillRule::NonZero));
}

static QPainterPath makeCrescentMoon() {
    QPainterPath p;
    p.addEllipse(QPointF(50, 50), 40, 40);
    QPainterPath inner;
    inner.addEllipse(QPointF(65, 45), 32, 35);
    return slDiff(p, inner);
}

static QPainterPath makeClover() {
    QPainterPath p;
    p.addEllipse(QPointF(50, 25), 18, 18);
    p.addEllipse(QPointF(30, 55), 18, 18);
    p.addEllipse(QPointF(70, 55), 18, 18);
    // stem
    p.addRect(QRectF(47, 60, 6, 30));
    return slUnion(p);
}

static QPainterPath makeDiamond() {
    QPainterPath p;
    p.moveTo(50, 5); p.lineTo(90, 50);
    p.lineTo(50, 95); p.lineTo(10, 50);
    p.closeSubpath();
    return p;
}

static QPainterPath makeCircle() {
    QPainterPath p;
    p.addEllipse(QPointF(50, 50), 42, 42);
    return p;
}

static QPainterPath makeSquare() {
    QPainterPath p;
    p.addRect(8, 8, 84, 84);
    return p;
}

static QPainterPath makeTriangle() {
    QPainterPath p;
    p.moveTo(50, 5); p.lineTo(95, 90); p.lineTo(5, 90);
    p.closeSubpath();
    return p;
}

static QPainterPath makeHexagon() {
    QPainterPath p;
    for (int i = 0; i < 6; ++i) {
        double a = M_PI / 3.0 * i - M_PI / 6.0;
        double x = 50 + 42 * std::cos(a);
        double y = 50 + 42 * std::sin(a);
        if (i == 0) p.moveTo(x, y);
        else p.lineTo(x, y);
    }
    p.closeSubpath();
    return p;
}

static QPainterPath makeOctagon() {
    QPainterPath p;
    for (int i = 0; i < 8; ++i) {
        double a = M_PI / 4.0 * i - M_PI / 8.0;
        double x = 50 + 42 * std::cos(a);
        double y = 50 + 42 * std::sin(a);
        if (i == 0) p.moveTo(x, y);
        else p.lineTo(x, y);
    }
    p.closeSubpath();
    return p;
}

static QPainterPath makeCross() {
    QPainterPath p;
    double w = 28, h = 84, cx = 50, cy = 50;
    p.addRect(cx - w/2, cy - h/2, w, h);
    p.addRect(cx - h/2, cy - w/2, h, w);
    return slUnion(p);
}

static QPainterPath makeRoundedRect() {
    QPainterPath p;
    p.addRoundedRect(8, 18, 84, 64, 14, 14);
    return p;
}

static QPainterPath makeLeaf() {
    QPainterPath p;
    p.moveTo(50, 5);
    p.cubicTo(90, 20, 95, 70, 50, 95);
    p.cubicTo(5, 70, 10, 20, 50, 5);
    p.closeSubpath();
    // vein
    QPainterPath vein;
    vein.moveTo(50, 15); vein.lineTo(50, 85);
    vein.moveTo(50, 40); vein.lineTo(35, 30);
    vein.moveTo(50, 40); vein.lineTo(65, 30);
    vein.moveTo(50, 55); vein.lineTo(30, 50);
    vein.moveTo(50, 55); vein.lineTo(70, 50);
    vein.moveTo(50, 70); vein.lineTo(35, 68);
    vein.moveTo(50, 70); vein.lineTo(65, 68);
    p.addPath(vein);
    return p;
}

static QPainterPath makeFlower() {
    QPainterPath p;
    const int petals = 6;
    for (int i = 0; i < petals; ++i) {
        double a = 2.0 * M_PI * i / petals;
        double cx = 50 + 22 * std::cos(a);
        double cy = 50 + 22 * std::sin(a);
        p.addEllipse(QPointF(cx, cy), 16, 16);
    }
    p.addEllipse(QPointF(50, 50), 10, 10);
    return slUnion(p);
}

static QPainterPath makeLightning() {
    QPainterPath p;
    p.moveTo(55, 5); p.lineTo(25, 48);
    p.lineTo(45, 48); p.lineTo(35, 95);
    p.lineTo(75, 45); p.lineTo(52, 45);
    p.closeSubpath();
    return p;
}

static QPainterPath makeMusic() {
    QPainterPath p;
    // two notes connected by beam
    p.addEllipse(QPointF(25, 75), 12, 8);
    p.addRect(QRectF(36, 20, 3, 55));
    p.addEllipse(QPointF(65, 70), 12, 8);
    p.addRect(QRectF(76, 15, 3, 55));
    p.addRect(QRectF(36, 18, 43, 5));
    return slUnion(p);
}

static QPainterPath makePaw() {
    QPainterPath p;
    // Central pad
    p.addEllipse(QPointF(50, 60), 18, 14);
    // Toes
    p.addEllipse(QPointF(30, 35), 10, 12);
    p.addEllipse(QPointF(45, 25), 10, 12);
    p.addEllipse(QPointF(60, 25), 10, 12);
    p.addEllipse(QPointF(75, 35), 10, 12);
    return p;
}

static QPainterPath makeDroplet() {
    QPainterPath p;
    p.moveTo(50, 5);
    p.cubicTo(80, 45, 85, 65, 50, 92);
    p.cubicTo(15, 65, 20, 45, 50, 5);
    p.closeSubpath();
    return p;
}

static QPainterPath makeShield() {
    QPainterPath p;
    p.moveTo(50, 95);
    p.cubicTo(10, 65, 10, 35, 10, 15);
    p.lineTo(50, 5);
    p.lineTo(90, 15);
    p.cubicTo(90, 35, 90, 65, 50, 95);
    p.closeSubpath();
    return p;
}

static QPainterPath makeInfinity() {
    QPainterPath p;
    p.moveTo(50, 50);
    p.cubicTo(70, 20, 95, 20, 85, 50);
    p.cubicTo(95, 80, 70, 80, 50, 50);
    p.cubicTo(30, 20, 5, 20, 15, 50);
    p.cubicTo(5, 80, 30, 80, 50, 50);
    return p;
}

static QPainterPath makeArrowLeft() {
    QPainterPath p;
    p.moveTo(90, 35); p.lineTo(40, 35);
    p.lineTo(40, 15); p.lineTo(10, 50);
    p.lineTo(40, 85); p.lineTo(40, 65);
    p.lineTo(90, 65); p.closeSubpath();
    return p;
}

static QPainterPath makeArrowDown() {
    QPainterPath p;
    p.moveTo(35, 10); p.lineTo(35, 60);
    p.lineTo(15, 60); p.lineTo(50, 90);
    p.lineTo(85, 60); p.lineTo(65, 60);
    p.lineTo(65, 10); p.closeSubpath();
    return p;
}

static QPainterPath makeDoubleArrow() {
    QPainterPath p;
    // left arrowhead
    p.moveTo(5, 50); p.lineTo(25, 30); p.lineTo(25, 42);
    p.lineTo(75, 42); p.lineTo(75, 30); p.lineTo(95, 50);
    p.lineTo(75, 70); p.lineTo(75, 58);
    p.lineTo(25, 58); p.lineTo(25, 70);
    p.closeSubpath();
    return p;
}

static QPainterPath makeCurvedArrow() {
    QPainterPath p;
    // arc body
    p.moveTo(75, 75);
    p.cubicTo(20, 75, 15, 30, 50, 20);
    p.cubicTo(55, 18, 58, 19, 60, 22);
    // arrowhead
    p.lineTo(70, 10); p.lineTo(55, 5); p.lineTo(48, 16);
    p.cubicTo(22, 24, 26, 68, 75, 68);
    p.closeSubpath();
    return p;
}

static QPainterPath makeYinYang() {
    QPainterPath p;
    // outer circle
    p.addEllipse(QPointF(50, 50), 42, 42);
    // upper half - S-curve
    QPainterPath upper;
    upper.moveTo(8, 50);
    upper.arcTo(QRectF(8, 8, 84, 84), 180, 180);      // bottom semi
    upper.arcTo(QRectF(29, 8, 42, 42), 0, 180);        // upper-right small semi
    upper.arcTo(QRectF(29, 50, 42, 42), 0, -180);      // lower-left small semi
    upper.closeSubpath();
    p = slDiff(p, upper);
    p.addPath(upper);
    // small circles
    p.addEllipse(QPointF(50, 29), 6, 6);
    p.addEllipse(QPointF(50, 71), 6, 6);
    return p;
}

static QPainterPath makePeace() {
    QPainterPath p;
    const double cx = 50, cy = 50, R = 42, w = 3;
    p.addEllipse(QPointF(cx, cy), R, R);
    QPainterPath inner;
    inner.addEllipse(QPointF(cx, cy), R - w, R - w);
    p = slDiff(p, inner);
    // vertical bar
    p.addRect(cx - w/2, cy - R, w, 2*R);
    // lower-left line
    double a1 = M_PI * 0.75;
    p.moveTo(cx, cy);
    p.lineTo(cx + R * std::cos(a1) + w * std::sin(a1),
             cy - R * std::sin(a1) + w * std::cos(a1));
    p.lineTo(cx + R * std::cos(a1) - w * std::sin(a1),
             cy - R * std::sin(a1) - w * std::cos(a1));
    p.closeSubpath();
    // lower-right line
    double a2 = M_PI * 0.25;
    p.moveTo(cx, cy);
    p.lineTo(cx + R * std::cos(a2) + w * std::sin(a2),
             cy - R * std::sin(a2) + w * std::cos(a2));
    p.lineTo(cx + R * std::cos(a2) - w * std::sin(a2),
             cy - R * std::sin(a2) - w * std::cos(a2));
    p.closeSubpath();
    return slUnion(p);
}

static QPainterPath makeAnchor() {
    QPainterPath p;
    // ring at top
    p.addEllipse(QPointF(50, 18), 10, 10);
    QPainterPath innerRing;
    innerRing.addEllipse(QPointF(50, 18), 6, 6);
    p = slDiff(p, innerRing);
    // vertical shank
    p.addRect(47, 28, 6, 52);
    // crossbar
    p.addRect(30, 42, 40, 5);
    // left fluke
    p.moveTo(15, 80); p.lineTo(20, 72); p.lineTo(30, 78);
    p.cubicTo(28, 82, 18, 84, 15, 80);
    p.closeSubpath();
    // right fluke
    p.moveTo(85, 80); p.lineTo(80, 72); p.lineTo(70, 78);
    p.cubicTo(72, 82, 82, 84, 85, 80);
    p.closeSubpath();
    return slUnion(p);
}

static QPainterPath makeCrown() {
    QPainterPath p;
    // base
    p.moveTo(10, 80); p.lineTo(90, 80); p.lineTo(90, 70); p.lineTo(10, 70);
    p.closeSubpath();
    // crown body with 5 points
    p.moveTo(10, 70);
    p.lineTo(15, 25); p.lineTo(28, 50);
    p.lineTo(38, 15); p.lineTo(50, 50);
    p.lineTo(62, 15); p.lineTo(72, 50);
    p.lineTo(85, 25); p.lineTo(90, 70);
    p.closeSubpath();
    // jewels
    p.addEllipse(QPointF(28, 55), 4, 4);
    p.addEllipse(QPointF(50, 55), 4, 4);
    p.addEllipse(QPointF(72, 55), 4, 4);
    return slUnion(p);
}

static QPainterPath makeTree() {
    QPainterPath p;
    // trunk
    p.addRect(44, 70, 12, 25);
    // three layers of foliage (triangles)
    p.moveTo(50, 5); p.lineTo(75, 35); p.lineTo(25, 35); p.closeSubpath();
    p.moveTo(50, 22); p.lineTo(80, 50); p.lineTo(20, 50); p.closeSubpath();
    p.moveTo(50, 38); p.lineTo(85, 72); p.lineTo(15, 72); p.closeSubpath();
    return slUnion(p);
}

static QPainterPath makeButterfly() {
    QPainterPath p;
    // left upper wing
    p.moveTo(50, 45);
    p.cubicTo(30, 10, 5, 15, 10, 45);
    p.cubicTo(12, 50, 30, 50, 50, 45);
    // left lower wing
    p.moveTo(50, 55);
    p.cubicTo(30, 55, 10, 60, 15, 85);
    p.cubicTo(20, 90, 40, 80, 50, 55);
    // right upper wing
    p.moveTo(50, 45);
    p.cubicTo(70, 10, 95, 15, 90, 45);
    p.cubicTo(88, 50, 70, 50, 50, 45);
    // right lower wing
    p.moveTo(50, 55);
    p.cubicTo(70, 55, 90, 60, 85, 85);
    p.cubicTo(80, 90, 60, 80, 50, 55);
    // body
    p.addEllipse(QPointF(50, 50), 3, 18);
    return p;
}

static QPainterPath makeSun() {
    QPainterPath p;
    // center disc
    p.addEllipse(QPointF(50, 50), 18, 18);
    // rays
    const int rays = 12;
    for (int i = 0; i < rays; ++i) {
        double a = 2.0 * M_PI * i / rays;
        double x1 = 50 + 22 * std::cos(a);
        double y1 = 50 + 22 * std::sin(a);
        double x2 = 50 + 40 * std::cos(a);
        double y2 = 50 + 40 * std::sin(a);
        double px = 3 * std::cos(a + M_PI/2);
        double py = 3 * std::sin(a + M_PI/2);
        p.moveTo(x1 + px, y1 + py);
        p.lineTo(x2, y2);
        p.lineTo(x1 - px, y1 - py);
        p.closeSubpath();
    }
    return slUnion(p);
}

static QPainterPath makeSnowflake() {
    QPainterPath p;
    const double cx = 50, cy = 50;
    const int arms = 6;
    const double armLen = 40;
    const double branchLen = 14;
    for (int i = 0; i < arms; ++i) {
        double a = 2.0 * M_PI * i / arms - M_PI / 2;
        double ex = cx + armLen * std::cos(a);
        double ey = cy + armLen * std::sin(a);
        // main arm
        p.moveTo(cx, cy); p.lineTo(ex, ey);
        // branches at 60% and 85% along the arm
        for (double frac : {0.45, 0.7}) {
            double bx = cx + armLen * frac * std::cos(a);
            double by = cy + armLen * frac * std::sin(a);
            for (int s : {-1, 1}) {
                double ba = a + s * M_PI / 3;
                double len = branchLen * (1.0 - frac * 0.4);
                p.moveTo(bx, by);
                p.lineTo(bx + len * std::cos(ba), by + len * std::sin(ba));
            }
        }
    }
    return p;
}

// ────────────────────────────────────────────────────────────
QVector<AssetShape> builtInShapes() {
    QVector<AssetShape> shapes;
    auto add = [&](const QString &name, const QString &cat, QPainterPath p) {
        shapes.push_back({name, cat, std::move(p)});
    };

    // Basic
    add("Circle", "Basic", makeCircle());
    add("Square", "Basic", makeSquare());
    add("Rounded Rect", "Basic", makeRoundedRect());
    add("Triangle", "Basic", makeTriangle());
    add("Diamond", "Basic", makeDiamond());
    add("Hexagon", "Basic", makeHexagon());
    add("Octagon", "Basic", makeOctagon());
    add("Cross", "Basic", makeCross());
    add("Star (5)", "Basic", makeStar(5));
    add("Star (6)", "Basic", makeStar(6));
    add("Star (8)", "Basic", makeStar(8, 0.42));

    // Symbols
    add("Heart", "Symbols", makeHeart());
    add("Crescent Moon", "Symbols", makeCrescentMoon());
    add("Clover", "Symbols", makeClover());
    add("Lightning", "Symbols", makeLightning());
    add("Music Note", "Symbols", makeMusic());
    add("Infinity", "Symbols", makeInfinity());
    add("Shield", "Symbols", makeShield());
    add("Yin Yang", "Symbols", makeYinYang());
    add("Peace", "Symbols", makePeace());
    add("Anchor", "Symbols", makeAnchor());
    add("Crown", "Symbols", makeCrown());

    // Nature
    add("Leaf", "Nature", makeLeaf());
    add("Flower", "Nature", makeFlower());
    add("Droplet", "Nature", makeDroplet());
    add("Paw Print", "Nature", makePaw());
    add("Tree", "Nature", makeTree());
    add("Butterfly", "Nature", makeButterfly());
    add("Sun", "Nature", makeSun());
    add("Snowflake", "Nature", makeSnowflake());

    // Arrows
    add("Arrow Right", "Arrows", makeArrowRight());
    add("Arrow Up", "Arrows", makeArrowUp());
    add("Arrow Left", "Arrows", makeArrowLeft());
    add("Arrow Down", "Arrows", makeArrowDown());
    add("Double Arrow", "Arrows", makeDoubleArrow());
    add("Curved Arrow", "Arrows", makeCurvedArrow());

    return shapes;
}

QIcon shapeToIcon(const QPainterPath &path, int size, const QColor &strokeColor) {
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter painter(&pm);
    painter.setRenderHint(QPainter::Antialiasing);

    // Map path to fit the pixmap with padding
    QRectF br = path.boundingRect();
    if (br.isEmpty()) return QIcon(pm);
    double pad = size * 0.1;
    double scale = std::min((size - 2 * pad) / br.width(), (size - 2 * pad) / br.height());
    QTransform t;
    t.translate(size / 2.0, size / 2.0);
    t.scale(scale, scale);
    t.translate(-br.center().x(), -br.center().y());
    QPainterPath mapped = t.map(path);

    QPen pen(strokeColor);
    pen.setWidthF(1.2);
    painter.setPen(pen);
    painter.setBrush(Qt::NoBrush);
    painter.drawPath(mapped);
    painter.end();
    return QIcon(pm);
}

QString painterPathToSvg(const QPainterPath &path, double viewBoxSize,
						 const QString &strokeColor, double strokeWidth) {
    if (path.isEmpty()) return {};

    // Build the SVG path data string from QPainterPath elements
    QString d;
    for (int i = 0; i < path.elementCount(); ++i) {
        const auto e = path.elementAt(i);
        switch (e.type) {
        case QPainterPath::MoveToElement:
            d += QStringLiteral("M%1 %2 ")
                .arg(e.x, 0, 'f', 2).arg(e.y, 0, 'f', 2);
            break;
        case QPainterPath::LineToElement:
            d += QStringLiteral("L%1 %2 ")
                .arg(e.x, 0, 'f', 2).arg(e.y, 0, 'f', 2);
            break;
        case QPainterPath::CurveToElement: {
            if (i + 2 >= path.elementCount()) break;
            const auto c1 = path.elementAt(i + 1);
            const auto c2 = path.elementAt(i + 2);
            d += QStringLiteral("C%1 %2 %3 %4 %5 %6 ")
                .arg(e.x, 0, 'f', 2).arg(e.y, 0, 'f', 2)
                .arg(c1.x, 0, 'f', 2).arg(c1.y, 0, 'f', 2)
                .arg(c2.x, 0, 'f', 2).arg(c2.y, 0, 'f', 2);
            break;
        }
        case QPainterPath::CurveToDataElement:
            break; // handled by CurveToElement above
        }
    }
    d = d.trimmed();
    if (d.isEmpty()) return {};

    // Scale and center the path within the viewBox
    const QRectF br = path.boundingRect();
    const double pad = viewBoxSize * 0.05;
    const double availW = viewBoxSize - 2 * pad;
    const double availH = viewBoxSize - 2 * pad;
    const double scale = std::min(availW / br.width(), availH / br.height());
    const double tx = pad + (availW - br.width() * scale) / 2 - br.x() * scale;
    const double ty = pad + (availH - br.height() * scale) / 2 - br.y() * scale;

    return QStringLiteral(
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 %1 %1\" width=\"%1\" height=\"%1\">\n"
        "  <path d=\"%2\" fill=\"none\" stroke=\"%3\" stroke-width=\"%4\" "
        "transform=\"translate(%5,%6) scale(%7)\"/>\n"
        "</svg>\n")
        .arg(viewBoxSize, 0, 'f', 0)
        .arg(d)
        .arg(strokeColor)
        .arg(strokeWidth, 0, 'f', 1)
        .arg(tx, 0, 'f', 2)
        .arg(ty, 0, 'f', 2)
        .arg(scale, 0, 'f', 4);
}

void exportBuiltInShapesToSvg(const QString &targetDir) {
    // Map internal categories to directory-friendly names
    static const QHash<QString, QString> catMap = {
        {QStringLiteral("Basic"), QStringLiteral("Geometric")},
        {QStringLiteral("Symbols"), QStringLiteral("Symbols")},
        {QStringLiteral("Nature"), QStringLiteral("Nature")},
        {QStringLiteral("Arrows"), QStringLiteral("Arrows")}
    };

    const QVector<AssetShape> shapes = builtInShapes();
    for (const auto &shape : shapes) {
        const QString dirName = catMap.value(shape.category, shape.category);
        const QString dirPath = targetDir + QStringLiteral("/") + dirName;
        QDir().mkpath(dirPath);

        // Derive filename from shape name
        QString filename = shape.name.toLower()
            .replace(QLatin1Char(' '), QLatin1Char('-'))
            .replace(QStringLiteral("("), QStringLiteral(""))
            .replace(QStringLiteral(")"), QStringLiteral(""));
        filename += QStringLiteral(".svg");

        const QString svg = painterPathToSvg(shape.path);
        if (svg.isEmpty()) continue;

        QFile f(dirPath + QStringLiteral("/") + filename);
        if (f.open(QIODevice::WriteOnly | QIODevice::Text)) {
            QTextStream out(&f);
            out << svg;
        }
    }
}

} // namespace laserapp
