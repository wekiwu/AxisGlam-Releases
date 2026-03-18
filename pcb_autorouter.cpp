// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "pcb_autorouter.h"

#include <algorithm>
#include <cmath>
#include <queue>
#include <set>

namespace laserapp {

// ═══════════════════════════════════════════════════════════════
//  A* Maze Router
// ═══════════════════════════════════════════════════════════════

static PcbAutoRouter::Config s_routerConfig;

PcbAutoRouter::Config &PcbAutoRouter::config() { return s_routerConfig; }

PcbAutoRouter::GridCell PcbAutoRouter::worldToGrid(
    const QPointF &pt, int layer, double gridRes)
{
    return {static_cast<int>(std::round(pt.x() / gridRes)),
            static_cast<int>(std::round(pt.y() / gridRes)),
            layer};
}

QPointF PcbAutoRouter::gridToWorld(const GridCell &cell, double gridRes)
{
    return {cell.x * gridRes, cell.y * gridRes};
}

QVector<QVector<QVector<bool>>> PcbAutoRouter::buildObstacleGrid(
    const PcbBoard &board, double gridRes,
    int gridW, int gridH, int layers,
    const QVector<PcbTrace> &extraTraces,
    const QString &excludeNet)
{
    QVector<QVector<QVector<bool>>> grid(layers,
        QVector<QVector<bool>>(gridH, QVector<bool>(gridW, false)));

    auto markSegment = [&](const QPointF &a, const QPointF &b,
                           double halfW, int layer) {
        if (layer < 0 || layer >= layers) return;
        int x0 = static_cast<int>((std::min(a.x(), b.x()) - halfW) / gridRes);
        int x1 = static_cast<int>((std::max(a.x(), b.x()) + halfW) / gridRes);
        int y0 = static_cast<int>((std::min(a.y(), b.y()) - halfW) / gridRes);
        int y1 = static_cast<int>((std::max(a.y(), b.y()) + halfW) / gridRes);

        x0 = std::max(0, x0); y0 = std::max(0, y0);
        x1 = std::min(gridW - 1, x1); y1 = std::min(gridH - 1, y1);

        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x)
                grid[layer][y][x] = true;
    };

    double clearance = board.rules.clearanceMm;

    // Mark existing traces
    auto markTraces = [&](const QVector<PcbTrace> &traces) {
        for (auto &tr : traces) {
            if (tr.netName == excludeNet) continue;
            int layerIdx = static_cast<int>(tr.layer);
            double hw = tr.width / 2.0 + clearance;
            for (int i = 0; i < tr.points.size() - 1; ++i)
                markSegment(tr.points[i], tr.points[i + 1], hw, layerIdx);
        }
    };

    markTraces(board.traces);
    markTraces(extraTraces);

    // Mark pads from other nets
    for (auto &comp : board.components) {
        for (auto &pad : comp.pads) {
            if (pad.netName == excludeNet) continue;
            double hw = std::max(pad.width, pad.height) / 2.0 + clearance;
            QPointF pos = pad.position + comp.position;

            int cx = static_cast<int>(pos.x() / gridRes);
            int cy = static_cast<int>(pos.y() / gridRes);
            int r = static_cast<int>(hw / gridRes) + 1;

            for (int dy = -r; dy <= r; ++dy) {
                for (int dx = -r; dx <= r; ++dx) {
                    int gx = cx + dx, gy = cy + dy;
                    if (gx < 0 || gx >= gridW || gy < 0 || gy >= gridH)
                        continue;
                    if (pad.isThrough) {
                        for (int l = 0; l < layers; ++l)
                            grid[l][gy][gx] = true;
                    } else {
                        int l = pad.layer;
                        if (l >= 0 && l < layers)
                            grid[l][gy][gx] = true;
                    }
                }
            }
        }
    }

