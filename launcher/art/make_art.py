# The picture on the front of the launcher's box while there is no game folder: a silver sword in a rock under the
# moon, drawn from shapes, so that the repository holds nothing of the game. Run after a change:
#   uv run --no-project --with pillow launcher/art/make_art.py
import random
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter

HERE = Path(__file__).resolve().parent
SCALE = 2  # drawn twice as large and scaled down, for smooth edges
W, H = 900, 1000
SKY_TOP, SKY_LOW = (9, 12, 24), (44, 62, 92)
SILVER, BRIGHT, SHADE = (170, 182, 200), (232, 238, 247), (96, 108, 130)
GOLD, RED = (176, 140, 72), (196, 30, 36)


def pts(*points):
    return [(x * SCALE, y * SCALE) for x, y in points]


def poly(d, points, fill):
    d.polygon(pts(*points), fill=fill)


def disc(d, x, y, r, fill):
    d.ellipse(pts((x - r, y - r), (x + r, y + r)), fill=fill)


def ridge(d, rng, base, height, colour):
    points = [(0, H)]
    x = 0
    while x <= W:
        points.append((x, base - rng.randint(0, height)))
        x += rng.randint(40, 90)
    poly(d, points + [(W, base), (W, H)], colour)


def sword(d, cx):
    poly(d, [(cx - 30, 330), (cx, 330), (cx, 800), (cx - 30, 760)], BRIGHT)  # blade, lit half
    poly(d, [(cx, 330), (cx + 30, 330), (cx + 30, 760), (cx, 800)], SILVER)
    poly(d, [(cx - 5, 340), (cx + 5, 340), (cx + 2, 690), (cx - 2, 690)], SHADE)  # fuller
    poly(d, [(cx - 130, 290), (cx - 40, 312), (cx + 40, 312), (cx + 130, 290), (cx + 118, 334), (cx + 34, 340),
             (cx - 34, 340), (cx - 118, 334)], GOLD)  # guard
    poly(d, [(cx - 17, 190), (cx + 17, 190), (cx + 20, 312), (cx - 20, 312)], (62, 40, 34))  # grip
    for y in range(204, 300, 22):
        poly(d, [(cx - 19, y + 8), (cx + 19, y), (cx + 19, y + 5), (cx - 19, y + 13)], GOLD)
    disc(d, cx, 172, 30, GOLD)  # pommel
    disc(d, cx, 172, 13, RED)


def main():
    rng = random.Random(5902)
    img = Image.new("RGB", (W * SCALE, H * SCALE))
    d = ImageDraw.Draw(img)
    for y in range(H):
        t = min(1.0, y / 800)
        poly(d, [(0, y), (W, y), (W, y + 1), (0, y + 1)],
             tuple(round(a + (b - a) * t) for a, b in zip(SKY_TOP, SKY_LOW)))
    for _ in range(160):
        disc(d, rng.randint(0, W), rng.randint(0, 560), rng.choice([1, 1, 1, 2]), SILVER)

    glow = Image.new("L", img.size)
    disc(ImageDraw.Draw(glow), 450, 330, 250, 110)
    img = Image.composite(Image.new("RGB", img.size, BRIGHT), img, glow.filter(ImageFilter.GaussianBlur(60 * SCALE)))
    d = ImageDraw.Draw(img)
    disc(d, 450, 330, 172, (188, 198, 216))
    for x, y, r in ((390, 270, 34), (520, 360, 46), (430, 420, 20), (505, 262, 16)):
        disc(d, x, y, r, (170, 180, 200))

    ridge(d, rng, 740, 130, (30, 40, 62))
    ridge(d, rng, 830, 90, (19, 25, 40))
    sword(d, 450)
    poly(d, [(190, H), (300, 800), (370, 735), (420, 762), (470, 728), (560, 770), (620, 820), (720, H)], (24, 27, 36))
    poly(d, [(370, 735), (420, 762), (470, 728), (452, 812), (400, 830)], (44, 50, 64))  # lit face of the rock
    ridge(d, rng, 960, 40, (8, 10, 18))
    img.resize((W, H), Image.LANCZOS).save(HERE / "title.png", optimize=True)


main()
