"""Makes the aura loot window's menu button, data/texture/auraloot/menu.bmp and menu_press.bmp.

    python Plugins/Interface/AuraLoot/make_menu_icons.py

The frame (border, shadow, transparent magenta corners) and the two background colours are taken from the talent
button (Plugins/Interface/TalentTree/data/texture/talenttree/menu*.bmp), so that both buttons look alike in the
menu; the picture inside is drawn here: an item in a bubble, with sparkles rising around it, as aura loot draws the
items on the floor.
"""

import math
from pathlib import Path

from PIL import Image, ImageDraw

HERE = Path(__file__).resolve().parent
TALENT = HERE.parent / "TalentTree" / "data" / "texture" / "talenttree"
OUT = HERE / "data" / "texture" / "auraloot"

# The inside of the frame, where the picture goes (inclusive bounds).
LEFT, TOP, RIGHT, BOTTOM = 4, 3, 27, 27
SCALE = 8

OUTLINE = (6, 3, 3)
BUBBLE_RIM = (157, 228, 255)
BUBBLE_FILL = (50, 165, 218)
BUBBLE_SHINE = (239, 254, 255)
GOLD = (227, 176, 68)
GOLD_LIGHT = (255, 251, 200)
GOLD_DARK = (133, 97, 56)


def blend(base, color, alpha):
    return tuple(int(b + (c - b) * alpha + 0.5) for b, c in zip(base, color))


def picture(background):
    """The picture at SCALE times its size, as RGBA over transparent."""
    width = (RIGHT - LEFT + 1) * SCALE
    height = (BOTTOM - TOP + 1) * SCALE
    image = Image.new("RGBA", (width, height), (0, 0, 0, 0))
    draw = ImageDraw.Draw(image)
    s = SCALE

    # The bubble: a translucent fill, a dark outline, a light rim and a shine at its top left.
    cx, cy, r = 12.0 * s, 14.0 * s, 9.0 * s
    draw.ellipse((cx - r - s, cy - r - s, cx + r + s, cy + r + s), fill=OUTLINE + (255,))
    draw.ellipse((cx - r, cy - r, cx + r, cy + r), fill=blend(background, BUBBLE_FILL, 0.45) + (255,))
    draw.ellipse((cx - r, cy - r, cx + r, cy + r), outline=BUBBLE_RIM + (255,), width=int(1.2 * s))
    draw.arc((cx - r + 2.5 * s, cy - r + 2.5 * s, cx + r - 2.5 * s, cy + r - 2.5 * s), 200, 250,
             fill=BUBBLE_SHINE + (255,), width=int(1.3 * s))

    # The item: a gold coin seen a little from the side, with an outline and a light edge.
    ix, iy, rx, ry = cx, cy + 0.5 * s, 4.6 * s, 3.6 * s
    draw.ellipse((ix - rx - s, iy - ry - s + 1.2 * s, ix + rx + s, iy + ry + s + 1.2 * s), fill=OUTLINE + (255,))
    draw.ellipse((ix - rx, iy - ry + 1.2 * s, ix + rx, iy + ry + 1.2 * s), fill=GOLD_DARK + (255,))
    draw.ellipse((ix - rx - s, iy - ry - s, ix + rx + s, iy + ry + s), fill=OUTLINE + (255,))
    draw.ellipse((ix - rx, iy - ry, ix + rx, iy + ry), fill=GOLD + (255,))
    draw.ellipse((ix - rx + 1.4 * s, iy - ry + 1.2 * s, ix + rx - 1.4 * s, iy + ry - 1.2 * s),
                 outline=GOLD_LIGHT + (255,), width=int(0.9 * s))

    # Sparkles: small squares, the larger ones with a dark edge.
    for x, y, size in ((21.0, 3.5, 2.0), (2.5, 5.0, 1.5), (21.0, 21.0, 1.5), (17.5, 0.8, 1.0)):
        half = size * s / 2
        px, py = x * s, y * s
        if size >= 1.5:
            draw.rectangle((px - half - s, py - half - s, px + half + s, py + half + s), fill=OUTLINE + (255,))
        draw.rectangle((px - half, py - half, px + half, py + half), fill=GOLD_LIGHT + (255,))
    return image


def make(source, target):
    frame = Image.open(source).convert("RGB")
    background = frame.getpixel((14, 26))
    result = frame.copy()
    for y in range(TOP, BOTTOM + 1):
        for x in range(LEFT, RIGHT + 1):
            result.putpixel((x, y), background)
    small = picture(background).resize((RIGHT - LEFT + 1, BOTTOM - TOP + 1), Image.LANCZOS)
    for y in range(small.height):
        for x in range(small.width):
            red, green, blue, alpha = small.getpixel((x, y))
            if alpha > 0:
                result.putpixel((LEFT + x, TOP + y), blend(background, (red, green, blue), alpha / 255.0))
    target.parent.mkdir(parents=True, exist_ok=True)
    result.save(target, "BMP")


def main():
    make(TALENT / "menu.bmp", OUT / "menu.bmp")
    make(TALENT / "menu_press.bmp", OUT / "menu_press.bmp")
    print("wrote", OUT / "menu.bmp", "and", OUT / "menu_press.bmp")


if __name__ == "__main__":
    main()