    // Mark board edges
    int edgeCells = static_cast<int>(board.rules.copperToEdgeMm / gridRes) + 1;
    for (int y = 0; y < gridH; ++y) {
        for (int x = 0; x < gridW; ++x) {
            if (x < edgeCells || x >= gridW - edgeCells ||
                y < edgeCells || y >= gridH - edgeCells) {
                for (int l = 0; l < layers; ++l)
                    grid[l][y][x] = true;
            }
        }
    }

    return grid;
}

QVector<PcbAutoRouter::GridCell> PcbAutoRouter::aStarRoute(
    const GridCell &start, const GridCell &end,
    const QVector<QVector<QVector<bool>>> &blocked,
    int gridW, int gridH, int layers)
{
    auto cellKey = [gridW, gridH](const GridCell &c) -> qint64 {
        return (qint64)c.layer * gridW * gridH + (qint64)c.y * gridW + c.x;
    };

    auto heuristic = [](const GridCell &a, const GridCell &b) -> double {
        return std::abs(a.x - b.x) + std::abs(a.y - b.y) +
               std::abs(a.layer - b.layer) * s_routerConfig.viaCost;
    };

    struct Compare {
        bool operator()(const AStarNode &a, const AStarNode &b) const {
            return a.fCost > b.fCost;
        }
    };

    QVector<AStarNode> allNodes;
    allNodes.reserve(s_routerConfig.maxSearchNodes);
    QHash<qint64, int> visited; // cellKey → node index

    std::priority_queue<AStarNode, std::vector<AStarNode>, Compare> open;

    AStarNode startNode;
    startNode.cell = start;
    startNode.gCost = 0;
    startNode.fCost = heuristic(start, end);
    startNode.parentIdx = -1;
    allNodes.append(startNode);
    open.push(startNode);
    visited[cellKey(start)] = 0;

    // 8-directional + layer change
    static constexpr int dx[] = {1, -1, 0, 0, 1, -1, 1, -1, 0, 0};
    static constexpr int dy[] = {0, 0, 1, -1, 1, -1, -1, 1, 0, 0};
    static constexpr int dl[] = {0, 0, 0, 0, 0, 0, 0, 0, 1, -1};
    static constexpr double moveCost[] = {
        1.0, 1.0, 1.0, 1.0, 1.414, 1.414, 1.414, 1.414, 0, 0};

    int directions = s_routerConfig.allow45Degree ? 10 : 6;

    while (!open.empty()) {
        AStarNode current = open.top();
        open.pop();

        qint64 curKey = cellKey(current.cell);
        if (!visited.contains(curKey)) continue;
        int curIdx = visited[curKey];

        // Check if we reached the goal
        if (current.cell.x == end.x &&
            current.cell.y == end.y &&
            current.cell.layer == end.layer) {
            // Reconstruct path
            QVector<GridCell> path;
            int idx = curIdx;
            while (idx >= 0) {
                path.prepend(allNodes[idx].cell);
                idx = allNodes[idx].parentIdx;
            }
            return path;
        }

        for (int d = 0; d < directions; ++d) {
            GridCell next;
            next.x = current.cell.x + dx[d];
            next.y = current.cell.y + dy[d];
            next.layer = current.cell.layer + dl[d];

            if (next.x < 0 || next.x >= gridW ||
                next.y < 0 || next.y >= gridH ||
                next.layer < 0 || next.layer >= layers)
                continue;

            if (blocked[next.layer][next.y][next.x]) continue;

            double cost = (dl[d] != 0) ? s_routerConfig.viaCost : moveCost[d];
            double newG = current.gCost + cost;

            qint64 nKey = cellKey(next);
            if (visited.contains(nKey) &&
                allNodes[visited[nKey]].gCost <= newG)
                continue;

            if (allNodes.size() >= s_routerConfig.maxSearchNodes)
                return {}; // Search space exhausted

            AStarNode nextNode;
            nextNode.cell = next;
            nextNode.gCost = newG;
            nextNode.fCost = newG + heuristic(next, end);
            nextNode.parentIdx = curIdx;

            int nextIdx = allNodes.size();
            allNodes.append(nextNode);
            visited[nKey] = nextIdx;
            open.push(nextNode);
        }
    }

    return {}; // No path found
}

