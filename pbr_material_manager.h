// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

// pbr_material_manager.h
// PBR Material Manager - Core component for managing physically-based rendering materials
// Handles loading, caching, and downloading of PBR texture sets from ambientcg.com

#pragma once

#include <QObject>
#include <QString>
#include <QVector>
#include <QImage>
#include <QJsonObject>
#include <QHash>
#include <memory>

class QNetworkAccessManager;
class QNetworkReply;

namespace laserapp {

// ═══════════════════════════════════════════════════════════════════════════
// PBR Texture Set Structure
// ═══════════════════════════════════════════════════════════════════════════

/// Complete set of PBR textures for a material
struct PBRTextures {
	QString assetId;           // e.g., "Wood066"
	QImage colorMap;           // Albedo/diffuse texture
	QImage normalMap;          // Normal/bump map (tangent space)
	QImage roughnessMap;       // Surface roughness (0=smooth, 1=rough)
	QImage displacementMap;    // Height/depth map for parallax
	
	/// Check if at least the color map is loaded
	bool isValid() const { return !colorMap.isNull(); }
	
	/// Check if all four texture maps are loaded
	bool isComplete() const {
		return !colorMap.isNull() && !normalMap.isNull() &&
		       !roughnessMap.isNull() && !displacementMap.isNull();
	}
	
	/// Estimate memory usage in MB (approximate)
	double memoryUsageMB() const {
		double bytes = 0;
		if (!colorMap.isNull()) bytes += colorMap.sizeInBytes();
		if (!normalMap.isNull()) bytes += normalMap.sizeInBytes();
		if (!roughnessMap.isNull()) bytes += roughnessMap.sizeInBytes();
		if (!displacementMap.isNull()) bytes += displacementMap.sizeInBytes();
		return bytes / (1024.0 * 1024.0);
	}
};

// ═══════════════════════════════════════════════════════════════════════════
// Material Metadata Structure
// ═══════════════════════════════════════════════════════════════════════════

/// Metadata for a PBR material asset from ambientcg.com
struct PBRMaterialMetadata {
	QString assetId;           // Unique identifier (e.g., "Wood066")
	QString displayName;       // Human-readable name (e.g., "Birch Wood")
	QString category;          // Material category: wood, metal, leather, fabric, plastic, stone, paper
	QString description;       // Detailed description
	QString source;            // Source website (e.g., "ambientcg.com")
	QString license;           // License type (e.g., "CC0")
	QString resolution;        // Texture resolution (e.g., "2K", "4K")
	double physicalSizeMm;     // Real-world size of texture tile in millimeters
	
	/// Relative paths to texture files (from materials directory)
	struct TexturePaths {
		QString color;         // e.g., "Wood066/Color.jpg"
		QString normal;        // e.g., "Wood066/Normal.jpg"
		QString roughness;     // e.g., "Wood066/Roughness.jpg"
		QString displacement;  // e.g., "Wood066/Displacement.jpg"
	} textures;
	
	bool bundled;              // True if included in installer
	QString downloadUrl;       // Download URL for on-demand fetch (Phase 2)
	QStringList tags;          // Searchable tags (e.g., ["natural", "light", "minimal-grain"])
	
	/// Deserialize from JSON object (from manifest.json)
	static PBRMaterialMetadata fromJson(const QJsonObject &obj);
	
	/// Serialize to JSON object (for saving custom materials)
	QJsonObject toJson() const;
	
	/// Check if metadata is valid
	bool isValid() const { return !assetId.isEmpty() && !displayName.isEmpty(); }
};

// ═══════════════════════════════════════════════════════════════════════════
// Main PBR Material Manager (Singleton)
// ═══════════════════════════════════════════════════════════════════════════

/// Central manager for PBR material assets
/// Responsibilities:
/// - Load and parse material manifest
/// - Load textures from disk (with caching)
/// - Manage texture memory cache (LRU eviction)
/// - Future: Download materials on-demand from ambientcg.com
/// - Support user-imported custom materials
class PBRMaterialManager : public QObject {
	Q_OBJECT
	
public:
	/// Get singleton instance
	static PBRMaterialManager &instance();
	
