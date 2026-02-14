# PBR Material System Architecture Design

**Document Version:** 1.0  
**Date:** February 6, 2026  
**Target Application:** LaserApp (C++/Qt6)  

---

## 1. Executive Summary

This document defines the architecture for integrating physically-based rendering (PBR) materials from ambientcg.com into LaserApp's existing material system. The design prioritizes:

- **Immediate availability**: Materials bundled with installer (no first-run download wait)
- **Seamless integration**: Extends existing MaterialProfile without breaking changes
- **Offline-first**: Works without internet connection after installation
- **Lightweight**: 2K textures provide quality/size balance (~15 materials ≈ 150-200 MB)
- **Extensible**: Supports future material additions and user customization

---

## 2. File Structure & Directory Organization

### 2.1 Installed Application Structure

```
LaserApp/
├── LaserApp.exe
├── resources/
│   ├── ai_models/                    [existing]
│   ├── materials/                    [NEW]
│   │   ├── manifest.json            # Material metadata registry
│   │   ├── Wood066/
│   │   │   ├── Color.jpg            # Albedo/diffuse map
│   │   │   ├── Normal.jpg           # Normal/bump map
│   │   │   ├── Roughness.jpg        # Surface roughness
│   │   │   ├── Displacement.jpg     # Height/displacement
│   │   │   └── metadata.json        # Material-specific metadata
│   │   ├── Metal032/
│   │   │   └── [same structure]
│   │   ├── Leather037/
│   │   │   └── [same structure]
│   │   └── [... 12 more materials]
│   └── shaders/                      [existing]
└── ...
```

### 2.2 User Data Directory (AppData)

Following existing pattern (`QStandardPaths::AppDataLocation`):

```
%APPDATA%/LaserApp/                   # Windows: C:\Users\<User>\AppData\Roaming\LaserApp
├── profiles.json                     [existing]
├── autosave.laserapp                 [existing]
├── materials/                        [NEW]
│   ├── cache_index.json             # Downloaded materials cache
│   ├── user_materials/              # User-imported custom materials
│   │   ├── MyCustomWood/
│   │   │   └── [PBR texture set]
│   │   └── ...
│   └── downloads/                    # Future: on-demand downloads
│       └── [additional materials from ambientcg.com]
└── ...
```

### 2.3 Naming Conventions

- **Material Directory**: `{AssetID}` (e.g., `Wood066`, `Metal032`)
- **Texture Files**: Standard PBR naming: `Color.jpg`, `Normal.jpg`, `Roughness.jpg`, `Displacement.jpg`
- **Metadata Files**: `metadata.json` (per-material), `manifest.json` (global registry)
- **Resolutions**: Stored in metadata, not filename (all 2K-JPG for bundled materials)

---

## 3. Data Model Extensions

### 3.1 Enhanced MaterialProfile Structure

**Design Decision**: Extend existing `MaterialProfile` using the `extras` QJsonObject rather than breaking the struct.

```cpp
// In profiles_manager.h (existing struct - NO CHANGES)
struct MaterialProfile {
    QString name;
    double thicknessMm = 0.0;
    double speedMmPerMin = 1000.0;
    int powerPercent = 50;
    QJsonObject extras;  // ← Use this for PBR metadata
};

// New PBR metadata stored in extras:
// {
//   "pbrMaterial": {
//     "assetId": "Wood066",
//     "assetSource": "ambientcg",
//     "colorMapPath": "resources/materials/Wood066/Color.jpg",
//     "normalMapPath": "resources/materials/Wood066/Normal.jpg",
//     "roughnessMapPath": "resources/materials/Wood066/Roughness.jpg",
//     "displacementMapPath": "resources/materials/Wood066/Displacement.jpg",
//     "materialType": "wood",  // enum: wood, metal, leather, etc.
//     "physicalSize": 100.0,   // Real-world texture tile size in mm
//     "textureResolution": "2K"
//   }
// }
```

### 3.2 PBR Material Metadata Schema

**File**: `resources/materials/manifest.json`

