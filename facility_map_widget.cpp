// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "facility_map_widget.h"
#include "facility_graph.h"
#include "transport_manager.h"

#include <QLineF>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QWheelEvent>

#include <cmath>

namespace laserapp {

// ===========================================================================
// Color helpers
// ===========================================================================

static QColor stationColor(FacilityStation::Type type)
{
    switch (type) {
    case FacilityStation::Type::Machine:      return QColor(60, 130, 240);
    case FacilityStation::Type::Storage:      return QColor(230, 150, 40);
    case FacilityStation::Type::Inspection:   return QColor(60, 190, 80);
    case FacilityStation::Type::ChargingDock: return QColor(230, 210, 50);
    case FacilityStation::Type::LoadingZone:  return QColor(160, 80, 200);
    }
    return QColor(128, 128, 128);
}

static QColor unitColor(TransportUnitInfo::Type type)
{
    switch (type) {
    case TransportUnitInfo::Type::WheeledRobot: return QColor(0, 220, 220);
    case TransportUnitInfo::Type::Drone:        return QColor(220, 60, 220);
    }
    return QColor(180, 180, 180);
}

// ===========================================================================
// Construction
// ===========================================================================

FacilityMapWidget::FacilityMapWidget(QWidget *parent)
    : QWidget(parent)
{
    setMinimumSize(200, 200);
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);

    // Center the view initially
    offset_ = QPointF(width() / 2.0, height() / 2.0);
}

// ===========================================================================
// Public API
// ===========================================================================

void FacilityMapWidget::setFacilityGraph(FacilityGraph *graph)
{
    if (graph_ == graph)
        return;
    if (graph_)
        disconnect(graph_, nullptr, this, nullptr);
    graph_ = graph;
    if (graph_)
        connect(graph_, &FacilityGraph::graphChanged, this,
                QOverload<>::of(&QWidget::update));
    update();
}

void FacilityMapWidget::setTransportUnits(
    const QVector<TransportUnitInfo> &units)
{
    units_ = units;
    update();
}

void FacilityMapWidget::setScale(double pixelsPerMeter)
{
    scale_ = qBound(5.0, pixelsPerMeter, 500.0);
    update();
}

double FacilityMapWidget::scale() const
{
    return scale_;
}

void FacilityMapWidget::centerOnStation(const QString &stationId)
{
    if (!graph_)
        return;
    const auto s = graph_->station(stationId);
    if (s.id.isEmpty())
        return;
    QPointF widgetCenter(width() / 2.0, height() / 2.0);
    offset_ = widgetCenter - QPointF(s.position.x() * scale_,
                                     s.position.y() * scale_);
    update();
}

void FacilityMapWidget::setEditMode(bool editing)
{
    editMode_ = editing;
    setCursor(editing ? Qt::CrossCursor : Qt::ArrowCursor);
    update();
}

bool FacilityMapWidget::isEditMode() const
{
    return editMode_;
}

void FacilityMapWidget::setActiveTaskRoutes(
    const QVector<QPair<QString, QString>> &srcDstPairs)
{
    activeRoutes_ = srcDstPairs;
    update();
}

// ===========================================================================
// Coordinate transforms
// ===========================================================================

QPointF FacilityMapWidget::facilityToWidget(const QPointF &fp) const
{
    return QPointF(fp.x() * scale_ + offset_.x(),
                   fp.y() * scale_ + offset_.y());
}

QPointF FacilityMapWidget::widgetToFacility(const QPointF &wp) const
{
    return QPointF((wp.x() - offset_.x()) / scale_,
                   (wp.y() - offset_.y()) / scale_);
}

QString FacilityMapWidget::hitTestStation(const QPointF &widgetPos) const
{
    if (!graph_)
        return {};
    const auto stations = graph_->stations();
    for (const auto &s : stations) {
        QPointF sw = facilityToWidget(s.position);
        double hitRadius = qMax(s.radius * scale_, 8.0);
        if (QLineF(sw, widgetPos).length() <= hitRadius)
            return s.id;
    }
    return {};
}

// ===========================================================================
// Paint
// ===========================================================================

