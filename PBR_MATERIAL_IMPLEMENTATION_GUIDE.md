# PBR Material System - Quick Implementation Guide

This guide provides step-by-step instructions for implementing the PBR material system in LaserApp.

## Prerequisites

- Read the full design document: [PBR_MATERIAL_SYSTEM_DESIGN.md](PBR_MATERIAL_SYSTEM_DESIGN.md)
- Familiarity with Qt6, C++17, OpenGL 3.3+
- Python 3.7+ with `requests` library (for build script)

---

## Phase 1: Core Infrastructure (Week 1-2)

### Step 1.1: Set Up Build Script

```bash
# Install Python dependencies
pip install requests Pillow

# Run downloader (downloads to resources/materials/)
python tools/download_pbr_materials.py --resolution 2K

# Verify downloads
ls resources/materials/
# Should show: manifest.json, Wood066/, Metal032/, etc.
```

### Step 1.2: Implement ZipExtractor

Create `zip_extractor.cpp`:

```cpp
#include "zip_extractor.h"
#include <private/qzipreader_p.h>  // Qt6 built-in
#include <QDir>
#include <QFile>
#include <QDebug>

namespace laserapp {

// Static error storage (thread-local)
static thread_local QString lastErrorMessage;

void ZipExtractor::setError(const QString &msg) {
    lastErrorMessage = msg;
}

QString ZipExtractor::lastError() {
    return lastErrorMessage;
}

bool ZipExtractor::extractAll(const QString &zipPath, const QString &destDir, bool overwrite) {
    QZipReader zip(zipPath);
    if (!zip.isReadable()) {
        setError("ZIP file not readable");
        return false;
    }
    
    QDir().mkpath(destDir);
    
    bool success = true;
    for (const auto &fileInfo : zip.fileInfoList()) {
        if (fileInfo.isDir) continue;
        
        QString safePath = sanitizePath(fileInfo.filePath);
        if (safePath.isEmpty()) {
            qWarning() << "Skipping unsafe path:" << fileInfo.filePath;
            continue;
        }
        
        QString fullPath = destDir + "/" + safePath;
        QFileInfo fi(fullPath);
        QDir().mkpath(fi.path());
        
        if (!overwrite && fi.exists()) continue;
        
        QByteArray data = zip.fileData(fileInfo.filePath);
        if (!writeFile(fullPath, data, overwrite)) {
            success = false;
        }
    }
    
    return success;
}

QString ZipExtractor::sanitizePath(const QString &path) {
    QString clean = path.trimmed();
    
    // Remove absolute paths
    if (clean.startsWith('/') || clean.startsWith('\\')) {
        clean = clean.mid(1);
    }
    
    // Check for drive letters (Windows)
    if (clean.length() >= 2 && clean[1] == ':') {
        return QString();  // Invalid
    }
    
    // Remove ".." components
    QStringList parts = clean.split('/');
    QStringList safe;
    for (const QString &part : parts) {
        if (part == "..") continue;
        if (part == ".") continue;
        if (part.isEmpty()) continue;
        safe.append(part);
    }
    
    return safe.join('/');
}

// ... implement other methods similarly

} // namespace laserapp
```

### Step 1.3: Implement PBRMaterialManager

Create `pbr_material_manager.cpp`:

