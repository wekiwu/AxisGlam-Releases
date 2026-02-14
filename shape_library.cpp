#include "shape_library.h"
#include <QPainter>
#include <QPixmap>
#include <cmath>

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

static QPainterPath makeCrescentMoon() {
    QPainterPath p;
    p.addEllipse(QPointF(50, 50), 40, 40);
    QPainterPath inner;
    inner.addEllipse(QPointF(65, 45), 32, 35);
    return p.subtracted(inner);
}

static QPainterPath makeClover() {
    QPainterPath p;
    p.addEllipse(QPointF(50, 25), 18, 18);
    p.addEllipse(QPointF(30, 55), 18, 18);
    p.addEllipse(QPointF(70, 55), 18, 18);
    // stem
    p.addRect(QRectF(47, 60, 6, 30));
    return p.simplified();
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
    return p.simplified();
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
    return p.simplified();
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
    return p.simplified();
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

    // Nature
    add("Leaf", "Nature", makeLeaf());
    add("Flower", "Nature", makeFlower());
    add("Droplet", "Nature", makeDroplet());
    add("Paw Print", "Nature", makePaw());

    // Arrows
    add("Arrow Right", "Arrows", makeArrowRight());
    add("Arrow Up", "Arrows", makeArrowUp());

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

} // namespace laserapp
