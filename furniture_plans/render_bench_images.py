"""Render listing images for the Workbench & Bench with Drawers bundle."""
import os
from pathlib import Path
from playwright.sync_api import sync_playwright

BASE = Path(__file__).parent
OUT = BASE / "bench_drawer_upload"
OUT.mkdir(exist_ok=True)

# Cover image SVG (created inline)
COVER_SVG = r"""<svg xmlns="http://www.w3.org/2000/svg" width="2400" height="1800" viewBox="0 0 2400 1800">
<defs>
  <linearGradient id="bg" x1="0" y1="0" x2="0" y2="1">
    <stop offset="0%" stop-color="#1a1a2e"/>
    <stop offset="100%" stop-color="#16213e"/>
  </linearGradient>
</defs>
<rect width="2400" height="1800" fill="url(#bg)"/>

<!-- Title -->
<text x="1200" y="160" text-anchor="middle" fill="#f0c040" font-family="Georgia,serif" font-size="80" font-weight="bold">WORKBENCH &amp; BENCH PLANS</text>
<text x="1200" y="230" text-anchor="middle" fill="#aaa" font-family="Arial,sans-serif" font-size="36">Two Complete Designs with Drawer Storage</text>

<!-- Divider -->
<line x1="400" y1="270" x2="2000" y2="270" stroke="#f0c040" stroke-width="2"/>

<!-- Design 1 box -->
<rect x="80" y="310" width="1100" height="700" rx="16" fill="#1e2d4a" stroke="#3a5a8a" stroke-width="2"/>
<text x="630" y="370" text-anchor="middle" fill="#f0c040" font-family="Arial,sans-serif" font-size="36" font-weight="bold">DESIGN 1</text>
<text x="630" y="420" text-anchor="middle" fill="#ddd" font-family="Arial,sans-serif" font-size="28">Garage Workbench with 4 Drawers</text>

<!-- Workbench simplified drawing -->
<g transform="translate(180,450)">
  <!-- Table top -->
  <rect x="0" y="0" width="860" height="30" fill="#b8860b" stroke="#8b6914" stroke-width="2" rx="3"/>
  <!-- Legs -->
  <rect x="30" y="30" width="30" height="400" fill="#deb887" stroke="#8b6914" stroke-width="1.5"/>
  <rect x="800" y="30" width="30" height="400" fill="#deb887" stroke="#8b6914" stroke-width="1.5"/>
  <!-- Cross rails -->
  <line x1="60" y1="180" x2="800" y2="180" stroke="#8b6914" stroke-width="2"/>
  <line x1="60" y1="400" x2="800" y2="400" stroke="#8b6914" stroke-width="2"/>
  <!-- Drawers -->
  <rect x="80" y="50" width="170" height="120" rx="4" fill="#c4a35a" stroke="#8b6914" stroke-width="2"/>
  <rect x="260" y="50" width="170" height="120" rx="4" fill="#c4a35a" stroke="#8b6914" stroke-width="2"/>
  <rect x="440" y="50" width="170" height="120" rx="4" fill="#c4a35a" stroke="#8b6914" stroke-width="2"/>
  <rect x="620" y="50" width="170" height="120" rx="4" fill="#c4a35a" stroke="#8b6914" stroke-width="2"/>
  <!-- Handles -->
  <rect x="145" y="100" width="40" height="8" rx="4" fill="#555" stroke="#333" stroke-width="1"/>
  <rect x="325" y="100" width="40" height="8" rx="4" fill="#555" stroke="#333" stroke-width="1"/>
  <rect x="505" y="100" width="40" height="8" rx="4" fill="#555" stroke="#333" stroke-width="1"/>
  <rect x="685" y="100" width="40" height="8" rx="4" fill="#555" stroke="#333" stroke-width="1"/>
</g>
<text x="630" y="970" text-anchor="middle" fill="#aaa" font-family="Arial,sans-serif" font-size="26">72" W × 24" D × 36" H</text>

<!-- Design 2 box -->
<rect x="1220" y="310" width="1100" height="700" rx="16" fill="#1e2d4a" stroke="#3a5a8a" stroke-width="2"/>
<text x="1770" y="370" text-anchor="middle" fill="#f0c040" font-family="Arial,sans-serif" font-size="36" font-weight="bold">DESIGN 2</text>
<text x="1770" y="420" text-anchor="middle" fill="#ddd" font-family="Arial,sans-serif" font-size="28">Storage Bench with 3 Drawers</text>

<!-- Bench simplified drawing -->
<g transform="translate(1370,500)">
  <!-- Seat -->
  <rect x="0" y="0" width="700" height="25" fill="#b8860b" stroke="#8b6914" stroke-width="2" rx="3"/>
  <!-- Legs -->
  <rect x="20" y="25" width="28" height="300" fill="#deb887" stroke="#8b6914" stroke-width="1.5"/>
  <rect x="652" y="25" width="28" height="300" fill="#deb887" stroke="#8b6914" stroke-width="1.5"/>
  <!-- Bottom rail -->
  <line x1="48" y1="290" x2="652" y2="290" stroke="#8b6914" stroke-width="2"/>
  <!-- Drawers -->
  <rect x="60" y="45" width="185" height="160" rx="4" fill="#c4a35a" stroke="#8b6914" stroke-width="2"/>
  <rect x="260" y="45" width="120" height="160" rx="4" fill="#c4a35a" stroke="#8b6914" stroke-width="2"/>
  <rect x="395" y="45" width="245" height="160" rx="4" fill="#c4a35a" stroke="#8b6914" stroke-width="2"/>
  <!-- Handles -->
  <rect x="132" y="115" width="36" height="7" rx="3" fill="#555" stroke="#333" stroke-width="1"/>
  <rect x="300" y="115" width="36" height="7" rx="3" fill="#555" stroke="#333" stroke-width="1"/>
  <rect x="497" y="115" width="36" height="7" rx="3" fill="#555" stroke="#333" stroke-width="1"/>
</g>
<text x="1770" y="970" text-anchor="middle" fill="#aaa" font-family="Arial,sans-serif" font-size="26">48" W × 18" D × 20" H</text>

<!-- Bottom feature badges -->
<g transform="translate(0,1080)">
  <rect x="120" y="0" width="380" height="120" rx="12" fill="#273c5a" stroke="#3a5a8a" stroke-width="1.5"/>
  <text x="310" y="45" text-anchor="middle" fill="#f0c040" font-family="Arial,sans-serif" font-size="30" font-weight="bold">📐 Full Plans</text>
  <text x="310" y="85" text-anchor="middle" fill="#ccc" font-family="Arial,sans-serif" font-size="22">Dimensioned drawings</text>

  <rect x="560" y="0" width="380" height="120" rx="12" fill="#273c5a" stroke="#3a5a8a" stroke-width="1.5"/>
  <text x="750" y="45" text-anchor="middle" fill="#f0c040" font-family="Arial,sans-serif" font-size="30" font-weight="bold">📋 Cut Lists</text>
  <text x="750" y="85" text-anchor="middle" fill="#ccc" font-family="Arial,sans-serif" font-size="22">Every part labeled</text>

  <rect x="1000" y="0" width="380" height="120" rx="12" fill="#273c5a" stroke="#3a5a8a" stroke-width="1.5"/>
  <text x="1190" y="45" text-anchor="middle" fill="#f0c040" font-family="Arial,sans-serif" font-size="30" font-weight="bold">🛒 Shopping Lists</text>
  <text x="1190" y="85" text-anchor="middle" fill="#ccc" font-family="Arial,sans-serif" font-size="22">Quantities + est. cost</text>

  <rect x="1440" y="0" width="380" height="120" rx="12" fill="#273c5a" stroke="#3a5a8a" stroke-width="1.5"/>
  <text x="1630" y="45" text-anchor="middle" fill="#f0c040" font-family="Arial,sans-serif" font-size="30" font-weight="bold">🔧 Build Guide</text>
  <text x="1630" y="85" text-anchor="middle" fill="#ccc" font-family="Arial,sans-serif" font-size="22">Step-by-step + tips</text>

  <rect x="1880" y="0" width="380" height="120" rx="12" fill="#273c5a" stroke="#3a5a8a" stroke-width="1.5"/>
  <text x="2070" y="45" text-anchor="middle" fill="#f0c040" font-family="Arial,sans-serif" font-size="30" font-weight="bold">🏷️ 2×4 + Plywood</text>
  <text x="2070" y="85" text-anchor="middle" fill="#ccc" font-family="Arial,sans-serif" font-size="22">No fancy joinery</text>
</g>

<!-- Bottom info bar -->
<rect x="0" y="1300" width="2400" height="500" fill="#111a2e"/>
<text x="1200" y="1400" text-anchor="middle" fill="#f0c040" font-family="Georgia,serif" font-size="52" font-weight="bold">DIGITAL DOWNLOAD — INSTANT ACCESS</text>
<text x="1200" y="1470" text-anchor="middle" fill="#ccc" font-family="Arial,sans-serif" font-size="32">PDF plans + SVG engineering drawings + build notes</text>
<text x="1200" y="1540" text-anchor="middle" fill="#888" font-family="Arial,sans-serif" font-size="26">Built with standard 2×4 lumber and plywood • No special tools required</text>

<!-- Brand -->
<text x="1200" y="1700" text-anchor="middle" fill="#555" font-family="Arial,sans-serif" font-size="22">BadBackCustoms</text>
</svg>"""

