from pathlib import Path
from PIL import Image, ImageDraw, ImageFont, ImageFilter

W, H = 2000, 1500


def f(size, bold=False):
    paths = [
        "C:/Windows/Fonts/seguisb.ttf" if bold else "C:/Windows/Fonts/segoeui.ttf",
        "C:/Windows/Fonts/arialbd.ttf" if bold else "C:/Windows/Fonts/arial.ttf",
    ]
    for p in paths:
        try:
            return ImageFont.truetype(p, size)
        except OSError:
            continue
    return ImageFont.load_default()


def bg(c1, c2):
    img = Image.new("RGB", (W, H), c1)
    d = ImageDraw.Draw(img)
    for y in range(H):
        t = y / (H - 1)
        r = int(c1[0] * (1 - t) + c2[0] * t)
        g = int(c1[1] * (1 - t) + c2[1] * t)
        b = int(c1[2] * (1 - t) + c2[2] * t)
        d.line([(0, y), (W, y)], fill=(r, g, b))
    return img


def draw_rack_illustration(img, x, y, scale=1.0):
    d = ImageDraw.Draw(img)
    post = (85, 62, 35)
    shelf = (123, 87, 48)
    tote = (60, 94, 130)

    pw = int(26 * scale)
    ph = int(650 * scale)
    sw = int(700 * scale)
    sh = int(28 * scale)

    d.rounded_rectangle((x, y, x + pw, y + ph), radius=5, fill=post)
    d.rounded_rectangle((x + sw, y, x + sw + pw, y + ph), radius=5, fill=post)

    levels = [70, 220, 370, 520]
    for lvl in levels:
        yy = y + int(lvl * scale)
        d.rounded_rectangle((x + 8, yy, x + sw + pw - 8, yy + sh), radius=4, fill=shelf)

        # totes on shelf
        for i in range(3):
            tx = x + int(45 * scale) + i * int(220 * scale)
            ty = yy - int(85 * scale)
            tw = int(170 * scale)
            th = int(78 * scale)
            d.rounded_rectangle((tx, ty, tx + tw, ty + th), radius=10, fill=tote, outline=(210, 230, 245), width=3)


def card(path, title, subtitle, bullets):
    img = bg((22, 35, 42), (71, 106, 118))
    d = ImageDraw.Draw(img)

    panel = (120, 120, 1880, 1380)
    d.rounded_rectangle(panel, radius=30, fill=(248, 244, 236), outline=(207, 189, 162), width=4)

    d.rounded_rectangle((160, 210, 1060, 236), radius=8, fill=(208, 128, 63))

    draw_rack_illustration(img, 1080, 350, scale=1.0)

    d.text((170, 250), title, font=f(68, True), fill=(26, 35, 44))
    d.text((170, 345), subtitle, font=f(36), fill=(75, 88, 98))

    y = 470
    for b in bullets:
        d.text((190, y), "- " + b, font=f(41), fill=(31, 44, 55))
        y += 88

    # Blur detail block to avoid giving away plans
    blur = Image.new("RGB", (640, 260), (233, 240, 246))
    bd = ImageDraw.Draw(blur)
    for i in range(13):
        yy = 18 + i * 18
        bd.line([(20, yy), (620, yy)], fill=(125, 145, 168), width=2)
    for i in range(8):
        xx = 20 + i * 75
        bd.line([(xx, 20), (xx, 240)], fill=(132, 151, 173), width=2)
    blur = blur.filter(ImageFilter.GaussianBlur(5))
    img.paste(blur, (180, 1010))

    d.rounded_rectangle((170, 1290, 1830, 1345), radius=18, fill=(225, 194, 113))
    d.text((220, 1302), "PREVIEW ONLY - FULL BUILD DETAILS ARE IN THE DIGITAL DOWNLOAD", font=f(31, True), fill=(72, 48, 20))

    img.save(path, format="PNG")


def main():
    out = Path(__file__).resolve().parent / "tote_rack_upload_original_v3"
    out.mkdir(parents=True, exist_ok=True)

    card(
        out / "01_tote_cover_original.png",
        "Garage Tote Rack Plans Bundle",
        "Custom digital woodworking plan pack",
        [
            "Built for real garage storage workflows",
            "Multiple rack configurations in one bundle",
            "Practical assembly order for fast building",
            "Clean finished look with high utility",
        ],
    )

    card(
        out / "02_tote_layouts_original.png",
        "Three Layout Options",
        "Pick the setup that fits your space",
        [
            "Standard 3-tier rack",
            "Narrow 4-tier footprint",
            "Heavy-duty high-capacity design",
            "All options designed for common tote systems",
        ],
    )

    card(
        out / "03_tote_included_original.png",
        "What You Receive",
        "Complete plan package for DIY builders",
        [
            "Printable build sheets",
            "Shopping and hardware guidance",
            "Assembly sequence notes",
            "Digital delivery after purchase",
        ],
    )

    card(
        out / "04_tote_difficulty_original.png",
        "Skill Level",
        "Beginner to intermediate friendly",
        [
            "Designed around standard tools",
            "No specialty machines required",
            "Clear order of operations",
            "Great weekend project potential",
        ],
    )

    card(
        out / "05_tote_real_use_original.png",
        "Designed for Daily Use",
        "Storage-first layout and durability",
        [
            "Strong frame concept",
            "Easy tote access",
            "Garage clutter reduction",
            "Easy to customize and paint",
        ],
    )

    card(
        out / "06_tote_digital_only_original.png",
        "Digital Product Notice",
        "No physical item ships",
        [
            "Instant download",
            "Build from your workshop",
            "Personal-use plan license",
            "Made for DIY furniture makers",
        ],
    )

    card(
        out / "07_tote_value_original.png",
        "Why Buyers Like This",
        "Useful project with clear output",
        [
            "Looks professional when finished",
            "Solves a real storage problem",
            "Gift-worthy project for makers",
            "High practical value per build",
        ],
    )


if __name__ == "__main__":
    main()