	// ───────────────────────────────────────────────────────────────────────
	// Initialization
	// ───────────────────────────────────────────────────────────────────────
	
	/// Initialize the material system (load manifest, set up paths)
	/// Call once at application startup
	/// @return true if initialization successful
	bool initialize();
	
	/// Check if the manager is initialized
	bool isInitialized() const { return initialized_; }
	
	// ───────────────────────────────────────────────────────────────────────
	// Material Queries
	// ───────────────────────────────────────────────────────────────────────
	
	/// Get all available materials (bundled + downloaded + custom)
	QVector<PBRMaterialMetadata> allMaterials() const;
	
	/// Get only materials bundled with the installer
	QVector<PBRMaterialMetadata> bundledMaterials() const;
	
	/// Get materials by category (wood, metal, leather, etc.)
	QVector<PBRMaterialMetadata> materialsByCategory(const QString &category) const;
	
	/// Get materials matching search tags
	QVector<PBRMaterialMetadata> materialsByTags(const QStringList &tags) const;
	
	/// Get metadata for a specific material
	/// @return Empty metadata if not found
	PBRMaterialMetadata materialMetadata(const QString &assetId) const;

	/// Get resolved thumbnail path for a material (if available)
	QString thumbnailPath(const QString &assetId) const;
	
	/// Check if a material exists in the library
	bool hasMaterial(const QString &assetId) const;
	
	// ───────────────────────────────────────────────────────────────────────
	// Texture Loading (with Caching)
	// ───────────────────────────────────────────────────────────────────────
	
	/// Load complete texture set for a material (cached)
	/// @param assetId Material identifier (e.g., "Wood066")
	/// @return PBRTextures struct (check isValid() before use)
	PBRTextures loadTextures(const QString &assetId);
	
	/// Load individual texture maps
	QImage loadColorMap(const QString &assetId);
	QImage loadNormalMap(const QString &assetId);
	QImage loadRoughnessMap(const QString &assetId);
	QImage loadDisplacementMap(const QString &assetId);
	
	/// Check if textures are currently cached in memory
	bool isCached(const QString &assetId) const;
	
	/// Get number of cached materials
	int cachedCount() const { return textureCache_.size(); }
	
	/// Get total memory usage of cache (MB)
	double cacheMemoryUsageMB() const;
	
	// ───────────────────────────────────────────────────────────────────────
	// Cache Management
	// ───────────────────────────────────────────────────────────────────────
	
	/// Clear all cached textures from memory (disk cache unaffected)
	void clearCache();
	
	/// Remove specific material from cache
	void evictFromCache(const QString &assetId);
	
	/// Set maximum cache size (number of materials)
	/// Older materials will be evicted when limit is exceeded
	void setMaxCacheSize(int count);
	int maxCacheSize() const { return maxCacheSize_; }
	
	/// Preload bundled materials in background thread
	/// Call after initialization to speed up first-time access
	void preloadBundledTextures();
	
	// ───────────────────────────────────────────────────────────────────────
	// Custom Materials (User-Imported)
	// ───────────────────────────────────────────────────────────────────────
	
	/// Import a custom PBR material from a directory or ZIP
	/// @param sourcePath Path to folder containing Color.jpg, Normal.jpg, etc.
	/// @param displayName User-friendly name for the material
	/// @return true if import successful
	bool importCustomMaterial(const QString &sourcePath, const QString &displayName);
	
	/// Remove a user-imported custom material
	/// @return true if removed successfully
	bool removeCustomMaterial(const QString &assetId);
	
	/// Get list of all custom (user-imported) materials
	QVector<PBRMaterialMetadata> customMaterials() const;
	
