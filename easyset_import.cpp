// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "easyset_import.h"
#include "easyset_crypto.h"
#include "profiles_manager.h"
#include "main_helpers.h"
#include <QMessageBox>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QSet>
#include <QJsonParseError>
#include <QtMath>

int easySetTryImportMaterialParaIntoLibrary(QWidget *parent, int materialParaId) {
    QString error;
    const QByteArray body = easySetFetchMaterialParaTreeEncrypted(materialParaId, &error);
    if (body.isEmpty()) {
        QMessageBox::warning(parent, "EasySet Import", error.isEmpty() ? QStringLiteral("Failed to fetch data") : error);
        return 0;
    }

    QByteArray plainJson;
    if (!easySetDecryptResponseToJsonBytes(body, &plainJson, &error)) {
        QMessageBox::warning(parent, "EasySet Import", error.isEmpty() ? QStringLiteral("Failed to decrypt data") : error);
        return 0;
    }

    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(plainJson, &pe);
    if (pe.error != QJsonParseError::NoError || !doc.isObject()) {
        QMessageBox::warning(parent, "EasySet Import", QStringLiteral("Decrypted data was not valid JSON"));
        return 0;
    }
    const QJsonObject root = doc.object();
    const QJsonObject materialInfo = root.value(QStringLiteral("materialInfo")).toObject();
    const QString materialName = easySetSafeNamePart(materialInfo.value(QStringLiteral("name")).toString());
    const double thicknessMm = materialInfo.value(QStringLiteral("thickness")).toDouble(0.0);
    const QString deviceModeCode = easySetPreferredDeviceModeCode();

    QSet<QString> usedNames;
    for (const auto &m : ProfilesManager::instance().materials()) usedNames.insert(m.name);

    int imported = 0;
    int skipped = 0;

    std::function<void(const QJsonArray &)> visit;
    visit = [&](const QJsonArray &nodes) {
        for (const auto &nv : nodes) {
            if (!nv.isObject()) continue;
            const QJsonObject n = nv.toObject();
            const QJsonArray machineParas = n.value(QStringLiteral("machineParas")).toArray();
            for (const auto &mpv : machineParas) {
                if (!mpv.isObject()) continue;
                const QJsonObject mp = mpv.toObject();
                const QJsonObject deviceMode = mp.value(QStringLiteral("deviceMode")).toObject();
                if (deviceMode.value(QStringLiteral("code")).toString() != deviceModeCode) {
                    continue;
                }

                double speedMmPerSec = mp.value(QStringLiteral("speed")).toDouble(0.0);
                double powerPct = mp.value(QStringLiteral("power")).toDouble(0.0);
                bool haveParams = (speedMmPerSec > 0.0 && powerPct > 0.0);

                const QJsonObject pm = mp.value(QStringLiteral("paraMatrix")).toObject();
                if (!pm.isEmpty()) {
                    const QString xType = pm.value(QStringLiteral("xType")).toString();
                    const QString yType = pm.value(QStringLiteral("yType")).toString();
                    const double xMin = pm.value(QStringLiteral("xMinVal")).toDouble(0.0);
                    const double xMax = pm.value(QStringLiteral("xMaxVal")).toDouble(0.0);
                    const double yMin = pm.value(QStringLiteral("yMinVal")).toDouble(0.0);
                    const double yMax = pm.value(QStringLiteral("yMaxVal")).toDouble(0.0);
                    if (xType == QStringLiteral("power") && yType == QStringLiteral("speed")) {
                        powerPct = (xMin + xMax) * 0.5;
                        speedMmPerSec = (yMin + yMax) * 0.5;
                        haveParams = (powerPct > 0.0 && speedMmPerSec > 0.0);
                    } else if (xType == QStringLiteral("speed") && yType == QStringLiteral("power")) {
                        speedMmPerSec = (xMin + xMax) * 0.5;
                        powerPct = (yMin + yMax) * 0.5;
                        haveParams = (powerPct > 0.0 && speedMmPerSec > 0.0);
                    }
                }

                if (!haveParams) {
                    skipped++;
                    continue;
                }

                const QJsonObject processingType = mp.value(QStringLiteral("processingType")).toObject();
                const QJsonObject processingMode = mp.value(QStringLiteral("processingMode")).toObject();
                const QJsonObject laserPower = mp.value(QStringLiteral("laserPower")).toObject();
                const int laserWatts = easySetLaserWattsFromLaserPower(laserPower);
                const MachineSurfaceMode surfaceMode = easySetSurfaceModeFromProcessingMode(processingMode);

                QString profileName = materialName;
                if (profileName.isEmpty()) {
                    profileName = QStringLiteral("EasySet Material %1").arg(materialParaId);
                }
                const QString typeName = easySetSafeNamePart(processingType.value(QStringLiteral("name")).toString());
                const QString powerName = easySetSafeNamePart(laserPower.value(QStringLiteral("name")).toString());
                const QString modeName = easySetSafeNamePart(processingMode.value(QStringLiteral("name")).toString());
                if (!typeName.isEmpty()) profileName += QStringLiteral(" - %1").arg(typeName);
                if (!powerName.isEmpty()) profileName += QStringLiteral(" - %1").arg(powerName);
                if (!modeName.isEmpty()) profileName += QStringLiteral(" - %1").arg(modeName);

                ProfilesManager::MaterialProfile mat;
                mat.name = easySetMakeUniqueMaterialName(profileName, &usedNames);
                mat.thicknessMm = thicknessMm;
                mat.speedMmPerMin = speedMmPerSec * 60.0;
                mat.powerPercent = qBound(0, (int)std::lround(powerPct), 100);
                mat.extras = QJsonObject{
                    {QStringLiteral("source"), QStringLiteral("xtool_easyset")},
                    {QStringLiteral("materialName"), materialName},
                    {QStringLiteral("materialParaId"), materialParaId},
                    {QStringLiteral("deviceMode"), deviceMode},
                    {QStringLiteral("processingType"), processingType},
                    {QStringLiteral("processingMode"), processingMode},
                    {QStringLiteral("laserPower"), laserPower},
                    {QStringLiteral("paraMatrix"), pm}
                };
                if (laserWatts > 0) {
                    mat.extras.insert(QStringLiteral("laserWatts"), laserWatts);
                }
                mat.extras.insert(QStringLiteral("surfaceMode"), machineSurfaceModeToInt(surfaceMode));

                if (ProfilesManager::instance().addMaterial(mat)) {
                    imported++;
                } else {
                    skipped++;
                }
            }

            const QJsonArray children = n.value(QStringLiteral("children")).toArray();
            if (!children.isEmpty()) {
                visit(children);
            }
        }
    };

    visit(root.value(QStringLiteral("paras")).toArray());

    if (imported > 0) {
        QMessageBox::information(
            parent,
            "EasySet Import",
            QStringLiteral("Imported %1 materials (%2 skipped).\n\nNote: EasySet often provides ranges (a test matrix). LaserApp imports the midpoint as a default.")
                .arg(imported)
                .arg(skipped));
    } else {
        QMessageBox::warning(parent,
            "EasySet Import",
            QStringLiteral("No usable presets found for device mode %1.").arg(deviceModeCode));
    }

    return imported;
}
