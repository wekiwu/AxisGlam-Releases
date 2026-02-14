# PBR Material System - Design Summary

**Status:** ✅ Design Complete - Ready for Implementation  
**Date:** February 6, 2026  
**Designer:** GitHub Copilot (Claude Sonnet 4.5)

---

## 📋 Quick Reference

### Documentation Files Created

1. **[PBR_MATERIAL_SYSTEM_DESIGN.md](PBR_MATERIAL_SYSTEM_DESIGN.md)** (15,000 words)
   - Complete technical design document
   - File structure, data models, class definitions
   - Download strategy, integration points
   - Implementation roadmap (6-week plan)
   - Performance considerations & testing

2. **[PBR_MATERIAL_IMPLEMENTATION_GUIDE.md](PBR_MATERIAL_IMPLEMENTATION_GUIDE.md)**
   - Step-by-step implementation instructions
   - Code examples for each phase
   - CMakeLists.txt modifications
   - Common issues & solutions

3. **[PBR_ARCHITECTURE_DIAGRAM.txt](PBR_ARCHITECTURE_DIAGRAM.txt)**
   - Visual ASCII architecture diagram
   - Data flow examples
   - Memory/performance profile
   - Component interaction maps

4. **Header Files (Architecture Skeletons)**
   - `pbr_material_manager.h` - Core material manager (singleton)
   - `pbr_material_profile.h` - MaterialProfile helper utilities
   - `zip_extractor.h` - ZIP extraction (Qt built-in, no external deps)

5. **Build & Deployment**
   - `tools/download_pbr_materials.py` - Material downloader script
   - `resources/materials/manifest.json` - Sample material registry
   - `resources/materials/manifest_schema.json` - JSON schema

---

## 🎯 Key Design Decisions

| Aspect | Decision | Rationale |
|--------|----------|-----------|
| **Material Source** | ambientcg.com (CC0 license) | Free, high-quality, no attribution required |
| **Resolution** | 2K-JPG | Good quality/size balance (~10 MB per material) |
| **Material Count** | 15 core materials (Phase 1) | Covers common laser cutting use cases |
| **Distribution** | Bundled with installer | Immediate availability, no network dependency |
| **Integration** | MaterialProfile.extras field | Non-breaking, backward compatible |
| **ZIP Library** | Qt6 QZipReader (private API) | No external dependencies needed |
| **Cache Strategy** | LRU, max 5 materials (~200 MB) | Balance performance vs memory |
| **Rendering** | PBR shader (Cook-Torrance) | Realistic material appearance |

---

## 📦 Bundled Materials (15 Total, ~150 MB)

### Woods (3)
- **Wood066** - Birch Wood (light, minimal grain)
- **Wood026** - Oak Plywood (medium, natural grain)
- **Wood027** - Pine Wood (yellowish, knotty)

### Metals (3)
- **Metal032** - Brushed Aluminum (industrial, linear grain)
- **Metal034** - Stainless Steel (polished, reflective)
- **Metal035** - Copper (warm tone, oxidized)

### Leather (2)
- **Leather037** - Natural Leather (brown, textured)
- **Leather019** - Embossed Leather (pattern)

### Other Materials (7)
- **Fabric050** - Canvas (woven texture)
- **Plastic001** - Matte Acrylic (smooth, modern)
- **Cardboard001** - Corrugated Cardboard (rippled)
- **Paper002** - Kraft Paper (tan, fibrous)
- **Marble015** - White Marble (luxury, veined)
- **Concrete028** - Smooth Concrete (industrial)
- **Rubber001** - Textured Rubber (grippy)

---

## 🏗️ Architecture Overview

```
User Interface (Qt Widgets)
    ↓
PBRMaterialManager (Singleton) ←→ PBRMaterialProfile (Helper)
    ↓                                      ↓
Texture Cache (LRU)                ProfilesManager (Existing)
    ↓                                      ↓
File System                         JSON Storage (profiles.json)
    ↓
Bundled: resources/materials/
User:    %APPDATA%/LaserApp/materials/
```

### Key Classes

**PBRMaterialManager** (Singleton)
- Load manifest.json
- Cache textures (LRU eviction)
- Resolve texture paths (bundled → user → downloads)
- Future: Network downloads

**PBRMaterialProfile** (Static Helpers)
- Create PBR-enabled MaterialProfiles
- Extract PBR metadata from extras field
- Type-safe JSON access

