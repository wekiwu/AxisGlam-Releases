#!/usr/bin/env python3
"""
PBR Material Downloader for LaserApp Build Process

This script downloads PBR textures from ambientcg.com API and prepares them
for bundling with the LaserApp installer. Run during the build process.

Requirements:
    pip install requests

Usage:
    python download_pbr_materials.py --output resources/materials --resolution 2K
    
Features:
    - Downloads materials specified in materials_to_download.json
    - Extracts ZIP files to organized directory structure
    - Generates manifest.json for runtime loading
    - Creates thumbnail previews (64x64) for UI
    - Validates downloaded files
    - Supports resume (skips already downloaded materials)
"""

import argparse
import json
import os
import re
import sys
import zipfile
from io import BytesIO
from pathlib import Path
from typing import Dict, List, Optional, Tuple

try:
    import requests
except ImportError:
    print("ERROR: requests library not found. Install with: pip install requests")
    sys.exit(1)

try:
    from PIL import Image
except ImportError:
    print("WARNING: PIL/Pillow not found. Thumbnails will not be generated.")
    print("Install with: pip install Pillow")
    Image = None


# ══════════════════════════════════════════════════════════════════════════
# Configuration
# ══════════════════════════════════════════════════════════════════════════

AMBIENTCG_API_URL = "https://ambientcg.com/api/v2/full_json"
DOWNLOAD_URL_TEMPLATE = "https://ambientcg.com/get?file={assetId}_{resolution}-JPG.zip"

# Default materials to download (can be overridden with --materials-list)
DEFAULT_MATERIALS = [
    # Woods
    {"id": "Wood066", "name": "Birch Wood", "category": "wood", "size_mm": 100.0},
    {"id": "Wood026", "name": "Oak Plywood", "category": "wood", "size_mm": 100.0},
    {"id": "Wood027", "name": "Pine Wood", "category": "wood", "size_mm": 100.0},
    
    # Metals
    {"id": "Metal032", "name": "Brushed Aluminum", "category": "metal", "size_mm": 200.0},
    {"id": "Metal034", "name": "Stainless Steel", "category": "metal", "size_mm": 200.0},
    {"id": "Metal035", "name": "Copper", "category": "metal", "size_mm": 200.0},
    
    # Leather
    {"id": "Leather037", "name": "Natural Leather", "category": "leather", "size_mm": 150.0},
    {"id": "Leather019", "name": "Embossed Leather", "category": "leather", "size_mm": 150.0},
    
    # Other materials
    {"id": "Fabric050", "name": "Canvas", "category": "fabric", "size_mm": 100.0},
    {"id": "Plastic001", "name": "Matte Acrylic", "category": "plastic", "size_mm": 150.0},
    {"id": "Cardboard001", "name": "Corrugated Cardboard", "category": "paper", "size_mm": 100.0},
    {"id": "Paper002", "name": "Kraft Paper", "category": "paper", "size_mm": 100.0},
    {"id": "Marble015", "name": "White Marble", "category": "stone", "size_mm": 300.0},
    {"id": "Concrete028", "name": "Smooth Concrete", "category": "stone", "size_mm": 200.0},
    {"id": "Rubber001", "name": "Textured Rubber", "category": "rubber", "size_mm": 100.0},
]

SUPPORTED_IMAGE_EXTS = {".jpg", ".jpeg", ".png", ".tif", ".tiff", ".webp", ".exr"}
EXT_PREFERENCE = [".jpg", ".jpeg", ".png", ".tif", ".tiff", ".webp", ".exr"]

STANDARD_TEXTURE_BASENAMES = {
    "color": "color",
    "normal": "normal",
    "roughness": "roughness",
    "displacement": "displacement",
    "metalness": "metalness",
    "ao": "ao",
}

REQUIRED_TEXTURE_TYPES = ["color", "normal", "roughness"]
OPTIONAL_TEXTURE_TYPES = ["displacement", "metalness", "ao"]


# ══════════════════════════════════════════════════════════════════════════
# Helper Functions
# ══════════════════════════════════════════════════════════════════════════

def download_file(url: str, desc: str = "Downloading") -> Optional[bytes]:
    """Download a file from URL with progress indication."""
    try:
        print(f"  {desc}: {url}")
        response = requests.get(url, stream=True, timeout=60)
        response.raise_for_status()
        
        total_size = int(response.headers.get('content-length', 0))
        downloaded = 0
        chunks = []
        
        for chunk in response.iter_content(chunk_size=8192):
            if chunk:
                chunks.append(chunk)
                downloaded += len(chunk)
                if total_size > 0:
                    pct = int(100 * downloaded / total_size)
                    print(f"\r  Progress: {pct}% ({downloaded}/{total_size} bytes)", end='')
        
        print()  # New line after progress
        return b''.join(chunks)
        
    except requests.RequestException as e:
        print(f"  ERROR: Failed to download: {e}")
        return None


