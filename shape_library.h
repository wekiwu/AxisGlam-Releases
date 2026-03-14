// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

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

// Convert a QPainterPath to minimal SVG markup.
QString painterPathToSvg(const QPainterPath &path,
						 double viewBoxSize = 100.0,
						 const QString &strokeColor = QStringLiteral("#000000"),
						 double strokeWidth = 1.0);

// Export all built-in shapes as SVG files into targetDir/<Category>/ subdirectories.
void exportBuiltInShapesToSvg(const QString &targetDir);

} // namespace laserapp