```cpp
#include "pbr_material_manager.h"
#include <QFile>
#include <QDir>
#include <QJsonDocument>
#include <QJsonArray>
#include <QStandardPaths>
#include <QCoreApplication>
#include <QDebug>

namespace laserapp {

PBRMaterialManager &PBRMaterialManager::instance() {
    static PBRMaterialManager mgr;
    return mgr;
}

PBRMaterialManager::PBRMaterialManager(QObject *parent)
    : QObject(parent)
{
    // Set up paths
    const QString exeDir = QCoreApplication::applicationDirPath();
    const QString appData = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    
    bundledMaterialsDir_ = exeDir + "/resources/materials";
    userMaterialsDir_ = appData + "/materials/user_materials";
    downloadedMaterialsDir_ = appData + "/materials/downloads";
    manifestPath_ = bundledMaterialsDir_ + "/manifest.json";
    
    QDir().mkpath(userMaterialsDir_);
    QDir().mkpath(downloadedMaterialsDir_);
}

bool PBRMaterialManager::initialize() {
    if (initialized_) return true;
    
    qDebug() << "PBRMaterialManager: Initializing...";
    qDebug() << "  Manifest path:" << manifestPath_;
    
    if (!loadManifest()) {
        qWarning() << "Failed to load manifest";
        return false;
    }
    
    loadCustomMaterialsIndex();
    
    initialized_ = true;
    emit materialsLoaded();
    
    qDebug() << "PBRMaterialManager: Ready (" << materials_.size() << "materials)";
    return true;
}

bool PBRMaterialManager::loadManifest() {
    QFile file(manifestPath_);
    if (!file.exists()) {
        qWarning() << "Manifest not found:" << manifestPath_;
        return false;
    }
    
    if (!file.open(QIODevice::ReadOnly)) {
        qWarning() << "Cannot open manifest:" << file.errorString();
        return false;
    }
    
    QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    file.close();
    
    if (!doc.isObject()) {
        qWarning() << "Invalid manifest JSON";
        return false;
    }
    
    QJsonObject root = doc.object();
    QJsonArray mats = root.value("materials").toArray();
    
    materials_.clear();
    materialIndexMap_.clear();
    
    int index = 0;
    for (const QJsonValue &val : mats) {
        PBRMaterialMetadata meta = PBRMaterialMetadata::fromJson(val.toObject());
        if (meta.isValid()) {
            materials_.append(meta);
            materialIndexMap_[meta.assetId] = index++;
        }
    }
    
    qDebug() << "Loaded" << materials_.size() << "materials from manifest";
    return !materials_.isEmpty();
}

PBRTextures PBRMaterialManager::loadTextures(const QString &assetId) {
    // Check cache first
    if (textureCache_.contains(assetId)) {
        touchCacheEntry(assetId);
        return textureCache_[assetId];
    }
    
    PBRTextures textures;
    textures.assetId = assetId;
    
    // Load texture maps
    textures.colorMap = loadColorMap(assetId);
    textures.normalMap = loadNormalMap(assetId);
    textures.roughnessMap = loadRoughnessMap(assetId);
    textures.displacementMap = loadDisplacementMap(assetId);
    
    // Cache if valid
    if (textures.isValid()) {
        textureCache_[assetId] = textures;
        touchCacheEntry(assetId);
        enforceCacheLimit();
        emit cacheUpdated();
    }
    
    return textures;
}

QImage PBRMaterialManager::loadColorMap(const QString &assetId) {
    auto meta = materialMetadata(assetId);
    if (!meta.isValid()) return QImage();
    
    QString path = resolveTexturePath(meta.textures.color);
    return loadTextureFromPath(path);
}

// ... implement other texture loaders similarly

QString PBRMaterialManager::resolveTexturePath(const QString &relativePath) const {
    // Check bundled resources first
    QString bundled = bundledMaterialsDir_ + "/" + relativePath;
    if (QFile::exists(bundled)) return bundled;
    
    // Check user materials
    QString user = userMaterialsDir_ + "/" + relativePath;
    if (QFile::exists(user)) return user;
    
    // Check downloads
    QString downloaded = downloadedMaterialsDir_ + "/" + relativePath;
    if (QFile::exists(downloaded)) return downloaded;
    
    qWarning() << "Texture not found:" << relativePath;
    return QString();
}

QImage PBRMaterialManager::loadTextureFromPath(const QString &path) {
    if (path.isEmpty()) return QImage();
    
    QImage img(path);
    if (img.isNull()) {
        qWarning() << "Failed to load texture:" << path;
    }
    return img;
}

// ... continue implementation

} // namespace laserapp
```

### Step 1.4: Add to CMakeLists.txt

```cmake
# In qt_add_executable(LaserApp ...)
qt_add_executable(LaserApp ${LASERAPP_WIN32_FLAG}
    # ... existing sources ...
    
    # PBR Material System
    pbr_material_manager.cpp
    pbr_material_manager.h
    pbr_material_profile.cpp
    pbr_material_profile.h
    zip_extractor.cpp
    zip_extractor.h
)

# Enable Qt private headers
target_include_directories(LaserApp PRIVATE
    ${Qt6Core_PRIVATE_INCLUDE_DIRS}
)

# Install material resources
install(DIRECTORY ${CMAKE_SOURCE_DIR}/resources/materials
    DESTINATION resources
    COMPONENT runtime
)
```

