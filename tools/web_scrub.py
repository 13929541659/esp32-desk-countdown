# -*- coding: utf-8 -*-
"""web-config.png 去敏：姓名/出生日期/退休日/SSID/密码 -> 虚构值（逐行插值保留渐变）"""
import os
import numpy as np
from PIL import Image, ImageDraw, ImageFont

ROOT = r"C:\Users\Admin\WorkBuddy\countdown-esp32\esp32"
SRC = os.path.join(ROOT, "docs", "images", "web-config.png")
OUT = os.path.join(ROOT, "tools", "_scrub_out", "web-config.png")
FT = "C:/Windows/Fonts/msyh.ttc"
F14 = ImageFont.truetype(FT, 14)
F15 = ImageFont.truetype(FT, 15)

arr = np.asarray(Image.open(SRC).convert("RGB")).astype(np.int32)
arr0 = arr.copy()

def fill_rows(x0, y0, x1, y1):
    """逐行用框内左右空白处的中位色做线性插值，保留纵向渐变"""
    w = x1 - x0 + 1
    t = (np.arange(w, dtype=np.float32) / max(1, w))[:, None]
    for y in range(y0, y1 + 1):
        l = np.median(arr0[y, x0:x0 + 4], axis=0)
        r = np.median(arr0[y, max(x0, x1 - 3):x1 + 1], axis=0)
        arr[y, x0:x1 + 1] = (l[None, :] + (r - l)[None, :] * t).astype(np.int32)

JOBS = [
    ((28, 107, 110, 129), "某", F15, (228, 236, 247)),
    ((28, 267, 150, 289), "1994/03/15", F14, (228, 236, 247)),
    ((28, 303, 214, 324), "法定退休日: 2053-08-20", F14, (87, 227, 196)),
    ((28, 561, 110, 590), "007", F14, (228, 236, 247)),
    ((28, 689, 150, 715), "86543210", F14, (228, 236, 247)),
]
for box, txt, font, col in JOBS:
    fill_rows(*box)

im = Image.fromarray(arr.astype(np.uint8))
d = ImageDraw.Draw(im)
for box, txt, font, col in JOBS:
    bb = d.textbbox((0, 0), txt, font=font)
    ty = box[1] + (box[3] - box[1] - (bb[3] - bb[1])) // 2 - bb[1]
    d.text((box[0] + 6, ty), txt, font=font, fill=col)

im.save(OUT)
print("ok ->", OUT)
