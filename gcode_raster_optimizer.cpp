// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "gcode_raster_optimizer.h"

#include <QtCore/QStringList>
#include <QtCore/QRegularExpression>
#include <QtCore/QPointF>
#include <QtCore/QVector>
#include <QtCore/QDebug>
#include <QtCore/QStandardPaths>
#include <QtCore/QFile>
#include <QtCore/QTextStream>
#include <cmath>
#include <algorithm>
#include <limits>

namespace laserapp {

struct RasterMove {
    QPointF pos;          // X, Y position
    QString rawLine;      // Original G-code line (for reconstruction)
    bool isRapid = false; // G0 = rapid, G1/G2/G3 = feed
    double feedRate = 0;  // F value (0 = no change)
    int powerS = 0;       // S value (laser power)
};

// Cached regex patterns for G-code parsing
static const QRegularExpression kXRe(QStringLiteral("X([-+]?[0-9]*\\.?[0-9]+)"), QRegularExpression::CaseInsensitiveOption);
static const QRegularExpression kYRe(QStringLiteral("Y([-+]?[0-9]*\\.?[0-9]+)"), QRegularExpression::CaseInsensitiveOption);
static const QRegularExpression kFRe(QStringLiteral("F([-+]?[0-9]*\\.?[0-9]+)"), QRegularExpression::CaseInsensitiveOption);
static const QRegularExpression kSRe(QStringLiteral("S([-+]?[0-9]*\\.?[0-9]+)"), QRegularExpression::CaseInsensitiveOption);
static const QRegularExpression kG0Re(QStringLiteral("G0(?![0-9])"), QRegularExpression::CaseInsensitiveOption);

// Parse raster G-code into move points
static QVector<RasterMove> parseRasterMoves(const QString &gcode) {
    QVector<RasterMove> moves;
    const QStringList lines = gcode.split('\n');

    for (const QString &line : lines) {
        const QString trimmed = line.trimmed();

        // Skip comments and empty lines
        if (trimmed.isEmpty() || trimmed.startsWith(';')) continue;

        // Parse G-code words
        QPointF pos(0, 0);
        bool hasPos = false;
        bool isRapid = false;
        double feedRate = 0;
        int powerS = 0;

        auto xMatch = kXRe.match(trimmed);
        auto yMatch = kYRe.match(trimmed);
        auto fMatch = kFRe.match(trimmed);
        auto sMatch = kSRe.match(trimmed);

        if (xMatch.hasMatch()) {
            pos.setX(xMatch.captured(1).toDouble());
            hasPos = true;
        }
        if (yMatch.hasMatch()) {
            pos.setY(yMatch.captured(1).toDouble());
            hasPos = true;
        }
        if (fMatch.hasMatch()) {
            feedRate = fMatch.captured(1).toDouble();
        }
        if (sMatch.hasMatch()) {
            powerS = int(sMatch.captured(1).toDouble());
        }
        if (kG0Re.match(trimmed).hasMatch()) {
            isRapid = true;
        }

        // Only add moves (G0/G1 with X/Y)
        if (hasPos && (trimmed.contains('G', Qt::CaseInsensitive))) {
            RasterMove m;
            m.pos = pos;
            m.rawLine = trimmed;
            m.isRapid = isRapid;
            m.feedRate = feedRate;
            m.powerS = powerS;
            moves.push_back(m);
        }
    }

    return moves;
}

// Simple greedy nearest-neighbor TSP solver for points
static QVector<int> greedyNearestNeighbor(const QVector<QPointF> &points) {
    if (points.isEmpty()) return {};
    if (points.size() <= 2) {
        QVector<int> result;
        for (int i = 0; i < points.size(); ++i) result.push_back(i);
        return result;
    }

    QVector<int> order;
    QVector<bool> visited(points.size(), false);

    // Start from first point
    int current = 0;
    order.push_back(current);
    visited[current] = true;

    // Greedily visit nearest unvisited point
    for (int i = 1; i < points.size(); ++i) {
        int nearest = -1;
        double minDist = 1e9;

        for (int j = 0; j < points.size(); ++j) {
            if (visited[j]) continue;
            double dx = points[j].x() - points[current].x();
            double dy = points[j].y() - points[current].y();
            double dist = std::sqrt(dx * dx + dy * dy);
            if (dist < minDist) {
                minDist = dist;
                nearest = j;
            }
        }

        if (nearest >= 0) {
            current = nearest;
            order.push_back(current);
            visited[current] = true;
        }
    }

    return order;
}

// 2-opt local search refinement
static void twoOptRefine(const QVector<QPointF> &points, QVector<int> &order, int maxIters = 1000) {
    if (order.size() < 4) return;

    bool improved = true;
    int iters = 0;

    while (improved && iters < maxIters) {
        improved = false;
        iters++;

        for (int i = 0; i < (int)order.size() - 2; ++i) {
            for (int j = i + 2; j < (int)order.size(); ++j) {
                int a = order[i];
                int b = order[i + 1];
                int c = order[j];
                int d = order[(j + 1) % order.size()];

                // Distance before swap
                double dx1 = points[b].x() - points[a].x();
                double dy1 = points[b].y() - points[a].y();
                double d1 = std::sqrt(dx1 * dx1 + dy1 * dy1);

                double dx2 = points[d].x() - points[c].x();
                double dy2 = points[d].y() - points[c].y();
                double d2 = std::sqrt(dx2 * dx2 + dy2 * dy2);

                double before = d1 + d2;

                // Distance after swap (reverse segment i+1 to j)
                double dx3 = points[c].x() - points[a].x();
                double dy3 = points[c].y() - points[a].y();
                double d3 = std::sqrt(dx3 * dx3 + dy3 * dy3);

                double dx4 = points[d].x() - points[b].x();
                double dy4 = points[d].y() - points[b].y();
                double d4 = std::sqrt(dx4 * dx4 + dy4 * dy4);

                double after = d3 + d4;

                if (after < before - 1e-9) {
                    // Reverse the segment
                    std::reverse(order.begin() + i + 1, order.begin() + j + 1);
                    improved = true;
                    break;
                }
            }
            if (improved) break;
        }
    }
}

// Reconstruct G-code from optimized moves
static QString reconstructRasterGcode(const QString &originalGcode, const QVector<RasterMove> &moves, const QVector<int> &moveIndices) {
    QStringList result;
    const QStringList originalLines = originalGcode.split('\n');

    // Build a set of original move line texts for quick lookup
    QSet<QString> moveLineSet;
    for (const auto &m : moves) {
        moveLineSet.insert(m.rawLine);
    }

    bool movedInserted = false;
    int linesSkipped = 0;
    int nMoveLinesAdded = 0;

    // Iterate through original G-code
    for (const QString &line : originalLines) {
        const QString trimmed = line.trimmed();

        // Skip empty lines but keep them in result
        if (trimmed.isEmpty()) {
            result.push_back(line);
            continue;
        }

        // Check if this is a move line
        if (moveLineSet.contains(trimmed)) {
            // First time we hit a move line, insert all optimized moves
            if (!movedInserted) {
                for (int idx : moveIndices) {
                    if (idx >= 0 && idx < moves.size()) {
                        result.push_back(moves[idx].rawLine);
                        nMoveLinesAdded++;
                    }
                }
                movedInserted = true;
            }
            // Skip original move lines (they're already replaced)
            linesSkipped++;
            continue;
        }

        // Keep all non-move lines (comments, setup, M4, etc.)
        result.push_back(line);
    }

#ifndef QT_NO_DEBUG
    // Log reconstruction stats (debug builds only)
    {
        const QString logDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        QFile debugLog(logDir + QStringLiteral("/raster_optimizer_debug.txt"));
        if (debugLog.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text)) {
            QTextStream ts(&debugLog);
            ts << QStringLiteral("[reconstruct] Original moves: %1, optimized moves added: %2, original move lines skipped: %3\n")
                .arg(moves.size()).arg(nMoveLinesAdded).arg(linesSkipped);

            int m4Count = 0;
            for (const QString &l : result) {
                if (l.contains(QStringLiteral("M4"), Qt::CaseInsensitive)) m4Count++;
            }
            ts << QStringLiteral("[reconstruct] M4 count in output: %1\n").arg(m4Count);
            debugLog.close();
        }
    }
#endif