void FacilityMapWidget::paintEvent(QPaintEvent * /*event*/)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);

    // 1. Background
    p.fillRect(rect(), QColor(40, 40, 45));

    // 2. Grid (1 meter spacing)
    {
        p.setPen(QPen(QColor(60, 60, 65), 1));
        QPointF topLeft = widgetToFacility(QPointF(0, 0));
        QPointF botRight = widgetToFacility(
            QPointF(width(), height()));
        double xMin = std::floor(topLeft.x());
        double xMax = std::ceil(botRight.x());
        double yMin = std::floor(topLeft.y());
        double yMax = std::ceil(botRight.y());
        for (double x = xMin; x <= xMax; x += 1.0) {
            QPointF a = facilityToWidget(QPointF(x, yMin));
            QPointF b = facilityToWidget(QPointF(x, yMax));
            p.drawLine(a, b);
        }
        for (double y = yMin; y <= yMax; y += 1.0) {
            QPointF a = facilityToWidget(QPointF(xMin, y));
            QPointF b = facilityToWidget(QPointF(xMax, y));
            p.drawLine(a, b);
        }
    }

    if (!graph_)
        return;

    // 3. No-go zones
    {
        p.setBrush(QColor(200, 40, 40, 60));
        p.setPen(QPen(QColor(200, 40, 40, 120), 1, Qt::DashLine));
        for (const auto &z : graph_->noGoZones()) {
            QPointF tl = facilityToWidget(z.bounds.topLeft());
            QPointF br = facilityToWidget(z.bounds.bottomRight());
            QRectF r(tl, br);
            p.drawRect(r);
            p.setPen(QColor(200, 80, 80));
            p.drawText(r, Qt::AlignCenter, z.label);
            p.setPen(QPen(QColor(200, 40, 40, 120), 1, Qt::DashLine));
        }
    }

    // 4. Paths (edges)
    {
        for (const auto &fp : graph_->paths()) {
            QPointF from = facilityToWidget(
                graph_->station(fp.fromStationId).position);
            QPointF to = facilityToWidget(
                graph_->station(fp.toStationId).position);

            QPen pen(QColor(120, 120, 130), 1.5);
            if (fp.droneOnly)
                pen.setStyle(Qt::DashLine);
            p.setPen(pen);
            p.drawLine(from, to);

            // Draw waypoints
            if (!fp.waypoints.isEmpty()) {
                p.setPen(QPen(QColor(120, 120, 130, 100), 1));
                QPointF prev = from;
                for (const auto &wp : fp.waypoints) {
                    QPointF ww = facilityToWidget(wp);
                    p.drawLine(prev, ww);
                    prev = ww;
                }
                p.drawLine(prev, to);
            }
        }
    }

    // 5. Active task routes (animated green)
    {
        QPen routePen(QColor(50, 220, 80), 2.5, Qt::DashDotLine);
        p.setPen(routePen);
        for (const auto &pair : activeRoutes_) {
            const auto route =
                graph_->shortestRoute(pair.first, pair.second);
            for (int i = 0; i + 1 < route.size(); ++i) {
                QPointF a = facilityToWidget(
                    graph_->station(route[i]).position);
                QPointF b = facilityToWidget(
                    graph_->station(route[i + 1]).position);
                p.drawLine(a, b);
            }
        }
    }

    // 6. Stations
    {
        QFont nameFont = font();
        nameFont.setPointSize(8);
        p.setFont(nameFont);

        for (const auto &s : graph_->stations()) {
            QPointF center = facilityToWidget(s.position);
            double r = qMax(s.radius * scale_, 6.0);

            // Filled circle
            QColor col = stationColor(s.type);
            p.setBrush(col);
            p.setPen(QPen(col.lighter(140), 1.5));
            p.drawEllipse(center, r, r);

            // Station name below
            p.setPen(QColor(210, 210, 210));
            QRectF textRect(center.x() - 50, center.y() + r + 2, 100, 16);
            p.drawText(textRect, Qt::AlignHCenter | Qt::AlignTop, s.name);
        }
    }

    // 7. Transport units
    {
        QFont unitFont = font();
        unitFont.setPointSize(7);
        p.setFont(unitFont);

        for (const auto &u : units_) {
            QPointF center = facilityToWidget(u.position);
            QColor col = unitColor(u.type);

            // Draw triangle pointing in heading direction
            double sz = 8.0;
            double rad = qDegreesToRadians(u.heading);
            QPointF tip(center.x() + sz * std::cos(rad),
                        center.y() + sz * std::sin(rad));
            QPointF left(
                center.x() + sz * 0.6 * std::cos(rad + 2.4),
                center.y() + sz * 0.6 * std::sin(rad + 2.4));
            QPointF right(
                center.x() + sz * 0.6 * std::cos(rad - 2.4),
                center.y() + sz * 0.6 * std::sin(rad - 2.4));

            QPainterPath tri;
            tri.moveTo(tip);
            tri.lineTo(left);
            tri.lineTo(right);
            tri.closeSubpath();

            p.setBrush(col);
            p.setPen(QPen(col.lighter(150), 1));
            p.drawPath(tri);

            // Unit name above
            p.setPen(col);
            QRectF nameRect(center.x() - 40, center.y() - sz - 14, 80, 14);
            p.drawText(nameRect, Qt::AlignHCenter | Qt::AlignBottom,
                       u.name);

            // Battery bar below
            if (u.batteryPercent >= 0) {
                double barW = 24.0;
                double barH = 4.0;
                double barX = center.x() - barW / 2.0;
                double barY = center.y() + sz + 4;
                p.setPen(Qt::NoPen);
                p.setBrush(QColor(60, 60, 65));
                p.drawRect(QRectF(barX, barY, barW, barH));
                QColor batCol = u.batteryPercent > 30
                                    ? QColor(60, 200, 80)
                                    : QColor(220, 60, 40);
                p.setBrush(batCol);
                p.drawRect(QRectF(barX, barY,
                                  barW * u.batteryPercent / 100.0, barH));
            }
        }
    }

    // Edit mode indicator
    if (editMode_) {
        p.setPen(QColor(255, 200, 50));
        p.drawText(10, 20, QStringLiteral("EDIT MODE"));
    }
}

