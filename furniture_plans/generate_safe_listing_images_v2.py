from pathlib import Path
from PIL import Image, ImageDraw, ImageFont, ImageFilter

W, H = 2000, 1500


def font(size, bold=False):
    paths = [
        "C:/Windows/Fonts/seguisb.ttf" if bold else "C:/Windows/Fonts/segoeui.ttf",
        "C:/Windows/Fonts/arialbd.ttf" if bold else "C:/Windows/Fonts/arial.ttf",
    ]
    for p in paths:
        try:
            return ImageFont.truetype(p, size)
        except OSError:
            pass
    return ImageFont.load_default()


def gradient(c1, c2):
    img = Image.new("RGB", (W, H), c1)
    d = ImageDraw.Draw(img)
    for y in range(H):
        t = y / max(H - 1, 1)
        r = int(c1[0] * (1 - t) + c2[0] * t)
        g = int(c1[1] * (1 - t) + c2[1] * t)
        b = int(c1[2] * (1 - t) + c2[2] * t)
        d.line([(0, y), (W, y)], fill=(r, g, b))
    return img


def add_blurred_blueprint(img, x, y, w, h):
    bp = Image.new("RGB", (w, h), (232, 239, 246))
    d = ImageDraw.Draw(bp)
    for i in range(12):
        yy = 18 + i * (h // 14)
        d.line([(18, yy), (w - 18, yy)], fill=(130, 150, 174), width=2)
    for i in range(12):
        xx = 18 + i * (w // 14)
        d.line([(xx, 18), (xx, h - 18)], fill=(130, 150, 174), width=2)
    for i in range(8):
        d.rectangle((40 + i * 70, 45 + (i % 3) * 35, 95 + i * 70, 100 + (i % 3) * 35), outline=(95, 120, 150), width=3)
    bp = bp.filter(ImageFilter.GaussianBlur(5))
    img.paste(bp, (x, y))


def card(path, title, subtitle, bullets, palette):
    bg = gradient(palette[0], palette[1])
    d = ImageDraw.Draw(bg)

    panel = (120, 140, W - 120, H - 140)
    d.rounded_rectangle(panel, radius=32, fill=(249, 246, 238), outline=(215, 198, 171), width=4)

    # Accent bars
    d.rounded_rectangle((165, 215, 1040, 240), radius=10, fill=palette[2])
    d.rounded_rectangle((165, 1260, 1835, 1320), radius=20, fill=(225, 192, 110))

    title_f = font(70, bold=True)
    sub_f = font(36)
    bullet_f = font(42)
    warn_f = font(34, bold=True)

    d.text((170, 255), title, fill=(25, 34, 42), font=title_f)
    d.text((170, 355), subtitle, fill=(77, 89, 101), font=sub_f)

    y = 490
    for b in bullets:
        d.text((190, y), f"- {b}", fill=(32, 44, 56), font=bullet_f)
        y += 90

    d.text((220, 1272), "PREVIEW IMAGES ONLY - PURCHASE DOWNLOAD FOR COMPLETE BUILD DETAILS", fill=(74, 49, 20), font=warn_f)
    add_blurred_blueprint(bg, 1200, 480, 600, 560)

    bg.save(path, format="PNG")


def make_set(folder, prefix, product, options):
    folder.mkdir(parents=True, exist_ok=True)
    palette = ((23, 39, 49), (58, 91, 113), (202, 126, 61))

    card(folder / f"01_{prefix}_cover.png", product, "DIY Digital Plan Bundle", [
        "High-value workshop/home build project",
        "Structured build order for smoother assembly",
        "Material and hardware guidance included",
        "Designed for practical weekend progress",
    ], palette)

    card(folder / f"02_{prefix}_design_options.png", "Choose Your Build Option", "Multiple variants in one bundle", options, palette)

    card(folder / f"03_{prefix}_whats_included.png", "What Is Included", "Complete digital package", [
        "Printable plan pages",
        "Shopping and tool checklist",
        "Build notes and pro tips",
        "Personal-use license",
    ], palette)

    card(folder / f"04_{prefix}_difficulty.png", "Skill Level and Tools", "Built to be achievable", [
        "Beginner to intermediate friendly",
        "Standard lumber and common tools",
        "No specialty machinery required",
        "Clear sequence for reduced mistakes",
    ], palette)

    card(folder / f"05_{prefix}_quality_focus.png", "Designed for Real Use", "Strong, practical, clean layout", [
        "Storage and workflow optimized",
        "Balanced footprint and usability",
        "Built for durability",
        "Easy to personalize after build",
    ], palette)

    card(folder / f"06_{prefix}_buyer_confidence.png", "Buy With Confidence", "Made for DIY builders", [
        "No physical item is shipped",
        "Instant digital delivery",
        "Print at home and build",
        "Ideal gift for makers and woodworkers",
    ], palette)

    card(folder / f"07_{prefix}_before_after.png", "From Raw Lumber to Finished Piece", "Showcase-ready result", [
        "Great garage or home upgrade",
        "Useful and giftable final piece",
        "Simple finishing options",
        "Works with many decor styles",
    ], palette)


def main():
    base = Path(__file__).resolve().parent
    make_set(
        base / "bench_drawer_upload_safe_v2",
        "bench",
        "Workbench + Storage Bench Plans",
        [
            "Garage workbench with drawers",
            "Storage bench with drawers",
            "Compact and standard layouts",
            "Custom finish ready",
        ],
    )
    make_set(
        base / "tote_rack_upload_safe_v2",
        "tote",
        "Garage Tote Rack Plans Bundle",
        [
            "3-tier organizer layout",
            "4-tier narrow footprint layout",
            "Heavy-duty high-capacity layout",
            "Fits common tote systems",
        ],
    )


if __name__ == "__main__":
    main()
