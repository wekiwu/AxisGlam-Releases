from __future__ import annotations

import argparse
import json
import re
import shutil
import subprocess
import tempfile
from dataclasses import dataclass
from pathlib import Path
from typing import Any


def slugify(value: str) -> str:
    normalized = re.sub(r"[^a-zA-Z0-9]+", "-", value.strip().lower())
    normalized = normalized.strip("-")
    return normalized or "listing"


def deep_merge(base: dict[str, Any], override: dict[str, Any]) -> dict[str, Any]:
    merged = dict(base)
    for key, value in override.items():
        if isinstance(value, dict) and isinstance(merged.get(key), dict):
            merged[key] = deep_merge(merged[key], value)
        else:
            merged[key] = value
    return merged


class SafeFormatDict(dict[str, Any]):
    def __missing__(self, key: str) -> str:
        return "{" + key + "}"


def format_value(value: Any, context: dict[str, Any]) -> Any:
    if isinstance(value, str):
        return value.format_map(SafeFormatDict(context))
    if isinstance(value, list):
        return [format_value(item, context) for item in value]
    if isinstance(value, dict):
        return {key: format_value(item, context) for key, item in value.items()}
    return value


@dataclass
class ListingRecord:
    family_id: str
    listing_id: str
    payload: dict[str, Any]

    @property
    def slug(self) -> str:
        explicit = self.payload.get("slug")
        return slugify(str(explicit or self.listing_id))


def load_catalog(path: Path) -> dict[str, Any]:
    return json.loads(path.read_text(encoding="utf-8"))


def expand_catalog(raw_catalog: dict[str, Any]) -> list[ListingRecord]:
    families = raw_catalog.get("families", [])
    expanded: list[ListingRecord] = []
    for family in families:
        family_id = str(family["family_id"])
        base_template = family.get("template", {})
        variants = family.get("variants", [])
        for variant in variants:
            merged = deep_merge(base_template, variant)
            context = {
                **family,
                **base_template,
                **variant,
                "family_id": family_id,
            }
            formatted = format_value(merged, context)
            listing_id = str(formatted.get("listing_id") or variant.get("listing_id"))
            expanded.append(ListingRecord(family_id=family_id, listing_id=listing_id, payload=formatted))
    return expanded


def validate_record(record: ListingRecord, repo_root: Path) -> list[str]:
    errors: list[str] = []
    payload = record.payload
    required_fields = ["title", "description", "price", "tags", "materials"]
    for field_name in required_fields:
        if not payload.get(field_name):
            errors.append(f"{record.listing_id}: missing {field_name}")

    tags = payload.get("tags", [])
    if len(tags) > 13:
        errors.append(f"{record.listing_id}: has {len(tags)} tags, Etsy max is 13")

    for collection_name in [
        "gallery_images",
        "digital_files",
        "instruction_files",
        "instruction_preview_images",
        "preview_3d_images",
    ]:
        for raw_path in payload.get(collection_name, []):
            file_path = repo_root / raw_path
            if not file_path.exists():
                errors.append(f"{record.listing_id}: missing {collection_name} file {raw_path}")

    generator = payload.get("generator")
    if generator and not generator.get("kind"):
        errors.append(f"{record.listing_id}: generator entry missing kind")

    return errors


def copy_assets(paths: list[str], repo_root: Path, destination: Path) -> list[str]:
    destination.mkdir(parents=True, exist_ok=True)
    staged: list[str] = []
    for raw_path in paths:
        source = repo_root / raw_path
        target = destination / source.name
        shutil.copy2(source, target)
        staged.append(str(target.relative_to(destination.parent)))
    return staged


def invoke_generator_export(
    exporter: str | None,
    payload: dict[str, Any],
    listing_dir: Path,
) -> dict[str, Any]:
    generator = payload.get("generator")
    if not generator or not exporter:
        return {}

    listing_dir.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile(
        mode="w",
        encoding="utf-8",
        suffix=".json",
        delete=False,
        dir=listing_dir,
    ) as handle:
        json.dump(payload, handle, indent=2)
        spec_path = Path(handle.name)

    try:
        completed = subprocess.run(
            [exporter, "--spec", str(spec_path), "--out", str(listing_dir)],
            check=False,
            capture_output=True,
            text=True,
        )
    finally:
        spec_path.unlink(missing_ok=True)

    manifest_path = listing_dir / "generated_assets.json"
    if manifest_path.exists():
        try:
            data = json.loads(manifest_path.read_text(encoding="utf-8"))
        except json.JSONDecodeError:
            data = {}
    else:
        data = {}

    if completed.returncode != 0:
        stderr = completed.stderr.strip()
        stdout = completed.stdout.strip()
        error = stderr or stdout or f"generator exporter exited with code {completed.returncode}"
        if not data:
            data = {"success": False, "status": "generator_pending", "error": error}
        else:
            data.setdefault("success", False)
            data.setdefault("status", "generator_pending")
            data.setdefault("error", error)

    return data


