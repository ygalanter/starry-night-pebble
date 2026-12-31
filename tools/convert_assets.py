#!/usr/bin/env python3
"""Generate Pebble resources from the Fitbit 'Starry' source assets.

Starfield background: scale-to-cover + center-crop per screen size.
  - Color platforms: quantized to 4 gray levels and saved as a palettized PNG
    (SDK packs it as GBitmapFormat2BitPalette). The C code re-tints the
    palette at runtime by lerping vacuumColor -> starColor, so the stored
    grays must be exactly 0/85/170/255 (2-bit-per-channel representable).
  - B&W platforms: Floyd-Steinberg dither to 1-bit.

Menu icon: small constellation drawn from scratch, white on transparent.
"""
import os
from PIL import Image, ImageDraw, ImageFont

SRC = os.path.expanduser(
    "~/Documents/Github/Starry.fitbit/clockfaces/atlas/resources/digits/background.png"
)
HERE = os.path.dirname(__file__)
OUT = os.path.join(HERE, "..", "resources", "images")
TTF = os.path.join(HERE, "..", "resources", "fonts", "MilkyWay-71P.ttf")

GRAY_LEVELS = [0, 85, 170, 255]

# Digit glyphs are rendered from the Milky Way TTF into 1-bit palettized PNGs
# (index 0 transparent, index 1 white). Pebble's font engine can't hold glyphs
# this large in its glyph cache, so they ship as bitmaps; the C side re-tints
# the palette with starColor at runtime.
DIGIT_SIZES = [(61, ""), (86, "~emery"), (86, "~gabbro")]  # font pt, resource tag suffix
THRESHOLD = 96


def make_digits():
    for pt, tag in DIGIT_SIZES:
        font = ImageFont.truetype(TTF, pt)
        boxes = {ch: font.getbbox(ch) for ch in "0123456789"}
        top = min(b[1] for b in boxes.values())
        bottom = max(b[3] for b in boxes.values())
        width = max(b[2] - b[0] for b in boxes.values())
        height = bottom - top
        for ch, b in boxes.items():
            im = Image.new("L", (width, height), 0)
            d = ImageDraw.Draw(im)
            # Common baseline (y = -top), centered horizontally in the cell.
            x = (width - (b[2] - b[0])) // 2 - b[0]
            d.text((x, -top), ch, font=font, fill=255)
            mask = im.point(lambda p: 1 if p > THRESHOLD else 0)
            out = Image.new("P", mask.size)
            out.putpalette([0, 0, 0, 255, 255, 255] + [0, 0, 0] * 254)
            out.putdata(list(mask.getdata()))
            out.save(f"{OUT}/digit-{ch}{tag}.png", transparency=0)
        print(f"digit cell{tag or '~144'}: {width}x{height} (pt {pt})")


def cover_crop(im, w, h):
    scale = max(w / im.width, h / im.height)
    im = im.resize((round(im.width * scale), round(im.height * scale)), Image.LANCZOS)
    x = (im.width - w) // 2
    y = (im.height - h) // 2
    return im.crop((x, y, x + w, y + h))


def quantize_4gray(im):
    # Map each pixel to the nearest of the 4 levels, then save palettized so
    # the SDK keeps a 4-entry palette the C side can swap.
    q = im.point(lambda p: GRAY_LEVELS[min(3, (p + 42) // 85)])
    pal_img = Image.new("P", q.size)
    palette = []
    for lv in GRAY_LEVELS:
        palette += [lv, lv, lv]
    palette += [0, 0, 0] * (256 - len(GRAY_LEVELS))
    pal_img.putpalette(palette)
    pal_img.putdata([GRAY_LEVELS.index(p) for p in q.getdata()])
    return pal_img


def make_backgrounds():
    src = Image.open(SRC).convert("L")
    for w, h, tag in [(144, 168, "basalt"), (200, 228, "emery"), (260, 260, "gabbro")]:
        quantize_4gray(cover_crop(src, w, h)).save(f"{OUT}/background~{tag}.png")
    # Threshold rather than dither: the source's faint gradients dither into
    # speckle noise on 1-bit; a threshold keeps only the actual stars.
    bw = cover_crop(src, 144, 168).point(lambda p: 255 if p > 64 else 0).convert("1")
    bw.save(f"{OUT}/background~bw.png")


def draw_star(d, cx, cy, r, fill):
    import math
    pts = []
    for i in range(10):
        ang = math.pi / 5 * i - math.pi / 2
        rr = r if i % 2 == 0 else r * 0.4
        pts.append((cx + rr * math.cos(ang), cy + rr * math.sin(ang)))
    d.polygon(pts, fill=fill)


def make_icon():
    im = Image.new("RGBA", (25, 25), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    stars = [(5, 19, 4), (12, 7, 5), (20, 16, 4)]
    for a, b in [(0, 1), (1, 2)]:
        d.line([stars[a][:2], stars[b][:2]], fill=(255, 255, 255, 180), width=1)
    for cx, cy, r in stars:
        draw_star(d, cx, cy, r, (255, 255, 255, 255))
    im.save(f"{OUT}/icon.png")


if __name__ == "__main__":
    make_backgrounds()
    make_digits()
    make_icon()
    for f in sorted(os.listdir(OUT)):
        print(f, Image.open(os.path.join(OUT, f)).size)
