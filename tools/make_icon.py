"""Draws the icon of a re project: own drawing, nothing from the game.

    uv run --no-project --with pillow python -I tools/make_icon.py [--out app/<game>.ico] [--letter S] [--font Georgia]
        [--top 3a2818] [--bottom 120a08] [--accent e2b24c] [--preview preview.png] [--png docs/images/icon.png]

A tile with a gradient in the colours of the game, border and letter in the accent colour, and the red "re" badge that
all re projects carry: program, window, task bar and link show that our engine runs and not the original. 16 and 24 px
show only "re". The result is committed, so the build does not depend on the fonts of the machine.
All sizes are 32 bit BMP with an AND mask: rc.exe of SDK 7.1A refuses PNG entries (RC2176 "old DIB").

--font is a family ("Georgia", taken bold) or a font file. The badge needs Arial.

Template: re-playbook/templates/tools/make_icon.py (handbook 14). In a project set the block "Project", so that a call
without arguments gives the icon of the repo. A motif of its own changes only the large branch of frame(); the badge
(colour, place, size) stays.
"""
from __future__ import annotations

import argparse
import struct
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

REPO = Path(__file__).resolve().parent.parent

# Project
OUT = "app/silver.ico"
LETTER, FONT = "S", "Georgia"
TOP, BOTTOM, ACCENT = "f6f8fb", "848e9c", "1a243c"  # silver tile, navy border and letter

SIZES = (16, 24, 32, 48, 256)
FINE = 8  # drawn this many times larger, then scaled down
RED, WHITE = (196, 30, 36), (255, 255, 255)


def colour(text: str) -> tuple[int, int, int]:
    return tuple(int(text[i:i + 2], 16) for i in (0, 2, 4))


def installed(family: str) -> str:
    """The file as Windows registered it, the bold face first, "" elsewhere: georgiab.ttf is not to be guessed."""
    if sys.platform != "win32":
        return ""
    import winreg
    for root in (winreg.HKEY_LOCAL_MACHINE, winreg.HKEY_CURRENT_USER):
        for face in (f"{family} Bold", family):  # Impact has no bold face
            try:
                with winreg.OpenKey(root, r"SOFTWARE\Microsoft\Windows NT\CurrentVersion\Fonts") as key:
                    return winreg.QueryValueEx(key, f"{face} (TrueType)")[0]
            except OSError:
                pass
    return ""


def font(family: str) -> ImageFont.FreeTypeFont:
    compact = family.replace(" ", "_")
    # The family itself comes after the bold files: macOS finds "Arial" as Arial.ttf, the regular face.
    for name in (installed(family), f"{family} Bold.ttf", f"{compact}_Bold.ttf", family, f"{family}.ttf"):
        if not name:
            continue
        try:
            return ImageFont.truetype(name, 1000)
        except OSError:
            pass
    raise SystemExit(f"font not found: {family} (give a font file with --font)")


def gradient(side: int, top: tuple, bottom: tuple) -> Image.Image:
    """Vertical, a little beyond the tile, else it starts bright again in the corner."""
    column = Image.new("RGB", (1, side))
    for y in range(side):
        t = (y + FINE) / (side + 2 * FINE)
        column.putpixel((0, y), tuple(round(a + (b - a) * t) for a, b in zip(top, bottom)))
    return column.resize((side, side))


def text_mask(side: int, text: str, family: str, x: float, y: float, w: float, h: float) -> Image.Image:
    """The text scaled into the middle of the box, whatever the metrics of the font."""
    letters = font(family)
    left, top, right, bottom = letters.getbbox(text)
    glyphs = Image.new("L", (right - left, bottom - top))
    ImageDraw.Draw(glyphs).text((-left, -top), text, font=letters, fill=255)
    k = min(w / glyphs.width, h / glyphs.height)
    glyphs = glyphs.resize((max(1, round(glyphs.width * k)), max(1, round(glyphs.height * k))), Image.LANCZOS)
    mask = Image.new("L", (side, side))
    mask.paste(glyphs, (round(x + (w - glyphs.width) / 2), round(y + (h - glyphs.height) / 2)))
    return mask


def rounded(side: int, box: tuple, radius: float) -> Image.Image:
    mask = Image.new("L", (side, side))
    ImageDraw.Draw(mask).rounded_rectangle(box, radius, fill=255)
    return mask