QVector<QPointF> PcbAutoRouter::simplifyPath(const QVector<QPointF> &path)
{
    if (path.size() < 3) return path;

    QVector<QPointF> simplified;
    simplified.append(path.first());

    for (int i = 1; i < path.size() - 1; ++i) {
        QPointF prev = path[i - 1];
        QPointF curr = path[i];
        QPointF next = path[i + 1];

        double dx1 = curr.x() - prev.x(), dy1 = curr.y() - prev.y();
        double dx2 = next.x() - curr.x(), dy2 = next.y() - curr.y();

        // Keep point if direction changes
        if (std::abs(dx1 * dy2 - dy1 * dx2) > 1e-6)
            simplified.append(curr);
    }

    simplified.append(path.last());
    return simplified;
}

QVector<PcbTrace> PcbAutoRouter::routeNet(
    const PcbBoard &board, const QString &netName,
    const QVector<PcbPad> &pads, const QVector<PcbTrace> &existingTraces)
{
    QVector<PcbTrace> result;
    if (pads.size() < 2) return result;

    double gridRes = s_routerConfig.gridResolution;
    if (gridRes <= 0.0) gridRes = 0.5; // safety: prevent divide-by-zero on misconfigured grid
    int gridW = static_cast<int>(board.width / gridRes) + 1;
    int gridH = static_cast<int>(board.height / gridRes) + 1;
    int layers = std::max(2, board.layerCount);

    auto grid = buildObstacleGrid(board, gridRes, gridW, gridH, layers,
                                   existingTraces, netName);

    // Route using nearest-neighbor ordering (greedy MST approximation)
    QVector<bool> connected(pads.size(), false);
    connected[0] = true;
    int connectedCount = 1;

    while (connectedCount < pads.size()) {
        double bestDist = 1e18;
        int bestFrom = -1, bestTo = -1;

        for (int i = 0; i < pads.size(); ++i) {
            if (!connected[i]) continue;
            for (int j = 0; j < pads.size(); ++j) {
                if (connected[j]) continue;
                double dx = pads[i].position.x() - pads[j].position.x();
                double dy = pads[i].position.y() - pads[j].position.y();
                double dist = std::sqrt(dx * dx + dy * dy);
                if (dist < bestDist) {
                    bestDist = dist;
                    bestFrom = i;
                    bestTo = j;
                }
            }
        }

        if (bestFrom < 0 || bestTo < 0) break;

        int fromLayer = pads[bestFrom].isThrough ? 0 : pads[bestFrom].layer;
        int toLayer = pads[bestTo].isThrough ? 0 : pads[bestTo].layer;

        GridCell startCell = worldToGrid(pads[bestFrom].position,
                                          fromLayer, gridRes);
        GridCell endCell = worldToGrid(pads[bestTo].position,
                                        toLayer, gridRes);

        auto path = aStarRoute(startCell, endCell, grid,
                               gridW, gridH, layers);

        if (path.isEmpty()) {
            // Fallback: Manhattan L-route (A* failed — mark as obstacle so
            // subsequent nets do not overlap this trace)
            const QPointF &p0 = pads[bestFrom].position;
            const QPointF &p2 = pads[bestTo].position;
            const QPointF  p1(p2.x(), p0.y()); // bend point

            PcbTrace trace;
            trace.netName = netName;
            trace.width   = board.rules.traceWidthMm;
            trace.layer   = static_cast<PcbLayer>(fromLayer);
            trace.points.append(p0);
            trace.points.append(p1);
            trace.points.append(p2);
            result.append(trace);

            // Rasterise the two L-segments into the obstacle grid
            double hw = board.rules.traceWidthMm / 2.0 + board.rules.clearanceMm;
            int    r  = static_cast<int>(hw / gridRes) + 1;
            auto markSeg = [&](const QPointF &a, const QPointF &b) {
                int steps = static_cast<int>(
                    std::max(std::abs(b.x() - a.x()),
                             std::abs(b.y() - a.y())) / gridRes) + 2;
                for (int s = 0; s <= steps; ++s) {
                    double t = (steps == 0) ? 0.0 : double(s) / steps;
                    GridCell c = PcbAutoRouter::worldToGrid(
                        a + (b - a) * t, fromLayer, gridRes);
                    for (int dy = -r; dy <= r; ++dy) {
                        for (int dx = -r; dx <= r; ++dx) {
                            int gx = c.x + dx, gy = c.y + dy;
                            if (gx >= 0 && gx < gridW && gy >= 0 && gy < gridH)
                                grid[fromLayer][gy][gx] = true;
                        }
                    }
                }
            };
            markSeg(p0, p1);
            markSeg(p1, p2);
        } else {
            // Convert grid path to world coordinates
            PcbTrace trace;
            trace.netName = netName;
            trace.width = board.rules.traceWidthMm;

            QVector<QPointF> worldPath;
            int currentLayer = path.first().layer;
            trace.layer = static_cast<PcbLayer>(currentLayer);

            for (auto &cell : path) {
                if (cell.layer != currentLayer) {
                    // Layer change — end current trace, start new one
                    trace.points = simplifyPath(worldPath);
                    if (trace.points.size() >= 2) result.append(trace);

                    currentLayer = cell.layer;
                    worldPath.clear();
                    trace = PcbTrace();
                    trace.netName = netName;
                    trace.width = board.rules.traceWidthMm;
                    trace.layer = static_cast<PcbLayer>(currentLayer);
                }
                worldPath.append(gridToWorld(cell, gridRes));
            }

            trace.points = simplifyPath(worldPath);
            if (trace.points.size() >= 2) result.append(trace);

            // Mark routed path as obstacles for next routes
            double hw = board.rules.traceWidthMm / 2.0 +
                        board.rules.clearanceMm;
            for (auto &cell : path) {
                int r = static_cast<int>(hw / gridRes) + 1;
                for (int dy = -r; dy <= r; ++dy) {
                    for (int dx = -r; dx <= r; ++dx) {
                        int gx = cell.x + dx, gy = cell.y + dy;
                        if (gx >= 0 && gx < gridW && gy >= 0 && gy < gridH)
                            grid[cell.layer][gy][gx] = true;
                    }
                }
            }
        }

        connected[bestTo] = true;
        connectedCount++;
    }

    return result;
}