// ===========================================================================
// Mouse events
// ===========================================================================

void FacilityMapWidget::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::RightButton) {
        panning_ = true;
        panStartPos_ = event->position();
        panStartOffset_ = offset_;
        setCursor(Qt::ClosedHandCursor);
        return;
    }

    if (event->button() == Qt::LeftButton) {
        QString hitId = hitTestStation(event->position());
        if (!hitId.isEmpty()) {
            if (editMode_) {
                dragging_ = true;
                dragStationId_ = hitId;
                dragStartPos_ = event->position();
            }
            emit stationClicked(hitId);
        } else {
            emit emptyAreaClicked(widgetToFacility(event->position()));
        }
    }
}

void FacilityMapWidget::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        QString hitId = hitTestStation(event->position());
        if (!hitId.isEmpty())
            emit stationDoubleClicked(hitId);
    }
}

void FacilityMapWidget::mouseMoveEvent(QMouseEvent *event)
{
    if (panning_) {
        QPointF delta = event->position() - panStartPos_;
        offset_ = panStartOffset_ + delta;
        update();
        return;
    }

    if (dragging_ && editMode_ && !dragStationId_.isEmpty()) {
        QPointF newFacilityPos = widgetToFacility(event->position());
        auto s = graph_->station(dragStationId_);
        s.position = newFacilityPos;
        graph_->updateStation(dragStationId_, s);
        update();
    }
}

void FacilityMapWidget::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::RightButton && panning_) {
        panning_ = false;
        setCursor(editMode_ ? Qt::CrossCursor : Qt::ArrowCursor);
        return;
    }

    if (event->button() == Qt::LeftButton && dragging_) {
        dragging_ = false;
        if (!dragStationId_.isEmpty()) {
            QPointF finalPos = widgetToFacility(event->position());
            emit stationMoved(dragStationId_, finalPos);
            dragStationId_.clear();
        }
    }
}

void FacilityMapWidget::wheelEvent(QWheelEvent *event)
{
    double factor = event->angleDelta().y() > 0 ? 1.15 : 1.0 / 1.15;

    // Zoom around the mouse position
    QPointF mousePos = event->position();
    QPointF facilityPos = widgetToFacility(mousePos);

    scale_ = qBound(5.0, scale_ * factor, 500.0);

    // Adjust offset so the point under the mouse stays fixed
    offset_ = mousePos - QPointF(facilityPos.x() * scale_,
                                 facilityPos.y() * scale_);
    update();
}

} // namespace laserapp
