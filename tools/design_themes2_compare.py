# -*- coding: utf-8 -*-
"""把 4 张设计稿拼成一张提案总览"""
import os
from PIL import Image, ImageDraw, ImageFont, ImageFilter

OUT = r"C:\Users\Admin\Doubao\chats\2026-12-25\new-chat-1"
FDIR = r"C:\Windows\Fonts"
S = 2  # 图整体放大


def f(px):
    return ImageFont.truetype(os.path.join(FDIR, "msyhbd.ttc"), px)


def fnum(px):
    ft = ImageFont.truetype(os.path.join(FDIR, "bahnschrift.ttf"), px)
    try:
        ft.set_variation_by_name("SemiBold")
    except Exception:
        pass
    return ft


W, H = 1180, 1070
cv = Image.new("RGB", (W, H), (247, 243, 237))
d = ImageDraw.Draw(cv)
# 顶部极淡暖光
glow = Image.new("RGB", (W, H), (0, 0, 0))
ImageDraw.Draw(glow).ellipse((-W * 0.2, -H * 0.3, W * 0.8, H * 0.35), fill=(20, 16, 12))
glow = glow.filter(ImageFilter.GaussianBlur(90))
import PIL.ImageChops as IC
cv = IC.add(cv, glow)
d = ImageDraw.Draw(cv)

d.text((44, 40), "倒计时主题提案", font=f(28), fill=(43, 33, 28))
d.text((44, 74), "两套新皮肤：上班进度做成环形条，分 上午 / 午休 / 下午 三段配色，走过段实色发光，当前段停在实时位置", font=f(13), fill=(136, 120, 106))
d.text((44, 96), "11 日出云海 / 浅雾 · 暖米＋琥珀 / 玫瑰 / 陶土蓝     12 暮色湖面 / 深色 · 深蓝＋冰青 / 淡紫 / 薄荷", font=f(13), fill=(168, 120, 84))


def paste(path, x, y, w, h, r=14):
    im = Image.open(path).convert("RGB").resize((w, h), Image.LANCZOS)
    # 投影
    sh = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    ImageDraw.Draw(sh).rounded_rectangle([x + 3, y + 7, x + w + 3, y + h + 7], r, fill=(120, 96, 72, 90))
    sh = sh.filter(ImageFilter.GaussianBlur(9))
    cv.paste(Image.alpha_composite(cv.convert("RGBA"), sh).convert("RGB"), (0, 0))
    mask = Image.new("L", (w, h), 0)
    ImageDraw.Draw(mask).rounded_rectangle([0, 0, w - 1, h - 1], r, fill=255)
    cv.paste(im, (x, y), mask)


pP = os.path.join(OUT, "主题_%s_竖.png")
pL = os.path.join(OUT, "主题_%s_横.png")
d.rectangle([0, 0, 0, 0], fill=(0, 0, 0))

# 上排：竖版
paste(pP % "日出云海", 100, 138, 360, 480)
paste(pP % "暮色湖面", 640, 138, 360, 480)
d.text((100, 118), "竖版 240×320 · 日出云海", font=f(13), fill=(108, 88, 72))
d.text((640, 118), "竖版 240×320 · 暮色湖面", font=f(13), fill=(108, 88, 72))

# 下排：横版
paste(pL % "日出云海", 100, 676, 480, 360)
paste(pL % "暮色湖面", 640, 676, 480, 360)
d.text((100, 656), "横版 320×240 · 日出云海", font=f(13), fill=(108, 88, 72))
d.text((640, 656), "横版 320×240 · 暮色湖面", font=f(13), fill=(108, 88, 72))

d.text((44, 1046), "示例数据：14:38:20.15 / 距下班 02:51:39.85 / 上班进度 68%（上午 100·午休 100·下午 28）/ 退休 9731.01 天", font=f(12), fill=(158, 142, 128))

cv.save(os.path.join(OUT, "新主题_对比总览.png"))
print("ok")
