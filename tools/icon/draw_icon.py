#!/usr/bin/env python3
"""Draw the app icon (.ico, .png, .svg) from plain shapes: no logo, cover or other game art goes in.

A spider web with a red glow on a dark rounded square, with a little blue in one corner. It is no emblem from the game.
The script reads no image. It writes:

  OUT/psxrecomp.ico   16, 24, 32, 48, 64, 128, 256 px; 16 and 24 px use a simpler, bolder web
  OUT/psxrecomp.png   512 px PNG with alpha (window icon; linuxdeploy rejects larger AppImage icons)
  OUT/psxrecomp.svg   wraps a 256 px PNG (the artwork is raster)
  --preview FILE      every shipped ICO size, decoded back, on a dark and a light strip

The output is the same on every run. The export code comes from make_icon.py of thypirate/psx-recomp-skills.

usage (needs Pillow):
  python -I tools/icon/draw_icon.py --out assets [--preview icon-preview.png]
"""
from __future__ import annotations

import argparse
import base64
import io
import math
import struct

from PIL import Image, ImageChops, ImageDraw, ImageFilter

N = 1024        # master size
SS = 3          # supersampling for the shapes
R = 0.19        # corner radius as a fraction of the size

FACE = (255, 236, 232)
GLOW = (255, 40, 48)
RIM = (255, 84, 84)
TINT = (84, 10, 20)
CORNER = (16, 40, 120)

# The web: thread width, the angle of the first spoke, the number of spokes, the rings' radii and the spokes' length,
# and how far the threads sag towards the centre. Lengths are fractions of the size.
LARGE = dict(width=0.030, first=15.0, spokes=8, rings=(0.130, 0.245, 0.365), length=0.440, sag=0.34)
SMALL = dict(width=0.062, first=22.5, spokes=6, rings=(0.190, 0.360), length=0.440, sag=0.30)


def thread(dr, points, width, size):
    """A line with round ends. points are fractions of the size."""
    points, w = [(x * size, y * size) for x, y in points], width * size
    dr.line(points, fill=255, width=max(1, int(w)), joint="curve")
    for x, y in (points[0], points[-1]):
        dr.ellipse((x - w / 2, y - w / 2, x + w / 2, y + w / 2), fill=255)


def sagging(p, q, sag, steps=24):
    """A curve from p to q that bends towards the centre."""
    mx, my = (p[0] + q[0]) / 2, (p[1] + q[1]) / 2
    bx, by = mx + (0.5 - mx) * sag, my + (0.5 - my) * sag
    return [((1 - t) ** 2 * p[0] + 2 * t * (1 - t) * bx + t * t * q[0],
             (1 - t) ** 2 * p[1] + 2 * t * (1 - t) * by + t * t * q[1]) for t in (i / steps for i in range(steps + 1))]


def web_mask(shape):
    """The web as an L mask of N px."""
    size = N * SS
    mask = Image.new("L", (size, size), 0)
    dr, count = ImageDraw.Draw(mask), shape["spokes"]

    def at(spoke, radius):
        a = math.radians(shape["first"] + 360 / count * spoke)
        return 0.5 + radius * math.cos(a), 0.5 + radius * math.sin(a)

    for i in range(count):
        thread(dr, [(0.5, 0.5), at(i, shape["length"])], shape["width"], size)
        for r in shape["rings"]:
            thread(dr, sagging(at(i, r), at(i + 1, r), shape["sag"]), shape["width"] * 0.85, size)
    return mask.resize((N, N), Image.LANCZOS)


def solid(color, mask):
    img = Image.new("RGBA", mask.size, (*color, 0)); img.putalpha(mask); return img


def master(shape) -> Image.Image:
    img = Image.new("RGBA", (N, N), (12, 9, 16, 255))
    halo = Image.new("L", (N, N), 0)
    ImageDraw.Draw(halo).ellipse((N * .1, N * .1, N * .9, N * .9), fill=190)
    img.alpha_composite(solid(TINT, halo.filter(ImageFilter.GaussianBlur(N * .12))))
    corner = Image.new("L", (N, N), 0)
    ImageDraw.Draw(corner).ellipse((N * .45, N * .6, N * 1.15, N * 1.2), fill=120)
    img.alpha_composite(solid(CORNER, corner.filter(ImageFilter.GaussianBlur(N * .12))))
    web = web_mask(shape)
    glow = solid(GLOW, web.filter(ImageFilter.GaussianBlur(N * .026)))
    img.alpha_composite(glow); img.alpha_composite(glow)
    img.alpha_composite(solid(FACE, web))
    rim = Image.new("RGBA", (N, N), (0, 0, 0, 0))
    ImageDraw.Draw(rim).rounded_rectangle((6, 6, N - 7, N - 7), radius=int(N * R) - 6, outline=(*RIM, 200), width=12)
    img.alpha_composite(rim)
    rounded = Image.new("L", (N, N), 0)
    ImageDraw.Draw(rounded).rounded_rectangle((0, 0, N - 1, N - 1), radius=int(N * R), fill=255)
    img.putalpha(ImageChops.multiply(img.getchannel("A"), rounded))
    return img