### Step 1.5: Initialize in main.cpp

```cpp
// In main.cpp, after QApplication initialization
#include "pbr_material_manager.h"

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    
    // ... existing initialization ...
    
    // Initialize PBR material system
    if (!laserapp::PBRMaterialManager::instance().initialize()) {
        qWarning() << "Failed to initialize PBR materials (non-fatal)";
    }
    
    // ... rest of main ...
}
```

---

## Phase 2: Rendering Integration (Week 2-3)

### Step 2.1: Enhance MaterialPreview3DWidget Shaders

Modify [material_preview_3d.cpp](material_preview_3d.cpp):

```cpp
// In ensureShaders(), add PBR shader
const char *pbrFrag = R"(
    #version 330 core
    in vec3 vNormal;
    in vec2 vTexCoord;
    in vec3 vWorldPos;
    in mat3 vTBN;  // Tangent-Bitangent-Normal matrix
    
    uniform sampler2D uMaterialTex;
    uniform sampler2D uNormalMap;
    uniform sampler2D uRoughnessMap;
    uniform bool uUsePBR;
    uniform vec3 uCameraPos;
    uniform vec3 uLightDir;
    uniform float uMaterialTexScale;
    
    out vec4 fragColor;
    
    void main() {
        vec2 uv = vTexCoord * uMaterialTexScale;
        
        // Sample textures
        vec4 albedo = texture(uMaterialTex, uv);
        vec3 normalTS = texture(uNormalMap, uv).rgb * 2.0 - 1.0;  // Tangent space
        float roughness = texture(uRoughnessMap, uv).r;
        
        // Transform normal to world space
        vec3 N = normalize(uUsePBR ? (vTBN * normalTS) : vNormal);
        
        // Basic PBR (simplified Cook-Torrance)
        vec3 V = normalize(uCameraPos - vWorldPos);
        vec3 L = normalize(uLightDir);
        vec3 H = normalize(V + L);
        
        float NdotL = max(dot(N, L), 0.0);
        float NdotH = max(dot(N, H), 0.0);
        
        // Diffuse
        vec3 diffuse = albedo.rgb * NdotL;
        
        // Specular (simplified)
        float alpha = roughness * roughness;
        float denom = (NdotH * NdotH * (alpha - 1.0) + 1.0);
        float D = alpha / (3.14159 * denom * denom + 0.001);
        vec3 specular = vec3(D) * (1.0 - roughness) * NdotL;
        
        // Ambient
        vec3 ambient = albedo.rgb * 0.1;
        
        fragColor = vec4(ambient + diffuse + specular * 0.3, albedo.a);
    }
)";

pbrShaderProg_.addShaderFromSourceCode(QOpenGLShader::Vertex, materialVert);
pbrShaderProg_.addShaderFromSourceCode(QOpenGLShader::Fragment, pbrFrag);
pbrShaderProg_.link();
```

### Step 2.2: Add PBR Texture Binding

```cpp
void MaterialPreview3DWidget::setPBRMaterial(const QString &assetId) {
    makeCurrent();
    
    auto &mgr = laserapp::PBRMaterialManager::instance();
    auto textures = mgr.loadTextures(assetId);
    
    if (!textures.isValid()) {
        qWarning() << "Failed to load PBR textures for" << assetId;
        doneCurrent();
        return;
    }
    
    // Upload to GPU
    pbrColorTexture_.reset(new QOpenGLTexture(textures.colorMap.mirrored()));
    pbrNormalTexture_.reset(new QOpenGLTexture(textures.normalMap.mirrored()));
    pbrRoughnessTexture_.reset(new QOpenGLTexture(textures.roughnessMap.mirrored()));
    
    pbrEnabled_ = true;
    
    doneCurrent();
    update();
}
```

---

## Phase 3: ProfilesManager Integration (Week 3-4)

### Step 3.1: Extend loadDefaults()