PcbAutoRouter::RouteResult PcbAutoRouter::routeAll(PcbBoard &board)
{
    RouteResult result;

    // Collect pads per net
    QHash<QString, QVector<PcbPad>> netPads;
    for (auto &comp : board.components) {
        for (auto &pad : comp.pads) {
            if (!pad.netName.isEmpty()) {
                PcbPad worldPad = pad;
                worldPad.position = pad.position + comp.position;
                netPads[pad.netName].append(worldPad);
            }
        }
    }

    result.totalNets = netPads.size();
    QVector<PcbTrace> allTraces;

    // Sort nets by pad count (fewest pads first — simpler routes first)
    QVector<QPair<QString, QVector<PcbPad>>> sortedNets;
    for (auto it = netPads.begin(); it != netPads.end(); ++it)
        sortedNets.append({it.key(), it.value()});
    std::sort(sortedNets.begin(), sortedNets.end(),
              [](const auto &a, const auto &b) {
                  return a.second.size() < b.second.size();
              });

    for (auto &[netName, pads] : sortedNets) {
        if (pads.size() < 2) continue;

        auto traces = routeNet(board, netName, pads, allTraces);
        if (!traces.isEmpty()) {
            result.routedNets++;
            allTraces.append(traces);
            result.traces.append(traces);
        } else {
            result.failedNets++;
            result.failedNetNames.append(netName);
        }
    }

    // Apply routes to board
    board.traces.append(result.traces);
    return result;
}

// ═══════════════════════════════════════════════════════════════
//  Design Rule Check
// ═══════════════════════════════════════════════════════════════

