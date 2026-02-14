# PBR Materials Directory

This directory contains physically-based rendering (PBR) textures for realistic material previews in LaserApp.

## Contents

- `manifest.json` - Master registry of all available materials
- `manifest_schema.json` - JSON schema for validation
- `{AssetID}/` - Individual material directories (e.g., Wood066, Metal032)

## Material Structure

Each material directory contains:

```
Wood066/
├── Color.jpg         # Albedo/diffuse texture (2048×2048)
├── Normal.jpg        # Normal map for surface detail
├── Roughness.jpg     # Surface roughness (0=smooth, 1=rough)
├── Displacement.jpg  # Height map for parallax
├── thumbnail.jpg     # 64×64 preview (generated)
└── metadata.json     # Material-specific metadata
```

## Source

All materials are sourced from **ambientcg.com** under **CC0 license** (Public Domain).

- No attribution required
- Free for commercial use
- High-quality scans of real materials

## Available Materials (15)

### Woods (3)
- **Wood066** - Birch Wood
- **Wood026** - Oak Plywood
- **Wood027** - Pine Wood

### Metals (3)
- **Metal032** - Brushed Aluminum
- **Metal034** - Stainless Steel
- **Metal035** - Copper

### Leather (2)
- **Leather037** - Natural Leather
- **Leather019** - Embossed Leather

### Other (7)
- **Fabric050** - Canvas
- **Plastic001** - Matte Acrylic
- **Cardboard001** - Corrugated Cardboard
- **Paper002** - Kraft Paper
- **Marble015** - White Marble
- **Concrete028** - Smooth Concrete
- **Rubber001** - Textured Rubber

## Resolution

All bundled textures are **2K-JPG** (2048×2048 pixels) for optimal quality/size balance.

**Size per material**: ~10 MB  
**Total size (15 materials)**: ~150 MB

## Usage

Materials are automatically loaded by `PBRMaterialManager` at application startup.

```cpp
// C++ example
auto &mgr = laserapp::PBRMaterialManager::instance();
auto textures = mgr.loadTextures("Wood066");

if (textures.isValid()) {
    // Use textures.colorMap, textures.normalMap, etc.
}
```

## Maintenance

### Adding New Materials

1. Download material from ambientcg.com or run:
   ```bash
   python tools/download_pbr_materials.py --force
   ```

2. Extract to this directory:
   ```
   resources/materials/{AssetID}/
   ```

3. Update `manifest.json` with new entry

4. Commit to repository

### Updating Materials

Materials are **immutable** once bundled. To update:
- Download new version
- Change AssetID (e.g., Wood066 → Wood066_v2)
- Update manifest

### Removing Materials

1. Delete material directory
2. Remove entry from `manifest.json`
3. Clean installer cache

## File Size Optimization

If installer becomes too large:

1. **Use 1K textures** instead of 2K (~2.5 MB per material)
   ```bash
   python tools/download_pbr_materials.py --resolution 1K
   ```

2. **Reduce material count** (keep only most common)

3. **Use on-demand download** (Phase 2 feature)

## License

**Materials**: CC0 (Public Domain) from ambientcg.com  
**Manifest & metadata**: Part of LaserApp (proprietary)

## Links

- **Material source**: https://ambientcg.com/
- **API documentation**: https://ambientcg.com/api/v2/docs
- **Design document**: `../PBR_MATERIAL_SYSTEM_DESIGN.md`

---

*This directory is populated during build or installer creation. If empty, run the download script.*