	// ───────────────────────────────────────────────────────────────────────
	// Network Download (Phase 2 - Future Feature)
	// ───────────────────────────────────────────────────────────────────────
	
	/// Download a material from ambientcg.com (async)
	/// Emits materialDownloadProgress and materialDownloadComplete signals
	void downloadMaterial(const QString &assetId);
	
	/// Cancel ongoing download
	void cancelDownload(const QString &assetId);
	
	/// Check if a material is currently downloading
	bool isDownloading(const QString &assetId) const;
	
	/// Get list of materials available for download (not yet cached)
	QVector<PBRMaterialMetadata> downloadableMaterials() const;
	
signals:
	/// Emitted when manifest is loaded and materials are available
	void materialsLoaded();
	
	/// Emitted during material download (Phase 2)
	/// @param assetId Material being downloaded
	/// @param bytesReceived Bytes downloaded so far
	/// @param bytesTotal Total file size (-1 if unknown)
	void materialDownloadProgress(QString assetId, qint64 bytesReceived, qint64 bytesTotal);
	
	/// Emitted when download completes (Phase 2)
	/// @param assetId Material that finished downloading
	/// @param success True if download and extraction succeeded
	void materialDownloadComplete(QString assetId, bool success);
	
	/// Emitted when cache is updated (eviction, preload, etc.)
	void cacheUpdated();
	
	/// Emitted when a custom material is added or removed
	void customMaterialsChanged();
	
private:
	/// Private constructor (singleton pattern)
	explicit PBRMaterialManager(QObject *parent = nullptr);
	
	/// Destructor
	~PBRMaterialManager() override;
	
	// Disable copy/move
	Q_DISABLE_COPY_MOVE(PBRMaterialManager)
	
	// ───────────────────────────────────────────────────────────────────────
	// Internal Helper Methods
	// ───────────────────────────────────────────────────────────────────────
	
	/// Load the master manifest file (resources/materials/manifest.json)
	bool loadManifest();
	
	/// Load custom materials from user directory
	bool loadCustomMaterialsIndex();
	
	/// Save custom materials index to disk
	bool saveCustomMaterialsIndex();
	
	/// Resolve a relative texture path to absolute filesystem path
	/// Checks: bundled resources, user materials, downloaded materials
	QString resolveTexturePath(const QString &relativePath) const;
	
	/// Load an image from disk with error handling
	QImage loadTextureFromPath(const QString &path);
	
	/// Enforce cache size limit (LRU eviction)
	void enforceCacheLimit();
	
	/// Update access time for LRU tracking
	void touchCacheEntry(const QString &assetId);
	
	// ───────────────────────────────────────────────────────────────────────
	// Member Variables
	// ───────────────────────────────────────────────────────────────────────
	
	bool initialized_ = false;
	
	/// Paths
	QString manifestPath_;                  // Path to manifest.json
	QString bundledMaterialsDir_;           // e.g., "resources/materials/"
	QString userMaterialsDir_;              // e.g., "%APPDATA%/LaserApp/materials/user_materials/"
	QString downloadedMaterialsDir_;        // e.g., "%APPDATA%/LaserApp/materials/downloads/"
	
	/// Material registry
	QVector<PBRMaterialMetadata> materials_;     // All materials (bundled + custom + downloadable)
	QHash<QString, int> materialIndexMap_;       // assetId -> index in materials_
	
	/// Texture cache (in-memory)
	QHash<QString, PBRTextures> textureCache_;   // assetId -> loaded textures
	QHash<QString, qint64> cacheAccessTime_;     // assetId -> last access timestamp (for LRU)
	int maxCacheSize_ = 5;                       // Max number of materials in memory cache
	
	/// Network manager (for Phase 2 downloads)
	QNetworkAccessManager *networkManager_ = nullptr;
	QHash<QString, QNetworkReply*> activeDownloads_;  // assetId -> active download
};

} // namespace laserapp