```json
{
  "version": "1.0",
  "materials": [
    {
      "assetId": "Wood066",
      "displayName": "Birch Wood",
      "category": "wood",
      "description": "Light birch plywood",
      "source": "ambientcg.com",
      "license": "CC0",
      "resolution": "2K",
      "physicalSizeMm": 100.0,
      "textures": {
        "color": "Wood066/Color.jpg",
        "normal": "Wood066/Normal.jpg",
        "roughness": "Wood066/Roughness.jpg",
        "displacement": "Wood066/Displacement.jpg"
      },
      "bundled": true,
      "downloadUrl": "https://ambientcg.com/get?file=Wood066_2K-JPG.zip",
      "tags": ["natural", "light", "minimal-grain"]
    }
  ]
}
```

**File**: Per-material `metadata.json`

```json
{
  "assetId": "Wood066",
  "displayName": "Birch Wood",
  "category": "wood",
  "ambientcgUrl": "https://ambientcg.com/view?id=Wood066",
  "resolution": "2K",
  "format": "JPG",
  "physicalSizeMm": 100.0,
  "importDate": "2026-02-06T10:00:00Z"
}
```

### 3.3 Material Type Enumeration

Extend existing `MaterialType` enum in [material_preview_3d.h](d:\Github\LaserApp\material_preview_3d.h):

```cpp
enum class MaterialType {
    Wood,           // [existing]
    Plywood,        // [existing]
    MDF,            // [existing]
    Acrylic,        // [existing]
    Leather,        // [existing]
    Cardboard,      // [existing]
    Paper,          // [existing]
    Custom,         // [existing]
    // Add PBR-specific types:
    PBR_Wood,       // ← NEW: Maps to ambientcg Wood assets
    PBR_Metal,      // ← NEW: Maps to ambientcg Metal assets
    PBR_Leather,    // ← NEW: Maps to ambientcg Leather assets
    PBR_Fabric,     // ← NEW
    PBR_Plastic,    // ← NEW
    PBR_Custom      // ← NEW: User-imported PBR materials
};
```

---

## 4. C++ Class Architecture

### 4.1 Core Component: PBRMaterialManager

**File**: `pbr_material_manager.h`

```cpp
#pragma once

#include <QObject>
#include <QString>
#include <QVector>
#include <QImage>
#include <QJsonObject>
#include <memory>

class QNetworkAccessManager;
class QNetworkReply;

namespace laserapp {

// PBR texture set for a material
struct PBRTextures {
    QString assetId;
    QImage colorMap;         // Albedo/diffuse
    QImage normalMap;        // Normal/bump
    QImage roughnessMap;     // Surface roughness
    QImage displacementMap;  // Height/depth
    
    bool isValid() const { return !colorMap.isNull(); }
    bool isComplete() const {
        return !colorMap.isNull() && !normalMap.isNull() &&
               !roughnessMap.isNull() && !displacementMap.isNull();
    }
};

// Metadata for a PBR material asset
struct PBRMaterialMetadata {
    QString assetId;           // e.g., "Wood066"
    QString displayName;       // e.g., "Birch Wood"
    QString category;          // wood, metal, leather, etc.
    QString description;
    QString source;            // "ambientcg.com"
    QString license;           // "CC0"
    QString resolution;        // "2K", "4K", etc.
    double physicalSizeMm;     // Real-world tile size
    
    struct TexturePaths {
        QString color;
        QString normal;
        QString roughness;
        QString displacement;
    } textures;
    
    bool bundled;              // Included in installer
    QString downloadUrl;       // For future on-demand downloads
    QStringList tags;
    
    static PBRMaterialMetadata fromJson(const QJsonObject &obj);
    QJsonObject toJson() const;
};

// Main manager class (singleton)
class PBRMaterialManager : public QObject {
    Q_OBJECT
    
public:
    static PBRMaterialManager &instance();
    
    // Initialization - call once at app startup
    bool initialize();
    
    // Manifest queries
    QVector<PBRMaterialMetadata> allMaterials() const;
    QVector<PBRMaterialMetadata> bundledMaterials() const;
    QVector<PBRMaterialMetadata> materialsByCategory(const QString &category) const;
    PBRMaterialMetadata materialMetadata(const QString &assetId) const;
    
    // Texture loading (cached)
    PBRTextures loadTextures(const QString &assetId);
    QImage loadColorMap(const QString &assetId);
    QImage loadNormalMap(const QString &assetId);
    QImage loadRoughnessMap(const QString &assetId);
    QImage loadDisplacementMap(const QString &assetId);
    
    // Cache management
    void clearCache();
    void preloadBundledTextures();  // Background thread load
    bool isCached(const QString &assetId) const;
    
    // User custom materials
    bool importCustomMaterial(const QString &sourcePath, const QString &displayName);
    bool removeCustomMaterial(const QString &assetId);
    
    // Future: On-demand download (Phase 2)
    void downloadMaterial(const QString &assetId);
    bool isDownloading(const QString &assetId) const;
    
signals:
    void materialsLoaded();
    void materialDownloadProgress(QString assetId, int progress);
    void materialDownloadComplete(QString assetId, bool success);
    void cacheUpdated();
    
private:
    PBRMaterialManager(QObject *parent = nullptr);
    ~PBRMaterialManager() override;
    
    bool loadManifest();
    QString resolveTexturePath(const QString &relativePath) const;
    QImage loadTextureFromPath(const QString &path);
    
    QString manifestPath_;
    QString bundledMaterialsDir_;    // e.g., "resources/materials/"
    QString userMaterialsDir_;       // e.g., "%APPDATA%/LaserApp/materials/user_materials/"
    
    QVector<PBRMaterialMetadata> materials_;
    QHash<QString, PBRTextures> textureCache_;  // assetId -> loaded textures
    
    QNetworkAccessManager *networkManager_ = nullptr;
    QHash<QString, QNetworkReply*> activeDownloads_;
};

} // namespace laserapp
```

