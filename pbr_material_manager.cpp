// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

// pbr_material_manager.cpp

#include "pbr_material_manager.h"
#include "zip_extractor.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QMutexLocker>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#if !defined(__ANDROID__)
#include <QOpenGLContext>
#include <QOpenGLTexture>
#endif
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtConcurrent>

#include <limits>

namespace laserapp {

namespace {
QMutex g_cacheMutex;
QMutex g_materialsMutex;

constexpr const char *kManifestKey = "materials";
constexpr const char *kCustomIndexFile = "custom_materials.json";

QString normalizeCategory(const QString &category) {
	return category.trimmed().toLower();
}

QStringList toLowerList(const QStringList &tags) {
	QStringList out;
	out.reserve(tags.size());
	for (const QString &t : tags) out << t.trimmed().toLower();
	return out;
}

QString guessExtension(const QString &filePath, const QString &fallback) {
	const QString ext = QFileInfo(filePath).suffix().toLower();
	return ext.isEmpty() ? fallback : ext;
}

QString findTextureByTokens(const QString &rootDir, const QStringList &tokens) {
	QDirIterator it(rootDir, QDir::Files, QDirIterator::Subdirectories);
	while (it.hasNext()) {
		const QString filePath = it.next();
		const QString name = QFileInfo(filePath).fileName().toLower();
		for (const QString &token : tokens) {
			if (name.contains(token)) return filePath;
		}
	}
	return QString();
}
} // namespace

PBRMaterialMetadata PBRMaterialMetadata::fromJson(const QJsonObject &obj) {
	PBRMaterialMetadata meta;
	meta.assetId = obj.value(QStringLiteral("assetId")).toString();
	meta.displayName = obj.value(QStringLiteral("displayName")).toString();
	meta.category = obj.value(QStringLiteral("category")).toString();
	meta.description = obj.value(QStringLiteral("description")).toString();
	meta.source = obj.value(QStringLiteral("source")).toString();
	meta.license = obj.value(QStringLiteral("license")).toString();
	meta.resolution = obj.value(QStringLiteral("resolution")).toString();
	meta.physicalSizeMm = obj.value(QStringLiteral("physicalSizeMm")).toDouble(100.0);

	const QJsonObject textures = obj.value(QStringLiteral("textures")).toObject();
	meta.textures.color = textures.value(QStringLiteral("color")).toString();
	meta.textures.normal = textures.value(QStringLiteral("normal")).toString();
	meta.textures.roughness = textures.value(QStringLiteral("roughness")).toString();
	meta.textures.displacement = textures.value(QStringLiteral("displacement")).toString();

	meta.bundled = obj.value(QStringLiteral("bundled")).toBool(true);
	meta.downloadUrl = obj.value(QStringLiteral("downloadUrl")).toString();

	const QJsonArray tags = obj.value(QStringLiteral("tags")).toArray();
	for (const QJsonValue &val : tags) {
		meta.tags << val.toString();
	}

	return meta;
}

QJsonObject PBRMaterialMetadata::toJson() const {
	QJsonObject obj;
	obj.insert(QStringLiteral("assetId"), assetId);
	obj.insert(QStringLiteral("displayName"), displayName);
	obj.insert(QStringLiteral("category"), category);
	obj.insert(QStringLiteral("description"), description);
	obj.insert(QStringLiteral("source"), source);
	obj.insert(QStringLiteral("license"), license);
	obj.insert(QStringLiteral("resolution"), resolution);
	obj.insert(QStringLiteral("physicalSizeMm"), physicalSizeMm);

	QJsonObject texObj;
	texObj.insert(QStringLiteral("color"), textures.color);
	texObj.insert(QStringLiteral("normal"), textures.normal);
	texObj.insert(QStringLiteral("roughness"), textures.roughness);
	texObj.insert(QStringLiteral("displacement"), textures.displacement);
	obj.insert(QStringLiteral("textures"), texObj);

	obj.insert(QStringLiteral("bundled"), bundled);
	obj.insert(QStringLiteral("downloadUrl"), downloadUrl);

	QJsonArray tagsArray;
	for (const QString &tag : tags) tagsArray.append(tag);
	obj.insert(QStringLiteral("tags"), tagsArray);

	return obj;
}

PBRMaterialManager &PBRMaterialManager::instance() {
	static PBRMaterialManager manager;
	return manager;
}

PBRMaterialManager::PBRMaterialManager(QObject *parent)
	: QObject(parent) {
	manifestPath_ = QStringLiteral(":/materials/manifest.json");
	bundledMaterialsDir_ = QStringLiteral(":/materials");

	const QString baseDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
	userMaterialsDir_ = QDir(baseDir).filePath(QStringLiteral("materials/user_materials"));
	downloadedMaterialsDir_ = QDir(baseDir).filePath(QStringLiteral("materials/downloads"));
}

PBRMaterialManager::~PBRMaterialManager() {
	for (auto reply : activeDownloads_) {
		reply->abort();
		reply->deleteLater();
	}
	activeDownloads_.clear();
}

bool PBRMaterialManager::initialize() {
	if (initialized_) return true;

	// Prefer filesystem materials when embedded resources are unavailable
	if (manifestPath_.startsWith(QStringLiteral(":/")) && !QFileInfo::exists(manifestPath_)) {
		const QString appDir = QCoreApplication::applicationDirPath();
		QStringList candidates;
		candidates << QDir(appDir).filePath(QStringLiteral("resources/materials/manifest.json"));
		candidates << QDir(appDir).filePath(QStringLiteral("../resources/materials/manifest.json"));
		candidates << QDir(appDir).filePath(QStringLiteral("../../resources/materials/manifest.json"));
		candidates << QDir(QDir::currentPath()).filePath(QStringLiteral("resources/materials/manifest.json"));

		for (const QString &candidate : candidates) {
			if (QFileInfo::exists(candidate)) {
				manifestPath_ = candidate;
				bundledMaterialsDir_ = QFileInfo(candidate).dir().absolutePath();
				break;
			}
		}
	}

	QDir().mkpath(userMaterialsDir_);
	QDir().mkpath(downloadedMaterialsDir_);

	if (!networkManager_) networkManager_ = new QNetworkAccessManager(this);

	const bool manifestOk = loadManifest();
	loadCustomMaterialsIndex();

	initialized_ = manifestOk;
	if (initialized_) emit materialsLoaded();
	return initialized_;
}

QVector<PBRMaterialMetadata> PBRMaterialManager::allMaterials() const {
	QMutexLocker lock(&g_materialsMutex);
	return materials_;
}

QVector<PBRMaterialMetadata> PBRMaterialManager::bundledMaterials() const {
	QMutexLocker lock(&g_materialsMutex);
	QVector<PBRMaterialMetadata> out;
	for (const auto &m : materials_) {
		if (m.bundled) out.push_back(m);
	}
	return out;
}

QVector<PBRMaterialMetadata> PBRMaterialManager::materialsByCategory(const QString &category) const {
	QMutexLocker lock(&g_materialsMutex);
	const QString want = normalizeCategory(category);
	QVector<PBRMaterialMetadata> out;
	for (const auto &m : materials_) {
		if (normalizeCategory(m.category) == want) out.push_back(m);
	}
	return out;
}

QVector<PBRMaterialMetadata> PBRMaterialManager::materialsByTags(const QStringList &tags) const {
	QMutexLocker lock(&g_materialsMutex);
	if (tags.isEmpty()) return materials_;
	const QStringList wantTags = toLowerList(tags);
	QVector<PBRMaterialMetadata> out;
	for (const auto &m : materials_) {
		const QStringList matTags = toLowerList(m.tags);
		bool match = false;
		for (const QString &tag : wantTags) {
			if (matTags.contains(tag)) {
				match = true;
				break;
			}
		}
		if (match) out.push_back(m);
	}
	return out;
}

PBRMaterialMetadata PBRMaterialManager::materialMetadata(const QString &assetId) const {
	QMutexLocker lock(&g_materialsMutex);
	const auto it = materialIndexMap_.find(assetId);
	if (it == materialIndexMap_.end()) return PBRMaterialMetadata();
	PBRMaterialMetadata meta = materials_.at(it.value());
	meta.textures.color = resolveTexturePath(meta.textures.color);
	meta.textures.normal = resolveTexturePath(meta.textures.normal);
	meta.textures.roughness = resolveTexturePath(meta.textures.roughness);
	meta.textures.displacement = resolveTexturePath(meta.textures.displacement);
	return meta;
}

QString PBRMaterialManager::thumbnailPath(const QString &assetId) const {
	if (assetId.trimmed().isEmpty()) return QString();
	return resolveTexturePath(assetId + QStringLiteral("/thumbnail.jpg"));
}

bool PBRMaterialManager::hasMaterial(const QString &assetId) const {
	QMutexLocker lock(&g_materialsMutex);
	return materialIndexMap_.contains(assetId);
}

PBRTextures PBRMaterialManager::loadTextures(const QString &assetId) {
	{
		QMutexLocker lock(&g_cacheMutex);
		const auto it = textureCache_.find(assetId);
		if (it != textureCache_.end()) {
			touchCacheEntry(assetId);
			return it.value();
		}
	}

	PBRTextures textures;
	textures.assetId = assetId;
	textures.colorMap = loadColorMap(assetId);
	textures.normalMap = loadNormalMap(assetId);
	textures.roughnessMap = loadRoughnessMap(assetId);
	textures.displacementMap = loadDisplacementMap(assetId);

	if (textures.isValid()) {
		{
			QMutexLocker lock(&g_cacheMutex);
			textureCache_.insert(assetId, textures);
			touchCacheEntry(assetId);
		}
		enforceCacheLimit();
	}

	return textures;
}

QImage PBRMaterialManager::loadColorMap(const QString &assetId) {
	const PBRMaterialMetadata meta = materialMetadata(assetId);
	return loadTextureFromPath(meta.textures.color);
}

QImage PBRMaterialManager::loadNormalMap(const QString &assetId) {
	const PBRMaterialMetadata meta = materialMetadata(assetId);
	return loadTextureFromPath(meta.textures.normal);
}

QImage PBRMaterialManager::loadRoughnessMap(const QString &assetId) {
	const PBRMaterialMetadata meta = materialMetadata(assetId);
	return loadTextureFromPath(meta.textures.roughness);
}

QImage PBRMaterialManager::loadDisplacementMap(const QString &assetId) {
	const PBRMaterialMetadata meta = materialMetadata(assetId);
	return loadTextureFromPath(meta.textures.displacement);
}

bool PBRMaterialManager::isCached(const QString &assetId) const {
	QMutexLocker lock(&g_cacheMutex);
	return textureCache_.contains(assetId);
}

double PBRMaterialManager::cacheMemoryUsageMB() const {
	QMutexLocker lock(&g_cacheMutex);
	double total = 0.0;
	for (const auto &textures : textureCache_) {
		total += textures.memoryUsageMB();
	}
	return total;
}

void PBRMaterialManager::clearCache() {
	bool hadEntries = false;
	{
		QMutexLocker lock(&g_cacheMutex);
		hadEntries = !textureCache_.isEmpty();
		textureCache_.clear();
		cacheAccessTime_.clear();
	}
	if (hadEntries) emit cacheUpdated();
}

void PBRMaterialManager::evictFromCache(const QString &assetId) {
	bool removed = false;
	{
		QMutexLocker lock(&g_cacheMutex);
		removed = textureCache_.remove(assetId) > 0;
		cacheAccessTime_.remove(assetId);
	}
	if (removed) emit cacheUpdated();
}

void PBRMaterialManager::setMaxCacheSize(int count) {
	maxCacheSize_ = std::max(1, count);
	enforceCacheLimit();
}

void PBRMaterialManager::preloadBundledTextures() {
	if (!initialized_) return;
	const QVector<PBRMaterialMetadata> bundled = bundledMaterials();
	for (const auto &meta : bundled) {
		QtConcurrent::run([this, id = meta.assetId]() {
			loadTextures(id);
		});
	}
}

bool PBRMaterialManager::importCustomMaterial(const QString &sourcePath, const QString &displayName) {
	QFileInfo info(sourcePath);
	if (!info.exists()) return false;

	if (info.isFile() && info.suffix().compare(QStringLiteral("zip"), Qt::CaseInsensitive) == 0) {
		QTemporaryDir tempDir;
		if (!tempDir.isValid()) return false;
		if (!ZipExtractor::extractAll(sourcePath, tempDir.path(), true)) return false;
		return importCustomMaterial(tempDir.path(), displayName);
	}

	if (!info.isDir()) return false;

	const QString colorPath = findTextureByTokens(sourcePath, {"color", "albedo", "basecolor", "diffuse"});
	if (colorPath.isEmpty()) return false;

	const QString normalPath = findTextureByTokens(sourcePath, {"normal"});
	const QString roughnessPath = findTextureByTokens(sourcePath, {"roughness"});
	const QString displacementPath = findTextureByTokens(sourcePath, {"displacement", "height"});

	QString assetId = displayName.trimmed().isEmpty()
		? QFileInfo(colorPath).baseName()
		: displayName.trimmed();
	assetId.replace(' ', '_');

	QString finalAssetId = assetId;
	int suffix = 1;
	while (hasMaterial(finalAssetId)) {
		finalAssetId = assetId + QStringLiteral("_") + QString::number(suffix++);
	}

	const QString destDir = QDir(userMaterialsDir_).filePath(finalAssetId);
	QDir().mkpath(destDir);

	const QString colorExt = guessExtension(colorPath, "jpg");
	const QString normalExt = guessExtension(normalPath, "jpg");
	const QString roughnessExt = guessExtension(roughnessPath, "jpg");
	const QString displacementExt = guessExtension(displacementPath, "jpg");

	const QString colorDest = QDir(destDir).filePath(QStringLiteral("color.") + colorExt);
	const QString normalDest = normalPath.isEmpty() ? QString() : QDir(destDir).filePath(QStringLiteral("normal.") + normalExt);
	const QString roughnessDest = roughnessPath.isEmpty() ? QString() : QDir(destDir).filePath(QStringLiteral("roughness.") + roughnessExt);
	const QString displacementDest = displacementPath.isEmpty() ? QString() : QDir(destDir).filePath(QStringLiteral("displacement.") + displacementExt);

	bool copied = true;
	QFile::remove(colorDest);
	copied = QFile::copy(colorPath, colorDest) && copied;
	if (!normalDest.isEmpty()) {
		QFile::remove(normalDest);
		copied = QFile::copy(normalPath, normalDest) && copied;
	}
	if (!roughnessDest.isEmpty()) {
		QFile::remove(roughnessDest);
		copied = QFile::copy(roughnessPath, roughnessDest) && copied;
	}
	if (!displacementDest.isEmpty()) {
		QFile::remove(displacementDest);
		copied = QFile::copy(displacementPath, displacementDest) && copied;
	}
	if (!copied) return false;

	PBRMaterialMetadata meta;
	meta.assetId = finalAssetId;
	meta.displayName = displayName.trimmed().isEmpty() ? finalAssetId : displayName.trimmed();
	meta.category = QStringLiteral("custom");
	meta.description = QString();
	meta.source = QStringLiteral("user");
	meta.license = QStringLiteral("custom");
	meta.resolution = QString();
	meta.physicalSizeMm = 100.0;
	meta.textures.color = finalAssetId + QStringLiteral("/color.") + colorExt;
	meta.textures.normal = normalDest.isEmpty() ? QString() : finalAssetId + QStringLiteral("/normal.") + normalExt;
	meta.textures.roughness = roughnessDest.isEmpty() ? QString() : finalAssetId + QStringLiteral("/roughness.") + roughnessExt;
	meta.textures.displacement = displacementDest.isEmpty() ? QString() : finalAssetId + QStringLiteral("/displacement.") + displacementExt;
	meta.bundled = false;

	{
		QMutexLocker lock(&g_materialsMutex);
		materialIndexMap_.insert(meta.assetId, materials_.size());
		materials_.push_back(meta);
	}

	saveCustomMaterialsIndex();
	emit customMaterialsChanged();
	return true;
}

bool PBRMaterialManager::removeCustomMaterial(const QString &assetId) {
	QMutexLocker lock(&g_materialsMutex);
	const auto it = materialIndexMap_.find(assetId);
	if (it == materialIndexMap_.end()) return false;
	const int index = it.value();
	if (materials_.at(index).bundled) return false;

	materials_.removeAt(index);
	materialIndexMap_.clear();
	for (int i = 0; i < materials_.size(); ++i) {
		materialIndexMap_.insert(materials_[i].assetId, i);
	}

	const QString dirPath = QDir(userMaterialsDir_).filePath(assetId);
	QDir(dirPath).removeRecursively();

	lock.unlock();
	saveCustomMaterialsIndex();
	emit customMaterialsChanged();
	return true;
}

QVector<PBRMaterialMetadata> PBRMaterialManager::customMaterials() const {
	QMutexLocker lock(&g_materialsMutex);
	QVector<PBRMaterialMetadata> out;
	for (const auto &m : materials_) {
		if (!m.bundled) out.push_back(m);
	}
	return out;
}

void PBRMaterialManager::downloadMaterial(const QString &assetId) {
	if (!networkManager_) networkManager_ = new QNetworkAccessManager(this);
	if (activeDownloads_.contains(assetId)) return;

	const PBRMaterialMetadata meta = materialMetadata(assetId);
	if (meta.downloadUrl.isEmpty()) {
		emit materialDownloadComplete(assetId, false);
		return;
	}

	QNetworkRequest request(QUrl(meta.downloadUrl));
	QNetworkReply *reply = networkManager_->get(request);
	activeDownloads_.insert(assetId, reply);

	connect(reply, &QNetworkReply::downloadProgress, this, [this, assetId](qint64 received, qint64 total) {
		emit materialDownloadProgress(assetId, received, total);
	});

	connect(reply, &QNetworkReply::finished, this, [this, assetId, reply]() {
		const bool ok = (reply->error() == QNetworkReply::NoError);
		bool extracted = false;
		if (ok) {
			const QByteArray data = reply->readAll();
			const QString targetDir = QDir(downloadedMaterialsDir_).filePath(assetId);
			QDir().mkpath(targetDir);
			extracted = ZipExtractor::extractFromMemory(data, targetDir, true);
		}

		reply->deleteLater();
		activeDownloads_.remove(assetId);
		emit materialDownloadComplete(assetId, ok && extracted);
	});
}

void PBRMaterialManager::cancelDownload(const QString &assetId) {
	auto it = activeDownloads_.find(assetId);
	if (it == activeDownloads_.end()) return;
	it.value()->abort();
}

bool PBRMaterialManager::isDownloading(const QString &assetId) const {
	return activeDownloads_.contains(assetId);
}

QVector<PBRMaterialMetadata> PBRMaterialManager::downloadableMaterials() const {
	QMutexLocker lock(&g_materialsMutex);
	QVector<PBRMaterialMetadata> out;
	for (const auto &m : materials_) {
		if (!m.downloadUrl.isEmpty()) out.push_back(m);
	}
	return out;
}

bool PBRMaterialManager::loadManifest() {
	QFile file(manifestPath_);
	if (!file.open(QIODevice::ReadOnly)) return false;
	const QByteArray data = file.readAll();
	file.close();

	QJsonParseError err;
	const QJsonDocument doc = QJsonDocument::fromJson(data, &err);
	if (err.error != QJsonParseError::NoError || !doc.isObject()) return false;

	const QJsonObject root = doc.object();
	const QJsonArray materials = root.value(QString::fromUtf8(kManifestKey)).toArray();

	QMutexLocker lock(&g_materialsMutex);
	materials_.clear();
	materialIndexMap_.clear();
	for (const QJsonValue &value : materials) {
		if (!value.isObject()) continue;
		PBRMaterialMetadata meta = PBRMaterialMetadata::fromJson(value.toObject());
		if (!meta.isValid()) continue;
		materialIndexMap_.insert(meta.assetId, materials_.size());
		materials_.push_back(meta);
	}
	return !materials_.isEmpty();
}

bool PBRMaterialManager::loadCustomMaterialsIndex() {
	const QString indexPath = QDir(userMaterialsDir_).filePath(QString::fromUtf8(kCustomIndexFile));
	QFile file(indexPath);
	if (!file.exists()) return true;
	if (!file.open(QIODevice::ReadOnly)) return false;

	const QByteArray data = file.readAll();
	file.close();

	QJsonParseError err;
	const QJsonDocument doc = QJsonDocument::fromJson(data, &err);
	if (err.error != QJsonParseError::NoError || !doc.isObject()) return false;

	const QJsonArray list = doc.object().value(QStringLiteral("materials")).toArray();
	QMutexLocker lock(&g_materialsMutex);
	for (const QJsonValue &value : list) {
		if (!value.isObject()) continue;
		PBRMaterialMetadata meta = PBRMaterialMetadata::fromJson(value.toObject());
		if (!meta.isValid()) continue;
		if (materialIndexMap_.contains(meta.assetId)) continue;
		materialIndexMap_.insert(meta.assetId, materials_.size());
		materials_.push_back(meta);
	}
	return true;
}

bool PBRMaterialManager::saveCustomMaterialsIndex() {
	QJsonArray list;
	{
		QMutexLocker lock(&g_materialsMutex);
		for (const auto &m : materials_) {
			if (m.bundled) continue;
			list.append(m.toJson());
		}
	}

	QJsonObject root;
	root.insert(QStringLiteral("materials"), list);

	const QString indexPath = QDir(userMaterialsDir_).filePath(QString::fromUtf8(kCustomIndexFile));
	QFile file(indexPath);
	if (!file.open(QIODevice::WriteOnly)) return false;
	file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
	file.close();
	return true;
}

QString PBRMaterialManager::resolveTexturePath(const QString &relativePath) const {
	if (relativePath.isEmpty()) return QString();
	if (relativePath.startsWith(QStringLiteral(":/"))) return relativePath;
	if (QDir::isAbsolutePath(relativePath) && QFileInfo::exists(relativePath)) return relativePath;

	const QString qrcPath = QStringLiteral(":/materials/") + relativePath;
	if (QFileInfo::exists(qrcPath)) return qrcPath;

	if (!bundledMaterialsDir_.isEmpty() && !bundledMaterialsDir_.startsWith(QStringLiteral(":/"))) {
		const QString bundledPath = QDir(bundledMaterialsDir_).filePath(relativePath);
		if (QFileInfo::exists(bundledPath)) return bundledPath;
	}

	const QString userPath = QDir(userMaterialsDir_).filePath(relativePath);
	if (QFileInfo::exists(userPath)) return userPath;

	const QString downloadedPath = QDir(downloadedMaterialsDir_).filePath(relativePath);
	if (QFileInfo::exists(downloadedPath)) return downloadedPath;

	return QString();
}

QImage PBRMaterialManager::loadTextureFromPath(const QString &path) {
	if (path.isEmpty()) return QImage();
	QImage image(path);
	if (image.isNull()) return image;

#if !defined(__ANDROID__)
	if (QOpenGLContext::currentContext()) {
		QOpenGLTexture warm(image.mirrored());
		warm.setMinMagFilters(QOpenGLTexture::LinearMipMapLinear, QOpenGLTexture::Linear);
		warm.setWrapMode(QOpenGLTexture::Repeat);
		warm.generateMipMaps();
	}
#endif

	return image;
}

void PBRMaterialManager::enforceCacheLimit() {
	bool updated = false;
	{
		QMutexLocker lock(&g_cacheMutex);
		while (textureCache_.size() > maxCacheSize_) {
			QString oldestId;
			qint64 oldestTime = std::numeric_limits<qint64>::max();
			for (auto it = cacheAccessTime_.constBegin(); it != cacheAccessTime_.constEnd(); ++it) {
				if (it.value() < oldestTime) {
					oldestTime = it.value();
					oldestId = it.key();
				}
			}

			if (oldestId.isEmpty()) break;
			textureCache_.remove(oldestId);
			cacheAccessTime_.remove(oldestId);
			updated = true;
		}
	}

	if (updated) emit cacheUpdated();
}

void PBRMaterialManager::touchCacheEntry(const QString &assetId) {
	cacheAccessTime_.insert(assetId, QDateTime::currentMSecsSinceEpoch());
}

} // namespace laserapp
