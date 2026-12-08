"""Builds the images of Cookie Trainer's own themes (pip install pillow; run from anywhere).

The overlay draws only flat rectangles, Segoe UI text and images, and it can't tint an image, so everything a theme
needs in another font or shape is a PNG in the colour it is drawn in.

  data/banner.png        the "Cookie Trainer" wordmark the classic themes show in their banner
  data/glyphs/<font>/    lettering in another font, one PNG per character and colour (<set>_<code>.png), with
                         metrics.txt (as data/pricedown/): poppins (capitals: c chocolate, y yellow) for the Cookie Box
                         and Tabloid page titles; overpass (w white) for the Highway sign; typewriter (Courier Prime:
                         i ink, r red) for the Case File; lcd (VT323: d dark, l light) for the Flip Phone screen.
  data/styles/           the pictures: wordmarks, the receipt's torn edges and barcode, the nutrition label's headings,
                         the highway shield, the case file's stamp and paperclip.

Fonts in tools/fonts, all SIL OFL 1.1 (their licences are next to them). The colours here must match the ones in
src/ui_styles.inc.
"""
import os
from PIL import Image, ImageDraw, ImageFilter, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FONTS = os.path.join(ROOT, "tools", "fonts")
STYLES = os.path.join(ROOT, "data", "styles")
GLYPHS = os.path.join(ROOT, "data", "glyphs")
BOLD = os.path.join(FONTS, "Poppins-Bold.ttf")
SEMI = os.path.join(FONTS, "Poppins-SemiBold.ttf")
ARCHIVO = os.path.join(FONTS, "ArchivoBlack-Regular.ttf")
OVERPASS = os.path.join(FONTS, "Overpass[wght].ttf")
COURIER = os.path.join(FONTS, "CourierPrime-Regular.ttf")
VT323 = os.path.join(FONTS, "VT323-Regular.ttf")
SS = 4

CHOC, CREAM, CARAMEL = (52, 30, 18), (255, 243, 224), (240, 150, 62)
INK, PAPER = (40, 38, 46), (250, 248, 240)
BLACK, WHITE, PINK, YELLOW = (14, 12, 18), (255, 255, 255), (255, 46, 136), (255, 230, 0)
CASE_INK, CASE_RED = (34, 36, 52), (196, 36, 40)
LCD_DARK, LCD_LIGHT = (30, 44, 22), (184, 204, 132)
SHIELD_BLUE, SIGN_RED = (0, 60, 150), (200, 30, 40)