### 4.2 Integration Component: PBRMaterialProfile

**File**: `pbr_material_profile.h`

```cpp
#pragma once

#include <QString>
#include <QJsonObject>
#include "profiles_manager.h"

namespace laserapp {

// Helper class to work with PBR-enhanced MaterialProfiles
class PBRMaterialProfile {
public:
    // Extract PBR metadata from MaterialProfile.extras
    static bool hasPBRData(const ProfilesManager::MaterialProfile &profile);
    static QString getPBRAssetId(const ProfilesManager::MaterialProfile &profile);
    static QString getPBRMaterialType(const ProfilesManager::MaterialProfile &profile);
    
    // Create a MaterialProfile with PBR metadata
    static ProfilesManager::MaterialProfile createPBRProfile(
        const QString &name,
        double thicknessMm,
        double speedMmPerMin,
        int powerPercent,
        const QString &assetId,
        const QString &materialType
    );
    
    // Update existing MaterialProfile with PBR data
    static void setPBRData(
        ProfilesManager::MaterialProfile &profile,
        const QString &assetId,
        const QString &materialType
    );
    
    // Remove PBR data from profile
    static void clearPBRData(ProfilesManager::MaterialProfile &profile);
    
    // Get full texture paths
    struct TexturePaths {
        QString colorMap;
        QString normalMap;
        QString roughnessMap;
        QString displacementMap;
    };
    static TexturePaths getTexturePaths(const ProfilesManager::MaterialProfile &profile);
};

} // namespace laserapp
```

### 4.3 ZIP Extraction Utility

**File**: `zip_extractor.h`

```cpp
#pragma once

#include <QString>
#include <QByteArray>

namespace laserapp {

// Lightweight ZIP extraction (NO QuaZIP dependency)
// Uses Qt's built-in QZipReader (private API) or minimal zlib wrapper
class ZipExtractor {
public:
    // Extract specific file from ZIP archive
    static QByteArray extractFile(const QString &zipPath, const QString &fileName);
    
    // Extract all files to destination directory
    static bool extractAll(const QString &zipPath, const QString &destDir);
    
    // List files in ZIP
    static QStringList listFiles(const QString &zipPath);
    
    // Extract ZIP from memory (for downloaded data)
    static bool extractFromMemory(const QByteArray &zipData, const QString &destDir);
};

} // namespace laserapp
```