    return result.join('\n');
}

struct RasterSection {
    int startLine = -1;      // First line index in this section
    QPointF centerPos;       // Approximate center of section for distance calcs
    QVector<QString> lines;  // All lines in this section
};

// Extract distinct raster sections (contiguous M4 regions)
static QVector<RasterSection> extractSections(const QStringList &gcodeLines) {
    QVector<RasterSection> sections;
    RasterSection current;

    double minX = std::numeric_limits<double>::infinity();
    double maxX = -std::numeric_limits<double>::infinity();
    double minY = std::numeric_limits<double>::infinity();
    double maxY = -std::numeric_limits<double>::infinity();
    bool hasPoints = false;

    for (int i = 0; i < gcodeLines.size(); ++i) {
        const QString trimmed = gcodeLines[i].trimmed();

        // M4 marks section start
        if (trimmed.contains("M4", Qt::CaseInsensitive)) {
            // Save previous section if exists
            if (current.startLine >= 0) {
                if (hasPoints) {
                    current.centerPos.setX((minX + maxX) * 0.5);
                    current.centerPos.setY((minY + maxY) * 0.5);
                }
                sections.push_back(current);
            }

            // Start new section
            current.startLine = i;
            current.lines.clear();
            current.lines.push_back(trimmed);
            minX = std::numeric_limits<double>::infinity();
            maxX = -std::numeric_limits<double>::infinity();
            minY = std::numeric_limits<double>::infinity();
            maxY = -std::numeric_limits<double>::infinity();
            hasPoints = false;
            continue;
        }

        // Collect lines in current section
        if (current.startLine >= 0) {
            current.lines.push_back(gcodeLines[i]);

            // Extract coordinates for section bbox center
            if (trimmed.contains('X') && trimmed.contains('Y')) {
                auto xMatch = kXRe.match(trimmed);
                auto yMatch = kYRe.match(trimmed);
                if (xMatch.hasMatch() && yMatch.hasMatch()) {
                    const double x = xMatch.captured(1).toDouble();
                    const double y = yMatch.captured(1).toDouble();
                    minX = std::min(minX, x); maxX = std::max(maxX, x);
                    minY = std::min(minY, y); maxY = std::max(maxY, y);
                    hasPoints = true;
                }
            }
        }
    }

    // Don't forget last section
    if (current.startLine >= 0) {
        if (hasPoints) {
            current.centerPos.setX((minX + maxX) * 0.5);
            current.centerPos.setY((minY + maxY) * 0.5);
        }
        sections.push_back(current);
    }

    return sections;
}