def stage_record(
    record: ListingRecord,
    repo_root: Path,
    out_dir: Path,
    generator_exporter: str | None = None,
) -> dict[str, Any]:
    listing_dir = out_dir / record.slug
    listing_dir.mkdir(parents=True, exist_ok=True)

    payload = dict(record.payload)
    generated_assets = invoke_generator_export(generator_exporter, payload, listing_dir)
    gallery_images = payload.get("gallery_images", [])
    digital_files = payload.get("digital_files", [])
    instruction_files = payload.get("instruction_files", [])
    instruction_preview_images = payload.get("instruction_preview_images", [])
    preview_3d_images = payload.get("preview_3d_images", [])

    staged_gallery = copy_assets(gallery_images, repo_root, listing_dir / "gallery") if gallery_images else []
    staged_downloads = copy_assets(digital_files, repo_root, listing_dir / "downloads") if digital_files else []
    staged_instruction_files = copy_assets(instruction_files, repo_root, listing_dir / "instructions") if instruction_files else []
    staged_instruction_previews = copy_assets(
        instruction_preview_images,
        repo_root,
        listing_dir / "instruction_previews",
    ) if instruction_preview_images else []
    staged_preview_3d = copy_assets(preview_3d_images, repo_root, listing_dir / "preview_3d") if preview_3d_images else []

    staged_gallery.extend(generated_assets.get("gallery_images", []))
    staged_downloads.extend(generated_assets.get("digital_files", []))
    staged_instruction_files.extend(generated_assets.get("instruction_files", []))
    staged_instruction_previews.extend(generated_assets.get("instruction_preview_images", []))
    staged_preview_3d.extend(generated_assets.get("preview_3d_images", []))

    has_staged_assets = any([
        staged_gallery,
        staged_downloads,
        staged_instruction_files,
        staged_instruction_previews,
        staged_preview_3d,
    ])

    generator_status = generated_assets.get("status")
    status = "staged" if has_staged_assets else str(generator_status or "generator_pending")
    notes = payload.get("notes", []) + generated_assets.get("notes", [])
    generator_error = generated_assets.get("error")

    listing_manifest = {
        "family_id": record.family_id,
        "listing_id": record.listing_id,
        "slug": record.slug,
        "status": status,
        "title": payload.get("title"),
        "description": payload.get("description"),
        "price": payload.get("price"),
        "quantity": payload.get("quantity", 999),
        "taxonomy_hint": payload.get("taxonomy_hint", "Patterns & Blueprints"),
        "tags": payload.get("tags", []),
        "materials": payload.get("materials", []),
        "shop_section": payload.get("shop_section", "Digital Plans"),
        "returns_policy": payload.get("returns_policy", "no_returns_digital"),
        "gallery_images": staged_gallery,
        "digital_files": staged_downloads,
        "instruction_files": staged_instruction_files,
        "instruction_preview_images": staged_instruction_previews,
        "preview_3d_images": staged_preview_3d,
        "generator": payload.get("generator"),
        "generator_error": generator_error,
        "notes": notes,
    }

    (listing_dir / "listing.json").write_text(
        json.dumps(listing_manifest, indent=2),
        encoding="utf-8",
    )
    return listing_manifest


def write_queue(manifests: list[dict[str, Any]], out_dir: Path) -> None:
    queue_path = out_dir / "upload_queue.jsonl"
    lines = [json.dumps(item, separators=(",", ":")) for item in manifests]
    queue_path.write_text("\n".join(lines) + ("\n" if lines else ""), encoding="utf-8")


def build_summary(records: list[ListingRecord]) -> dict[str, Any]:
    by_family: dict[str, int] = {}
    generator_pending = 0
    for record in records:
        by_family[record.family_id] = by_family.get(record.family_id, 0) + 1
        if record.payload.get("generator"):
            generator_pending += 1
    return {
        "total_listings": len(records),
        "families": by_family,
        "generator_backed": generator_pending,
        "static_backed": len(records) - generator_pending,
    }


def command_prepare(args: argparse.Namespace) -> int:
    catalog_path = Path(args.catalog).resolve()
    repo_root = Path(args.repo_root).resolve()
    out_dir = Path(args.out).resolve()
    out_dir.mkdir(parents=True, exist_ok=True)

    raw_catalog = load_catalog(catalog_path)
    records = expand_catalog(raw_catalog)

    errors: list[str] = []
    for record in records:
        errors.extend(validate_record(record, repo_root))
    if errors:
        for error in errors:
            print(error)
        return 1

    manifests = [stage_record(record, repo_root, out_dir, args.generator_exporter) for record in records]
    write_queue(manifests, out_dir)

    summary = build_summary(records)
    (out_dir / "catalog_summary.json").write_text(json.dumps(summary, indent=2), encoding="utf-8")

    print(json.dumps(summary, indent=2))
    return 0


def command_summarize(args: argparse.Namespace) -> int:
    catalog_path = Path(args.catalog).resolve()
    records = expand_catalog(load_catalog(catalog_path))
    print(json.dumps(build_summary(records), indent=2))
    return 0


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(description="Stage marketplace listings from AxisGlam generator outputs.")
    subparsers = parser.add_subparsers(dest="command", required=True)

    prepare_parser = subparsers.add_parser("prepare", help="Validate a catalog and stage listing bundles.")
    prepare_parser.add_argument("--catalog", required=True, help="Path to catalog JSON file.")
    prepare_parser.add_argument("--repo-root", default=".", help="Repo root used to resolve relative asset paths.")
    prepare_parser.add_argument("--out", required=True, help="Output directory for staged listing bundles.")
    prepare_parser.add_argument(
        "--generator-exporter",
        help="Optional path to the MarketplaceAssetExporter executable for supported generator-backed listings.",
    )
    prepare_parser.set_defaults(func=command_prepare)

    summarize_parser = subparsers.add_parser("summarize", help="Print aggregate listing counts per family.")
    summarize_parser.add_argument("--catalog", required=True, help="Path to catalog JSON file.")
    summarize_parser.set_defaults(func=command_summarize)

    return parser


def main() -> int:
    parser = build_parser()
    args = parser.parse_args()
    return int(args.func(args))


if __name__ == "__main__":
    raise SystemExit(main())