**Implementation Note**: Use Qt's internal `QZipReader` (available in Qt6) rather than adding QuaZIP dependency:

```cpp
// Implementation will use:
#include <private/qzipreader_p.h>  // Qt6 built-in ZIP support
```

### 4.4 Enhanced MaterialPreview3DWidget

**Modifications to existing** [material_preview_3d.h](d:\Github\LaserApp\material_preview_3d.h):

```cpp
// ADD to existing class:
class MaterialPreview3DWidget final : public QOpenGLWidget, protected QOpenGLFunctions {
    // ... existing members ...
    
public:
    // NEW: Set PBR material with full texture set
    void setPBRMaterial(const QString &assetId);
    void setPBRTextures(const PBRTextures &textures, double physicalSizeMm);
    
    // NEW: Enable/disable PBR rendering mode
    void setPBRRenderingEnabled(bool enabled);
    bool isPBRRenderingEnabled() const { return pbrEnabled_; }
    
private:
    // NEW: Enhanced shader support
    void ensurePBRShaders();
    QOpenGLShaderProgram pbrShaderProg_;  // Full PBR shader
    
    // NEW: PBR texture units
    std::unique_ptr<QOpenGLTexture> pbrNormalTexture_;
    std::unique_ptr<QOpenGLTexture> pbrRoughnessTexture_;
    std::unique_ptr<QOpenGLTexture> pbrDisplacementTexture_;
    
    bool pbrEnabled_ = false;
    double pbrPhysicalSizeMm_ = 100.0;
};
```

---

## 5. Download Strategy

### 5.1 Phase 1: Installer Bundling (Immediate Implementation)

**Approach**: Pre-download and package 15 core materials with installer.

**Process**:
1. **Build-time Script** (`download_pbr_materials.py`):
   ```python
   # Run during installer build
   # Downloads from ambientcg.com API
   # Extracts to resources/materials/
   # Generates manifest.json
   ```

2. **Installer Integration** (Inno Setup - [AxisGlamInstaller.iss](d:\Github\LaserApp\AxisGlamInstaller.iss)):
   ```iss
   [Files]
   Source: "resources\materials\*"; DestDir: "{app}\resources\materials"; Flags: recursesubdirs
   ```

3. **First Launch**: No download needed, materials immediately available.

**Pros**:
- No network dependency at runtime
- Predictable user experience
- Faster material preview
- Works offline

**Cons**:
- Larger installer (~150 MB increase)
- Cannot update materials without app update

### 5.2 Phase 2: On-Demand Download (Future Enhancement)

**Trigger**: User requests material not bundled in installer.

**Flow**:
```
User selects material → Check cache → If not cached:
  ↓
Download ZIP from ambientcg.com
  ↓
Extract to AppData/materials/downloads/
  ↓
Update cache index
  ↓
Load textures → Render
```

**Implementation** (not in initial release):
```cpp
void PBRMaterialManager::downloadMaterial(const QString &assetId) {
    auto meta = materialMetadata(assetId);
    if (meta.assetId.isEmpty() || meta.downloadUrl.isEmpty()) return;
    
    QNetworkRequest req(QUrl(meta.downloadUrl));
    QNetworkReply *reply = networkManager_->get(req);
    
    connect(reply, &QNetworkReply::downloadProgress, this,
            [this, assetId](qint64 recv, qint64 total) {
        int pct = total > 0 ? int(100 * recv / total) : 0;
        emit materialDownloadProgress(assetId, pct);
    });
    
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, assetId]() {
        bool success = (reply->error() == QNetworkReply::NoError);
        if (success) {
            QByteArray zipData = reply->readAll();
            QString destDir = userMaterialsDir_ + "/" + assetId;
            success = ZipExtractor::extractFromMemory(zipData, destDir);
        }
        emit materialDownloadComplete(assetId, success);
        reply->deleteLater();
    });
    
    activeDownloads_[assetId] = reply;
}
```

