"""
Etsy Listing Creator — Playwright browser automation.

Fills the full Etsy listing-editor form using data from listing.json.
Uses a persistent browser profile so you only log in once.

Usage:
    # First run — save your login session:
    python etsy_browser_upload.py login

    # Upload a specific listing:
    python etsy_browser_upload.py upload --listing garage-tote-rack-bundle

    # Upload the first staged listing (auto-detected):
    python etsy_browser_upload.py upload

    # Dry-run (prints plan, no browser):
    python etsy_browser_upload.py upload --dry-run

    # Publish immediately instead of draft:
    python etsy_browser_upload.py upload --publish

Requirements:
    pip install playwright
    playwright install chromium
"""

import argparse
import json
import os
import sys
import time
from pathlib import Path

TOOLS_DIR = Path(__file__).resolve().parent
STAGED_DIR = TOOLS_DIR / "staged"
QUEUE_FILE = STAGED_DIR / "upload_queue.jsonl"
PROFILE_DIR = TOOLS_DIR / ".browser-profile"

# Also check the flat etsy_upload folder for assets
ASSETS_FALLBACK = Path(r"D:\Github\LaserApp\furniture_plans\etsy_upload")

LISTING_URL = "https://www.etsy.com/your/shops/me/listing-editor/create"


# ---------------------------------------------------------------------------
# Helpers
# ---------------------------------------------------------------------------

def load_listing(slug: str | None) -> tuple[dict, Path]:
    """Load a listing.json and return (data, listing_dir)."""
    if slug:
        path = STAGED_DIR / slug / "listing.json"
        if not path.exists():
            alt = slug.replace("_", "-")
            path = STAGED_DIR / alt / "listing.json"
        if not path.exists():
            sys.exit(f"Listing not found: {slug}")
        return json.loads(path.read_text(encoding="utf-8")), path.parent

    # Auto-pick first 'staged' entry from queue
    if QUEUE_FILE.exists():
        for line in QUEUE_FILE.read_text(encoding="utf-8").splitlines():
            line = line.strip()
            if not line:
                continue
            entry = json.loads(line)
            if entry.get("status") == "staged":
                return load_listing(entry["slug"])

    sys.exit("No staged listing found. Run the pipeline first or pass --listing SLUG.")


def resolve_asset(listing_dir: Path, rel: str) -> Path:
    """Resolve a listing-relative asset path, with fallback to ASSETS_FALLBACK."""
    candidate = listing_dir / rel.replace("\\", "/")
    if candidate.exists():
        return candidate
    basename = Path(rel.replace("\\", "/")).name
    fallback = ASSETS_FALLBACK / basename
    if fallback.exists():
        return fallback
    raise FileNotFoundError(f"Asset not found: tried {candidate} and {fallback}")


def print_plan(listing: dict, listing_dir: Path):
    """Print what the script would do without opening a browser."""
    print("\n=== DRY RUN — Etsy Listing Upload Plan ===\n")
    print(f"  Title:       {listing['title']}")
    print(f"  Price:       ${listing['price']}")
    print(f"  Quantity:    {listing['quantity']}")
    print(f"  Category:    {listing.get('taxonomy_hint', 'N/A')}")
    print(f"  Tags:        {', '.join(listing.get('tags', []))}")
    print(f"  Materials:   {', '.join(listing.get('materials', []))}")

    print("\n  Gallery images:")
    for img in listing.get("gallery_images", []):
        try:
            p = resolve_asset(listing_dir, img)
            print(f"    OK  {p.name}  ({p.stat().st_size // 1024} KB)")
        except FileNotFoundError as e:
            print(f"    MISSING  {img}  ({e})")

    print("\n  Digital files:")
    for df in listing.get("digital_files", []):
        try:
            p = resolve_asset(listing_dir, df)
            print(f"    OK  {p.name}  ({p.stat().st_size // 1024} KB)")
        except FileNotFoundError as e:
            print(f"    MISSING  {df}  ({e})")

    desc = listing.get("description", "")[:120].replace("\n", " ")
    print(f"\n  Description: {desc}...")
    print("\n=== End of plan ===\n")