# "What's Included" image SVG
WHATS_INCLUDED_SVG = r"""<svg xmlns="http://www.w3.org/2000/svg" width="2400" height="1800" viewBox="0 0 2400 1800">
<rect width="2400" height="1800" fill="#fafafa"/>

<text x="1200" y="100" text-anchor="middle" fill="#1a1a2e" font-family="Georgia,serif" font-size="64" font-weight="bold">What's Included</text>
<line x1="400" y1="130" x2="2000" y2="130" stroke="#e67e22" stroke-width="3"/>

<!-- Items grid -->
<g font-family="Arial,sans-serif">
  <!-- Row 1 -->
  <rect x="100" y="180" width="680" height="300" rx="12" fill="#fff" stroke="#ddd" stroke-width="2"/>
  <text x="440" y="260" text-anchor="middle" fill="#c0392b" font-size="42" font-weight="bold">📐 2 Engineering Drawings</text>
  <text x="440" y="320" text-anchor="middle" fill="#555" font-size="28">Full-scale dimensioned SVG drawings</text>
  <text x="440" y="360" text-anchor="middle" fill="#555" font-size="28">Front, side, top views + exploded details</text>
  <text x="440" y="400" text-anchor="middle" fill="#888" font-size="24">Print at any scale — vectors never blur</text>

  <rect x="860" y="180" width="680" height="300" rx="12" fill="#fff" stroke="#ddd" stroke-width="2"/>
  <text x="1200" y="260" text-anchor="middle" fill="#2980b9" font-size="42" font-weight="bold">📋 2 Complete Cut Lists</text>
  <text x="1200" y="320" text-anchor="middle" fill="#555" font-size="28">Every part labeled with ID, material,</text>
  <text x="1200" y="360" text-anchor="middle" fill="#555" font-size="28">dimensions, quantity, and cut source</text>
  <text x="1200" y="400" text-anchor="middle" fill="#888" font-size="24">Take the list straight to the saw</text>

  <rect x="1620" y="180" width="680" height="300" rx="12" fill="#fff" stroke="#ddd" stroke-width="2"/>
  <text x="1960" y="260" text-anchor="middle" fill="#27ae60" font-size="42" font-weight="bold">🛒 2 Shopping Lists</text>
  <text x="1960" y="320" text-anchor="middle" fill="#555" font-size="28">Exact quantities of lumber, plywood,</text>
  <text x="1960" y="360" text-anchor="middle" fill="#555" font-size="28">hardware, slides, and pulls</text>
  <text x="1960" y="400" text-anchor="middle" fill="#888" font-size="24">One trip to the store</text>

  <!-- Row 2 -->
  <rect x="100" y="540" width="680" height="300" rx="12" fill="#fff" stroke="#ddd" stroke-width="2"/>
  <text x="440" y="620" text-anchor="middle" fill="#e67e22" font-size="42" font-weight="bold">🔧 Step-by-Step Guide</text>
  <text x="440" y="680" text-anchor="middle" fill="#555" font-size="28">Clear build instructions for both</text>
  <text x="440" y="720" text-anchor="middle" fill="#555" font-size="28">designs, plus drawer assembly guide</text>
  <text x="440" y="760" text-anchor="middle" fill="#888" font-size="24">Beginner-friendly — no experience needed</text>

  <rect x="860" y="540" width="680" height="300" rx="12" fill="#fff" stroke="#ddd" stroke-width="2"/>
  <text x="1200" y="620" text-anchor="middle" fill="#8e44ad" font-size="42" font-weight="bold">💡 Drawer Slide Tips</text>
  <text x="1200" y="680" text-anchor="middle" fill="#555" font-size="28">How to mount full-extension slides,</text>
  <text x="1200" y="720" text-anchor="middle" fill="#555" font-size="28">spacer tricks, and buying guide</text>
  <text x="1200" y="760" text-anchor="middle" fill="#888" font-size="24">Get smooth, professional drawers</text>

  <rect x="1620" y="540" width="680" height="300" rx="12" fill="#fff" stroke="#ddd" stroke-width="2"/>
  <text x="1960" y="620" text-anchor="middle" fill="#16a085" font-size="42" font-weight="bold">📄 Printable PDF</text>
  <text x="1960" y="680" text-anchor="middle" fill="#555" font-size="28">Print-optimized HTML document</text>
  <text x="1960" y="720" text-anchor="middle" fill="#555" font-size="28">with all plans, lists, and notes</text>
  <text x="1960" y="760" text-anchor="middle" fill="#888" font-size="24">Letter size — take to the shop</text>
</g>

<!-- Designs summary -->
<rect x="100" y="920" width="2200" height="460" rx="16" fill="#1a1a2e"/>
<text x="1200" y="1000" text-anchor="middle" fill="#f0c040" font-family="Georgia,serif" font-size="48" font-weight="bold">Two Builds, One Bundle</text>

<g font-family="Arial,sans-serif">
  <rect x="200" y="1050" width="900" height="280" rx="12" fill="#1e2d4a" stroke="#3a5a8a" stroke-width="1.5"/>
  <text x="650" y="1110" text-anchor="middle" fill="#f0c040" font-size="34" font-weight="bold">Design 1: Garage Workbench</text>
  <text x="650" y="1160" text-anchor="middle" fill="#ddd" font-size="26">72" × 24" × 36" — 4 full-width drawers</text>
  <text x="650" y="1210" text-anchor="middle" fill="#aaa" font-size="24">10× 2×4 studs, 3 plywood sheets</text>
  <text x="650" y="1260" text-anchor="middle" fill="#aaa" font-size="24">22" full-extension slides — est. $60–85</text>

  <rect x="1200" y="1050" width="1000" height="280" rx="12" fill="#1e2d4a" stroke="#3a5a8a" stroke-width="1.5"/>
  <text x="1700" y="1110" text-anchor="middle" fill="#f0c040" font-size="34" font-weight="bold">Design 2: Storage Bench</text>
  <text x="1700" y="1160" text-anchor="middle" fill="#ddd" font-size="26">48" × 18" × 20" — 3 mixed-width drawers</text>
  <text x="1700" y="1210" text-anchor="middle" fill="#aaa" font-size="24">4× 2×4 studs, 3 plywood sheets</text>
  <text x="1700" y="1260" text-anchor="middle" fill="#aaa" font-size="24">16" slides — est. $45–65</text>
</g>

<text x="1200" y="1520" text-anchor="middle" fill="#f0c040" font-family="Arial,sans-serif" font-size="36" font-weight="bold">INSTANT DOWNLOAD — BUILD THIS WEEKEND</text>
<text x="1200" y="1580" text-anchor="middle" fill="#888" font-family="Arial,sans-serif" font-size="24">Standard 2×4 lumber + plywood — no special tools or joinery</text>

<!-- Footer -->
<rect x="0" y="1680" width="2400" height="120" fill="#f0f0f0"/>
<text x="1200" y="1740" text-anchor="middle" fill="#888" font-family="Arial,sans-serif" font-size="22">BadBackCustoms — Personal use license. Build &amp; sell your furniture freely.</text>
</svg>"""