QVector<DrcViolation> PcbDrc::checkAll(const PcbBoard &board)
{
    QVector<DrcViolation> violations;
    violations.append(checkTraceWidth(board));
    violations.append(checkClearance(board));
    violations.append(checkViaDrill(board));
    violations.append(checkAnnularRing(board));
    violations.append(checkCopperToEdge(board));
    violations.append(checkUnroutedNets(board));
    violations.append(checkShortCircuits(board));
    return violations;
}

QVector<DrcViolation> PcbDrc::checkTraceWidth(const PcbBoard &board)
{
    QVector<DrcViolation> v;
    for (auto &tr : board.traces) {
        if (tr.width < board.rules.traceWidthMm) {
            DrcViolation viol;
            viol.type = DrcViolation::TraceWidth;
            viol.description = QStringLiteral("Trace width %1mm < minimum %2mm")
                .arg(tr.width).arg(board.rules.traceWidthMm);
            viol.actualValue = tr.width;
            viol.requiredValue = board.rules.traceWidthMm;
            viol.netName = tr.netName;
            if (!tr.points.isEmpty()) viol.location = tr.points.first();
            v.append(viol);
        }
    }
    return v;
}

QVector<DrcViolation> PcbDrc::checkClearance(const PcbBoard &board)
{
    QVector<DrcViolation> v;
    double minClear = board.rules.clearanceMm;

    // Check trace-to-trace clearance on same layer
    for (int i = 0; i < board.traces.size(); ++i) {
        for (int j = i + 1; j < board.traces.size(); ++j) {
            if (board.traces[i].layer != board.traces[j].layer) continue;
            if (board.traces[i].netName == board.traces[j].netName) continue;

            // Simple segment-to-segment distance check
            for (int pi = 0; pi < board.traces[i].points.size(); ++pi) {
                for (int pj = 0; pj < board.traces[j].points.size(); ++pj) {
                    double dx = board.traces[i].points[pi].x() -
                                board.traces[j].points[pj].x();
                    double dy = board.traces[i].points[pi].y() -
                                board.traces[j].points[pj].y();
                    double dist = std::sqrt(dx * dx + dy * dy);
                    double required = (board.traces[i].width +
                                       board.traces[j].width) / 2.0 + minClear;

                    if (dist < required) {
                        DrcViolation viol;
                        viol.type = DrcViolation::TraceClearance;
                        viol.description = QStringLiteral(
                            "Clearance %1mm < %2mm between %3 and %4")
                            .arg(dist, 0, 'f', 3).arg(minClear)
                            .arg(board.traces[i].netName,
                                 board.traces[j].netName);
                        viol.actualValue = dist;
                        viol.requiredValue = required;
                        viol.location = board.traces[i].points[pi];
                        v.append(viol);
                        goto nextTracePair; // One violation per pair
                    }
                }
            }
            nextTracePair:;
        }
    }
    return v;
}

QVector<DrcViolation> PcbDrc::checkViaDrill(const PcbBoard &board)
{
    QVector<DrcViolation> v;
    for (auto &via : board.vias) {
        if (via.drillDiameter < board.rules.viaDrillMm) {
            DrcViolation viol;
            viol.type = DrcViolation::ViaDrill;
            viol.description = QStringLiteral("Via drill %1mm < minimum %2mm")
                .arg(via.drillDiameter).arg(board.rules.viaDrillMm);
            viol.actualValue = via.drillDiameter;
            viol.requiredValue = board.rules.viaDrillMm;
            viol.location = via.position;
            v.append(viol);
        }
    }
    return v;
}

QVector<DrcViolation> PcbDrc::checkAnnularRing(const PcbBoard &board)
{
    QVector<DrcViolation> v;
    double minAnnular = 0.15; // Industry standard minimum

    for (auto &via : board.vias) {
        double annular = (via.outerDiameter - via.drillDiameter) / 2.0;
        if (annular < minAnnular) {
            DrcViolation viol;
            viol.type = DrcViolation::ViaAnnularRing;
            viol.description = QStringLiteral(
                "Annular ring %1mm < minimum %2mm")
                .arg(annular, 0, 'f', 3).arg(minAnnular);
            viol.actualValue = annular;
            viol.requiredValue = minAnnular;
            viol.location = via.position;
            v.append(viol);
        }
    }
    return v;
}