def tokenize_filename(filename: str) -> Tuple[str, List[str]]:
    base = os.path.splitext(os.path.basename(filename))[0]
    lower = base.lower()
    tokens = [t for t in re.split(r"[^a-z0-9]+", lower) if t]
    return lower, tokens


def detect_texture_type(lower_base: str, tokens: List[str]) -> Optional[str]:
    if any(t in {"preview", "thumb", "thumbnail", "sphere", "render", "preview1", "preview2"} for t in tokens):
        return None

    if "ambientocclusion" in tokens or ("ambient" in tokens and "occlusion" in tokens) or "ao" in tokens:
        return "ao"
    if "metalness" in tokens or "metallic" in tokens:
        return "metalness"
    if "roughness" in tokens or "rough" in tokens:
        return "roughness"
    if "displacement" in tokens or "height" in tokens or "disp" in tokens:
        return "displacement"
    if any(t.startswith("normal") for t in tokens):
        return "normal"
    if "color" in tokens or "albedo" in tokens or "diffuse" in tokens or "basecolor" in tokens or ("base" in tokens and "color" in tokens):
        return "color"

    return None


def score_candidate(tex_type: str, lower_base: str, tokens: List[str], ext: str) -> int:
    score = 0
    if ext in EXT_PREFERENCE:
        score += (len(EXT_PREFERENCE) - EXT_PREFERENCE.index(ext)) * 10

    if tex_type == "normal":
        if "normalgl" in lower_base:
            score += 25
        if "normaldx" in lower_base:
            score -= 5
    elif tex_type == "color":
        if "color" in tokens:
            score += 10
        if "albedo" in tokens:
            score += 8
        if "basecolor" in tokens or ("base" in tokens and "color" in tokens):
            score += 9
        if "diffuse" in tokens:
            score += 5
    elif tex_type == "roughness":
        if "roughness" in tokens:
            score += 10
        if "rough" in tokens:
            score += 4
    elif tex_type == "displacement":
        if "displacement" in tokens:
            score += 10
        if "height" in tokens:
            score += 8
        if "disp" in tokens:
            score += 4
    elif tex_type == "metalness":
        if "metalness" in tokens:
            score += 10
        if "metallic" in tokens:
            score += 8
    elif tex_type == "ao":
        if "ambientocclusion" in tokens:
            score += 10
        if "ao" in tokens:
            score += 6

    return score


def find_best_textures(members: List[str]) -> Dict[str, Tuple[str, str]]:
    candidates: Dict[str, List[Tuple[int, str, str]]] = {t: [] for t in STANDARD_TEXTURE_BASENAMES}

    for member in members:
        if member.endswith("/"):
            continue

        filename = os.path.basename(member)
        ext = os.path.splitext(filename)[1].lower()
        if ext not in SUPPORTED_IMAGE_EXTS:
            continue

        lower_base, tokens = tokenize_filename(filename)
        tex_type = detect_texture_type(lower_base, tokens)
        if not tex_type:
            continue

        score = score_candidate(tex_type, lower_base, tokens, ext)
        candidates[tex_type].append((score, member, ext))

    best: Dict[str, Tuple[str, str]] = {}
    for tex_type, entries in candidates.items():
        if not entries:
            continue
        entries.sort(key=lambda x: (-x[0], len(x[1])))
        _, member, ext = entries[0]
        best[tex_type] = (member, ext)

    return best


def get_texture_path(material_dir: Path, tex_type: str) -> Optional[Path]:
    base = STANDARD_TEXTURE_BASENAMES[tex_type]
    for ext in EXT_PREFERENCE:
        candidate = material_dir / f"{base}{ext}"
        if candidate.exists():
            return candidate
    return None


def clear_existing_textures(material_dir: Path):
    for tex_type, base in STANDARD_TEXTURE_BASENAMES.items():
        for ext in EXT_PREFERENCE:
            path = material_dir / f"{base}{ext}"
            if path.exists():
                path.unlink()
    thumb = material_dir / "thumbnail.jpg"
    if thumb.exists():
        thumb.unlink()


def write_texture_file(zf: zipfile.ZipFile, member: str, output_path: Path, force_jpg: bool = True) -> Path:
    data = zf.read(member)
    ext = os.path.splitext(member)[1].lower()

    if force_jpg and ext in {".jpg", ".jpeg"}:
        output_path.write_bytes(data)
        return output_path

    if force_jpg and Image is not None:
        img = Image.open(BytesIO(data))
        if img.mode not in ("RGB", "L"):
            img = img.convert("RGB")
        elif img.mode == "L":
            img = img.convert("RGB")
        img.save(output_path, format="JPEG", quality=90)
        return output_path

    if output_path.suffix.lower() != ext:
        output_path = output_path.with_suffix(ext)
    output_path.write_bytes(data)
    return output_path