### 5.3 Caching Strategy

**Memory Cache**: Recently used textures (up to 5 materials, ~50 MB).  
**Disk Cache**: All installed/downloaded materials persistent.  
**Eviction**: LRU for memory cache; disk cache only cleared manually.

**Cache Index** (`AppData/materials/cache_index.json`):
```json
{
  "version": "1.0",
  "lastUpdated": "2026-02-06T10:00:00Z",
  "cached": [
    {
      "assetId": "Wood066",
      "location": "bundled",
      "path": "resources/materials/Wood066",
      "lastAccessed": "2026-02-06T09:45:00Z"
    },
    {
      "assetId": "Fabric050",
      "location": "downloaded",
      "path": "AppData/materials/downloads/Fabric050",
      "downloadDate": "2026-02-05T14:30:00Z",
      "lastAccessed": "2026-02-06T08:12:00Z"
    }
  ]
}
```

---

## 6. Integration Points

### 6.1 ProfilesManager Integration

**Modifications**: None directly to ProfilesManager. Use `extras` field.

**Example Usage**:
```cpp
// Creating a PBR-enabled material profile
auto profile = PBRMaterialProfile::createPBRProfile(
    "Birch Plywood (3mm)",  // name
    3.0,                     // thickness
    800,                     // speed
    60,                      // power
    "Wood066",               // PBR assetId
    "wood"                   // material type
);

ProfilesManager::instance().addMaterial(profile);
```

### 6.2 3D Rendering Pipeline

**Current**: [material_preview_3d.cpp](d:\Github\LaserApp\material_preview_3d.cpp) uses procedural textures.

**Enhanced Flow**:
```
setMaterialType(PBR_Wood)
  ↓
Check if MaterialProfile has PBR data
  ↓
If yes: Load PBR textures from PBRMaterialManager
  ↓
Bind textures to shader (Color, Normal, Roughness, Displacement)
  ↓
Use PBR shader for lighting calculation
  ↓
Render with realistic material appearance
```

**Shader Changes**:
```glsl
// Enhanced fragment shader (add to existing materialFrag)
uniform sampler2D uMaterialTex;      // [existing] Color/albedo
uniform sampler2D uNormalMap;        // [NEW] Normal map
uniform sampler2D uRoughnessMap;     // [NEW] Roughness map
uniform bool uUsePBR;                // [NEW] Enable PBR mode

void main() {
    vec4 albedo = texture(uMaterialTex, vTexCoord);
    
    if (uUsePBR) {
        // Sample PBR textures
        vec3 normal = texture(uNormalMap, vTexCoord).rgb * 2.0 - 1.0;
        float roughness = texture(uRoughnessMap, vTexCoord).r;
        
        // Transform normal from tangent to world space
        vec3 N = normalize(TBN * normal);
        
        // PBR lighting (simplified Cook-Torrance)
        vec3 V = normalize(uCameraPos - vWorldPos);
        vec3 L = normalize(uLightDir);
        vec3 H = normalize(V + L);
        
        float NdotH = max(dot(N, H), 0.0);
        float NdotV = max(dot(N, V), 0.0);
        float NdotL = max(dot(N, L), 0.0);
        
        // Simplified specular (GGX-like)
        float alpha = roughness * roughness;
        float specular = pow(NdotH, (2.0 / (alpha * alpha)) - 2.0);
        
        vec3 diffuse = albedo.rgb * NdotL;
        vec3 spec = vec3(specular) * (1.0 - roughness);
        
        fragColor = vec4(diffuse + spec, albedo.a);
    } else {
        // [existing] Simple diffuse shading
        vec3 n = normalize(vNormal);
        vec3 lightDir = normalize(vec3(0.3, 0.5, 0.8));
        float diff = max(0.3, dot(n, lightDir));
        fragColor = vec4(albedo.rgb * diff, albedo.a);
    }
    
    // [existing] Apply burn effect...
}
```

### 6.3 Material Selection UI

**Location**: Machine configuration dialog (where material profiles are selected).