QVector<DrcViolation> PcbDrc::checkCopperToEdge(const PcbBoard &board)
{
    QVector<DrcViolation> v;
    double minEdge = board.rules.copperToEdgeMm;

    for (auto &tr : board.traces) {
        for (auto &pt : tr.points) {
            double edgeDist = std::min({pt.x(), pt.y(),
                                        board.width - pt.x(),
                                        board.height - pt.y()});
            if (edgeDist < minEdge) {
                DrcViolation viol;
                viol.type = DrcViolation::CopperToEdge;
                viol.description = QStringLiteral(
                    "Copper %1mm from edge < minimum %2mm")
                    .arg(edgeDist, 0, 'f', 3).arg(minEdge);
                viol.actualValue = edgeDist;
                viol.requiredValue = minEdge;
                viol.location = pt;
                viol.netName = tr.netName;
                v.append(viol);
                break; // One per trace
            }
        }
    }
    return v;
}

QVector<DrcViolation> PcbDrc::checkUnroutedNets(const PcbBoard &board)
{
    QVector<DrcViolation> v;

    // Collect expected nets from pads
    QHash<QString, int> expectedPads;
    for (auto &comp : board.components)
        for (auto &pad : comp.pads)
            if (!pad.netName.isEmpty())
                expectedPads[pad.netName]++;

    // Count routed connections per net
    QSet<QString> routedNets;
    for (auto &tr : board.traces)
        routedNets.insert(tr.netName);

    for (auto it = expectedPads.begin(); it != expectedPads.end(); ++it) {
        if (it.value() > 1 && !routedNets.contains(it.key())) {
            DrcViolation viol;
            viol.type = DrcViolation::UnroutedNet;
            viol.description = QStringLiteral("Net '%1' has %2 pads but no traces")
                .arg(it.key()).arg(it.value());
            viol.netName = it.key();
            viol.severity = PcbIssueSeverity::Warning;
            v.append(viol);
        }
    }
    return v;
}

QVector<DrcViolation> PcbDrc::checkShortCircuits(const PcbBoard &board)
{
    QVector<DrcViolation> v;
    // Check for traces from different nets that overlap
    for (int i = 0; i < board.traces.size(); ++i) {
        for (int j = i + 1; j < board.traces.size(); ++j) {
            if (board.traces[i].netName == board.traces[j].netName) continue;
            if (board.traces[i].layer != board.traces[j].layer) continue;

            for (auto &pi : board.traces[i].points) {
                for (auto &pj : board.traces[j].points) {
                    double dx = pi.x() - pj.x(), dy = pi.y() - pj.y();
                    double dist = std::sqrt(dx * dx + dy * dy);
                    double minDist = (board.traces[i].width +
                                      board.traces[j].width) / 2.0;
                    if (dist < minDist * 0.5) {
                        DrcViolation viol;
                        viol.type = DrcViolation::ShortCircuit;
                        viol.severity = PcbIssueSeverity::Error;
                        viol.description = QStringLiteral(
                            "Short circuit between %1 and %2")
                            .arg(board.traces[i].netName,
                                 board.traces[j].netName);
                        viol.location = pi;
                        v.append(viol);
                        goto nextPair;
                    }
                }
            }
            nextPair:;
        }
    }
    return v;
}

// ═══════════════════════════════════════════════════════════════
//  Gerber RS-274X Export
// ═══════════════════════════════════════════════════════════════

