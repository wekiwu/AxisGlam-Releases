// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QImage>
#include <QPointF>
#include <QRect>
#include <QTransform>
#include <QVector>
#include <QJsonObject>
#include <QSet>
#include <QString>
#include "profiles_manager.h"

// Machine surface mode enumeration
enum class MachineSurfaceMode {
	Flat = 0,
	Extension = 1,
	Rotary = 2,
};

// Conversion functions for MachineSurfaceMode
MachineSurfaceMode machineSurfaceModeFromInt(int v);
int machineSurfaceModeToInt(MachineSurfaceMode m);

// Detected fiducial structure
struct LaserAppDetectedFiducial {
	QPointF centerPx;
	int area = 0;
	QRect bbox;
	double score = 0.0;
};

// Parse first positive integer from a string
int parseFirstPositiveInt(const QString &s);

// Detect dark blob fiducials in an image
QVector<LaserAppDetectedFiducial> detectDarkBlobFiducials(const QImage &src, int maxCount, QString *debugOut = nullptr);

// Sort points by top-left order (by y, then x)
QVector<QPointF> sortPointsTopLeft(const QVector<QPointF> &in);

// Solve linear system using Gaussian elimination
bool solveLinearSystemGaussian(QVector<QVector<double>> A, QVector<double> b, QVector<double> &xOut);

// Compute image-to-scene transform from point correspondences
bool computeImageToSceneTransform(const QVector<QPointF> &imagePtsIn, const QVector<QPointF> &scenePtsIn, QTransform &out, QString *errorOut = nullptr);

// EasySet helper: extract laser watts from laserPower JSON object
int easySetLaserWattsFromLaserPower(const QJsonObject &laserPower);

// EasySet helper: determine surface mode from processingMode JSON object
MachineSurfaceMode easySetSurfaceModeFromProcessingMode(const QJsonObject &processingMode);

// EasySet operation kind enumeration
enum class EasySetOpKind {
	Cut,
	Engrave,
	Score,
	Unknown,
};

// EasySet helper: determine operation kind from processingType JSON object
EasySetOpKind easySetOpKindFromProcessingType(const QJsonObject &processingType);

// EasySet helper: check if material profile matches machine filters
bool easySetMatchesMachineProfileFilters(const ProfilesManager::MaterialProfile &m,
										 int machineWatts,
										 MachineSurfaceMode surfaceMode,
										 QString deviceModeCode);

// EasySet helper: clean up string for use in material names
QString easySetSafeNamePart(const QString &s);

// EasySet helper: make unique material name avoiding duplicates
QString easySetMakeUniqueMaterialName(const QString &baseName, QSet<QString> *usedNames);