# ---------------------------------------------------------------------------
# Core automation
# ---------------------------------------------------------------------------

def do_login():
    """Open a persistent browser and let the user sign in manually."""
    from playwright.sync_api import sync_playwright

    PROFILE_DIR.mkdir(parents=True, exist_ok=True)
    print(f"Opening Etsy for manual login (session saved to {PROFILE_DIR})...")

    with sync_playwright() as pw:
        ctx = pw.chromium.launch_persistent_context(
            str(PROFILE_DIR),
            headless=False,
            viewport={"width": 1280, "height": 900},
            args=["--disable-blink-features=AutomationControlled"],
        )
        page = ctx.pages[0] if ctx.pages else ctx.new_page()
        page.goto("https://www.etsy.com/signin", timeout=60000)
        print("\n>>> Sign in to your Etsy seller account in the browser window.")
        print(">>> After you see the shop dashboard, press ENTER here to save.\n")
        input("Press ENTER when done...")
        ctx.close()

    print("Session saved. Run: python etsy_browser_upload.py upload")


def do_upload(listing: dict, listing_dir: Path, *, publish: bool) -> None:
    """Automate the entire Etsy listing creation form."""
    from playwright.sync_api import sync_playwright

    gallery = []
    for img in listing.get("gallery_images", []):
        gallery.append(resolve_asset(listing_dir, img))

    digital = []
    for df in listing.get("digital_files", []):
        digital.append(resolve_asset(listing_dir, df))

    print(f"\nCreating listing: {listing['title'][:70]}...")
    print(f"  Gallery: {len(gallery)} images")
    print(f"  Digital: {len(digital)} files")
    print(f"  Price:   ${listing['price']}")
    print(f"  Mode:    {'PUBLISH' if publish else 'DRAFT'}\n")

    if not PROFILE_DIR.exists():
        print("ERROR: No saved session. Run 'login' first.")
        sys.exit(1)

    with sync_playwright() as pw:
        ctx = pw.chromium.launch_persistent_context(
            str(PROFILE_DIR),
            headless=False,
            viewport={"width": 1400, "height": 1000},
            args=["--disable-blink-features=AutomationControlled"],
        )
        page = ctx.pages[0] if ctx.pages else ctx.new_page()
        page.set_default_timeout(30000)

        # ------------------------------------------------------------------
        # 1. Navigate
        # ------------------------------------------------------------------
        print("[1/9] Opening listing editor...")
        page.goto(LISTING_URL, wait_until="domcontentloaded", timeout=60000)
        _wait_for_form(page)

        # ------------------------------------------------------------------
        # 2. Handle category selection dialog (if it appears)
        # ------------------------------------------------------------------
        print("[2/9] Category dialog...")
        _handle_category_dialog(page, listing)

        # ------------------------------------------------------------------
        # 3. Handle "tell us about your listing" core-details dialog
        # ------------------------------------------------------------------
        print("[3/9] Core details dialog...")
        _handle_core_details_dialog(page)

        # ------------------------------------------------------------------
        # 4. Title
        # ------------------------------------------------------------------
        print("[4/9] Title...")
        _fill_title(page, listing["title"])

        # ------------------------------------------------------------------
        # 5. Gallery images
        # ------------------------------------------------------------------
        print(f"[5/9] Gallery images ({len(gallery)})...")
        _upload_images(page, gallery)

        # ------------------------------------------------------------------
        # 6. Description
        # ------------------------------------------------------------------
        print("[6/9] Description...")
        _fill_description(page, listing["description"])

        # ------------------------------------------------------------------
        # 7. Price & Quantity
        # ------------------------------------------------------------------
        print("[7/9] Price & Quantity...")
        _fill_price_quantity(page, listing["price"], listing["quantity"])

        # ------------------------------------------------------------------
        # 8. Details: craft type, tags, materials, digital files
        # ------------------------------------------------------------------
        print("[8/9] Details (craft type, tags, materials, files)...")
        _fill_craft_type(page)
        _fill_tags(page, listing.get("tags", []))
        _fill_materials(page, listing.get("materials", []))
        _upload_digital_files(page, digital)
        _select_shop_section(page, listing.get("shop_section", ""))

        # ------------------------------------------------------------------
        # 9. Save
        # ------------------------------------------------------------------
        action = "Publish" if publish else "Save as draft"
        print(f"[9/9] {action}...")
        _click(page, action)
        time.sleep(4)

        # Check for validation errors
        err = page.locator("text=Please fix the following error")
        if err.is_visible(timeout=2000):
            print("\n!!! Etsy shows validation errors. Review the form in the browser.")
            print("    Press ENTER here after fixing, or Ctrl+C to abort.")
            input()
        else:
            print(f"\n  Listing saved as {'published' if publish else 'draft'}!")

        print("Review in your Etsy shop manager.")
        input("\nPress ENTER to close browser...")
        ctx.close()


