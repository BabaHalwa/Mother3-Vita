# SPDX-License-Identifier: GPL-2.0-only
"""Bake the static Latin font atlas using Pillow. Run after editing its faces."""
import struct
import zlib
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

root = Path(__file__).resolve().parent
faces = [
    ("fredoka-bold.ttf", 46),
    ("fredoka-bold.ttf", 34),
    ("fredoka-semibold.ttf", 26),
    ("fredoka-semibold.ttf", 22),
    ("fredoka-semibold.ttf", 18),
    ("pixelify.ttf", 18),
    ("pixelify.ttf", 22),
]
size = 768
image = Image.new("L", (size, size))
draw = ImageDraw.Draw(image)
metrics = bytearray()
x = y = 2
line_height = 0
for name, points in faces:
    font = ImageFont.truetype(str(root / name), points)
    for code in range(32, 127):
        text = chr(code)
        left, top, right, bottom = font.getbbox(text, anchor="ls")
        w, h = right - left, bottom - top
        if x + w + 2 > size:
            x, y = 2, y + line_height + 2
            line_height = 0
        if y + h + 2 > size:
            raise ValueError("Atlas is full")
        draw.text((x - left, y - top), text, font=font, fill=255, anchor="ls")
        metrics += struct.pack("<HHBBbbH", x, y, w, h, left, top, round(font.getlength(text) * 64))
        x += w + 2
        line_height = max(line_height, h)
(root / "strawberry.bin").write_bytes(metrics + zlib.compress(image.tobytes(), 9))
