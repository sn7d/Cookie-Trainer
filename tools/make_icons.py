"""Section icons for the main menu and the Favorites star: data/icons/<name>_l.png (light) and _d.png (dark).

The overlay can't tint an image, so each icon comes in two shades and the menu picks the one that reads on the row
(see ui.cpp drawIcon). Glyphs from Tabler Icons (MIT, tools/fonts/tabler-icons*.ttf, tools/fonts/tabler-icons-LICENSE.txt).
Run from the repository root: python3 tools/make_icons.py
"""
import os
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "data", "icons")
SIZE = 64
SHADES = {"l": (255, 255, 255), "d": (26, 22, 26)}

# name: (font, codepoint). "outline" is Tabler's regular set, "filled" its filled set.
ICONS = {
    "star": ("filled", 0xF6A6),      # Favorites
    "player": ("outline", 0xEB4D),   # user
    "money": ("outline", 0xEE25),    # cash-banknote: the bill
    "wanted": ("outline", 0xEB48),   # urgent: a police light
    "movement": ("outline", 0xEC82), # run
    "weapons": ("outline", 0xEC3E),  # crosshair
    "car": ("outline", 0xEBBB),
    "wrench": ("outline", 0xEB40),   # tool
    "map": ("outline", 0xEAE7),      # map-2
    "pin": ("outline", 0xEAE8),      # map-pin
    "shirt": ("outline", 0xEC0A),
    "dance": ("outline", 0xEAFC),    # music
    "peds": ("outline", 0xEBF2),     # users
    "inspect": ("outline", 0xEF89),  # user-search
    "shield": ("outline", 0xEB24),
    "camera": ("outline", 0xEA54),
    "globe": ("outline", 0xEB54),    # world
    "weather": ("outline", 0xF4A3),  # sun-moon
    "eye": ("outline", 0xEA9A),
    "flag": ("outline", 0xEAA6),
    "gear": ("outline", 0xEB20),     # settings
}


def main():
    fonts = {
        "outline": ImageFont.truetype(os.path.join(HERE, "fonts", "tabler-icons.ttf"), 56),
        "filled": ImageFont.truetype(os.path.join(HERE, "fonts", "tabler-icons-filled.ttf"), 56),
    }
    os.makedirs(OUT, exist_ok=True)
    for name, (font, cp) in ICONS.items():
        f = fonts[font]
        ch = chr(cp)
        # Render big, crop to the glyph, centre it in a square with a small margin, then scale down (smooth edges).
        big = Image.new("L", (256, 256), 0)
        ImageDraw.Draw(big).text((128, 128), ch, font=ImageFont.truetype(f.path, 200), fill=255, anchor="mm")
        box = big.getbbox()
        if not box:
            raise SystemExit("no glyph for %s (U+%04X)" % (name, cp))
        glyph = big.crop(box)
        side = int(max(glyph.size) * 1.08)
        sq = Image.new("L", (side, side), 0)
        sq.paste(glyph, ((side - glyph.size[0]) // 2, (side - glyph.size[1]) // 2))
        mask = sq.resize((SIZE, SIZE), Image.LANCZOS)
        for shade, rgb in SHADES.items():
            if name == "star" and shade == "l":
                rgb = (255, 198, 64)  # the star is gold wherever it reads (dark rows), dark on light rows
            img = Image.new("RGBA", (SIZE, SIZE), rgb + (0,))
            img.putalpha(mask)
            img.save(os.path.join(OUT, "%s_%s.png" % (name, shade)), optimize=True)
    print("wrote %d icons to %s" % (len(ICONS) * len(SHADES), os.path.normpath(OUT)))


if __name__ == "__main__":
    main()