def extract_zip_to_dir(zip_data: bytes, dest_dir: Path, asset_id: str) -> bool:
    """Extract ZIP file to destination directory."""
    try:
        with zipfile.ZipFile(BytesIO(zip_data)) as zf:
            members = zf.namelist()
            print(f"  ZIP contains {len(members)} files")

            material_dir = dest_dir / asset_id
            material_dir.mkdir(parents=True, exist_ok=True)
            clear_existing_textures(material_dir)

            best = find_best_textures(members)
            if not best:
                print("  WARNING: No recognizable texture files found in ZIP")
                print("  Sample files:")
                for sample in members[:12]:
                    print(f"    - {sample}")
                return False

            extracted = 0
            for tex_type, (member, _) in best.items():
                output_name = f"{STANDARD_TEXTURE_BASENAMES[tex_type]}.jpg"
                output_path = material_dir / output_name
                try:
                    final_path = write_texture_file(zf, member, output_path, force_jpg=True)
                    print(f"    ✓ {tex_type}: {os.path.basename(member)} -> {final_path.name}")
                    extracted += 1
                except Exception as e:
                    print(f"    WARNING: Failed to extract {member}: {e}")

            if extracted == 0:
                print("  WARNING: No texture files extracted")
                return False

            print(f"  ✓ Extracted {extracted} textures to {material_dir}")
            return True

    except zipfile.BadZipFile as e:
        print(f"  ERROR: Invalid ZIP file: {e}")
        return False
    except Exception as e:
        print(f"  ERROR: Extraction failed: {e}")
        return False


def generate_thumbnail(color_map_path: Path, output_path: Path, size: int = 64):
    """Generate thumbnail preview from color map."""
    if Image is None:
        return False
    
    try:
        img = Image.open(color_map_path)
        img.thumbnail((size, size), Image.Resampling.LANCZOS)
        img.save(output_path, format='JPEG', quality=85)
        print(f"    ✓ Generated thumbnail: {output_path.name}")
        return True
    except Exception as e:
        print(f"    WARNING: Failed to generate thumbnail: {e}")
        return False


def validate_material(material_dir: Path) -> bool:
    """Check if all required texture files exist."""
    for tex_type in REQUIRED_TEXTURE_TYPES:
        if not get_texture_path(material_dir, tex_type):
            return False
    return True


def query_ambientcg_api(asset_id: str) -> Optional[Dict]:
    """Query ambientcg.com API for material metadata."""
    try:
        response = requests.get(AMBIENTCG_API_URL, timeout=30)
        response.raise_for_status()
        data = response.json()
        
        # Search for asset in API response
        for asset in data.get('foundAssets', []):
            if asset.get('assetId') == asset_id:
                return asset
        
        print(f"  WARNING: Asset {asset_id} not found in API")
        return None
        
    except requests.RequestException as e:
        print(f"  WARNING: API query failed: {e}")
        return None


def generate_manifest(materials: List[Dict], output_dir: Path, resolution: str):
    """Generate manifest.json for runtime loading."""
    manifest = {
        "version": "1.0",
        "appMinVersion": "2.0.0",
        "lastUpdated": "2026-02-06T10:00:00Z",
        "materials": []
    }
    
    for mat in materials:
        asset_id = mat['id']
        material_dir = output_dir / asset_id
        
        # Skip if validation failed
        if not validate_material(material_dir):
            print(f"  WARNING: Skipping {asset_id} (incomplete)")
            continue
        
        # Query API for additional metadata
        api_data = query_ambientcg_api(asset_id)
        
        textures = {}
        for tex_type in REQUIRED_TEXTURE_TYPES + OPTIONAL_TEXTURE_TYPES:
            tex_path = get_texture_path(material_dir, tex_type)
            if tex_path:
                textures[tex_type] = f"{asset_id}/{tex_path.name}"

        material_entry = {
            "assetId": asset_id,
            "displayName": mat.get('name', asset_id),
            "category": mat.get('category', 'custom'),
            "description": mat.get('description', ''),
            "source": "ambientcg.com",
            "license": "CC0",
            "resolution": resolution,
            "physicalSizeMm": mat.get('size_mm', 100.0),
            "textures": textures,
            "bundled": True,
            "downloadUrl": DOWNLOAD_URL_TEMPLATE.format(assetId=asset_id, resolution=resolution),
            "tags": mat.get('tags', []),
            "ambientcgUrl": f"https://ambientcg.com/view?id={asset_id}"
        }
        
        # Add API metadata if available
        if api_data:
            material_entry["description"] = api_data.get('description', material_entry["description"])
            material_entry["tags"] = api_data.get('tags', material_entry["tags"])
        
        manifest["materials"].append(material_entry)
    
    # Write manifest
    manifest_path = output_dir / "manifest.json"
    with open(manifest_path, 'w', encoding='utf-8') as f:
        json.dump(manifest, f, indent=2, ensure_ascii=False)
    
    print(f"\n✓ Generated manifest: {manifest_path}")
    print(f"  Total materials: {len(manifest['materials'])}")


