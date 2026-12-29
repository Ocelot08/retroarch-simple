#!/usr/bin/env python3
"""Draws the pictures of the system overlays' buttons into img/, from
images.txt (make_overlays.py). Usage: make_images.py [font]"""
import os
import struct
import subprocess
import sys
import tempfile
import zlib

here = os.path.dirname(os.path.abspath(__file__))
top = os.path.join(here, "../../../..")
lc = os.path.join(top, "libretro-common")
font = sys.argv[1] if len(sys.argv) > 1 else os.path.join(
    here, "../assets/overlays/gamepads/neo-custom/button-font.ttf")


def png(path, w, h, argb):
    """Grey with alpha: a button's red, green and blue are the same"""
    rows = b"".join(b"\0" + b"".join(
        bytes((argb[i], argb[i + 3])) for i in range(y * w * 4,
                                                     (y + 1) * w * 4, 4))
        for y in range(h))
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        for kind, data in ((b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 4,
                                                 0, 0, 0)),
                           (b"IDAT", zlib.compress(rows, 9)), (b"IEND", b"")):
            f.write(struct.pack(">I", len(data)) + kind + data
                    + struct.pack(">I", zlib.crc32(kind + data)))


with tempfile.TemporaryDirectory() as tmp:
    tool = os.path.join(tmp, "make_images")
    subprocess.check_call(
        os.environ.get("CC", "cc").split() + ["-O2", "-w", "-I" + top,
         "-I" + lc + "/include", "-DHAVE_STB_FONT",
         here + "/make_images.c", top + "/input/input_overlay_draw.c",
         top + "/gfx/drivers_font_renderer/stb.c",
         top + "/gfx/bitmapfont.c",
         lc + "/compat/compat_strl.c", lc + "/encodings/encoding_utf.c",
         "-lm", "-o", tool])
    out = subprocess.check_output([tool, font, here + "/images.txt"])

while out:
    line, out = out.split(b"\n", 1)
    name, w, h = line.decode().split()
    w, h = int(w), int(h)
    png(os.path.join(here, "img", name + ".png"), w, h, out[:w * h * 4])
    out = out[w * h * 4:]