def render_svg_to_png(browser, svg_content, out_path, width=2400, height=1800):
    """Render an SVG string to a PNG file via Playwright."""
    page = browser.new_page(viewport={"width": width, "height": height})
    page.set_content(f"""<!DOCTYPE html><html><head><style>
        body {{ margin:0; padding:0; overflow:hidden; }}
        </style></head><body>{svg_content}</body></html>""")
    page.screenshot(path=str(out_path), full_page=False)
    page.close()
    print(f"  -> {out_path.name} ({out_path.stat().st_size // 1024} KB)")


def render_svg_file_to_png(browser, svg_path, out_path, width=2400, height=None):
    """Render an SVG file to a PNG file."""
    svg_text = svg_path.read_text(encoding="utf-8")
    # Parse height from SVG if not specified
    if height is None:
        import re
        m = re.search(r'height="(\d+)"', svg_text)
        height = int(m.group(1)) if m else 1800
    render_svg_to_png(browser, svg_text, out_path, width, height)


def main():
    print("Rendering listing images for Workbench & Bench bundle...")
    with sync_playwright() as p:
        browser = p.chromium.launch()

        # 1. Cover image
        print("\n1. Cover image...")
        render_svg_to_png(browser, COVER_SVG, OUT / "01_cover.png")

        # 2. Workbench hero (from SVG file)
        print("2. Workbench engineering drawing...")
        render_svg_file_to_png(
            browser,
            BASE / "workbench_with_drawers.svg",
            OUT / "02_hero_workbench.png",
        )

        # 3. Storage bench hero (from SVG file)
        print("3. Storage bench engineering drawing...")
        render_svg_file_to_png(
            browser,
            BASE / "storage_bench_with_drawers.svg",
            OUT / "03_hero_bench.png",
        )

        # 4. What's included
        print("4. What's included...")
        render_svg_to_png(browser, WHATS_INCLUDED_SVG, OUT / "04_whats_included.png")

        browser.close()

    print(f"\nDone! {len(list(OUT.glob('*.png')))} images in {OUT}")


if __name__ == "__main__":
    main()
