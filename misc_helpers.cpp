#include "misc_helpers.h"
#include <QDebug>
// Uses only QtCore string utilities; avoid deprecated QRegExp on Qt6

namespace misc_helpers {

QString padSerialValue(int value, int digits) {
    QString s = QString::number(value);
    if (digits <= 0) return s;
    if (s.size() >= digits) return s;
    return QString(digits - s.size(), '0') + s;
}

QStringList splitWsComma(const QString &s) {
    QStringList out;
    QString cur;
    cur.reserve(s.size());
    bool inQuotes = false;
    for (int i = 0; i < s.size(); ++i) {
        const QChar ch = s[i];
        if (inQuotes) {
            if (ch == '"') {
                if (i + 1 < s.size() && s[i + 1] == '"') {
                    cur.append('"');
                    ++i;
                } else {
                    inQuotes = false;
                }
            } else {
                cur.append(ch);
            }
        } else {
            if (ch == '"') {
                inQuotes = true;
            } else if (ch.isSpace() || ch == ',') {
                if (!cur.isEmpty()) {
                    out.push_back(cur.trimmed());
                    cur.clear();
                }
            } else {
                cur.append(ch);
            }
        }
    }
    if (!cur.isEmpty()) out.push_back(cur.trimmed());
    return out;
}

bool tryParseViewBoxRect(const QString &viewBox, QRectF &out) {
    const QStringList parts = ::misc_helpers::splitWsComma(viewBox.trimmed());
    if (parts.size() != 4) return false;
    bool ok0=false, ok1=false, ok2=false, ok3=false;
    const double x = parts[0].toDouble(&ok0);
    const double y = parts[1].toDouble(&ok1);
    const double w = parts[2].toDouble(&ok2);
    const double h = parts[3].toDouble(&ok3);
    if (!(ok0 && ok1 && ok2 && ok3)) return false;
    out = QRectF(x, y, w, h);
    return true;
}

void applyTransformToShape(laserapp::SvgShape &shape, const QTransform &t) {
    if (shape.type == laserapp::SvgShapeType::Image) {
        // For images, we bake scale into rect dimensions only.
        // The transform should only contain rotation (if any).
        // This avoids double-scaling when showStructured creates items using both rect and transform.
        
        // Extract scale factors from transform t
        // In Qt: x' = m11*x + m21*y, y' = m12*x + m22*y
        // So x-axis (1,0) maps to (m11, m12), y-axis (0,1) maps to (m21, m22)
        const double sx = std::sqrt(t.m11() * t.m11() + t.m12() * t.m12());
        const double sy = std::sqrt(t.m21() * t.m21() + t.m22() * t.m22());
        
        // Compute old center in scene space
        QRectF oldBounds = shape.rect;
        oldBounds.translate(shape.translate);
        const QPointF oldCenter = oldBounds.center();
        const QPointF newCenter = t.map(oldCenter);
		
        // Scale the rect dimensions (preserve local offset)
        if (!shape.rect.isNull() && sx > 1e-9 && sy > 1e-9) {
            shape.rect = QRectF(shape.rect.x() * sx, shape.rect.y() * sy,
                shape.rect.width() * sx, shape.rect.height() * sy);
        }
        
        // Extract rotation from t (remove scale) and apply to shape.transform
        // Normalize each column by its length to get pure rotation
        QTransform newTransform = shape.transform;
        if (sx > 1e-9 && sy > 1e-9) {
            QTransform rotOnly;
            rotOnly.setMatrix(t.m11() / sx, t.m12() / sx, 0,
                          t.m21() / sy, t.m22() / sy, 0,
                          0, 0, 1);
            if (!rotOnly.isIdentity()) {
                newTransform = rotOnly * newTransform;
            }
        }
        shape.transform = newTransform;
        const QPointF localCenter = shape.rect.center();
        shape.translate = newCenter - newTransform.map(localCenter);
    } else {
        // Non-image shapes: Transform the geometry directly in scene space.
        //
        // The shape's current scene appearance is:
        //   sceneP = transform.map(localP) + translate
        //
        // We want to apply delta (a scene-space transform):
        //   newSceneP = delta.map(sceneP)
        //
        // Build scene transform: T(translate) * transform
        QTransform sceneTransform;
        sceneTransform.translate(shape.translate.x(), shape.translate.y());
        sceneTransform = sceneTransform * shape.transform;
        
        // Combined: sceneTransform followed by delta
        // Qt uses row-vector convention: p' = p * M
        // So "apply A then B" is: A * B (not B * A)
        // We want: first map to scene (sceneTransform), then apply delta
        QTransform combined = sceneTransform * t;
        
        qDebug() << "[applyTransformToShape] shape.type:" << (int)shape.type
                 << "translate:" << shape.translate << "transform:" << shape.transform
                 << "delta:" << t << "combined:" << combined;
        
        // Transform geometry based on shape type
        QRectF beforeBounds;
        switch (shape.type) {
            case laserapp::SvgShapeType::Path:
                beforeBounds = shape.path.boundingRect();
                shape.path = combined.map(shape.path);
                qDebug() << "[applyTransformToShape] Path before:" << beforeBounds 
                         << "after:" << shape.path.boundingRect();
                break;
            case laserapp::SvgShapeType::Polyline:
            case laserapp::SvgShapeType::Polygon:
                for (int i = 0; i < shape.points.size(); ++i) {
                    shape.points[i] = combined.map(shape.points[i]);
                }
                qDebug() << "[applyTransformToShape] Polyline/Polygon points transformed";
                break;
            case laserapp::SvgShapeType::Line:
                shape.p1 = combined.map(shape.p1);
                shape.p2 = combined.map(shape.p2);
                qDebug() << "[applyTransformToShape] Line p1:" << shape.p1 << "p2:" << shape.p2;
                break;
            case laserapp::SvgShapeType::Rect:
            case laserapp::SvgShapeType::Circle:
            case laserapp::SvgShapeType::Ellipse:
                // Check if combined transform includes rotation/shear
                // A pure scale+translate has m12 == 0 and m21 == 0
                {
                    const bool hasRotation = !qFuzzyIsNull(combined.m12()) || !qFuzzyIsNull(combined.m21());
                    QRectF r = shape.rect;
                    
                    if (hasRotation) {
                        // Convert to Path type to preserve rotation
                        // Build the original path from the shape's geometry
                        QPainterPath originalPath;
                        if (shape.type == laserapp::SvgShapeType::Rect) {
                            originalPath.addRect(r);
                        } else if (shape.type == laserapp::SvgShapeType::Circle) {
                            originalPath.addEllipse(shape.p1, r.width(), r.width());
                        } else { // Ellipse
                            originalPath.addEllipse(shape.p1, r.width(), r.height());
                        }
                        // Transform the path
                        shape.path = combined.map(originalPath);
                        // Change type to Path so it renders correctly
                        shape.type = laserapp::SvgShapeType::Path;
                        shape.rect = QRectF(); // Clear rect since we're now a path
                        qDebug() << "[applyTransformToShape] Rect/Circle/Ellipse converted to Path due to rotation"
                                 << "newPath.bounds:" << shape.path.boundingRect();
                    } else {
                        // Pure scale+translate: just update the rect
                        QPolygonF poly;
                        poly << r.topLeft() << r.topRight() << r.bottomRight() << r.bottomLeft();
                        poly = combined.map(poly);
                        shape.rect = poly.boundingRect();
                        // For Circle/Ellipse, also update center point
                        if (shape.type == laserapp::SvgShapeType::Circle || 
                            shape.type == laserapp::SvgShapeType::Ellipse) {
                            shape.p1 = combined.map(shape.p1);
                        }
                        qDebug() << "[applyTransformToShape] Rect/Circle/Ellipse scaled, before:" << r << "after:" << shape.rect;
                    }
                }
                break;
            default:
                if (!shape.path.isEmpty()) {
                    shape.path = combined.map(shape.path);
                }
                qDebug() << "[applyTransformToShape] Default case";
                break;
        }
        
        // Reset translate and transform to identity
        shape.translate = QPointF(0, 0);
        shape.transform = QTransform();
        // Accumulate the delta rotation angle (baked into geometry above)
        const double deltaRotDeg = std::atan2(t.m12(), t.m11()) * 180.0 / M_PI;
        shape.rotationDeg += deltaRotDeg;
    }
}

double polygonArea(const QPolygonF &poly) {
    double a = 0.0;
    const int n = poly.size();
    if (n < 3) return 0.0;
    for (int i = 0; i < n; ++i) {
        const QPointF &p1 = poly[i];
        const QPointF &p2 = poly[(i + 1) % n];
        a += (p1.x() * p2.y() - p2.x() * p1.y());
    }
    return 0.5 * a;
}

bool pointInTriangle(const QPointF &p, const QPointF &a, const QPointF &b, const QPointF &c) {
    const double v0x = c.x() - a.x();
    const double v0y = c.y() - a.y();
    const double v1x = b.x() - a.x();
    const double v1y = b.y() - a.y();
    const double v2x = p.x() - a.x();
    const double v2y = p.y() - a.y();

    const double dot00 = v0x * v0x + v0y * v0y;
    const double dot01 = v0x * v1x + v0y * v1y;
    const double dot02 = v0x * v2x + v0y * v2y;
    const double dot11 = v1x * v1x + v1y * v1y;
    const double dot12 = v1x * v2x + v1y * v2y;

    const double invDenom = 1.0 / (dot00 * dot11 - dot01 * dot01);
    const double u = (dot11 * dot02 - dot01 * dot12) * invDenom;
    const double v = (dot00 * dot12 - dot01 * dot02) * invDenom;
    return (u >= 0) && (v >= 0) && (u + v < 1);
}

QVector<int> triangulatePolygon(QPolygonF poly) {
    QVector<int> out;
    const int n = poly.size();
    if (n < 3) return out;
    QVector<int> idx(n);
    for (int i = 0; i < n; ++i) idx[i] = i;

    auto isEar = [&](int i)->bool {
        const QPointF &a = poly[idx[(i - 1 + idx.size()) % idx.size()]];
        const QPointF &b = poly[idx[i]];
        const QPointF &c = poly[idx[(i + 1) % idx.size()]];
        if (::misc_helpers::polygonArea(QPolygonF{a, b, c}) <= 0) return false;
        for (int j = 0; j < idx.size(); ++j) {
            if (j == (i - 1 + idx.size()) % idx.size() || j == i || j == (i + 1) % idx.size()) continue;
            if (::misc_helpers::pointInTriangle(poly[idx[j]], a, b, c)) return false;
        }
        return true;
    };

    while (idx.size() > 3) {
        bool found = false;
        for (int i = 0; i < idx.size(); ++i) {
            if (isEar(i)) {
                const int ia = idx[(i - 1 + idx.size()) % idx.size()];
                const int ib = idx[i];
                const int ic = idx[(i + 1) % idx.size()];
                out.push_back(ia);
                out.push_back(ib);
                out.push_back(ic);
                idx.removeAt(i);
                found = true;
                break;
            }
        }
        if (!found) break;
    }
    if (idx.size() == 3) {
        out.push_back(idx[0]); out.push_back(idx[1]); out.push_back(idx[2]);
    }
    return out;
}

} // namespace misc_helpers