**New UI Components**:
```
┌─────────────────────────────────────┐
│ Material Library                    │
├─────────────────────────────────────┤
│ ○ Procedural Materials              │
│   - Plywood (3mm)                   │
│   - MDF (6mm)                       │
│   - Acrylic (3mm)                   │
│                                      │
│ ● PBR Materials                      │
│   [Preview]  Birch Wood (3mm)       │ ← Thumbnail preview
│   [Preview]  Oak Plywood (6mm)      │
│   [Preview]  Brushed Aluminum       │
│   [Preview]  Natural Leather        │
│                                      │
│ [ + Import Custom Material... ]     │
└─────────────────────────────────────┘
```

**Code Integration** (add to material selection dialog):
```cpp
// Populate material list with PBR materials
void MaterialSelectionDialog::populateMaterials() {
    // [existing] Add procedural materials
    addProceduralMaterials();
    
    // [NEW] Add PBR materials
    auto &pbrMgr = PBRMaterialManager::instance();
    for (const auto &meta : pbrMgr.bundledMaterials()) {
        // Create preview thumbnail
        QImage colorMap = pbrMgr.loadColorMap(meta.assetId);
        QPixmap preview = QPixmap::fromImage(
            colorMap.scaled(64, 64, Qt::KeepAspectRatio, Qt::SmoothTransformation)
        );
        
        // Add to list with preview
        addMaterialItem(meta.displayName, preview, meta.assetId);
    }
}
```

### 6.4 Startup Initialization

**Location**: `main.cpp` or application initialization.

```cpp
int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    
    // [existing] Initialize app...
    
    // [NEW] Initialize PBR material system
    if (!laserapp::PBRMaterialManager::instance().initialize()) {
        qWarning() << "Failed to load PBR material manifest";
    }
    
    // [NEW - Optional] Preload textures in background thread
    QFuture<void> preload = QtConcurrent::run([]() {
        laserapp::PBRMaterialManager::instance().preloadBundledTextures();
    });
    
    // [existing] Show main window...
}
```

---

## 7. Recommended Initial Material Set

Based on ambientcg.com library and laser cutting use cases:

| Asset ID | Category | Description | Use Case |
|----------|----------|-------------|----------|
| Wood066  | Wood | Birch wood | Light wood projects |
| Wood026  | Wood | Oak plywood | Furniture, boxes |
| Wood027  | Wood | Pine wood | General woodwork |
| Metal032 | Metal | Brushed aluminum | Industrial look |
| Metal034 | Metal | Stainless steel | Modern aesthetic |
| Metal035 | Metal | Copper | Decorative items |
| Leather037 | Leather | Natural leather | Crafts, accessories |
| Leather019 | Leather | Embossed leather | Textured designs |
| Fabric050 | Fabric | Canvas | Signage, patches |
| Plastic001 | Plastic | Matte acrylic | Clean, modern |
| Cardboard001 | Paper | Corrugated cardboard | Prototyping |
| Paper002 | Paper | Kraft paper | Packaging |
| Marble015 | Stone | White marble | Luxury items |
| Concrete028 | Stone | Smooth concrete | Industrial |
| Rubber001 | Rubber | Textured rubber | Grips, gaskets |

**Total**: 15 materials × ~10 MB each = **~150 MB** bundled size.

---

## 8. Qt Components & Libraries Required

### 8.1 Qt Modules (Already Available)

✅ **QtCore** - File I/O, JSON parsing  
✅ **QtNetwork** - QNetworkAccessManager for downloads  
✅ **QtGui** - QImage texture loading  
✅ **QtOpenGL** - PBR shader rendering  
✅ **QtConcurrent** - Background texture loading  

### 8.2 ZIP Library Strategy

**Option A: Qt Built-in (RECOMMENDED)**
```cpp
#include <private/qzipreader_p.h>  // Qt6 internal ZIP reader
```
- **Pros**: No external dependency, lightweight, already in Qt6
- **Cons**: Private API (may change in Qt updates, but stable since Qt5)