Modify [profiles_manager.cpp](profiles_manager.cpp):

```cpp
bool ProfilesManager::loadDefaults() {
    // ... existing procedural materials ...
    
    // Add PBR materials (if available)
    if (laserapp::PBRMaterialManager::instance().isInitialized()) {
        auto pbrMats = laserapp::PBRMaterialManager::instance().bundledMaterials();
        
        for (const auto &meta : pbrMats) {
            // Create profile with PBR metadata
            auto profile = laserapp::PBRMaterialProfile::createPBRProfile(
                meta.displayName + " (3mm)",  // Name
                3.0,                           // Default thickness
                800,                           // Speed
                60,                            // Power
                meta.assetId,
                meta.category
            );
            
            materials_.push_back(profile);
        }
    }
    
    // ... rest of method ...
}
```

---

## Phase 4: UI Integration (Week 4-5)

### Step 4.1: Material Selection Dialog

Create thumbnail-based material picker:

```cpp
// In material selection UI
void populateMaterialList() {
    auto &pbrMgr = laserapp::PBRMaterialManager::instance();
    
    for (const auto &meta : pbrMgr.bundledMaterials()) {
        // Load thumbnail
        QImage thumb = pbrMgr.loadColorMap(meta.assetId)
            .scaled(64, 64, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        
        QListWidgetItem *item = new QListWidgetItem(QIcon(QPixmap::fromImage(thumb)), 
                                                     meta.displayName);
        item->setData(Qt::UserRole, meta.assetId);
        listWidget->addItem(item);
    }
}
```

---

## Phase 5: Installer Integration (Week 5-6)

### Step 5.1: Run Build Script

Add to build process (e.g., `build_laserapp.bat`):

```batch
@echo off
echo Downloading PBR materials...
python tools\download_pbr_materials.py --output resources\materials --resolution 2K
if errorlevel 1 (
    echo WARNING: Material download failed, using existing materials
)
```

### Step 5.2: Update Inno Setup

Modify [AxisGlamInstaller.iss](AxisGlamInstaller.iss):

```iss
[Files]
; Existing files...

; PBR Materials (new)
Source: "resources\materials\manifest.json"; DestDir: "{app}\resources\materials"; Flags: ignoreversion
Source: "resources\materials\Wood066\*"; DestDir: "{app}\resources\materials\Wood066"; Flags: ignoreversion recursesubdirs
Source: "resources\materials\Metal032\*"; DestDir: "{app}\resources\materials\Metal032"; Flags: ignoreversion recursesubdirs
; ... add all 15 materials ...
```

---

## Testing Checklist

- [ ] Manifest loads without errors
- [ ] All 15 materials can be loaded
- [ ] Textures display correctly in 3D preview
- [ ] Material profiles save/load with PBR metadata
- [ ] Cache limits work (no memory leaks)
- [ ] Installer includes all materials
- [ ] Works on clean install (fresh PC)
- [ ] Performance: 30+ FPS with PBR enabled

---

## Common Issues & Solutions

**Issue**: QZipReader not found  
**Solution**: Enable Qt private headers in CMake:
```cmake
target_include_directories(LaserApp PRIVATE ${Qt6Core_PRIVATE_INCLUDE_DIRS})
```

**Issue**: Textures not loading  
**Solution**: Check paths with `qDebug() << QDir::currentPath()` and `QFile::exists()`

**Issue**: Installer too large  
**Solution**: Use 2K textures instead of 4K, compress JPG at 80% quality

**Issue**: Slow first load  
**Solution**: Call `preloadBundledTextures()` in background thread at startup

---

## Next Steps After Implementation

1. User testing with 3D preview
2. Performance profiling (large materials)
3. Add material browser UI (search/filter)
4. Implement Phase 2 (on-demand download)
5. Add user material import wizard
6. Create video tutorial for users

---

## Support & Resources

- Design doc: `PBR_MATERIAL_SYSTEM_DESIGN.md`
- ambientcg.com API: https://ambientcg.com/api/v2/docs
- Qt6 Private APIs: https://doc.qt.io/qt-6/qtcore-index.html
- PBR Theory: https://learnopengl.com/PBR/Theory

For questions, contact the LaserApp dev team.
