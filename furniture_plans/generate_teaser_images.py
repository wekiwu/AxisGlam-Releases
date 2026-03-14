from pathlib import Path
from PIL import Image, ImageDraw, ImageFont, ImageFilter

W, H = 2000, 1500


def get_font(size: int, bold: bool = False):
    candidates = [
        "C:/Windows/Fonts/seguisb.ttf" if bold else "C:/Windows/Fonts/segoeui.ttf",
        "C:/Windows/Fonts/arialbd.ttf" if bold else "C:/Windows/Fonts/arial.ttf",
    ]
    for p in candidates:
        try:
            return ImageFont.truetype(p, size)
        except OSError:
            pass
    return ImageFont.load_default()


def gradient_bg(color1, color2):
    img = Image.new("RGB", (W, H), color1)
    draw = ImageDraw.Draw(img)
    for y in range(H):
        t = y / max(H - 1, 1)
        r = int(color1[0] * (1 - t) + color2[0] * t)
        g = int(color1[1] * (1 - t) + color2[1] * t)
        b = int(color1[2] * (1 - t) + color2[2] * t)
        draw.line([(0, y), (W, y)], fill=(r, g, b))
    return img


def draw_teaser_card(path: Path, title: str, subtitle: str, bullets):
    img = gradient_bg((25, 35, 45), (62, 86, 104))
    draw = ImageDraw.Draw(img)

    # Decorative translucent shapes
    for i in range(7):
        x0 = 120 + i * 250
        y0 = 140 + (i % 2) * 120
        x1 = x0 + 320
        y1 = y0 + 220
        draw.rounded_rectangle((x0, y0, x1, y1), radius=26, outline=(200, 220, 230, 55), width=2)

    panel = (130, 210, W - 130, H - 170)
    draw.rounded_rectangle(panel, radius=30, fill=(250, 247, 238), outline=(205, 190, 165), width=4)

    title_f = get_font(74, bold=True)
    sub_f = get_font(38)
    bullet_f = get_font(44)
    warn_f = get_font(34, bold=True)

    draw.text((190, 290), title, fill=(25, 31, 40), font=title_f)
    draw.text((190, 390), subtitle, fill=(84, 95, 110), font=sub_f)

    y = 510
    for b in bullets:
        draw.text((210, y), f"- {b}", fill=(34, 42, 52), font=bullet_f)
        y += 90

    # Preview safety strip
    strip_y0 = H - 300
    draw.rounded_rectangle((180, strip_y0, W - 180, H - 200), radius=20, fill=(226, 193, 113))
    draw.text((220, strip_y0 + 28), "PREVIEW ONLY - FULL DIMENSIONS AND CUT LISTS ARE INSIDE DOWNLOAD", fill=(70, 46, 16), font=warn_f)

    # Simulated blurred blueprint block (teaser style, no readable dimensions)
    blueprint = Image.new("RGB", (680, 360), (236, 242, 249))
    bp = ImageDraw.Draw(blueprint)
    for i in range(18):
        x = 30 + i * 34
        bp.line([(x, 30), (x + 28, 320)], fill=(126, 145, 170), width=2)
    for j in range(8):
        yline = 45 + j * 35
        bp.line([(20, yline), (640, yline)], fill=(150, 167, 188), width=2)
    blueprint = blueprint.filter(ImageFilter.GaussianBlur(radius=4))
    img.paste(blueprint, (W - 840, 520))

    img.save(path, format="PNG")


def generate_set(folder: Path, prefix: str, project_name: str, variants):
    folder.mkdir(parents=True, exist_ok=True)

    draw_teaser_card(
        folder / f"01_{prefix}_cover_teaser.png",
        f"{project_name}",
        "DIY Digital Build Plans Bundle",
        [
            "Step-by-step build sequence",
            "Printable cut lists and shopping list",
            "Material and tool recommendations",
            "Great for garage and home projects",
        ],
    )

    draw_teaser_card(
        folder / f"02_{prefix}_design_options_teaser.png",
        "Multiple Design Options",
        "Choose the layout that fits your space",
        variants,
    )

    draw_teaser_card(
        folder / f"03_{prefix}_included_teaser.png",
        "What You Get",
        "Complete digital package for fast builds",
        [
            "Plan drawings with assembly order",
            "Exact cut list sheets",
            "Hardware checklist",
            "Personal-use license",
        ],
    )

    draw_teaser_card(
        folder / f"04_{prefix}_build_confidence_teaser.png",
        "Built for Real-World Shops",
        "Simple joinery, practical dimensions, strong results",
        [
            "Beginner-friendly structure",
            "No specialty machines required",
            "Works with standard lumber sizes",
            "Optimized for weekend builds",
        ],
    )


def main():
    base = Path(__file__).resolve().parent
    generate_set(
        base / "bench_drawer_upload_teasers",
        "bench",
        "Workbench + Storage Bench Plans",
        [
            "72 in garage workbench with drawers",
            "48 in storage bench with drawer bays",
            "Compact footprint options",
            "Easy to customize finish",
        ],
    )

    generate_set(
        base / "tote_rack_upload_teasers",
        "tote",
        "Garage Tote Rack Plans Bundle",
        [
            "3-tier storage rack option",
            "4-tier narrow footprint option",
            "Heavy-duty tote organizer option",
            "Fits common garage tote sizes",
        ],
    )


if __name__ == "__main__":
    main()