def cookie(size):
    """A small cookie: a caramel disc with a darker rim, chocolate chips and a bite out of it."""
    n = size * SS
    img = Image.new("RGBA", (n, n), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    d.ellipse([0, 0, n - 1, n - 1], fill=CHOC)
    d.ellipse([n * 0.05, n * 0.05, n * 0.95, n * 0.95], fill=(196, 122, 58, 255))
    d.ellipse([n * 0.10, n * 0.08, n * 0.90, n * 0.86], fill=(232, 160, 88, 255))
    for cx, cy, r in [(0.34, 0.30, 0.085), (0.66, 0.36, 0.07), (0.50, 0.58, 0.09), (0.28, 0.66, 0.065), (0.72, 0.68, 0.075)]:
        d.ellipse([n * (cx - r), n * (cy - r), n * (cx + r), n * (cy + r)], fill=CHOC + (255,))
    bite = Image.new("L", (n, n), 255)
    bd = ImageDraw.Draw(bite)
    for bx, by, br in [(0.95, 0.12, 0.17), (0.82, 0.02, 0.12), (1.02, 0.30, 0.11)]:
        bd.ellipse([n * (bx - br), n * (by - br), n * (bx + br), n * (by + br)], fill=0)
    img.putalpha(Image.composite(img.getchannel("A"), Image.new("L", (n, n), 0), bite))
    return img.resize((size, size), Image.LANCZOS)


def save(img, *path):
    img.save(os.path.join(*path), optimize=True)


def banner():
    """The classic themes' banner: cookie + "Cookie Trainer" on one line, with a soft shadow."""
    h = 240
    bold, semi = ImageFont.truetype(BOLD, 132), ImageFont.truetype(SEMI, 132)
    w1, w2 = bold.getlength("Cookie"), semi.getlength(" Trainer")
    icon, gap = 150, 34
    w = int(icon + gap + w1 + w2 + 24)
    img = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    sh = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    sd = ImageDraw.Draw(sh)
    base = h // 2 + 42
    sd.ellipse([6, (h - icon) // 2 + 8, 6 + icon, (h + icon) // 2 + 8], fill=(0, 0, 0, 120))
    sd.text((icon + gap, base + 6), "Cookie", font=bold, fill=(0, 0, 0, 140), anchor="ls")
    sd.text((icon + gap + w1, base + 6), " Trainer", font=semi, fill=(0, 0, 0, 140), anchor="ls")
    img.alpha_composite(sh.filter(ImageFilter.GaussianBlur(7)))
    img.alpha_composite(cookie(icon), (6, (h - icon) // 2))
    d = ImageDraw.Draw(img)
    d.text((icon + gap, base), "Cookie", font=bold, fill=(255, 250, 244, 255), anchor="ls")
    d.text((icon + gap + w1, base), " Trainer", font=semi, fill=(245, 172, 98, 255), anchor="ls")
    save(img.crop(img.getbbox()), ROOT, "data", "banner.png")


def box_wordmark():
    """Cookie Box: the cookie, then COOKIE (chocolate) over TRAINER (cream with a chocolate outline)."""
    f = ImageFont.truetype(BOLD, 120)
    icon = 250
    w1, w2 = f.getlength("COOKIE"), f.getlength("TRAINER")
    w = int(icon + 40 + max(w1, w2) + 30)
    h = 280
    img = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    img.alpha_composite(cookie(icon), (0, (h - icon) // 2))
    d = ImageDraw.Draw(img)
    tx = icon + 40
    d.text((tx, 128), "COOKIE", font=f, fill=CHOC + (255,), anchor="ls")
    d.text((tx, 252), "TRAINER", font=f, fill=CREAM + (255,), anchor="ls", stroke_width=9, stroke_fill=CHOC + (255,))
    save(img.crop(img.getbbox()), STYLES, "box_wordmark.png")


def receipt():
    f = ImageFont.truetype(BOLD, 110)
    w = int(f.getlength("COOKIE TRAINER")) + 20
    img = Image.new("RGBA", (w, 150), (0, 0, 0, 0))
    ImageDraw.Draw(img).text((10, 120), "COOKIE TRAINER", font=f, fill=INK + (255,), anchor="ls")
    save(img.crop(img.getbbox()), STYLES, "receipt_wordmark.png")
    # torn edges: 8 teeth, 14 px wide and 7 px deep, drawn at 1080p size
    tw, td, n = 14, 7, 8
    for name, down in (("top", False), ("bottom", True)):
        big = Image.new("RGBA", (tw * n * SS, td * SS), (0, 0, 0, 0))
        d = ImageDraw.Draw(big)
        for i in range(n):
            x0 = i * tw * SS
            if down:   # the bottom edge: paper hangs down in teeth
                d.polygon([(x0, 0), (x0 + tw * SS, 0), (x0 + tw * SS // 2, td * SS)], fill=PAPER + (255,))
            else:      # the top edge: teeth point up
                d.polygon([(x0, td * SS), (x0 + tw * SS // 2, 0), (x0 + tw * SS, td * SS)], fill=PAPER + (255,))
        save(big.resize((tw * n, td), Image.LANCZOS), STYLES, f"receipt_edge_{name}.png")


def tabloid():
    f1, f2 = ImageFont.truetype(BOLD, 190), ImageFont.truetype(BOLD, 96)
    w = int(max(f1.getlength("COOKIE"), f2.getlength("TRAINER"))) + 20
    img = Image.new("RGBA", (w, 330), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    d.text((6, 170), "COOKIE", font=f1, fill=WHITE + (255,), anchor="ls")
    d.text((10, 290), "TRAINER", font=f2, fill=BLACK + (255,), anchor="ls")
    save(img.crop(img.getbbox()), STYLES, "tabloid_masthead.png")


def glyph_font(name, path, size, sets, caps_only=False, variation=None):
    """One PNG per character and colour: data/glyphs/<name>/<set>_<code>.png, and metrics.txt.

    metrics.txt: "font <cap height> <pad> <image height> <baseline>" in pixels, "c <code> <advance> <image width>",
    "k <a> <b> <kerning>" (the same format as data/pricedown/metrics.txt; ui.cpp reads both).
    """
    font = ImageFont.truetype(path, size)
    if variation:
        font.set_variation_by_name(variation)
    out = os.path.join(GLYPHS, name)
    os.makedirs(out, exist_ok=True)
    for f in os.listdir(out):
        os.remove(os.path.join(out, f))
    pad = 4
    ascent, descent = font.getmetrics()
    height = ascent + descent + pad * 2
    baseline = pad + ascent
    cap_px = -font.getbbox("H", anchor="ls")[1]
    chars = [chr(c) for c in range(33, 127) if not (caps_only and "a" <= chr(c) <= "z")]
    lines = [f"font {cap_px} {pad} {height} {baseline}", f"c 32 {font.getlength(' '):.2f} 0"]
    for ch in chars:
        adv = font.getlength(ch)
        box = font.getbbox(ch, anchor="ls")
        width = int(max(adv, box[2]) + pad * 2 + 1)
        lines.append(f"c {ord(ch)} {adv:.2f} {width}")
        for set_name, fill in sets.items():
            img = Image.new("RGBA", (width, height), fill + (0,))
            ImageDraw.Draw(img).text((pad, baseline), ch, font=font, anchor="ls", fill=fill + (255,))
            save(img, out, f"{set_name}_{ord(ch):03d}.png")
    alnum = [c for c in chars if c.isalnum()]
    for a in alnum:
        for b in alnum:
            k = font.getlength(a + b) - font.getlength(a) - font.getlength(b)
            if abs(k) >= 0.5:
                lines.append(f"k {ord(a)} {ord(b)} {k:.2f}")
    with open(os.path.join(out, "metrics.txt"), "w", encoding="ascii") as f:
        f.write("\n".join(lines) + "\n")


def big_text(text, path, size, fill, variation=None):
    f = ImageFont.truetype(path, size * SS)
    if variation:
        f.set_variation_by_name(variation)
    w = int(f.getlength(text)) + 40 * SS
    img = Image.new("RGBA", (w, int(size * 1.6 * SS)), fill + (0,))
    ImageDraw.Draw(img).text((20 * SS, int(size * 1.2 * SS)), text, font=f, fill=fill + (255,), anchor="ls")
    img = img.crop(img.getbbox())
    return img.resize((max(1, img.width // SS), max(1, img.height // SS)), Image.LANCZOS)


def receipt_barcode():
    import random
    rnd = random.Random(9)
    h, bars, x = 60, [], 0
    while x < 440:
        bw = rnd.choice([2, 2, 4, 6])
        bars.append((x, bw))
        x += bw + rnd.choice([2, 4, 4, 6])
    img = Image.new("RGBA", (x, h), INK + (0,))
    d = ImageDraw.Draw(img)
    for bx, bw in bars:
        d.rectangle([bx, 0, bx + bw - 1, h - 1], fill=INK + (255,))
    save(img, STYLES, "receipt_barcode.png")


def facts():
    """Trainer Facts: the nutrition label's heading, and its "Fun 100%" line."""
    save(big_text("Trainer Facts", ARCHIVO, 120, BLACK), STYLES, "facts_heading.png")
    save(big_text("Fun", ARCHIVO, 80, BLACK), STYLES, "facts_fun.png")
    save(big_text("100%", ARCHIVO, 80, BLACK), STYLES, "facts_100.png")


def highway_shield():
    """Highway: an interstate-style shield with CT on it."""
    n = 220 * SS
    img = Image.new("RGBA", (n, n), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)

    def shield(inset, fill, top_band=False):
        i = inset
        pts = [(i, i), (n - i, i), (n - i, n * 0.52), (n * 0.5, n - i * 1.4), (i, n * 0.52)]
        d.polygon(pts, fill=fill)
        if top_band:  # the red band across the top, as on an interstate shield
            d.rectangle([i, i, n - i, n * 0.27], fill=SIGN_RED + (255,))
    shield(0, WHITE + (255,))
    shield(9 * SS, SHIELD_BLUE + (255,), top_band=True)
    d.rectangle([9 * SS, n * 0.27, n - 9 * SS, n * 0.27 + 6 * SS], fill=WHITE + (255,))
    f = ImageFont.truetype(OVERPASS, 104 * SS)
    f.set_variation_by_name("Bold")
    d.text((n / 2, n * 0.58), "CT", font=f, fill=WHITE + (255,), anchor="mm")
    save(img.resize((220, 220), Image.LANCZOS), STYLES, "highway_shield.png")


def case_file():
    """Case File: a red CLASSIFIED stamp (rotated, worn) and a paperclip."""
    import random
    f = ImageFont.truetype(COURIER, 76 * SS)
    tw = int(f.getlength("CLASSIFIED"))
    w, h = tw + 60 * SS, 130 * SS
    img = Image.new("RGBA", (w, h), CASE_RED + (0,))
    d = ImageDraw.Draw(img)
    d.rounded_rectangle([6 * SS, 6 * SS, w - 6 * SS, h - 6 * SS], radius=12 * SS, outline=CASE_RED + (255,), width=9 * SS)
    d.text((w / 2, h / 2 + 4 * SS), "CLASSIFIED", font=f, fill=CASE_RED + (255,), anchor="mm", stroke_width=2 * SS,
           stroke_fill=CASE_RED + (255,))
    rnd = random.Random(4)
    a = img.getchannel("A")
    wear = Image.new("L", img.size, 255)
    wd = ImageDraw.Draw(wear)
    for _ in range(900):
        x, y, r = rnd.randint(0, w), rnd.randint(0, h), rnd.randint(1, 5) * SS
        wd.ellipse([x - r, y - r, x + r, y + r], fill=rnd.randint(40, 150))
    a = Image.composite(a, Image.new("L", img.size, 0), wear)
    img.putalpha(a)
    img = img.rotate(12, resample=Image.BICUBIC, expand=True)
    img = img.crop(img.getbbox())
    save(img.resize((img.width // SS, img.height // SS), Image.LANCZOS), STYLES, "case_stamp.png")
    # paperclip: a long rounded loop inside a shorter one, steel grey with a light edge
    cw, ch = 46 * SS, 150 * SS
    clip = Image.new("RGBA", (cw, ch), (0, 0, 0, 0))
    cd = ImageDraw.Draw(clip)
    for col, wd_ in (((90, 96, 108), 7 * SS), ((196, 202, 212), 3 * SS)):
        cd.rounded_rectangle([4 * SS, 4 * SS, cw - 4 * SS, ch - 4 * SS], radius=19 * SS, outline=col + (255,), width=wd_)
        cd.rounded_rectangle([13 * SS, 26 * SS, cw - 13 * SS, ch - 40 * SS], radius=10 * SS, outline=col + (255,), width=wd_)
    save(clip.resize((cw // SS, ch // SS), Image.LANCZOS), STYLES, "case_clip.png")


if __name__ == "__main__":
    os.makedirs(STYLES, exist_ok=True)
    os.makedirs(GLYPHS, exist_ok=True)
    banner()
    box_wordmark()
    receipt()
    tabloid()
    receipt_barcode()
    facts()
    highway_shield()
    case_file()
    glyph_font("poppins", BOLD, 96, {"c": CHOC, "y": YELLOW}, caps_only=True)
    glyph_font("overpass", OVERPASS, 96, {"w": WHITE}, variation="Bold")
    glyph_font("typewriter", COURIER, 64, {"i": CASE_INK, "r": CASE_RED})
    glyph_font("lcd", VT323, 64, {"d": LCD_DARK, "l": LCD_LIGHT})
    print("written: data/banner.png, data/styles/, data/glyphs/")
