"""Section icons for the main menu and the Favorites star, in the art of every theme.

  data/icons/<name>_l.png, _d.png      the classic themes: plain line icons, light and dark (the menu picks the one that
                                       reads on the row's colour)
  data/icons/<theme>/<name>_<v>.png    Cookie Trainer's own themes, drawn to match them (v: n on a plain row, s on the
                                       selected row, when the two need different colours):
                                       box     Cookie Box: chocolate (cream when selected) with a hard caramel shadow
                                       receipt Receipt: thermal-printed, in halftone dots (paper-white when selected)
                                       tabloid Tabloid: black, with a pink misprint behind it
                                       facts   Trainer Facts: heavy black (white when selected), like label type
                                       highway Highway: white pictograms on blue service-sign tiles
                                       case    Case File: navy rubber-stamp prints in a stamped frame, tilted and worn
                                       phone   Flip Phone: pixel art for the LCD (dark, light when selected)

The overlay can't tint an image, so every colour is its own file. Glyphs: Tabler Icons (MIT, tools/fonts/tabler-icons*),
and Font Awesome Free's pistol (icons CC BY 4.0, tools/fonts/fontawesome-LICENSE.txt), drawn as an outline to match.
Run from the repository root: python3 tools/make_icons.py
"""
import math
import os
import random

from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
FONTS = os.path.join(HERE, "fonts")
OUT = os.path.join(HERE, "..", "data", "icons")
SIZE = 64      # the PNGs (drawn at ~17-22 px; 64 keeps them sharp at 4K)
BIG = 256      # masks are drawn this size, then shrunk

# name: (font, codepoint). outline: Tabler's regular set, filled: its filled set, fa: Font Awesome Free solid (outlined here).
ICONS = {
    "star": ("filled", 0xF6A6),      # Favorites
    "player": ("outline", 0xEB4D),   # user
    "money": ("outline", 0xEE25),    # cash-banknote: the bill (Cash / BuckMe)
    "wanted": ("outline", 0xEB48),   # urgent: a police light
    "movement": ("outline", 0xEC82), # run
    "weapons": ("fa", 0xE19B),       # gun
    "car": ("outline", 0xEBBB),      # Vehicle Spawner
    "wheel": ("outline", 0xEC7B),    # steering-wheel: Vehicle Options
    "map": ("outline", 0xEAE7),      # map-2: Locations
    "pin": ("outline", 0xEAE8),      # map-pin: Teleport & Bookmarks
    "shirt": ("outline", 0xEC0A),    # Wardrobe
    "dance": ("outline", 0xEAFC),    # music: Animations
    "peds": ("outline", 0xEBF2),     # users
    "inspect": ("outline", 0xEF89),  # user-search: NPC Inspector
    "shield": ("outline", 0xEB24),   # Bodyguards
    "camera": ("outline", 0xEA54),
    "globe": ("outline", 0xEB54),    # world
    "weather": ("outline", 0xF4A3),  # sun-moon
    "eye": ("outline", 0xEA9A),      # Visuals
    "flag": ("outline", 0xEAA6),     # Story & Mission
    "gear": ("outline", 0xEB20),     # Menu Settings
    "report": ("outline", 0xEA06),   # alert-triangle: Report a Problem
    "search": ("outline", 0xEB1C),   # Search Menu
}
STROKE = 15    # Tabler's line width at BIG size, for the outlined pistol


