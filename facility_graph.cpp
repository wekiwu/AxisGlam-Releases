// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "facility_graph.h"

#include <QJsonArray>
#include <QLineF>
#include <QQueue>

#include <algorithm>
#include <limits>
#include <queue>
#include <unordered_map>

namespace laserapp {

// ===========================================================================
// Construction
// ===========================================================================

FacilityGraph::FacilityGraph(QObject *parent)
    : QObject(parent)
{
}

// ===========================================================================
// Station CRUD
// ===========================================================================

void FacilityGraph::addStation(const FacilityStation &station)
{
    stations_.append(station);
    emit graphChanged();
}

void FacilityGraph::removeStation(const QString &id)
{
    stations_.erase(
        std::remove_if(stations_.begin(), stations_.end(),
                       [&](const FacilityStation &s) { return s.id == id; }),
        stations_.end());

    // Also remove any paths referencing this station
    paths_.erase(
        std::remove_if(paths_.begin(), paths_.end(),
                       [&](const FacilityPath &p) {
                           return p.fromStationId == id ||
                                  p.toStationId == id;
                       }),
        paths_.end());

    emit graphChanged();
}

void FacilityGraph::updateStation(const QString &id,
                                  const FacilityStation &station)
{
    for (auto &s : stations_) {
        if (s.id == id) {
            s = station;
            s.id = id; // preserve original id
            emit graphChanged();
            return;
        }
    }
}

FacilityStation FacilityGraph::station(const QString &id) const
{
    for (const auto &s : stations_) {
        if (s.id == id)
            return s;
    }
    return {};
}

QVector<FacilityStation> FacilityGraph::stations() const
{
    return stations_;
}

int FacilityGraph::stationCount() const
{
    return stations_.size();
}

// ===========================================================================
// Path CRUD
// ===========================================================================

void FacilityGraph::addPath(const FacilityPath &path)
{
    paths_.append(path);
    emit graphChanged();
}

void FacilityGraph::removePath(const QString &from, const QString &to)
{
    paths_.erase(
        std::remove_if(paths_.begin(), paths_.end(),
                       [&](const FacilityPath &p) {
                           return (p.fromStationId == from &&
                                   p.toStationId == to) ||
                                  (p.bidirectional &&
                                   p.fromStationId == to &&
                                   p.toStationId == from);
                       }),
        paths_.end());
    emit graphChanged();
}

QVector<FacilityPath> FacilityGraph::paths() const
{
    return paths_;
}

QVector<FacilityPath> FacilityGraph::pathsFrom(const QString &stationId) const
{
    QVector<FacilityPath> result;
    for (const auto &p : paths_) {
        if (p.fromStationId == stationId)
            result.append(p);
        else if (p.bidirectional && p.toStationId == stationId) {
            // Create a reversed copy
            FacilityPath rev = p;
            rev.fromStationId = p.toStationId;
            rev.toStationId = p.fromStationId;
            result.append(rev);
        }
    }
    return result;
}

// ===========================================================================
// Pathfinding — Dijkstra
// ===========================================================================

QVector<QString> FacilityGraph::shortestRoute(const QString &from,
                                               const QString &to,
                                               bool droneCapable) const
{
    if (from == to)
        return {from};

    // Build adjacency list, filtering edges that pass through no-go zones
    struct Edge {
        QString target;
        double weight;
    };
    std::unordered_map<QString, QVector<Edge>> adj;

    for (const auto &p : paths_) {
        if (!droneCapable && p.droneOnly)
            continue;

        // Check if edge midpoint or waypoints pass through no-go zones
        bool blocked = false;
        QPointF fromPos = station(p.fromStationId).position;
        QPointF toPos = station(p.toStationId).position;

        // Check edge midpoint
        QPointF mid((fromPos.x() + toPos.x()) / 2.0,
                    (fromPos.y() + toPos.y()) / 2.0);
        if (isInsideNoGoZone(mid))
            blocked = true;

        // Check waypoints
        if (!blocked) {
            for (const auto &wp : p.waypoints) {
                if (isInsideNoGoZone(wp)) {
                    blocked = true;
                    break;
                }
            }
        }

        // Sample points along each segment of the edge (handling waypoints)
        if (!blocked) {
            QVector<QPointF> edgePoints;
            edgePoints.append(fromPos);
            edgePoints += p.waypoints;
            edgePoints.append(toPos);

            constexpr int kSamplesPerSegment = 3;
            for (int seg = 0; seg + 1 < edgePoints.size() && !blocked; ++seg) {
                const QPointF &segA = edgePoints[seg];
                const QPointF &segB = edgePoints[seg + 1];
                for (int s = 1; s <= kSamplesPerSegment; ++s) {
                    double t = static_cast<double>(s) / (kSamplesPerSegment + 1);
                    QPointF sample(segA.x() + t * (segB.x() - segA.x()),
                                   segA.y() + t * (segB.y() - segA.y()));
                    if (isInsideNoGoZone(sample)) {
                        blocked = true;
                        break;
                    }
                }
            }
        }

        if (blocked)
            continue;

        double d = edgeDistance(p);
        adj[p.fromStationId].append({p.toStationId, d});
        if (p.bidirectional)
            adj[p.toStationId].append({p.fromStationId, d});
    }

    // Dijkstra with proper min-heap
    std::unordered_map<QString, double> dist;
    std::unordered_map<QString, QString> prev;
    for (const auto &s : stations_)
        dist[s.id] = std::numeric_limits<double>::infinity();
    dist[from] = 0.0;

    using PQEntry = std::pair<double, QString>;
    std::priority_queue<PQEntry, std::vector<PQEntry>, std::greater<PQEntry>> pq;
    pq.push({0.0, from});

    while (!pq.empty()) {
        auto [d, u] = pq.top();
        pq.pop();

        if (d > dist[u])
            continue; // stale entry

        if (u == to)
            break;

        auto it = adj.find(u);
        if (it == adj.end())
            continue;

        for (const auto &edge : it->second) {
            double alt = dist[u] + edge.weight;
            if (alt < dist[edge.target]) {
                dist[edge.target] = alt;
                prev[edge.target] = u;
                pq.push({alt, edge.target});
            }
        }
    }

    // Reconstruct path
    if (!prev.count(to) && from != to)
        return {}; // no route

    QVector<QString> route;
    QString cur = to;
    while (!cur.isEmpty()) {
        route.prepend(cur);
        if (cur == from)
            break;
        cur = prev.count(cur) ? prev[cur] : QString();
    }

    if (route.isEmpty() || route.first() != from)
        return {};

    return route;
}

double FacilityGraph::routeDistance(const QVector<QString> &route) const
{
    double total = 0.0;
    for (int i = 0; i + 1 < route.size(); ++i) {
        const QString &a = route[i];
        const QString &b = route[i + 1];
        bool found = false;
        for (const auto &p : paths_) {
            if ((p.fromStationId == a && p.toStationId == b) ||
                (p.bidirectional && p.fromStationId == b &&
                 p.toStationId == a)) {
                total += edgeDistance(p);
                found = true;
                break;
            }
        }
        if (!found) {
            // Fallback: straight-line distance
            QPointF pa = station(a).position;
            QPointF pb = station(b).position;
            total += QLineF(pa, pb).length();
        }
    }
    return total;
}

// ===========================================================================
// No-go zones
// ===========================================================================

void FacilityGraph::addNoGoZone(const NoGoZone &zone)
{
    noGoZones_.append(zone);
    emit graphChanged();
}

void FacilityGraph::removeNoGoZone(int index)
{
    if (index >= 0 && index < noGoZones_.size()) {
        noGoZones_.removeAt(index);
        emit graphChanged();
    }
}

QVector<NoGoZone> FacilityGraph::noGoZones() const
{
    return noGoZones_;
}

bool FacilityGraph::isInsideNoGoZone(const QPointF &pos) const
{
    for (const auto &z : noGoZones_) {
        if (z.bounds.contains(pos))
            return true;
    }
    return false;
}

// ===========================================================================
// Nearest station
// ===========================================================================

QString FacilityGraph::findNearestStation(const QPointF &pos,
                                          FacilityStation::Type type) const
{
    QString bestId;
    double bestDist = std::numeric_limits<double>::infinity();
    for (const auto &s : stations_) {
        if (s.type != type)
            continue;
        double d = QLineF(pos, s.position).length();
        if (d < bestDist) {
            bestDist = d;
            bestId = s.id;
        }
    }
    return bestId;
}

QString FacilityGraph::findNearestStation(const QPointF &pos) const
{
    QString bestId;
    double bestDist = std::numeric_limits<double>::infinity();
    for (const auto &s : stations_) {
        double d = QLineF(pos, s.position).length();
        if (d < bestDist) {
            bestDist = d;
            bestId = s.id;
        }
    }
    return bestId;
}

// ===========================================================================
// Persistence
// ===========================================================================

QJsonObject FacilityGraph::toJson() const
{
    QJsonObject obj;

    // Stations
    QJsonArray stationsArr;
    for (const auto &s : stations_) {
        QJsonObject so;
        so[QStringLiteral("id")] = s.id;
        so[QStringLiteral("name")] = s.name;
        so[QStringLiteral("type")] = stationTypeToString(s.type);
        so[QStringLiteral("x")] = s.position.x();
        so[QStringLiteral("y")] = s.position.y();
        so[QStringLiteral("radius")] = s.radius;
        if (!s.linkedSessionId.isEmpty())
            so[QStringLiteral("linkedSessionId")] = s.linkedSessionId;
        stationsArr.append(so);
    }
    obj[QStringLiteral("stations")] = stationsArr;

    // Paths
    QJsonArray pathsArr;
    for (const auto &p : paths_) {
        QJsonObject po;
        po[QStringLiteral("from")] = p.fromStationId;
        po[QStringLiteral("to")] = p.toStationId;
        po[QStringLiteral("distance")] = p.distance;
        po[QStringLiteral("bidirectional")] = p.bidirectional;
        po[QStringLiteral("droneOnly")] = p.droneOnly;
        if (!p.waypoints.isEmpty()) {
            QJsonArray wps;
            for (const auto &wp : p.waypoints) {
                QJsonObject wpo;
                wpo[QStringLiteral("x")] = wp.x();
                wpo[QStringLiteral("y")] = wp.y();
                wps.append(wpo);
            }
            po[QStringLiteral("waypoints")] = wps;
        }
        pathsArr.append(po);
    }
    obj[QStringLiteral("paths")] = pathsArr;

    // No-go zones
    QJsonArray zonesArr;
    for (const auto &z : noGoZones_) {
        QJsonObject zo;
        zo[QStringLiteral("label")] = z.label;
        zo[QStringLiteral("x")] = z.bounds.x();
        zo[QStringLiteral("y")] = z.bounds.y();
        zo[QStringLiteral("w")] = z.bounds.width();
        zo[QStringLiteral("h")] = z.bounds.height();
        zonesArr.append(zo);
    }
    obj[QStringLiteral("noGoZones")] = zonesArr;

    return obj;
}

FacilityGraph *FacilityGraph::fromJson(const QJsonObject &obj,
                                        QObject *parent)
{
    auto *graph = new FacilityGraph(parent);
    graph->loadFromJson(obj);
    return graph;
}

void FacilityGraph::loadFromJson(const QJsonObject &obj)
{
    stations_.clear();
    paths_.clear();
    noGoZones_.clear();

    // Stations
    const auto stationsArr = obj[QStringLiteral("stations")].toArray();
    for (const auto &val : stationsArr) {
        const auto so = val.toObject();
        FacilityStation s;
        s.id = so[QStringLiteral("id")].toString();
        s.name = so[QStringLiteral("name")].toString();
        s.type = stationTypeFromString(so[QStringLiteral("type")].toString());
        s.position = QPointF(so[QStringLiteral("x")].toDouble(),
                             so[QStringLiteral("y")].toDouble());
        s.radius = so[QStringLiteral("radius")].toDouble(0.5);
        s.linkedSessionId =
            so[QStringLiteral("linkedSessionId")].toString();
        stations_.append(s);
    }

    // Paths
    const auto pathsArr = obj[QStringLiteral("paths")].toArray();
    for (const auto &val : pathsArr) {
        const auto po = val.toObject();
        FacilityPath p;
        p.fromStationId = po[QStringLiteral("from")].toString();
        p.toStationId = po[QStringLiteral("to")].toString();
        p.distance = po[QStringLiteral("distance")].toDouble();
        p.bidirectional = po[QStringLiteral("bidirectional")].toBool(true);
        p.droneOnly = po[QStringLiteral("droneOnly")].toBool(false);
        const auto wpsArr = po[QStringLiteral("waypoints")].toArray();
        for (const auto &wpVal : wpsArr) {
            const auto wpo = wpVal.toObject();
            p.waypoints.append(
                QPointF(wpo[QStringLiteral("x")].toDouble(),
                        wpo[QStringLiteral("y")].toDouble()));
        }
        paths_.append(p);
    }

    // No-go zones
    const auto zonesArr = obj[QStringLiteral("noGoZones")].toArray();
    for (const auto &val : zonesArr) {
        const auto zo = val.toObject();
        NoGoZone z;
        z.label = zo[QStringLiteral("label")].toString();
        z.bounds = QRectF(zo[QStringLiteral("x")].toDouble(),
                          zo[QStringLiteral("y")].toDouble(),
                          zo[QStringLiteral("w")].toDouble(),
                          zo[QStringLiteral("h")].toDouble());
        noGoZones_.append(z);
    }

    emit graphChanged();
}

// ===========================================================================
// Helpers
// ===========================================================================

double FacilityGraph::edgeDistance(const FacilityPath &path) const
{
    if (path.distance > 0.0)
        return path.distance;

    QPointF pFrom = station(path.fromStationId).position;
    QPointF pTo = station(path.toStationId).position;
    return QLineF(pFrom, pTo).length();
}

QString FacilityGraph::stationTypeToString(FacilityStation::Type t)
{
    switch (t) {
    case FacilityStation::Type::Machine:      return QStringLiteral("Machine");
    case FacilityStation::Type::Storage:      return QStringLiteral("Storage");
    case FacilityStation::Type::Inspection:   return QStringLiteral("Inspection");
    case FacilityStation::Type::ChargingDock: return QStringLiteral("ChargingDock");
    case FacilityStation::Type::LoadingZone:  return QStringLiteral("LoadingZone");
    }
    return QStringLiteral("Machine");
}

FacilityStation::Type FacilityGraph::stationTypeFromString(const QString &s)
{
    if (s == QStringLiteral("Storage"))      return FacilityStation::Type::Storage;
    if (s == QStringLiteral("Inspection"))   return FacilityStation::Type::Inspection;
    if (s == QStringLiteral("ChargingDock")) return FacilityStation::Type::ChargingDock;
    if (s == QStringLiteral("LoadingZone"))  return FacilityStation::Type::LoadingZone;
    return FacilityStation::Type::Machine;
}

} // namespace laserapp
