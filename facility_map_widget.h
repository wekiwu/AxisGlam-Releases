// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QPair>
#include <QPointF>
#include <QString>
#include <QVector>
#include <QWidget>

namespace laserapp {

class FacilityGraph;
struct TransportUnitInfo;

// ---------------------------------------------------------------------------
// FacilityMapWidget — 2D overhead view of the facility layout
// ---------------------------------------------------------------------------

class FacilityMapWidget : public QWidget {
    Q_OBJECT
public:
    explicit FacilityMapWidget(QWidget *parent = nullptr);

    void setFacilityGraph(FacilityGraph *graph);
    void setTransportUnits(const QVector<TransportUnitInfo> &units);

    // View control
    void setScale(double pixelsPerMeter);
    double scale() const;
    void centerOnStation(const QString &stationId);

    // Editing
    void setEditMode(bool editing);
    bool isEditMode() const;

    // Task visualization
    void setActiveTaskRoutes(
        const QVector<QPair<QString, QString>> &srcDstPairs);

signals:
    void stationClicked(const QString &stationId);
    void stationDoubleClicked(const QString &stationId);
    void stationMoved(const QString &stationId, QPointF newPosition);
    void emptyAreaClicked(QPointF facilityPos);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;

private:
    QPointF facilityToWidget(const QPointF &facilityPos) const;
    QPointF widgetToFacility(const QPointF &widgetPos) const;
    QString hitTestStation(const QPointF &widgetPos) const;

    FacilityGraph *graph_ = nullptr;
    QVector<TransportUnitInfo> units_;
    QVector<QPair<QString, QString>> activeRoutes_;

    double scale_ = 40.0;  // pixels per meter
    QPointF offset_;        // pan offset in pixels

    bool editMode_ = false;
    bool dragging_ = false;
    QString dragStationId_;
    QPointF dragStartPos_;

    bool panning_ = false;
    QPointF panStartPos_;
    QPointF panStartOffset_;
};

} // namespace laserapp