# ---------------------------------------------------------------------------
# Wait helpers
# ---------------------------------------------------------------------------

def _wait_for_form(page) -> None:
    """Wait for the page to fully load; handle sign-in redirect."""
    time.sleep(3)
    if "signin" in page.url.lower() or "sign-in" in page.url.lower():
        print("\n*** Not logged in — please sign in in the browser window. ***")
        input("Press ENTER after signing in...")
        page.goto(LISTING_URL, wait_until="domcontentloaded", timeout=60000)
        time.sleep(3)


# ---------------------------------------------------------------------------
# Dialog handlers
# ---------------------------------------------------------------------------

def _handle_category_dialog(page, listing: dict) -> None:
    """If a category-selection dialog appears, pick the right category."""
    try:
        dialog = page.locator("dialog").first
        if not dialog.is_visible(timeout=3000):
            print("  (no category dialog)")
            return
        heading_text = dialog.locator("h2").first.inner_text(timeout=2000)
        if "category" not in heading_text.lower() and "type" not in heading_text.lower():
            return
    except Exception:
        return

    hint = listing.get("taxonomy_hint", "Patterns & Blueprints")
    print(f"  Selecting category: {hint}...")

    try:
        search = dialog.locator("input[type='text']").first
        search.fill(hint)
        time.sleep(1.5)
        result = dialog.locator(f"text={hint}").first
        result.click()
        time.sleep(0.5)
        dialog.locator("button:has-text('Continue')").click()
        time.sleep(1.5)
        print("  Category selected.")
    except Exception as e:
        print(f"  Warning: category dialog issue: {e}")


def _handle_core_details_dialog(page) -> None:
    """
    Handle the 'Next, tell us about your listing' dialog.
    Selects: Digital files / I did / A finished product / Made To Order.
    """
    try:
        dialog = page.locator("dialog:has-text('tell us about your listing')")
        dialog.wait_for(state="visible", timeout=5000)
    except Exception:
        print("  (no core-details dialog)")
        return

    print("  Filling core details...")

    # "What type of item is it?" → Digital files
    try:
        dialog.locator("label:has-text('Digital files'), "
                        "div[cursor='pointer']:has-text('Digital files')").first.click()
    except Exception:
        dialog.locator("text=Digital files").first.click()
    time.sleep(0.5)

    # "Who made it?" → I did
    try:
        dialog.locator("label:has-text('I did'), "
                        "div[cursor='pointer']:has-text('I did')").first.click()
    except Exception:
        dialog.locator("text=I did").first.click()
    time.sleep(0.3)

    # "What is it?" → A finished product
    try:
        dialog.locator("label:has-text('A finished product'), "
                        "div[cursor='pointer']:has-text('A finished product')").first.click()
    except Exception:
        dialog.locator("text=A finished product").first.click()
    time.sleep(0.3)

    # "When was it made?" → Made To Order (select/combobox)
    try:
        when_select = dialog.locator("select, [role='combobox']").first
        when_select.select_option(label="Made To Order")
    except Exception:
        try:
            when_select = dialog.get_by_role("combobox", name="When was it made?")
            when_select.select_option(label="Made To Order")
        except Exception as e:
            print(f"  Warning: 'when made' dropdown: {e}")
    time.sleep(0.3)

    # Click Continue
    dialog.locator("button:has-text('Continue')").click()
    time.sleep(2)
    print("  Core details done.")


