// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

// pbr_material_profile.h
// Helper utilities for working with PBR-enhanced MaterialProfiles
// Provides a non-invasive way to extend ProfilesManager::MaterialProfile with PBR metadata

#pragma once

#include <QString>
#include <QJsonObject>
#include "profiles_manager.h"

namespace laserapp {

// ═══════════════════════════════════════════════════════════════════════════
// PBR Material Profile Helper Class
// ═══════════════════════════════════════════════════════════════════════════

/// Static helper class for managing PBR metadata in MaterialProfile.extras
/// 
/// Design Philosophy:
/// - Non-invasive: Uses MaterialProfile.extras (QJsonObject) without modifying the struct
/// - Backward compatible: Existing profiles without PBR data continue to work
/// - Type-safe: Validates JSON structure on read
class PBRMaterialProfile {
public:
	// ───────────────────────────────────────────────────────────────────────
	// PBR Data Detection
	// ───────────────────────────────────────────────────────────────────────
	
	/// Check if a MaterialProfile contains PBR metadata
	/// @param profile The MaterialProfile to check
	/// @return true if profile.extras contains valid "pbrMaterial" object
	static bool hasPBRData(const ProfilesManager::MaterialProfile &profile);
	
	/// Check if a MaterialProfile is marked as using PBR rendering
	/// (Same as hasPBRData, but more semantically explicit)
	static bool isPBRMaterial(const ProfilesManager::MaterialProfile &profile) {
		return hasPBRData(profile);
	}
	
	// ───────────────────────────────────────────────────────────────────────
	// PBR Metadata Extraction
	// ───────────────────────────────────────────────────────────────────────
	
	/// Get the PBR asset ID (e.g., "Wood066") from a profile
	/// @return Asset ID, or empty string if not a PBR material
	static QString getPBRAssetId(const ProfilesManager::MaterialProfile &profile);
	
	/// Get the material type/category (e.g., "wood", "metal", "leather")
	/// @return Material type string, or empty if not available
	static QString getPBRMaterialType(const ProfilesManager::MaterialProfile &profile);
	
	/// Get the source of the PBR material (e.g., "ambientcg")
	/// @return Source identifier, or empty if not specified
	static QString getPBRSource(const ProfilesManager::MaterialProfile &profile);
	
	/// Get the physical size of the texture tile in millimeters
	/// @return Texture tile size, or 100.0 (default) if not specified
	static double getPBRPhysicalSizeMm(const ProfilesManager::MaterialProfile &profile);
	
	/// Get the texture resolution string (e.g., "2K", "4K")
	/// @return Resolution string, or empty if not specified
	static QString getPBRResolution(const ProfilesManager::MaterialProfile &profile);
	
	// ───────────────────────────────────────────────────────────────────────
	// Texture Path Retrieval
	// ───────────────────────────────────────────────────────────────────────
	
	/// Structure containing paths to all PBR texture maps
	struct TexturePaths {
		QString colorMap;         // Albedo/diffuse texture path
		QString normalMap;        // Normal map path
		QString roughnessMap;     // Roughness map path
		QString displacementMap;  // Displacement map path
		
		bool isValid() const { return !colorMap.isEmpty(); }
		bool isComplete() const {
			return !colorMap.isEmpty() && !normalMap.isEmpty() &&
			       !roughnessMap.isEmpty() && !displacementMap.isEmpty();
		}
	};
	
	/// Get all texture paths from a PBR material profile
	/// @return TexturePaths struct (check isValid() before use)
	static TexturePaths getTexturePaths(const ProfilesManager::MaterialProfile &profile);
	
	// ───────────────────────────────────────────────────────────────────────
	// Profile Creation
	// ───────────────────────────────────────────────────────────────────────
	
	/// Create a new MaterialProfile with PBR metadata
	/// @param name Profile display name (e.g., "Birch Plywood (3mm)")
	/// @param thicknessMm Material thickness in millimeters
	/// @param speedMmPerMin Default cutting speed (mm/min)
	/// @param powerPercent Default laser power (0-100%)
	/// @param assetId PBR material asset ID (e.g., "Wood066")
	/// @param materialType Material category (e.g., "wood", "metal")
	/// @return Fully configured MaterialProfile
	static ProfilesManager::MaterialProfile createPBRProfile(
		const QString &name,
		double thicknessMm,
		double speedMmPerMin,
		int powerPercent,
		const QString &assetId,
		const QString &materialType
	);
	
