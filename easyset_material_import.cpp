// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "easyset_material_import.h"
#include "easyset_helpers.h"
#include "profiles_manager.h"
#include <QMessageBox>
#include <QJsonArray>
#include <QJsonObject>
#include <QSet>
#include <functional>

int easySetTryImportMaterialParaIntoLibrary(QWidget *parent, int materialParaId) {

QString error;

const QByteArray body = easySetFetchMaterialParaTreeEncrypted(materialParaId, &error);

if (body.isEmpty()) {

ing(parent, "EasySet Import", error.isEmpty() ? QStringLiteral("Failed to fetch data") : error);

 0;

}



QByteArray plainJson;

if (!easySetDecryptResponseToJsonBytes(body, &plainJson, &error)) {

ing(parent, "EasySet Import", error.isEmpty() ? QStringLiteral("Failed to decrypt data") : error);

 0;

}



QString materialNameRaw;

double thicknessMm = 0.0;

QJsonArray paras;

if (!easySetParseMaterialJson(plainJson, &materialNameRaw, &thicknessMm, &paras, &error)) {

ing(parent, "EasySet Import", error.isEmpty() ? QStringLiteral("Decrypted data was not valid JSON") : error);

 0;

}

const QString materialName = easySetSafeNamePart(materialNameRaw);

const QString deviceModeCode = easySetPreferredDeviceModeCode();



QSet<QString> usedNames;

for (const auto &m : ProfilesManager::instance().materials()) usedNames.insert(m.name);



int imported = 0;

int skipped = 0;



std::function<void(const QJsonArray &)> visit;

visit = [&](const QJsonArray &nodes) {

st auto &nv : nodes) {

v.isObject()) continue;

st QJsonObject n = nv.toObject();

st QJsonArray machineParas = n.value(QStringLiteral("machineParas")).toArray();

st auto &mpv : machineParas) {

tinue;

st QJsonObject mp = mpv.toObject();

st QJsonObject deviceMode = mp.value(QStringLiteral("deviceMode")).toObject();

StringLiteral("code")).toString() != deviceModeCode) {

tinue;

mp.value(QStringLiteral("speed")).toDouble(0.0);

mp.value(QStringLiteral("power")).toDouble(0.0);

(speedMmPerSec > 0.0 && powerPct > 0.0);



st QJsonObject pm = mp.value(QStringLiteral("paraMatrix")).toObject();

{

st QString xType = pm.value(QStringLiteral("xType")).toString();

st QString yType = pm.value(QStringLiteral("yType")).toString();

st double xMin = pm.value(QStringLiteral("xMinVal")).toDouble(0.0);

st double xMax = pm.value(QStringLiteral("xMaxVal")).toDouble(0.0);

st double yMin = pm.value(QStringLiteral("yMinVal")).toDouble(0.0);

st double yMax = pm.value(QStringLiteral("yMaxVal")).toDouble(0.0);

== QStringLiteral("power") && yType == QStringLiteral("speed")) {

 + xMax) * 0.5;

Min + yMax) * 0.5;

> 0.0 && speedMmPerSec > 0.0);

(xType == QStringLiteral("speed") && yType == QStringLiteral("power")) {

 + xMax) * 0.5;

Min + yMax) * 0.5;

> 0.0 && speedMmPerSec > 0.0);

tinue;

st QJsonObject processingType = mp.value(QStringLiteral("processingType")).toObject();

st QJsonObject processingMode = mp.value(QStringLiteral("processingMode")).toObject();

st QJsonObject laserPower = mp.value(QStringLiteral("laserPower")).toObject();

st int laserWatts = easySetLaserWattsFromLaserPower(laserPower);

st MachineSurfaceMode surfaceMode = easySetSurfaceModeFromProcessingMode(processingMode);

st QString typeName = easySetSafeNamePart(processingType.value(QStringLiteral("name")).toString());



g finalName = materialName;

ame.isEmpty()) {

alName += QStringLiteral(" (") + typeName + QStringLiteral(")");

essMm > 0.0) {

alName += QStringLiteral(" ") + QString::number(thicknessMm, 'f', 1) + QStringLiteral("mm");

ames.contains(finalName)) {

t counter = 2;

g candidate;

didate = finalName + QStringLiteral(" #") + QString::number(counter++);

ames.contains(candidate));

alName = candidate;

ames.insert(finalName);



ame = finalName;

t = powerPct;

= laserWatts;



ager::instance().addMaterial(preset);



st QJsonArray children = n.value(QStringLiteral("children")).toArray();

.isEmpty()) {

);

0) {

formation(

t,

StringLiteral("Imported %1 materials (%2 skipped).\n\nNote: EasySet often provides ranges (a test matrix). AxisGlam imports the midpoint as a default.")

MessageBox::warning(parent,

StringLiteral("No usable presets found for device mode %1.").arg(deviceModeCode));

}



return imported;

}