# ---------------------------------------------------------------------------
# Form fillers
# ---------------------------------------------------------------------------

def _fill_title(page, title: str) -> None:
    el = page.get_by_role("textbox", name="Title").first
    el.scroll_into_view_if_needed()
    el.click()
    el.fill(title)
    time.sleep(0.3)
    print(f"  Title: {title[:50]}...")


def _upload_images(page, images: list[Path]) -> None:
    """Upload gallery images via the hidden file input."""
    if not images:
        return
    # Etsy uses <input type="file" accept="image/..."> for gallery photos
    file_input = page.locator('input[type="file"][accept*="image"]').first
    # Upload all at once (Etsy accepts multiple)
    file_input.set_input_files([str(p) for p in images])
    print(f"  Uploaded {len(images)} images, waiting for processing...")
    time.sleep(len(images) * 2.5)
    print("  Gallery done.")


def _fill_description(page, desc: str) -> None:
    el = page.get_by_role("textbox", name="Description").first
    el.scroll_into_view_if_needed()
    el.click()
    el.fill(desc)
    time.sleep(0.3)
    print(f"  Description: {len(desc)} chars")


def _fill_price_quantity(page, price: float, qty: int) -> None:
    p = page.get_by_role("textbox", name="Price").first
    p.scroll_into_view_if_needed()
    p.click()
    p.fill("")
    p.fill(str(price))
    time.sleep(0.3)

    q = page.get_by_role("textbox", name="Quantity").first
    q.scroll_into_view_if_needed()
    q.click()
    q.fill("")
    q.fill(str(qty))
    time.sleep(0.3)
    print(f"  Price: ${price}  Qty: {qty}")


def _fill_craft_type(page) -> None:
    """Fill the required Craft type attribute (Woodworking)."""
    try:
        ct = page.get_by_role("textbox", name="Craft type").first
        ct.scroll_into_view_if_needed()
        ct.click()
        ct.fill("Woodworking")
        time.sleep(1)
        # Pick from the autocomplete dropdown
        option = page.locator(
            "[role='option']:has-text('Woodworking'), "
            "li:has-text('Woodworking')"
        ).first
        option.click(timeout=3000)
        time.sleep(0.5)
        print("  Craft type: Woodworking")
    except Exception:
        # Fallback: press Enter to accept typed value
        try:
            ct = page.get_by_role("textbox", name="Craft type").first
            ct.press("Enter")
            print("  Craft type: Woodworking (Enter)")
        except Exception as e:
            print(f"  Warning: craft type: {e}")


def _fill_tags(page, tags: list[str]) -> None:
    if not tags:
        return
    tag_input = page.get_by_role("textbox", name="Add tag").first
    tag_input.scroll_into_view_if_needed()

    for tag in tags:
        tag_input.click()
        tag_input.fill(tag)
        time.sleep(0.3)
        # Press Enter (the standard way to add tags on Etsy)
        tag_input.press("Enter")
        time.sleep(0.4)
        print(f"    + tag: {tag}")

    print(f"  Tags: {len(tags)} added")