**ZipExtractor** (Static Utility)
- Extract ZIP archives (Qt QZipReader)
- Path sanitization (security)
- Memory/file extraction

---

## 🔄 Implementation Phases

### Phase 1: Core Infrastructure (Week 1-2)
✅ Design complete  
⬜ Implement PBRMaterialManager  
⬜ Implement ZipExtractor  
⬜ Load manifest.json  
⬜ Basic texture loading  

### Phase 2: Rendering (Week 2-3)
⬜ PBR shader (normal + roughness)  
⬜ MaterialPreview3DWidget integration  
⬜ Texture caching  
⬜ Performance testing  

### Phase 3: Data Integration (Week 3-4)
⬜ PBRMaterialProfile helpers  
⬜ ProfilesManager integration  
⬜ Default PBR profiles  
⬜ Save/load with PBR metadata  

### Phase 4: UI/UX (Week 4-5)
⬜ Material selection with thumbnails  
⬜ PBR preview toggle  
⬜ Cache management UI  
⬜ User testing  

### Phase 5: Installer (Week 5-6)
⬜ Build script integration  
⬜ Inno Setup modifications  
⬜ Installer testing  
⬜ Documentation  

### Phase 6: Future Enhancements
⬜ On-demand downloads  
⬜ Material browser UI  
⬜ User material import wizard  
⬜ Cloud sync (optional)  

---

## 📊 Performance Targets

| Metric | Target | Notes |
|--------|--------|-------|
| Load time (uncached) | < 200 ms | First-time load per material |
| Load time (cached) | < 10 ms | Already in memory |
| Render FPS | > 30 FPS | 1920×1080 with PBR enabled |
| Memory usage | < 400 MB | 10 materials cached |
| Installer size | < 200 MB | Material bundle overhead |
| Cache hit rate | > 90% | Typical usage pattern |

---

## 🔧 Build Process

### Developer Build
```bash
# Download materials (run once or when adding new materials)
python tools/download_pbr_materials.py --resolution 2K

# Build as usual
cmake --build build --config Release
```

### Installer Build
```bash
# Materials auto-downloaded if missing
build_laserapp.bat Release

# Inno Setup packages materials
build_installer.bat
```

---

## 🧪 Testing Checklist

**Unit Tests**
- [ ] Manifest loading
- [ ] Texture loading (all 15 materials)
- [ ] Cache eviction (LRU)
- [ ] Path resolution
- [ ] ZIP extraction
- [ ] JSON serialization

**Integration Tests**
- [ ] ProfilesManager with PBR data
- [ ] 3D preview rendering
- [ ] Material switching
- [ ] Cache performance

**System Tests**
- [ ] Fresh install (clean PC)
- [ ] Materials immediately available
- [ ] Works offline
- [ ] No crashes
- [ ] Installer size < 600 MB

**Performance Tests**
- [ ] Load 15 materials sequentially
- [ ] Render at 1080p (>30 FPS)
- [ ] Memory usage stays < 400 MB
- [ ] No memory leaks

---

## 📚 Material Data Flow Example

```
User selects "Birch Wood (3mm)"
    ↓
ProfilesManager.materialByName("Birch Wood (3mm)")
    ↓
profile.extras["pbrMaterial"]["assetId"] = "Wood066"
    ↓
MaterialPreview3DWidget.setPBRMaterial("Wood066")
    ↓
PBRMaterialManager.loadTextures("Wood066")
    ↓
Check cache → MISS
    ↓
Load from disk: resources/materials/Wood066/
    ├─ Color.jpg (2048×2048, 16 MB)
    ├─ Normal.jpg (2048×2048, 16 MB)
    ├─ Roughness.jpg (2048×2048, 4 MB)
    └─ Displacement.jpg (2048×2048, 4 MB)
    ↓
Upload to GPU (QOpenGLTexture)
    ↓
PBR shader renders with normal mapping
    ↓
User sees realistic wood texture!
```

---

## 🗂️ File Structure After Implementation