# ══════════════════════════════════════════════════════════════════════════
# Main Download Logic
# ══════════════════════════════════════════════════════════════════════════

def download_material(asset_id: str, output_dir: Path, resolution: str, force: bool = False) -> bool:
    """Download and extract a single material."""
    material_dir = output_dir / asset_id
    
    # Skip if already exists (unless force)
    if material_dir.exists() and validate_material(material_dir) and not force:
        print(f"\n[{asset_id}] Already exists, skipping (use --force to re-download)")
        return True
    
    print(f"\n[{asset_id}] Downloading...")
    
    # Construct download URL
    download_url = DOWNLOAD_URL_TEMPLATE.format(assetId=asset_id, resolution=resolution)
    
    # Download ZIP
    zip_data = download_file(download_url, "Downloading material ZIP")
    if not zip_data:
        return False
    
    # Extract
    if not extract_zip_to_dir(zip_data, output_dir, asset_id):
        return False
    
    # Generate thumbnail
    color_map = get_texture_path(material_dir, "color")
    if color_map and color_map.exists():
        thumbnail_path = material_dir / "thumbnail.jpg"
        generate_thumbnail(color_map, thumbnail_path)
    
    # Validate
    if validate_material(material_dir):
        print(f"  ✓ Material {asset_id} ready")
        return True
    else:
        print(f"  ✗ Material {asset_id} incomplete")
        return False


def main():
    parser = argparse.ArgumentParser(
        description="Download PBR materials from ambientcg.com for LaserApp"
    )
    parser.add_argument(
        '--output', '-o',
        type=str,
        default='resources/materials',
        help='Output directory (default: resources/materials)'
    )
    parser.add_argument(
        '--resolution', '-r',
        type=str,
        default='2K',
        choices=['1K', '2K', '4K', '8K'],
        help='Texture resolution (default: 2K)'
    )
    parser.add_argument(
        '--materials-list',
        type=str,
        help='JSON file with custom materials list (overrides defaults)'
    )
    parser.add_argument(
        '--force', '-f',
        action='store_true',
        help='Force re-download even if material exists'
    )
    parser.add_argument(
        '--dry-run',
        action='store_true',
        help='Show what would be downloaded without downloading'
    )
    
    args = parser.parse_args()
    
    # Load materials list
    materials = DEFAULT_MATERIALS
    if args.materials_list:
        try:
            with open(args.materials_list, 'r') as f:
                materials = json.load(f)
            print(f"Loaded {len(materials)} materials from {args.materials_list}")
        except Exception as e:
            print(f"ERROR: Failed to load materials list: {e}")
            return 1
    
    # Create output directory
    output_dir = Path(args.output)
    output_dir.mkdir(parents=True, exist_ok=True)
    
    print(f"\n{'='*70}")
    print(f"LaserApp PBR Material Downloader")
    print(f"{'='*70}")
    print(f"Output directory: {output_dir.absolute()}")
    print(f"Resolution: {args.resolution}")
    print(f"Materials to download: {len(materials)}")
    print(f"Force re-download: {args.force}")
    print(f"{'='*70}\n")
    
    if args.dry_run:
        print("DRY RUN - No files will be downloaded\n")
        for mat in materials:
            print(f"  - {mat['id']}: {mat['name']} ({mat['category']})")
        return 0
    
    # Download materials
    success_count = 0
    failed = []
    
    for mat in materials:
        asset_id = mat['id']
        if download_material(asset_id, output_dir, args.resolution, args.force):
            success_count += 1
        else:
            failed.append(asset_id)
    
    # Generate manifest
    print(f"\n{'='*70}")
    print("Generating manifest...")
    generate_manifest(materials, output_dir, args.resolution)
    
    # Summary
    print(f"\n{'='*70}")
    print(f"DOWNLOAD COMPLETE")
    print(f"{'='*70}")
    print(f"Total: {len(materials)} materials")
    print(f"Success: {success_count}")
    print(f"Failed: {len(failed)}")
    
    if failed:
        print(f"\nFailed materials:")
        for asset_id in failed:
            print(f"  - {asset_id}")
        return 1
    
    print(f"\n✓ All materials downloaded successfully!")
    print(f"✓ Ready for installer bundling")
    return 0


if __name__ == '__main__':
    sys.exit(main())
