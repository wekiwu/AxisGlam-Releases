// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QImage>
#include <QRect>
#include <QString>
#include <QByteArray>
#include <QVector>

namespace laserapp::cloud_ai {

struct ImageResult {
    QImage image;
    QString error;
    bool usedCloud = false;
};

struct SessionInfo {
    bool authenticated = false;
    QString tier;
    int totalEnergy = 0;
    QString error;
};

struct CloudProjectInfo {
    QString projectId;
    QString name;
    QString thumbnailUrl;
    QString createdAt;
    qint64 bytes = 0;
};

struct CloudProjectListResult {
    QVector<CloudProjectInfo> projects;
    QString error;
};

struct CloudProjectDataResult {
    QByteArray data;
    QString projectId;
    QString error;
};

struct OcrBlock {
    QString text;
    QRect bounds;
};

struct OcrResult {
    QString fullText;
    QVector<OcrBlock> blocks;
    QString error;
    bool usedCloud = false;
};

struct SvgResult {
    QString svg;
    QString error;
    bool usedCloud = false;
};

struct SmartCropParams {
    int width = 1024;
    int height = 1024;
    QString gravity = QStringLiteral("auto");
};

ImageResult removeBackground(const QImage &sourceImage);
ImageResult enhanceImage(const QImage &sourceImage);
ImageResult generateImageFromPrompt(const QString &prompt);
ImageResult smartCrop(const QImage &sourceImage, const SmartCropParams &params = {});
OcrResult extractText(const QImage &sourceImage);
SvgResult generateSvg(const QString &prompt);
SvgResult editSvg(const QString &svgCode, const QString &instruction);
SvgResult styleSvg(const QString &svgCode, const QString &style);
SessionInfo fetchSessionInfo();
bool saveProject(const QString &name, const QByteArray &projectData, QString *errorOut = nullptr);
CloudProjectListResult listProjects();
CloudProjectDataResult loadProject(const QString &projectId);
bool renameProject(const QString &projectId, const QString &newName, QString *errorOut = nullptr);
bool duplicateProject(const QString &projectId, const QString &newName, QString *errorOut = nullptr);
bool deleteProject(const QString &projectId, QString *errorOut = nullptr);

} // namespace laserapp::cloud_ai
