# AxisGlam Marketplace Pipeline

This folder is the first working scaffold for turning AxisGlam generator output into staged marketplace listings.

## What This Solves

Instead of manually building each Etsy listing, this pipeline treats each product as structured data:

1. A product family defines shared metadata.
2. Each variant defines concrete assets or a generator seed.
3. The staging script expands the catalog into per-listing bundles.
4. The output becomes the handoff point for a future Etsy uploader.

## Current Shape

The script in `axis_marketplace_pipeline.py` currently does three concrete things:

1. Validates listing metadata and asset paths.
2. Copies gallery images, instruction documents, instruction-preview images, 3D preview screenshots, and digital download files into per-listing staging folders.
3. Emits `listing.json`, `catalog_summary.json`, and `upload_queue.jsonl`.

That gives us a durable source of truth before wiring Etsy auth and publish calls.

## Existing AxisGlam Integration Points

The repo already has the primitives needed for the product factory:

1. `map_sign_generator.cpp` and `map_sign_generator.h`
   - Existing map generator that can back city-map product families.
2. `assembly_document.h`
   - `exportDrawingToSvg(...)` is the right low-level export hook for printable technical drawing sheets.
3. `asset_library_panel.cpp` and `cloud_library_client.h`
   - Existing JSON and network patterns are suitable precedents for marketplace metadata and uploader transport.

## Example Catalog Model

The sample file `catalog.example.json` shows three family types:

1. Garage storage plans
2. Layered city maps
3. Laser box products

Each family uses a shared template and a list of variants. A variant can be either:

1. Static-backed
   - Already has `gallery_images`, `instruction_files`, `instruction_preview_images`, `preview_3d_images`, and `digital_files` on disk.
2. Generator-backed
   - Carries a `generator.kind` and `generator.seed` block for later export automation.

## Usage

Summarize the catalog:

```powershell
python tools/marketplace/axis_marketplace_pipeline.py summarize --catalog tools/marketplace/catalog.example.json
```

Stage listing bundles:

```powershell
python tools/marketplace/axis_marketplace_pipeline.py prepare `
  --catalog tools/marketplace/catalog.example.json `
  --repo-root . `
  --out release_assets/marketplace_stage
```

Stage listing bundles and invoke the exporter scaffold for supported generator-backed listings:

```powershell
python tools/marketplace/axis_marketplace_pipeline.py prepare `
   --catalog tools/marketplace/catalog.example.json `
   --repo-root . `
   --out release_assets/marketplace_stage `
   --generator-exporter build\Release\MarketplaceAssetExporter.exe
```

## Output Layout

Each staged listing gets its own folder:

```text
release_assets/marketplace_stage/
  garage-tote-rack-bundle/
    listing.json
    gallery/
    instructions/
    instruction_previews/
    preview_3d/
    downloads/
  upload_queue.jsonl
  catalog_summary.json
```

## Asset Expectations Per Listing

The normalized listing schema now supports five asset groups:

1. `gallery_images`
   - Marketplace gallery images and thumbnails.
2. `preview_3d_images`
   - Angled assembled or mockup-style screenshots used to prove the product visually.
3. `instruction_files`
   - Buyer-facing build or assembly instructions in Markdown, PDF, or HTML.
4. `instruction_preview_images`
   - Screenshot snippets of shop sheets, shopping lists, or assembly pages for listing galleries.
5. `digital_files`
   - The actual purchased deliverables such as SVG, PDF, ZIP, or plan bundles.

## Next Integration Steps

1. Expand the dedicated export command inside AxisGlam so more generator kinds can emit SVG, instruction sheets, 3D preview PNGs, and gallery PNGs.
2. Create a marketplace catalog editor or JSON export action from the app.
3. Add an uploader layer that consumes `upload_queue.jsonl` and pushes drafts through Etsy's API once credentials and taxonomy mapping are locked down.
4. Persist marketplace state locally:
   - listing slug
   - generator seed hash
   - staged asset paths
   - Etsy listing id
   - draft or published status

## Recommended First Production Families

1. Garage storage/workbench plans
   - Highest immediate monetization potential.
2. Layered city maps
   - Strong search intent and natural variant scale.
3. Box and gift packaging files
   - Fast generator turnaround and clear buyer intent.

That is enough to validate the pipeline before expanding to 100+ SKUs.

## Exporter Scaffold Status

`MarketplaceAssetExporter` is now the generator-backed asset hook for the pipeline. The current scaffold supports:

1. `map_sign`
   - Fetches Overpass data.
   - Emits cut-ready SVG, seed JSON, Markdown instructions, gallery PNGs, and a poster-style mockup.

Unsupported generator kinds remain in `generator_pending` status until their exporter path is added.