def bordered(image: Image.Image, box: tuple, radius: float, line: float, edge: tuple, fill) -> None:
    """A rounded rectangle whose line lies half outside and half inside of the box, as a pen draws it."""
    x0, y0, x1, y1 = box
    half = line / 2
    image.paste(edge, mask=rounded(image.width, (x0 - half, y0 - half, x1 + half, y1 + half), radius + half))
    image.paste(fill, mask=rounded(image.width, (x0 + half, y0 + half, x1 - half, y1 - half), max(0, radius - half)))


def frame(size: int, letter: str = LETTER, family: str = FONT, top: str = TOP, bottom: str = BOTTOM,
          accent: str = ACCENT) -> Image.Image:
    s = size * FINE
    image = Image.new("RGBA", (s, s))
    inset = max(0.5 * FINE, s / 32)
    bordered(image, (inset, inset, s - inset, s - inset), s * 0.18, max(FINE, s / 24), colour(accent),
             gradient(s, colour(top), colour(bottom)))
    if size <= 24:
        # Small: only "re" on a red badge over the whole tile (red on dark is too weak at 16 px).
        image.paste(RED, mask=rounded(s, (s * 0.12, s * 0.2, s * 0.88, s * 0.8), s * 0.14))
        image.paste(WHITE, mask=text_mask(s, "re", "Arial", s * 0.2, s * 0.3, s * 0.6, s * 0.4))
    else:
        image.paste(colour(accent), mask=text_mask(s, letter, family, s * 0.13, s * 0.1, s * 0.56, s * 0.62))
        w, h = s * 0.58, s * 0.38
        x, y = s * 0.94 - w, s * 0.94 - h
        bordered(image, (x, y, x + w, y + h), h * 0.28, max(FINE, s / 32), WHITE, RED)
        image.paste(WHITE, mask=text_mask(s, "re", "Arial", x + w * 0.16, y + h * 0.2, w * 0.68, h * 0.56))
    return image.resize((size, size), Image.BOX)


def bmp_entry(image: Image.Image) -> bytes:
    """BITMAPINFOHEADER with double height, BGRA from the bottom up, then the AND mask with one bit per pixel."""
    s = image.width
    row = (s + 31) // 32 * 4
    clear = image.getchannel("A").point(lambda a: 255 if a < 128 else 0).convert("1", dither=Image.Dither.NONE)
    pixels = image.tobytes("raw", "BGRA", 0, -1)
    return struct.pack("<IiiHHIIiiII", 40, s, 2 * s, 1, 32, 0, len(pixels) + row * s, 0, 0, 0, 0) + pixels + clear.tobytes(
        "raw", "1", row, -1)


def ico(frames: list[Image.Image]) -> bytes:
    entries = [bmp_entry(image) for image in frames]
    head, offset = struct.pack("<HHH", 0, 1, len(entries)), 6 + 16 * len(entries)
    for image, entry in zip(frames, entries):
        side = image.width % 256  # 0 means 256
        head += struct.pack("<BBBBHHII", side, side, 0, 0, 1, 32, len(entry), offset)
        offset += len(entry)
    return head + b"".join(entries)


def preview(frames: list[Image.Image]) -> Image.Image:
    """All sizes side by side on grey and on black, small ones enlarged up to 8 times without smoothing."""
    sheet = Image.new("RGB", (272 * len(frames), 544), (200, 200, 200))
    sheet.paste((0, 0, 0), (0, 272, sheet.width, 544))
    for i, image in enumerate(frames):
        large = image.resize((image.width * min(8, 256 // image.width),) * 2, Image.NEAREST)
        for y in (8, 280):
            sheet.paste(large, (272 * i + 8, y), large)
    return sheet


def main(argv: list[str] | None = None) -> None:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--out", type=Path, default=REPO / OUT if OUT else None, required=not OUT)
    p.add_argument("--letter", default=LETTER)
    p.add_argument("--font", default=FONT)
    p.add_argument("--top", default=TOP)
    p.add_argument("--bottom", default=BOTTOM)
    p.add_argument("--accent", default=ACCENT)
    p.add_argument("--preview", type=Path)
    p.add_argument("--png", type=Path, help="256 px for the README")
    o = p.parse_args(argv)
    frames = [frame(size, o.letter, o.font, o.top, o.bottom, o.accent) for size in SIZES]
    o.out.write_bytes(ico(frames))
    print(f"wrote {o.out} ({o.out.stat().st_size} bytes, {', '.join(map(str, SIZES))} px)")
    if o.png:
        frames[-1].save(o.png)
    if o.preview:
        preview(frames).save(o.preview)


if __name__ == "__main__":
    main()