QString optimizeRasterGcode(const QString &gcodeIn, PathOptimizeMode mode) {
#ifndef QT_NO_DEBUG
    auto writeDebugLog = [](const QString &msg) {
        const QString logDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        QFile debugLog(logDir + QStringLiteral("/raster_optimizer_debug.txt"));
        if (debugLog.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text)) {
            QTextStream ts(&debugLog);
            ts << msg << QStringLiteral("\n");
            debugLog.close();
        }
    };
    writeDebugLog(QStringLiteral("[RasterOptimizer] Island optimizer called with mode=%1").arg(int(mode)));
#endif

    if (mode == PathOptimizeMode::Off) {
        return gcodeIn;
    }

    if (!gcodeIn.contains("M4", Qt::CaseInsensitive)) {
        return gcodeIn;
    }

    const QStringList originalLines = gcodeIn.split('\n');
    QVector<RasterSection> sections = extractSections(originalLines);

#ifndef QT_NO_DEBUG
    writeDebugLog(QStringLiteral("[RasterOptimizer] Extracted %1 raster islands/sections").arg(sections.size()));
#endif

    if (sections.size() < 2) {
        // Single section - no reordering benefit
        return gcodeIn;
    }

    // Optimize island order using TSP on section centers
    QVector<QPointF> centers;
    for (const auto &s : sections) {
        centers.push_back(s.centerPos);
    }

    QVector<int> optimizedOrder = greedyNearestNeighbor(centers);

    if (mode == PathOptimizeMode::GreedyTwoOpt ||
        mode == PathOptimizeMode::MultiStartTwoOpt ||
        mode == PathOptimizeMode::ExactTsp ||
        mode == PathOptimizeMode::GreedyLookahead) {
        int iterations = (mode == PathOptimizeMode::ExactTsp) ? 200 : 100;
        twoOptRefine(centers, optimizedOrder, iterations);
    }

    // Reconstruct with reordered sections
    QStringList result;
    for (int idx : optimizedOrder) {
        if (idx >= 0 && idx < sections.size()) {
            for (const QString &line : sections[idx].lines) {
                result.push_back(line);
            }
        }
    }

#ifndef QT_NO_DEBUG
    writeDebugLog(QStringLiteral("[RasterOptimizer] Reordered %1 islands for optimized path").arg(sections.size()));
#endif

    return result.join('\n');
}

} // namespace laserapp