```
LaserApp/
├── main.cpp                                [MODIFIED: Initialize PBRMaterialManager]
├── CMakeLists.txt                          [MODIFIED: Add PBR sources, install materials]
├── pbr_material_manager.h/.cpp             [NEW]
├── pbr_material_profile.h/.cpp             [NEW]
├── zip_extractor.h/.cpp                    [NEW]
├── material_preview_3d.h/.cpp              [MODIFIED: Add PBR shader, texture binding]
├── profiles_manager.cpp                    [MODIFIED: Add PBR profiles to defaults]
├── resources/
│   └── materials/
│       ├── manifest.json                   [NEW]
│       ├── manifest_schema.json            [NEW]
│       ├── Wood066/                        [NEW]
│       │   ├── Color.jpg
│       │   ├── Normal.jpg
│       │   ├── Roughness.jpg
│       │   ├── Displacement.jpg
│       │   ├── thumbnail.jpg
│       │   └── metadata.json
│       └── [14 more materials...]
├── tools/
│   └── download_pbr_materials.py           [NEW]
├── AxisGlamInstaller.iss                   [MODIFIED: Include materials]
└── build_laserapp.bat                      [MODIFIED: Run material downloader]
```

---

## 🚀 Quick Start for Implementer

1. **Read design doc** (15 minutes)
   - `PBR_MATERIAL_SYSTEM_DESIGN.md` - Sections 1-5

2. **Review architecture** (10 minutes)
   - `PBR_ARCHITECTURE_DIAGRAM.txt`

3. **Download materials** (5 minutes)
   ```bash
   pip install requests Pillow
   python tools/download_pbr_materials.py
   ```

4. **Follow implementation guide** (Step-by-step)
   - `PBR_MATERIAL_IMPLEMENTATION_GUIDE.md`

5. **Start with Phase 1** (Week 1-2)
   - Implement `ZipExtractor` (simplest)
   - Implement `PBRMaterialManager` (core)
   - Add unit tests

---

## 🔗 External Resources

- **ambientcg.com API**: https://ambientcg.com/api/v2/docs
- **Qt6 Private QZipReader**: https://doc.qt.io/qt-6/qzipreader.html
- **PBR Theory**: https://learnopengl.com/PBR/Theory
- **Cook-Torrance BRDF**: https://en.wikipedia.org/wiki/Specular_highlight#Cook%E2%80%93Torrance_model

---

## 🎨 Sample Material Profile (JSON)

```json
{
  "name": "Birch Plywood (3mm)",
  "thicknessMm": 3.0,
  "speedMmPerMin": 800.0,
  "powerPercent": 60,
  "extras": {
    "pbrMaterial": {
      "assetId": "Wood066",
      "assetSource": "ambientcg",
      "materialType": "wood",
      "physicalSizeMm": 100.0,
      "textureResolution": "2K",
      "colorMapPath": "resources/materials/Wood066/Color.jpg",
      "normalMapPath": "resources/materials/Wood066/Normal.jpg",
      "roughnessMapPath": "resources/materials/Wood066/Roughness.jpg",
      "displacementMapPath": "resources/materials/Wood066/Displacement.jpg"
    }
  }
}
```

---

## ✅ Success Criteria

- ✅ Design phase complete
- ⬜ All 15 materials load without errors
- ⬜ 3D preview shows realistic textures
- ⬜ Performance: >30 FPS with PBR
- ⬜ Installer includes materials (<600 MB total)
- ⬜ Works on fresh Windows install
- ⬜ No memory leaks after 1 hour use
- ⬜ 90% user satisfaction (realistic appearance)

---

## 📝 Notes for Future Maintainers

### Adding New Materials
1. Update `tools/download_pbr_materials.py` DEFAULT_MATERIALS list
2. Run: `python tools/download_pbr_materials.py --force`
3. Verify textures in `resources/materials/{AssetID}/`
4. Commit to repository
5. Rebuild installer

### Updating Material URLs
- Check ambientcg.com API for changes: `https://ambientcg.com/api/v2/full_json`
- Update DOWNLOAD_URL_TEMPLATE in download script if needed

### Performance Tuning
- Adjust `maxCacheSize_` in PBRMaterialManager (default: 5)
- Use 1K textures for low-end systems
- Compress textures to DXT/BC format for GPU

### Troubleshooting
- Enable debug logging: `qSetMessagePattern("%{time} [%{type}] %{message}");`
- Check manifest path: `qDebug() << PBRMaterialManager::instance().manifestPath();`
- Verify Qt private headers: `#include <private/qzipreader_p.h>`

---

## 🏆 Credits

**Design & Architecture:** GitHub Copilot (Claude Sonnet 4.5)  
**Material Source:** ambientcg.com (CC0 Public Domain)  
**Target App:** LaserApp (C++/Qt6 laser cutting software)  
**Date:** February 6, 2026

---

*This design represents ~6 weeks of implementation work and provides a solid foundation for realistic material rendering in LaserApp.*
