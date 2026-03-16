// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QImage>
#include <QObject>
#include <QString>

class QLabel;

namespace laserapp {

/// Abstract interface shared by all photogrammetry capture sources:
///   LocalWebcam     — USB/built-in via Qt Multimedia (MultiCameraSession)
///   NetworkCamera   — Android, iPhone, ESP32-CAM, WiFi DSLR, IP cam (HTTP/WS)
///   LaserScanner    — Structured-light depth scanner (laser + Arduino)
///   DepthSensor     — Intel RealSense, Azure Kinect, LiDAR
///
/// Coverage fields (assignedAzimuthDeg / assignedElevDeg) are written by
/// ScanOrchestrator::assignNextPositions() before each burst.
class CaptureSource : public QObject
{
    Q_OBJECT
public:
    enum class Type {
        LocalWebcam,   ///< Qt Multimedia USB/built-in
        NetworkCamera, ///< HTTP MJPEG, snapshot, or WebSocket (Android companion, IP cam)
        LaserScanner,  ///< Structured-light (camera + Arduino laser projector)
        DepthSensor,   ///< Time-of-flight, stereo, LiDAR
    };
    Q_ENUM(Type)

    explicit CaptureSource(QObject *parent = nullptr) : QObject(parent) {}
    ~CaptureSource() override = default;

    virtual Type    type()        const = 0;
    virtual QString displayName() const = 0;
    virtual QString identifier()  const = 0;   ///< device ID or URL
    virtual bool    isRunning()   const = 0;
    virtual float   fovDeg()      const { return 0.0f; }
    virtual bool    hasDepth()    const { return false; }

    virtual void   start()  = 0;
    virtual void   stop()   = 0;
    virtual QImage latestFrame()    const = 0;
    virtual QImage latestDepthMap() const { return {}; }
    virtual void   setPreviewWidget(QLabel *label) = 0;

    float assignedAzimuthDeg = 0.0f;  ///< set by ScanOrchestrator before each burst
    float assignedElevDeg    = 0.0f;

signals:
    void stateChanged(bool running);
    void frameReady(const QImage &frame);
    void errorOccurred(const QString &message);
};

} // namespace laserapp