def _fill_materials(page, materials: list[str]) -> None:
    if not materials:
        return
    mat_input = page.get_by_role("textbox", name="Add material").first
    mat_input.scroll_into_view_if_needed()

    for mat in materials:
        mat_input.click()
        mat_input.fill(mat)
        time.sleep(0.3)
        mat_input.press("Enter")
        time.sleep(0.4)
        print(f"    + material: {mat}")

    print(f"  Materials: {len(materials)} added")


def _upload_digital_files(page, files: list[Path]) -> None:
    """Upload digital download files (ZIP, PDF, etc.)."""
    if not files:
        return

    # After selecting "Digital files" in core details, Etsy adds a digital
    # file upload section with its own <input type="file">. It typically
    # does NOT have accept="image/*".
    all_inputs = page.locator('input[type="file"]')
    count = all_inputs.count()

    for f in files:
        uploaded = False
        for i in range(count):
            fi = all_inputs.nth(i)
            accept = fi.get_attribute("accept") or ""
            # Skip inputs restricted to images
            if accept and "image" in accept and "*" not in accept:
                continue
            try:
                fi.set_input_files(str(f))
                uploaded = True
                print(f"  Digital file: {f.name} ({f.stat().st_size // 1024} KB)")
                break
            except Exception:
                continue

        if not uploaded:
            # Last resort
            all_inputs.last.set_input_files(str(f))
            print(f"  Digital file (fallback): {f.name}")

        time.sleep(3)

    print("  Digital files done.")


def _select_shop_section(page, section_name: str) -> None:
    """Pick or create a shop section."""
    if not section_name:
        return

    try:
        select = page.get_by_role("combobox", name="Shop section")
        select.scroll_into_view_if_needed()

        # Check if section already exists
        options = select.locator("option")
        found = False
        for i in range(options.count()):
            if options.nth(i).inner_text().strip() == section_name:
                select.select_option(label=section_name)
                found = True
                break

        if not found:
            # "Add a section" triggers a text input
            select.select_option(label="Add a section")
            time.sleep(1)
            new_input = page.locator(
                "input[placeholder*='section' i], "
                "input[name*='section' i]"
            ).last
            if new_input.is_visible(timeout=3000):
                new_input.fill(section_name)
                new_input.press("Enter")
                time.sleep(0.5)

        print(f"  Shop section: {section_name}")
    except Exception as e:
        print(f"  Warning: shop section: {e}")


def _click(page, text: str) -> None:
    """Click a button by its visible text."""
    try:
        btn = page.get_by_role("button", name=text).first
        btn.scroll_into_view_if_needed()
        btn.click()
    except Exception:
        btn = page.locator(f"button:has-text('{text}')").first
        btn.scroll_into_view_if_needed()
        btn.click()


# ---------------------------------------------------------------------------
# CLI
# ---------------------------------------------------------------------------

def main():
    parser = argparse.ArgumentParser(
        description="Automate Etsy listing creation via Playwright browser."
    )
    sub = parser.add_subparsers(dest="command")

    sub.add_parser("login", help="Open browser to sign in and save session")

    up = sub.add_parser("upload", help="Create a listing from staged listing.json")
    up.add_argument("--listing", "-l", default=None,
                    help="Listing slug (folder name under staged/).")
    up.add_argument("--publish", action="store_true",
                    help="Publish immediately instead of saving as draft.")
    up.add_argument("--dry-run", action="store_true",
                    help="Print plan without opening browser.")

    args = parser.parse_args()

    if args.command == "login":
        do_login()
    elif args.command == "upload":
        listing, listing_dir = load_listing(args.listing)
        if args.dry_run:
            print_plan(listing, listing_dir)
        else:
            do_upload(listing, listing_dir, publish=args.publish)
    else:
        parser.print_help()
        print("\nCommands:")
        print("  login   — Open browser, sign in, save session")
        print("  upload  — Create listing from staged data")


if __name__ == "__main__":
    main()