def mask(font_kind, cp):
    """The glyph, white on black, centred in a BIG square with a small margin."""
    path = {"outline": "tabler-icons.ttf", "filled": "tabler-icons-filled.ttf", "fa": "fa-solid-900.woff2"}[font_kind]
    font = ImageFont.truetype(os.path.join(FONTS, path), 640)
    big = Image.new("L", (900, 900), 0)
    ImageDraw.Draw(big).text((450, 450), chr(cp), font=font, fill=255, anchor="mm")
    box = big.getbbox()
    if not box:
        raise SystemExit("no glyph U+%04X in %s" % (cp, path))
    glyph = big.crop(box)
    side = int(max(glyph.size) * 1.08)
    sq = Image.new("L", (side, side), 0)
    sq.paste(glyph, ((side - glyph.size[0]) // 2, (side - glyph.size[1]) // 2))
    m = sq.resize((BIG, BIG), Image.LANCZOS)
    if font_kind == "fa":  # solid -> outline: the shape minus itself shrunk by a line width
        solid = m.point(lambda v: 255 if v > 127 else 0)
        inner = solid.filter(ImageFilter.MinFilter(2 * (STROKE // 2) + 1))
        m = ImageChops.subtract(solid, inner).filter(ImageFilter.GaussianBlur(0.8))
    return m


def colored(m, rgb, alpha=1.0):
    img = Image.new("RGBA", m.size, rgb + (0,))
    img.putalpha(m.point(lambda v: int(v * alpha)))
    return img


def shrink(img):
    return img.resize((SIZE, SIZE), Image.LANCZOS)


# ---- classic themes --------------------------------------------------------------------------
def classic(name, m):
    for shade, rgb in {"l": (255, 255, 255), "d": (26, 22, 26)}.items():
        if name == "star" and shade == "l":
            rgb = (255, 198, 64)  # gold where it reads (dark rows), dark on light rows
        shrink(colored(m, rgb)).save(os.path.join(OUT, "%s_%s.png" % (name, shade)), optimize=True)


# ---- Case File: a rubber stamp ----------------------------------------------------------------
CASE_NAVY, CASE_RED = (38, 52, 124), (196, 36, 40)


def case(name, m, seed):
    rnd = random.Random(seed)
    art = Image.new("L", (BIG, BIG), 0)
    d = ImageDraw.Draw(art)
    d.rounded_rectangle([10, 10, BIG - 11, BIG - 11], radius=26, outline=255, width=11)   # the stamp's frame
    inner = m.resize((int(BIG * 0.70),) * 2, Image.LANCZOS).filter(ImageFilter.MaxFilter(7))  # rubber prints fat
    o = (BIG - inner.width) // 2
    art.paste(ImageChops.lighter(art.crop((o, o, o + inner.width, o + inner.height)), inner), (o, o))
    art = art.point(lambda v: 255 if v > 90 else 0)                 # stamps print hard edges
    wear = Image.new("L", (BIG, BIG), 255)                          # where the ink didn't take
    wd = ImageDraw.Draw(wear)
    for _ in range(170):
        x, y, r = rnd.randint(0, BIG), rnd.randint(0, BIG), rnd.choice([2, 3, 3, 4, 6])
        wd.ellipse([x - r, y - r, x + r, y + r], fill=rnd.randint(30, 140))
    side = rnd.choice([(0, 0, BIG // 2, BIG), (BIG // 2, 0, BIG, BIG), (0, BIG // 2, BIG, BIG)])
    fade = Image.new("L", (BIG, BIG), 255)                          # one side pressed lighter
    ImageDraw.Draw(fade).rectangle(side, fill=200)
    art = ImageChops.multiply(ImageChops.multiply(art, wear), fade.filter(ImageFilter.GaussianBlur(40)))
    art = art.rotate(rnd.uniform(-7, 7), resample=Image.BICUBIC)
    rgb = CASE_RED if name in ("star", "report") else CASE_NAVY
    shrink(colored(art, rgb, 0.92)).save(os.path.join(OUT, "case", "%s_n.png" % name), optimize=True)


def save_theme(theme, name, variant, img):
    shrink(img).save(os.path.join(OUT, theme, "%s_%s.png" % (name, variant)), optimize=True)


def fat(m, px):
    return m.filter(ImageFilter.MaxFilter(px))


# ---- Cookie Box: chocolate with a hard caramel shadow (cream on the chocolate selection bar) ----
BOX_CHOC, BOX_CREAM, BOX_CARAMEL = (52, 30, 18), (255, 243, 224), (240, 150, 62)


def box(name, m, seed):
    g = fat(m.resize((int(BIG * 0.86),) * 2, Image.LANCZOS), 5)
    for variant, rgb in (("n", BOX_CHOC), ("s", BOX_CREAM)):
        img = Image.new("RGBA", (BIG, BIG), (0, 0, 0, 0))
        img.alpha_composite(colored(g, BOX_CARAMEL), (22, 22))
        img.alpha_composite(colored(g, (232, 54, 70) if name in ("star", "report") and variant == "n" else rgb), (8, 8))
        save_theme("box", name, variant, img)


# ---- Receipt: thermal print, halftone dots ----
REC_INK, REC_PAPER = (40, 38, 46), (250, 248, 240)


def receipt(name, m, seed):
    g = fat(m, 5)
    dots = Image.new("L", (BIG, BIG), 0)
    d = ImageDraw.Draw(dots)
    step = 8
    for yy in range(0, BIG, step):
        for xx in range(0, BIG, step):
            v = g.getpixel((min(BIG - 1, xx + step // 2), min(BIG - 1, yy + step // 2))) / 255.0
            if v > 0.08:
                r = step * 0.62 * math.sqrt(v)
                cx, cy = xx + step / 2, yy + step / 2
                d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=255)
    for variant, rgb in (("n", REC_INK), ("s", REC_PAPER)):
        save_theme("receipt", name, variant, colored(dots, rgb))


# ---- Tabloid: black with a pink misprint ----
def tabloid(name, m, seed):
    g = fat(m, 7)
    img = Image.new("RGBA", (BIG, BIG), (0, 0, 0, 0))
    img.alpha_composite(colored(g, (255, 46, 136)), (9, 7))
    img.alpha_composite(colored(g, (14, 12, 18)))
    save_theme("tabloid", name, "n", img)


# ---- Trainer Facts: heavy black, like the label's type ----
def facts(name, m, seed):
    g = fat(m, 9)
    for variant, rgb in (("n", (17, 17, 17)), ("s", (255, 255, 255))):
        save_theme("facts", name, variant, colored(g, rgb))


# ---- Highway: a blue service-sign tile with a white pictogram ----
def highway(name, m, seed):
    img = Image.new("RGBA", (BIG, BIG), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    d.rounded_rectangle([2, 2, BIG - 3, BIG - 3], radius=34, fill=(255, 255, 255, 255))
    blue = (200, 30, 40) if name in ("star", "report") else (0, 70, 160)
    d.rounded_rectangle([14, 14, BIG - 15, BIG - 15], radius=24, fill=blue + (255,))
    g = fat(m.resize((int(BIG * 0.62),) * 2, Image.LANCZOS), 5)
    o = (BIG - g.width) // 2
    img.alpha_composite(colored(g, (255, 255, 255)), (o, o))
    save_theme("highway", name, "n", img)


# ---- Flip Phone: pixel art for the LCD ----
def phone(name, m, seed):
    px = 16
    small = fat(m, 9).resize((px, px), Image.BOX).point(lambda v: 255 if v > 92 else 0)
    big = small.resize((BIG, BIG), Image.NEAREST)
    for variant, rgb in (("n", (30, 44, 22)), ("s", (184, 204, 132))):
        img = colored(big, rgb)
        img.resize((SIZE, SIZE), Image.NEAREST).save(os.path.join(OUT, "phone", "%s_%s.png" % (name, variant)), optimize=True)


THEMES = {"box": box, "receipt": receipt, "tabloid": tabloid, "facts": facts, "highway": highway, "case": case, "phone": phone}



def main():
    os.makedirs(OUT, exist_ok=True)
    for f in os.listdir(OUT):
        if f.endswith(".png"):
            os.remove(os.path.join(OUT, f))
    for t in THEMES:
        os.makedirs(os.path.join(OUT, t), exist_ok=True)
        for f in os.listdir(os.path.join(OUT, t)):
            os.remove(os.path.join(OUT, t, f))
    for i, (name, (kind, cp)) in enumerate(ICONS.items()):
        m = mask(kind, cp)
        classic(name, m)
        for t, fn in THEMES.items():
            fn(name, m, seed=i * 31 + 7)
    print("wrote the icons of %d themes to %s" % (len(THEMES) + 1, os.path.normpath(OUT)))


if __name__ == "__main__":
    main()