**Option B: QuaZIP (if private API is unacceptable)**
```cmake
# CMakeLists.txt
find_package(QuaZIP-Qt6 REQUIRED)
target_link_libraries(LaserApp PRIVATE QuaZIP::QuaZIP)
```
- **Pros**: Public API, feature-rich
- **Cons**: External dependency, larger binary

**Decision**: Use Option A initially; fallback to B if issues arise.

### 8.3 CMakeLists.txt Additions

```cmake
# Add PBR material system sources
qt_add_executable(LaserApp ${LASERAPP_WIN32_FLAG}
    # ... existing sources ...
    
    # PBR Material System
    pbr_material_manager.cpp
    pbr_material_profile.cpp
    zip_extractor.cpp
)

# Enable Qt private headers for QZipReader
target_include_directories(LaserApp PRIVATE
    ${Qt6Core_PRIVATE_INCLUDE_DIRS}
)

# Install material resources
install(DIRECTORY resources/materials
    DESTINATION ${CMAKE_INSTALL_PREFIX}/resources
    COMPONENT runtime
)
```

---

## 9. Implementation Roadmap

### Phase 1: Core Infrastructure (Week 1-2)
1. **PBRMaterialManager** class skeleton
2. **Manifest loading** from JSON
3. **Texture loading** (color maps only)
4. **ZipExtractor** utility (Qt built-in)
5. **Unit tests** for manager & loader

### Phase 2: Rendering Integration (Week 2-3)
6. **PBR shader** implementation (normal + roughness)
7. **MaterialPreview3DWidget** enhancements
8. **Texture caching** mechanism
9. **Performance testing** (multiple materials)

### Phase 3: Data Integration (Week 3-4)
10. **PBRMaterialProfile** helper class
11. **ProfilesManager** integration (use extras field)
12. **Default PBR profiles** (extend loadDefaults())
13. **Migration** for existing profiles

### Phase 4: UI/UX (Week 4-5)
14. **Material selection UI** with thumbnails
15. **Preview pane** with PBR rendering toggle
16. **Settings page** for cache management
17. **User testing** & feedback

### Phase 5: Installer & Distribution (Week 5-6)
18. **Build script** to download materials
19. **Inno Setup** integration
20. **Installer testing** (fresh install)
21. **Documentation** update (user guide)

### Future: On-Demand Download (Phase 2 - Optional)
22. Network download manager
23. Progress UI
24. Material browser (online catalog)

---

## 10. Performance Considerations

### 10.1 Memory Management

**Texture Memory Usage** (per material, 2K resolution):
- Color map: 2048×2048×4 = 16 MB (RGBA)
- Normal map: 16 MB
- Roughness: 4 MB (grayscale)
- Displacement: 4 MB (grayscale)
- **Total**: ~40 MB per full material set

**Cache Strategy**:
- Keep **5 most recent** materials in memory (~200 MB)
- Lazy-load on demand
- Compress textures to GPU-native formats (DXT5/BC7)

### 10.2 Loading Optimization

```cpp
// Background loading to avoid UI freeze
void PBRMaterialManager::preloadBundledTextures() {
    for (const auto &meta : bundledMaterials()) {
        // Load in background thread
        QFuture<PBRTextures> future = QtConcurrent::run([this, meta]() {
            return loadTextures(meta.assetId);
        });
        // Cache will be populated asynchronously
    }
}
```

### 10.3 GPU Optimization

- **Generate mipmaps** for all textures (reduces aliasing)
- **Use GPU compression** (DXT/BC formats) to save VRAM
- **Bind textures once** per frame (minimize state changes)
- **Cull back faces** (most laser-cut materials are flat)

---

## 11. Testing Strategy

### 11.1 Unit Tests

```cpp
// test_pbr_material_manager.cpp
void TestPBRMaterialManager::testManifestLoading() {
    auto &mgr = PBRMaterialManager::instance();
    QVERIFY(mgr.initialize());
    QVERIFY(mgr.allMaterials().size() >= 15);
    
    auto wood066 = mgr.materialMetadata("Wood066");
    QCOMPARE(wood066.assetId, "Wood066");
    QCOMPARE(wood066.category, "wood");
}

void TestPBRMaterialManager::testTextureLoading() {
    auto &mgr = PBRMaterialManager::instance();
    QImage colorMap = mgr.loadColorMap("Wood066");
    QVERIFY(!colorMap.isNull());
    QCOMPARE(colorMap.width(), 2048);
    QCOMPARE(colorMap.height(), 2048);
}
```