def png_bytes(img):
    buf = io.BytesIO(); img.save(buf, "PNG", optimize=True, compress_level=9); return buf.getvalue()


def posterize(img, step=4):
    """Colour rounded to multiples of step (alpha untouched), so the large sizes compress better."""
    lut = [min(255, round(v / step) * step) for v in range(256)]
    r, g, b, al = img.split()
    return Image.merge("RGBA", (r.point(lut), g.point(lut), b.point(lut), al))


def bmp_entry(img):
    w, h = img.size
    hdr = struct.pack("<IiiHHIIiiII", 40, w, h * 2, 1, 32, 0, 0, 0, 0, 0, 0)
    px = b"".join(img.crop((0, y, w, y + 1)).tobytes("raw", "BGRA") for y in range(h - 1, -1, -1))
    alpha, rows = img.getchannel("A"), []
    for y in range(h - 1, -1, -1):
        bits = bytearray((w + 31) // 32 * 4)
        for x in range(w):
            if alpha.getpixel((x, y)) == 0:
                bits[x // 8] |= 0x80 >> (x % 8)
        rows.append(bytes(bits))
    return hdr + px + b"".join(rows)


def write_ico(path, entries):
    out, offset = struct.pack("<HHH", 0, 1, len(entries)), 6 + 16 * len(entries)
    for n, data in entries:
        out += struct.pack("<BBBBHHII", n % 256, n % 256, 0, 0, 1, 32, len(data), offset)
        offset += len(data)
    with open(path, "wb") as f:
        f.write(out + b"".join(data for _, data in entries))


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--out", required=True, help="folder for psxrecomp.ico/.png/.svg")
    ap.add_argument("--preview", help="PNG sheet of the shipped sizes")
    a = ap.parse_args()
    large, small = master(LARGE), master(SMALL)

    def at(n):
        return (small if n <= 24 else large).resize((n, n), Image.LANCZOS)

    with open(f"{a.out}/psxrecomp.png", "wb") as f:
        f.write(png_bytes(posterize(at(512))))
    entries = []
    for n in (16, 24, 32, 48, 64, 128, 256):
        img = posterize(at(n)) if n >= 128 else at(n)
        entries.append((n, min(png_bytes(img), bmp_entry(img), key=len)))
    write_ico(f"{a.out}/psxrecomp.ico", entries)
    b64 = base64.b64encode(png_bytes(posterize(at(256)))).decode()
    with open(f"{a.out}/psxrecomp.svg", "w", encoding="utf-8", newline="\n") as f:
        f.write('<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink" '
                'viewBox="0 0 512 512" role="img" aria-label="Spider-Man Recompiled">\n'
                '  <!-- Raster icon drawn from plain shapes by tools/icon/draw_icon.py; see assets/ICON_SOURCE.md. -->\n'
                f'  <image width="512" height="512" xlink:href="data:image/png;base64,{b64}"/>\n</svg>\n')

    if a.preview:
        ico = Image.open(f"{a.out}/psxrecomp.ico")
        show, pad = (16, 24, 32, 48, 64, 128, 256), 24
        wd, ht = sum(show) + pad * (len(show) + 1), 256 + 2 * pad
        sheet = Image.new("RGBA", (wd, ht * 2), (0, 0, 0, 255))
        for row, bg in enumerate([(32, 34, 40, 255), (236, 236, 236, 255)]):
            strip = Image.new("RGBA", (wd, ht), bg); x = pad
            for n in show:
                ico.size = (n, n)
                strip.alpha_composite(ico.copy().convert("RGBA"), (x, pad + (256 - n) // 2)); x += n + pad
            sheet.alpha_composite(strip, (0, row * ht))
        sheet.save(a.preview)


if __name__ == "__main__":
    main()
