// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

// pbr_material_profile.cpp

#include "pbr_material_profile.h"

#include <QJsonValue>

namespace laserapp {

namespace {
constexpr const char *kPbrKey = "pbrMaterial";
constexpr const char *kSchemaKey = "schemaVersion";
constexpr const char *kAssetIdKey = "assetId";
constexpr const char *kMaterialTypeKey = "materialType";
constexpr const char *kSourceKey = "source";
constexpr const char *kPhysicalSizeKey = "physicalSizeMm";
constexpr const char *kResolutionKey = "resolution";
constexpr const char *kTexturesKey = "textures";
constexpr const char *kColorKey = "color";
constexpr const char *kNormalKey = "normal";
constexpr const char *kRoughnessKey = "roughness";
constexpr const char *kDisplacementKey = "displacement";
} // namespace

bool PBRMaterialProfile::hasPBRData(const ProfilesManager::MaterialProfile &profile) {
	const QJsonObject pbrObj = extractPBRObject(profile);
	return validatePBRJson(pbrObj);
}

QString PBRMaterialProfile::getPBRAssetId(const ProfilesManager::MaterialProfile &profile) {
	const QJsonObject pbrObj = extractPBRObject(profile);
	return readPBRString(pbrObj, kAssetIdKey);
}

QString PBRMaterialProfile::getPBRMaterialType(const ProfilesManager::MaterialProfile &profile) {
	const QJsonObject pbrObj = extractPBRObject(profile);
	return readPBRString(pbrObj, kMaterialTypeKey);
}

QString PBRMaterialProfile::getPBRSource(const ProfilesManager::MaterialProfile &profile) {
	const QJsonObject pbrObj = extractPBRObject(profile);
	return readPBRString(pbrObj, kSourceKey);
}

double PBRMaterialProfile::getPBRPhysicalSizeMm(const ProfilesManager::MaterialProfile &profile) {
	const QJsonObject pbrObj = extractPBRObject(profile);
	return readPBRDouble(pbrObj, kPhysicalSizeKey, 100.0);
}

QString PBRMaterialProfile::getPBRResolution(const ProfilesManager::MaterialProfile &profile) {
	const QJsonObject pbrObj = extractPBRObject(profile);
	return readPBRString(pbrObj, kResolutionKey);
}

PBRMaterialProfile::TexturePaths PBRMaterialProfile::getTexturePaths(const ProfilesManager::MaterialProfile &profile) {
	TexturePaths paths;
	const QJsonObject pbrObj = extractPBRObject(profile);
	if (pbrObj.isEmpty()) return paths;

	const QJsonObject texObj = pbrObj.value(kTexturesKey).toObject();
	paths.colorMap = readPBRString(texObj, kColorKey);
	paths.normalMap = readPBRString(texObj, kNormalKey);
	paths.roughnessMap = readPBRString(texObj, kRoughnessKey);
	paths.displacementMap = readPBRString(texObj, kDisplacementKey);
	return paths;
}

ProfilesManager::MaterialProfile PBRMaterialProfile::createPBRProfile(
	const QString &name,
	double thicknessMm,
	double speedMmPerMin,
	int powerPercent,
	const QString &assetId,
	const QString &materialType) {
	ProfilesManager::MaterialProfile profile;
	profile.name = name;
	profile.thicknessMm = thicknessMm;
	profile.speedMmPerMin = speedMmPerMin;
	profile.powerPercent = powerPercent;
	setPBRData(profile, assetId, materialType);
	return profile;
}

ProfilesManager::MaterialProfile PBRMaterialProfile::createPBRProfile(
	const QString &name,
	double thicknessMm,
	double speedMmPerMin,
	int powerPercent,
	const QString &assetId,
	const QString &materialType,
	const QJsonObject &customExtras) {
	ProfilesManager::MaterialProfile profile;
	profile.name = name;
	profile.thicknessMm = thicknessMm;
	profile.speedMmPerMin = speedMmPerMin;
	profile.powerPercent = powerPercent;
	profile.extras = customExtras;

	QJsonObject pbrObj = profile.extras.value(kPbrKey).toObject();
	pbrObj.insert(kSchemaKey, currentSchemaVersion());
	pbrObj.insert(kAssetIdKey, assetId);
	pbrObj.insert(kMaterialTypeKey, materialType);
	profile.extras.insert(kPbrKey, pbrObj);
	return profile;
}

void PBRMaterialProfile::setPBRData(
	ProfilesManager::MaterialProfile &profile,
	const QString &assetId,
	const QString &materialType) {
	QJsonObject pbrObj = extractPBRObject(profile);
	pbrObj.insert(kSchemaKey, currentSchemaVersion());
	pbrObj.insert(kAssetIdKey, assetId);
	pbrObj.insert(kMaterialTypeKey, materialType);
	if (!pbrObj.contains(kSourceKey)) {
		pbrObj.insert(kSourceKey, QStringLiteral("ambientcg"));
	}
	profile.extras.insert(kPbrKey, pbrObj);
}

void PBRMaterialProfile::setPBRTexturePaths(
	ProfilesManager::MaterialProfile &profile,
	const TexturePaths &paths) {
	QJsonObject pbrObj = extractPBRObject(profile);
	QJsonObject texObj = pbrObj.value(kTexturesKey).toObject();
	if (!paths.colorMap.isEmpty()) texObj.insert(kColorKey, paths.colorMap);
	if (!paths.normalMap.isEmpty()) texObj.insert(kNormalKey, paths.normalMap);
	if (!paths.roughnessMap.isEmpty()) texObj.insert(kRoughnessKey, paths.roughnessMap);
	if (!paths.displacementMap.isEmpty()) texObj.insert(kDisplacementKey, paths.displacementMap);
	pbrObj.insert(kTexturesKey, texObj);
	profile.extras.insert(kPbrKey, pbrObj);
}

void PBRMaterialProfile::setPBRPhysicalSize(
	ProfilesManager::MaterialProfile &profile,
	double sizeMm) {
	QJsonObject pbrObj = extractPBRObject(profile);
	pbrObj.insert(kPhysicalSizeKey, sizeMm);
	profile.extras.insert(kPbrKey, pbrObj);
}

void PBRMaterialProfile::clearPBRData(ProfilesManager::MaterialProfile &profile) {
	profile.extras.remove(kPbrKey);
}

bool PBRMaterialProfile::validatePBRJson(const QJsonObject &pbrObject) {
	if (pbrObject.isEmpty()) return false;
	const QString assetId = readPBRString(pbrObject, kAssetIdKey);
	return !assetId.trimmed().isEmpty();
}

QJsonObject PBRMaterialProfile::extractPBRObject(const ProfilesManager::MaterialProfile &profile) {
	const QJsonValue val = profile.extras.value(kPbrKey);
	if (!val.isObject()) return QJsonObject();
	return val.toObject();
}

QString PBRMaterialProfile::readPBRString(const QJsonObject &pbrObj, const char *key, const QString &fallback) {
	const QJsonValue val = pbrObj.value(QString::fromUtf8(key));
	if (val.isString()) return val.toString();
	return fallback;
}

double PBRMaterialProfile::readPBRDouble(const QJsonObject &pbrObj, const char *key, double fallback) {
	const QJsonValue val = pbrObj.value(QString::fromUtf8(key));
	if (val.isDouble()) return val.toDouble();
	if (val.isString()) {
		bool ok = false;
		const double parsed = val.toString().toDouble(&ok);
		return ok ? parsed : fallback;
	}
	return fallback;
}

} // namespace laserapp
