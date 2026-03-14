// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QJsonObject>
#include <QObject>
#include <QPointF>
#include <QRectF>
#include <QString>
#include <QVector>

namespace laserapp {

// ---------------------------------------------------------------------------
// FacilityStation — a node in the facility graph
// ---------------------------------------------------------------------------

struct FacilityStation {
    QString id;              // UUID
    QString name;            // "Machine A", "Storage Bay 3"
    enum class Type { Machine, Storage, Inspection, ChargingDock, LoadingZone };
    Type type = Type::Machine;
    QPointF position;        // Facility coords in meters
    double radius = 0.5;     // Approach radius (meters)
    QString linkedSessionId; // For Machine type: MachineSession::id()
};

// ---------------------------------------------------------------------------
// FacilityPath — an edge connecting two stations
// ---------------------------------------------------------------------------

struct FacilityPath {
    QString fromStationId;
    QString toStationId;
    double distance = 0.0;   // meters, 0 = auto-calculate from positions
    bool bidirectional = true;
    bool droneOnly = false;  // e.g. over obstacles
    QVector<QPointF> waypoints; // Optional intermediate points
};

// ---------------------------------------------------------------------------
// NoGoZone — a rectangular area where units must not enter
// ---------------------------------------------------------------------------

struct NoGoZone {
    QString label;
    QRectF bounds;           // meters
};

// ---------------------------------------------------------------------------
// FacilityGraph — the workshop/factory floor layout as a graph
// ---------------------------------------------------------------------------

class FacilityGraph : public QObject {
    Q_OBJECT
public:
    explicit FacilityGraph(QObject *parent = nullptr);

    // Station CRUD
    void addStation(const FacilityStation &station);
    void removeStation(const QString &id);
    void updateStation(const QString &id, const FacilityStation &station);
    FacilityStation station(const QString &id) const;
    QVector<FacilityStation> stations() const;
    int stationCount() const;

    // Path CRUD
    void addPath(const FacilityPath &path);
    void removePath(const QString &from, const QString &to);
    QVector<FacilityPath> paths() const;
    QVector<FacilityPath> pathsFrom(const QString &stationId) const;

    // Pathfinding (Dijkstra)
    QVector<QString> shortestRoute(const QString &from, const QString &to,
                                    bool droneCapable = false) const;
    double routeDistance(const QVector<QString> &route) const;

    // No-go zones
    void addNoGoZone(const NoGoZone &zone);
    void removeNoGoZone(int index);
    QVector<NoGoZone> noGoZones() const;
    bool isInsideNoGoZone(const QPointF &pos) const;

    // Find nearest station of a type
    QString findNearestStation(const QPointF &pos,
                               FacilityStation::Type type) const;
    // Find nearest station of any type
    QString findNearestStation(const QPointF &pos) const;

    // Persistence
    QJsonObject toJson() const;
    static FacilityGraph *fromJson(const QJsonObject &obj,
                                    QObject *parent = nullptr);
    void loadFromJson(const QJsonObject &obj);

signals:
    void graphChanged();

private:
    QVector<FacilityStation> stations_;
    QVector<FacilityPath> paths_;
    QVector<NoGoZone> noGoZones_;

    double edgeDistance(const FacilityPath &path) const;
    static FacilityStation::Type stationTypeFromString(const QString &s);

public:
    static QString stationTypeToString(FacilityStation::Type t);
};

} // namespace laserapp