### 11.2 Integration Tests

- Load PBR profile into ProfilesManager
- Render material in MaterialPreview3DWidget
- Verify correct texture binding in OpenGL
- Test cache eviction behavior

### 11.3 Performance Benchmarks

- Time to load 1 material: < 200ms
- Time to switch materials: < 50ms (cached)
- Memory usage with 10 materials loaded: < 400 MB
- Render FPS with PBR shading: > 30 FPS (1920×1080)

---

## 12. Security & Licensing

### 12.1 License Compliance

- **ambientcg.com materials**: CC0 (Public Domain)
- **No attribution required** (but good practice to credit)
- **Commercial use**: Allowed
- **Redistribution**: Allowed (perfect for bundling)

### 12.2 Security Considerations

**ZIP Extraction**:
- Validate ZIP file integrity (check magic bytes)
- Prevent directory traversal (sanitize paths)
- Limit extraction size (max 100 MB per material)

**Network Downloads** (Phase 2):
- Use HTTPS only
- Verify SSL certificates
- Timeout after 60 seconds
- Handle redirects safely

---

## 13. Maintenance & Updates

### 13.1 Adding New Materials

**Process**:
1. Download ZIP from ambientcg.com
2. Extract to `resources/materials/{AssetID}/`
3. Update `manifest.json` with new entry
4. Generate thumbnail (64×64 preview)
5. Test in MaterialPreview3DWidget
6. Commit to repository

**Script**: `tools/add_material.py`
```bash
python tools/add_material.py --asset-id Fabric075 --category fabric
```

### 13.2 Version Management

**Manifest versioning**:
```json
{
  "version": "1.1",  // Increment when adding/removing materials
  "appMinVersion": "2.0.0",  // Minimum LaserApp version required
  "materials": [...]
}
```

**Backward compatibility**:
- Old profiles without PBR data: Fall back to procedural textures
- Missing texture files: Use solid color placeholder
- Unknown material types: Default to "Custom"

---

## 14. Alternative Approaches Considered

### 14.1 ❌ Runtime Download Only (Rejected)

**Why rejected**: Poor user experience (network dependency, slow first use).

### 14.2 ❌ Procedural PBR Textures (Rejected)

**Why rejected**: Quality insufficient for realistic previews; complex to implement.

### 14.3 ❌ Cloud Texture Streaming (Rejected)

**Why rejected**: Adds complexity, requires server infrastructure, privacy concerns.

### 14.4 ✅ Hybrid Bundled + Optional Download (Selected)

**Why selected**: Best of both worlds—immediate availability with extensibility.

---

## 15. Summary & Next Steps

### Key Decisions

1. **File Storage**: Bundle in `resources/materials/`, user additions in `AppData/`
2. **Data Model**: Extend MaterialProfile.extras (non-breaking)
3. **ZIP Library**: Qt's built-in QZipReader (no external deps)
4. **Download Strategy**: Phase 1 bundled, Phase 2 on-demand
5. **Material Count**: 15 core materials (~150 MB)

### Immediate Actions

1. Create header files for PBRMaterialManager, PBRMaterialProfile, ZipExtractor
2. Design JSON schemas for manifest and metadata
3. Set up build script to download materials from ambientcg.com
4. Prototype PBR shader (normal + roughness maps)
5. Create test fixture with 3 sample materials

### Success Metrics

- ✅ Materials load in < 200ms
- ✅ Installer size increase < 200 MB
- ✅ Zero runtime crashes
- ✅ 90% positive user feedback on realism
- ✅ No breaking changes to existing profiles

---

**Document Status**: Ready for Implementation  
**Review**: Engineering team, UI/UX team  
**Approval**: Project lead

---

*End of Design Document*
