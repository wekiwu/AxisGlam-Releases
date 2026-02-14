#pragma once

#include <QPainterPath>
#include <QString>
#include <QVector>
#include <QIcon>

namespace laserapp {

struct AssetShape {
    QString name;
    QString category;  // "Basic", "Nature", "Arrows", "Symbols"
    QPainterPath path;  // normalized to ~0..100 coordinate range
};

// Returns the full built-in shape library.
QVector<AssetShape> builtInShapes();

// Render a shape to a QIcon of the given size.
QIcon shapeToIcon(const QPainterPath &path, int size, const QColor &strokeColor);

} // namespace laserapp
