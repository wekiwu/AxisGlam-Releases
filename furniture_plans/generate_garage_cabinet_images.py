from pathlib import Path
from PIL import Image, ImageDraw, ImageFont, ImageFilter

W, H = 2000, 1500


def font(size, bold=False):
    paths = [
        "C:/Windows/Fonts/seguisb.ttf" if bold else "C:/Windows/Fonts/segoeui.ttf",
        "C:/Windows/Fonts/arialbd.ttf" if bold else "C:/Windows/Fonts/arial.ttf",
    ]
    for path in paths:
        try:
            return ImageFont.truetype(path, size)
        except OSError:
            pass
    return ImageFont.load_default()


def gradient(c1, c2):
    image = Image.new("RGB", (W, H), c1)
    draw = ImageDraw.Draw(image)
    for y in range(H):
        t = y / max(H - 1, 1)
        color = (
            int(c1[0] * (1 - t) + c2[0] * t),
            int(c1[1] * (1 - t) + c2[1] * t),
            int(c1[2] * (1 - t) + c2[2] * t),
        )
        draw.line([(0, y), (W, y)], fill=color)
    return image


def draw_cabinets(draw, x, y):
    wood = (142, 99, 58)
    front = (199, 156, 104)
    line = (77, 52, 28)

    # base cabinet
    draw.rounded_rectangle((x, y + 380, x + 340, y + 760), radius=8, fill=wood, outline=line, width=4)
    draw.rounded_rectangle((x + 18, y + 398, x + 165, y + 740), radius=8, fill=front, outline=line, width=3)
    draw.rounded_rectangle((x + 175, y + 398, x + 322, y + 740), radius=8, fill=front, outline=line, width=3)

    # wall cabinet
    draw.rounded_rectangle((x + 420, y + 160, x + 760, y + 470), radius=8, fill=wood, outline=line, width=4)
    draw.rounded_rectangle((x + 438, y + 178, x + 585, y + 452), radius=8, fill=front, outline=line, width=3)
    draw.rounded_rectangle((x + 595, y + 178, x + 742, y + 452), radius=8, fill=front, outline=line, width=3)

    # tall cabinet
    draw.rounded_rectangle((x + 870, y + 80, x + 1160, y + 760), radius=8, fill=wood, outline=line, width=4)
    draw.rounded_rectangle((x + 888, y + 98, x + 1142, y + 742), radius=8, fill=front, outline=line, width=3)

    for handle_x, handle_y in [(x + 156, y + 570), (x + 184, y + 570), (x + 576, y + 315), (x + 604, y + 315), (x + 1110, y + 420)]:
        draw.ellipse((handle_x - 5, handle_y - 5, handle_x + 5, handle_y + 5), fill=(60, 60, 60))


def add_blur_panel(image, x, y, w, h):
    panel = Image.new("RGB", (w, h), (232, 239, 245))
    d = ImageDraw.Draw(panel)
    for row in range(12):
        yy = 18 + row * 18
        d.line([(20, yy), (w - 20, yy)], fill=(132, 149, 170), width=2)
    for col in range(7):
        xx = 22 + col * 78
        d.line([(xx, 20), (xx, h - 20)], fill=(145, 161, 180), width=2)
    panel = panel.filter(ImageFilter.GaussianBlur(5))
    image.paste(panel, (x, y))


def card(path, title, subtitle, bullets):
    img = gradient((28, 34, 42), (79, 101, 116))
    draw = ImageDraw.Draw(img)
    draw.rounded_rectangle((120, 120, 1880, 1380), radius=32, fill=(249, 246, 238), outline=(211, 195, 172), width=4)
    draw.rounded_rectangle((170, 210, 980, 236), radius=8, fill=(189, 127, 72))
    draw_cabinets(draw, 1050, 260)
    draw.text((180, 255), title, fill=(27, 37, 46), font=font(66, True))
    draw.text((180, 350), subtitle, fill=(76, 89, 101), font=font(36))

    y = 470
    for bullet in bullets:
        draw.text((200, y), "- " + bullet, fill=(32, 44, 56), font=font(41))
        y += 90

    add_blur_panel(img, 185, 1020, 620, 230)
    draw.rounded_rectangle((170, 1292, 1830, 1345), radius=18, fill=(224, 194, 113))
    draw.text((215, 1304), "PREVIEW ONLY - FULL BUILD DETAILS ARE IN THE DIGITAL DOWNLOAD", fill=(70, 48, 20), font=font(30, True))
    img.save(path, format="PNG")


def main():
    out = Path(__file__).resolve().parent / "garage_cabinet_upload"
    out.mkdir(parents=True, exist_ok=True)

    card(out / "01_cover.png", "Garage Cabinet Plans Bundle", "Modular DIY storage system", [
        "Base, wall, and tall cabinet designs",
        "Consistent build method across the bundle",
        "Workshop and garage organization focus",
        "Custom finish friendly",
    ])
    card(out / "02_build_options.png", "Three Matching Cabinets", "Build one piece or a full storage wall", [
        "Base cabinet for lower storage",
        "Wall cabinet for fast-access tools",
        "Tall utility cabinet for bulk storage",
        "Designed to look cohesive together",
    ])
    card(out / "03_whats_included.png", "What You Receive", "Complete digital woodworking package", [
        "Printable plan sheets",
        "Cut lists and shopping guidance",
        "Assembly sequence notes",
        "Instant digital delivery",
    ])
    card(out / "04_skill_level.png", "Skill Level", "Beginner to intermediate friendly", [
        "Straightforward cabinet construction",
        "Built around common shop tools",
        "Repeatable cabinet workflow",
        "Good weekend project progression",
    ])
    card(out / "05_real_use.png", "Built for Real Garages", "Practical storage with clean visual style", [
        "Works as a single unit or full system",
        "Great for tools, paint, and hardware",
        "Strong perceived value for buyers",
        "Easy to customize later",
    ])
    card(out / "06_digital_notice.png", "Digital Product Notice", "No physical item ships", [
        "Print at home or in the shop",
        "Instant download after purchase",
        "Files for DIY builders",
        "Personal-use plan license",
    ])
    card(out / "07_conversion_image.png", "Why This Sells", "Clear outcome and practical value", [
        "Garage clutter reduction",
        "Matching cabinet look",
        "Useful and gift-worthy project",
        "High-value bundle feel",
    ])
    card(out / "08_full_wall_mockup.png", "Full Garage Wall Potential", "Designed to scale into a complete storage setup", [
        "Works as a single cabinet or full run",
        "Matching modules raise perceived value",
        "Clean shop-upgrade presentation",
        "Strong before-and-after listing image",
    ])

if __name__ == "__main__":
    main()