GerberExporter::GerberFileSet GerberExporter::exportAll(const PcbBoard &board)
{
    GerberFileSet files;

    // Export copper layers
    QVector<PcbLayer> copperLayers = {PcbLayer::TopCopper, PcbLayer::BottomCopper};
    if (board.layerCount > 2) {
        copperLayers.insert(1, PcbLayer::InnerCopper1);
        copperLayers.insert(2, PcbLayer::InnerCopper2);
    }

    for (PcbLayer layer : copperLayers)
        files.layerFiles[layer] = exportLayer(board, layer);

    // Silkscreen
    files.layerFiles[PcbLayer::TopSilkscreen] =
        exportLayer(board, PcbLayer::TopSilkscreen);

    // Solder mask
    files.layerFiles[PcbLayer::TopSolderMask] =
        exportLayer(board, PcbLayer::TopSolderMask);
    files.layerFiles[PcbLayer::BottomSolderMask] =
        exportLayer(board, PcbLayer::BottomSolderMask);

    // Board outline
    files.layerFiles[PcbLayer::BoardOutline] = exportBoardOutline(board);

    // Drill file
    files.drillFile = exportDrillFile(board);

    return files;
}

QByteArray GerberExporter::exportLayer(const PcbBoard &board, PcbLayer layer)
{
    QByteArray gerber;
    gerber.append("%FSLAX36Y36*%\n");                    // Format spec: 3+6 digits, absolute
    gerber.append("%MOMM*%\n");                          // Units: mm
    gerber.append(QStringLiteral("G04 Layer: %1*\n")
                      .arg(static_cast<int>(layer)).toUtf8());

    // Define apertures
    int apertureNum = 10;
    QHash<double, int> widthToAperture;

    // Collect unique trace widths on this layer
    for (auto &tr : board.traces) {
        if (tr.layer != layer) continue;
        if (!widthToAperture.contains(tr.width)) {
            widthToAperture[tr.width] = apertureNum;
            gerber.append(QStringLiteral("%%ADD%1C,%2*%%\n")
                              .arg(apertureNum)
                              .arg(tr.width, 0, 'f', 4).toUtf8());
            apertureNum++;
        }
    }

    // Add pad apertures
    for (auto &comp : board.components) {
        for (auto &pad : comp.pads) {
            double size = std::max(pad.width, pad.height);
            if (!widthToAperture.contains(size)) {
                widthToAperture[size] = apertureNum;
                gerber.append(QStringLiteral("%%ADD%1R,%2X%3*%%\n")
                                  .arg(apertureNum)
                                  .arg(pad.width, 0, 'f', 4)
                                  .arg(pad.height, 0, 'f', 4).toUtf8());
                apertureNum++;
            }
        }
    }

    // Draw traces
    for (auto &tr : board.traces) {
        if (tr.layer != layer) continue;
        if (tr.points.size() < 2) continue;

        int apt = widthToAperture.value(tr.width, 10);
        gerber.append(QStringLiteral("D%1*\n").arg(apt).toUtf8());

        // Move to first point
        gerber.append(QStringLiteral("X%1Y%2D02*\n")
                          .arg(static_cast<qint64>(tr.points[0].x() * 1000000))
                          .arg(static_cast<qint64>(tr.points[0].y() * 1000000))
                          .toUtf8());

        // Draw to subsequent points
        for (int i = 1; i < tr.points.size(); ++i) {
            gerber.append(QStringLiteral("X%1Y%2D01*\n")
                              .arg(static_cast<qint64>(tr.points[i].x() * 1000000))
                              .arg(static_cast<qint64>(tr.points[i].y() * 1000000))
                              .toUtf8());
        }
    }

    // Flash pads
    for (auto &comp : board.components) {
        for (auto &pad : comp.pads) {
            bool padOnLayer = pad.isThrough ||
                (layer == PcbLayer::TopCopper && !comp.onBottom) ||
                (layer == PcbLayer::BottomCopper && comp.onBottom);
            if (!padOnLayer) continue;

            double size = std::max(pad.width, pad.height);
            int apt = widthToAperture.value(size, 10);
            QPointF pos = pad.position + comp.position;
            gerber.append(QStringLiteral("D%1*\n").arg(apt).toUtf8());
            gerber.append(QStringLiteral("X%1Y%2D03*\n")
                              .arg(static_cast<qint64>(pos.x() * 1000000))
                              .arg(static_cast<qint64>(pos.y() * 1000000))
                              .toUtf8());
        }
    }

    gerber.append("M02*\n"); // End of file
    return gerber;
}

