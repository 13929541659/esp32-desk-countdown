# -*- coding: utf-8 -*-
"""横竖双版定稿对比板：竖版 np_afternoon + 横版 land_b。"""
import os, sys
from PIL import Image, ImageDraw, ImageFont

V3 = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "tools", "design_preview", "v3")
OUT = sys.argv[1] if len(sys.argv) > 1 else V3
FDIR = r"C:\Windows\Fonts"

port = Image.open(os.path.join(OUT, "np_afternoon.png")).convert("RGB")
land = Image.open(os.path.join(OUT, "land_b.png")).convert("RGB")

pw, ph = 520, 694
lw, lh = 860, 645
pad, top = 44, 116
bw = pad + pw + pad + lw + pad
bh = top + ph + 56
b = Image.new("RGB", (bw, bh), (9, 9, 16))
d = ImageDraw.Draw(b)
f1 = ImageFont.truetype(os.path.join(FDIR, "msyhbd.ttc"), 30)
f2 = ImageFont.truetype(os.path.join(FDIR, "msyh.ttc"), 16)
f3 = ImageFont.truetype(os.path.join(FDIR, "msyhbd.ttc"), 17)
d.text((pad, 30), "NEON PULSE // UI 改版定稿 · 横竖双版", font=f1, fill=(240, 246, 255))
d.text((pad + 1, 72), "顶栏时钟放大居中 / 今日大字温度 / 明日小卡；横竖同一套视觉语言（对应真机 240×320 与 320×240）",
       font=f2, fill=(140, 150, 190))

x1 = pad
b.paste(port.resize((pw, ph), Image.LANCZOS), (x1, top))
d.rectangle((x1 - 1, top - 1, x1 + pw, top + ph), outline=(50, 52, 86))
d.text((x1 + pw // 2, top + ph + 20), "竖版 240×320", font=f3, fill=(200, 208, 240), anchor="mm")

x2 = x1 + pw + pad
b.paste(land.resize((lw, lh), Image.LANCZOS), (x2, top + (ph - lh) // 2))
d.rectangle((x2 - 1, top + (ph - lh) // 2 - 1, x2 + lw, top + (ph - lh) // 2 + lh), outline=(50, 52, 86))
d.text((x2 + lw // 2, top + ph + 20), "横版 320×240", font=f3, fill=(200, 208, 240), anchor="mm")

p = os.path.join(OUT, "ui_v3_board.png")
b.save(p)
print("saved", p)