	/// Create a PBR profile with additional custom metadata
	/// @param name Profile display name
	/// @param thicknessMm Material thickness
	/// @param speedMmPerMin Default cutting speed
	/// @param powerPercent Default laser power
	/// @param assetId PBR asset ID
	/// @param materialType Material category
	/// @param customExtras Additional custom JSON metadata (merged into extras)
	/// @return Configured MaterialProfile
	static ProfilesManager::MaterialProfile createPBRProfile(
		const QString &name,
		double thicknessMm,
		double speedMmPerMin,
		int powerPercent,
		const QString &assetId,
		const QString &materialType,
		const QJsonObject &customExtras
	);
	
	// ───────────────────────────────────────────────────────────────────────
	// Profile Modification
	// ───────────────────────────────────────────────────────────────────────
	
	/// Add PBR metadata to an existing MaterialProfile
	/// @param profile The profile to modify (in-place)
	/// @param assetId PBR material asset ID
	/// @param materialType Material category
	static void setPBRData(
		ProfilesManager::MaterialProfile &profile,
		const QString &assetId,
		const QString &materialType
	);
	
	/// Update PBR metadata with texture paths
	/// (Usually not needed - PBRMaterialManager resolves paths dynamically)
	/// @param profile The profile to modify
	/// @param paths Texture file paths
	static void setPBRTexturePaths(
		ProfilesManager::MaterialProfile &profile,
		const TexturePaths &paths
	);
	
	/// Set physical texture tile size
	/// @param profile The profile to modify
	/// @param sizeMm Real-world size of texture tile in millimeters
	static void setPBRPhysicalSize(
		ProfilesManager::MaterialProfile &profile,
		double sizeMm
	);
	
	/// Remove PBR metadata from a profile (convert back to non-PBR)
	/// @param profile The profile to modify
	static void clearPBRData(ProfilesManager::MaterialProfile &profile);
	
	// ───────────────────────────────────────────────────────────────────────
	// JSON Schema Validation
	// ───────────────────────────────────────────────────────────────────────
	
	/// Validate PBR metadata JSON structure
	/// @param pbrObject The "pbrMaterial" JSON object from extras
	/// @return true if structure is valid
	static bool validatePBRJson(const QJsonObject &pbrObject);
	
	/// Get JSON schema version for PBR metadata
	/// (For future backward compatibility if schema changes)
	static QString currentSchemaVersion() { return QStringLiteral("1.0"); }
	
private:
	// Private constructor - this is a static utility class
	PBRMaterialProfile() = delete;
	
	// ───────────────────────────────────────────────────────────────────────
	// Internal Helpers
	// ───────────────────────────────────────────────────────────────────────
	
	/// Extract "pbrMaterial" object from profile.extras
	static QJsonObject extractPBRObject(const ProfilesManager::MaterialProfile &profile);
	
	/// Safely read a string value from PBR JSON object
	static QString readPBRString(const QJsonObject &pbrObj, const char *key, const QString &fallback = QString());
	
	/// Safely read a double value from PBR JSON object
	static double readPBRDouble(const QJsonObject &pbrObj, const char *key, double fallback);
};

// ═══════════════════════════════════════════════════════════════════════════
// Convenience Functions
// ═══════════════════════════════════════════════════════════════════════════

/// Quick check if a material profile should use PBR rendering
inline bool shouldUsePBRRendering(const ProfilesManager::MaterialProfile &profile) {
	return PBRMaterialProfile::hasPBRData(profile);
}

/// Get display name with PBR indicator (for UI lists)
/// Example: "Birch Plywood (3mm) [PBR]"
inline QString profileDisplayNameWithPBR(const ProfilesManager::MaterialProfile &profile) {
	if (PBRMaterialProfile::hasPBRData(profile)) {
		return profile.name + QStringLiteral(" [PBR]");
	}
	return profile.name;
}

} // namespace laserapp