QByteArray GerberExporter::exportDrillFile(const PcbBoard &board)
{
    QByteArray drill;
    drill.append("M48\n");              // Header start
    drill.append("METRIC,TZ\n");       // Metric, trailing zeros

    // Collect unique drill sizes
    QHash<double, int> drillTools;
    int toolNum = 1;

    for (auto &comp : board.components) {
        for (auto &pad : comp.pads) {
            if (pad.drillDiameter <= 0) continue;
            if (!drillTools.contains(pad.drillDiameter)) {
                drillTools[pad.drillDiameter] = toolNum;
                drill.append(QStringLiteral("T%1C%2\n")
                                 .arg(toolNum, 2, 10, QLatin1Char('0'))
                                 .arg(pad.drillDiameter, 0, 'f', 3).toUtf8());
                toolNum++;
            }
        }
    }

    for (auto &via : board.vias) {
        if (!drillTools.contains(via.drillDiameter)) {
            drillTools[via.drillDiameter] = toolNum;
            drill.append(QStringLiteral("T%1C%2\n")
                             .arg(toolNum, 2, 10, QLatin1Char('0'))
                             .arg(via.drillDiameter, 0, 'f', 3).toUtf8());
            toolNum++;
        }
    }

    drill.append("%\n"); // End header

    // Drill holes grouped by tool
    for (auto it = drillTools.begin(); it != drillTools.end(); ++it) {
        double drillSize = it.key();
        int tool = it.value();
        drill.append(QStringLiteral("T%1\n")
                         .arg(tool, 2, 10, QLatin1Char('0')).toUtf8());

        // Pad holes
        for (auto &comp : board.components) {
            for (auto &pad : comp.pads) {
                if (std::abs(pad.drillDiameter - drillSize) > 0.001) continue;
                QPointF pos = pad.position + comp.position;
                drill.append(QStringLiteral("X%1Y%2\n")
                                 .arg(pos.x(), 0, 'f', 3)
                                 .arg(pos.y(), 0, 'f', 3).toUtf8());
            }
        }

        // Via holes
        for (auto &via : board.vias) {
            if (std::abs(via.drillDiameter - drillSize) > 0.001) continue;
            drill.append(QStringLiteral("X%1Y%2\n")
                             .arg(via.position.x(), 0, 'f', 3)
                             .arg(via.position.y(), 0, 'f', 3).toUtf8());
        }
    }

    drill.append("M30\n"); // End of program
    return drill;
}

QByteArray GerberExporter::exportBoardOutline(const PcbBoard &board)
{
    QByteArray gerber;
    gerber.append("%FSLAX36Y36*%\n");
    gerber.append("%MOMM*%\n");
    gerber.append("G04 Board Outline*\n");

    // Define 0.1mm line aperture for outline
    gerber.append("%ADD10C,0.1000*%\n");
    gerber.append("D10*\n");

    // Draw rectangle outline
    qint64 x0 = 0, y0 = 0;
    qint64 x1 = static_cast<qint64>(board.width * 1000000);
    qint64 y1 = static_cast<qint64>(board.height * 1000000);

    gerber.append(QStringLiteral("X%1Y%2D02*\n").arg(x0).arg(y0).toUtf8());
    gerber.append(QStringLiteral("X%1Y%2D01*\n").arg(x1).arg(y0).toUtf8());
    gerber.append(QStringLiteral("X%1Y%2D01*\n").arg(x1).arg(y1).toUtf8());
    gerber.append(QStringLiteral("X%1Y%2D01*\n").arg(x0).arg(y1).toUtf8());
    gerber.append(QStringLiteral("X%1Y%2D01*\n").arg(x0).arg(y0).toUtf8());

    gerber.append("M02*\n");
    return gerber;
}

} // namespace laserapp
