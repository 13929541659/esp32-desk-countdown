# -*- coding: utf-8 -*-
"""两套新主题设计稿（参考「日出云海」浅色暖调 /「暮色湖面」深色冷调）
   核心：环形进度条承载「上班进度」，环外大号显示下班倒计时。
   逻辑分辨率 竖 240x320 / 横 320x240，@4x 超采样。仅设计稿，不参与固件编译。"""
import os, math
import numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageFilter

S = 4
FDIR = r"C:\Windows\Fonts"
OUT = r"C:\Users\Admin\Doubao\chats\2026-12-25\new-chat-1"


def mix(c1, c2, t):
    return tuple(int(c1[i] + (c2[i] - c1[i]) * t) for i in range(3))


_fc = {}


def nf(px, var="Bold Condensed"):
    k = ("n", px, var)
    if k not in _fc:
        f = ImageFont.truetype(os.path.join(FDIR, "bahnschrift.ttf"), int(round(px * S)))
        try:
            f.set_variation_by_name(var)
        except Exception:
            pass
        _fc[k] = f
    return _fc[k]


def cf(px):
    k = ("c", px)
    if k not in _fc:
        _fc[k] = ImageFont.truetype(os.path.join(FDIR, "msyhbd.ttc"), int(round(px * S)))
    return _fc[k]


# ================= 两套调色板 =================
PAL = {
    # 日出云海 · 浅雾（暖米 + 陶土橙）
    "dawn": dict(
        bg_top=(252, 240, 228), bg_bot=(244, 226, 210),
        card=(255, 253, 249), card2=(255, 250, 243),
        sh=(214, 186, 160), hi=(255, 255, 255),
        ink=(59, 41, 32), ink2=(146, 116, 98), ink3=(186, 160, 142),
        ring_from=(230, 164, 114), ring_to=(168, 78, 46),
        ring_track=(240, 224, 208),
        accent=(196, 104, 63), accent2=(214, 128, 78),
        blue=(92, 138, 176), green=(72, 148, 118), gold=(198, 142, 56),
        pink=(190, 96, 110),
        temp=(206, 90, 50),
        sep=(238, 220, 202),
        dark=False,
    ),
    # 暮色湖面 · 深色（深蓝 + 冰蓝辉光）
    "dusk": dict(
        bg_top=(8, 18, 30), bg_bot=(14, 34, 56),
        card=(19, 35, 54), card2=(22, 40, 62),
        sh=(4, 10, 18), hi=(90, 150, 200),
        ink=(232, 244, 255), ink2=(146, 180, 210), ink3=(96, 130, 162),
        ring_from=(200, 236, 255), ring_to=(62, 126, 190),
        ring_track=(28, 46, 68),
        accent=(159, 214, 247), accent2=(108, 186, 232),
        blue=(108, 178, 232), green=(82, 199, 196), gold=(224, 180, 92),
        pink=(168, 142, 214),
        temp=(255, 168, 116),
        sep=(34, 56, 82),
        dark=True,
    ),
}


class Skin:
    def __init__(self, w, h, pal):
        self.W, self.H = w, h
        self.p = pal
        W, H = w * S, h * S
        g = Image.new("RGB", (1, H))
        px = g.load()
        for y in range(H):
            px[0, y] = mix(pal["bg_top"], pal["bg_bot"], y / (H - 1))
        self.img = g.resize((W, H), Image.BILINEAR)
        # 顶部柔光（浅色暖阳 / 深色月光）
        rad = Image.new("RGB", (W, H), (0, 0, 0))
        c = (26, 20, 14) if not pal["dark"] else (10, 26, 44)
        ImageDraw.Draw(rad).ellipse((-W * 0.45, -H * 0.42, W * 0.9, H * 0.5), fill=c)
        rad = rad.filter(ImageFilter.GaussianBlur(S * 36))
        import PIL.ImageChops as ImageChops
        self.img = ImageChops.add(self.img, rad)
        self.d = ImageDraw.Draw(self.img)

    def comp(self, layer):
        self.img = Image.alpha_composite(self.img.convert("RGBA"), layer).convert("RGB")
        self.d = ImageDraw.Draw(self.img)

    def mask(self, box, r, grow=0):
        m = Image.new("L", self.img.size, 0)
        ImageDraw.Draw(m).rounded_rectangle(
            [box[0] - grow * S, box[1] - grow * S, box[2] + grow * S, box[3] + grow * S], int(r * S), fill=255)
        return m

    def card(self, x0, y0, x1, y1, r=12, body=None, depth=3.0, blur=9.0):
        p = self.p
        body = p["card"] if body is None else body
        box = [x0 * S, y0 * S, x1 * S - 1, y1 * S - 1]
        rad = int(r * S)
        # 阴影
        layer = Image.new("RGBA", self.img.size, (0, 0, 0, 0))
        ImageDraw.Draw(layer).rounded_rectangle(
            [box[0] + depth * S * 0.7, box[1] + depth * S, box[2] + depth * S * 0.7, box[3] + depth * S],
            rad, fill=p["sh"] + (150 if not p["dark"] else 210,))
        layer = layer.filter(ImageFilter.GaussianBlur(blur * S * 0.5))
        self.comp(layer)
        self.d.rounded_rectangle(box, rad, fill=body)
        # 描边 / 内高光
        layer = Image.new("RGBA", self.img.size, (0, 0, 0, 0))
        col = p["hi"] if p["dark"] else p["hi"]
        a = 70 if p["dark"] else 200
        ImageDraw.Draw(layer).rounded_rectangle(
            [box[0], box[1], box[2], box[3]], rad, outline=col + (a,), width=max(1, int(1.1 * S)))
        layer = layer.filter(ImageFilter.GaussianBlur(0.8 * S))
        layer.putalpha(Image.composite(layer.split()[3], Image.new("L", self.img.size, 0), self.mask(box, r, 0.2)))
        self.comp(layer)
        if p["dark"]:
            # 卡片顶部一道极淡的受光
            layer = Image.new("RGBA", self.img.size, (0, 0, 0, 0))
            ImageDraw.Draw(layer).rounded_rectangle(
                [box[0] + 2 * S, box[1] + 1 * S, box[2] - 2 * S, box[1] + 3 * S], S, fill=p["hi"] + (26,))
            layer = layer.filter(ImageFilter.GaussianBlur(1.4 * S))
            layer.putalpha(Image.composite(layer.split()[3], Image.new("L", self.img.size, 0), self.mask(box, r)))
            self.comp(layer)

    def text(self, x, y, s, font, fill, anchor="lm"):
        self.d.text((x * S, y * S), s, font=font, fill=fill, anchor=anchor)

    def tw(self, s, font):
        return self.d.textlength(s, font=font) / S

    def rr(self, x0, y0, x1, y1, r, col):
        self.d.rounded_rectangle([x0 * S, y0 * S, x1 * S - 1, y1 * S - 1], int(r * S), fill=col)

    def line(self, x0, y0, x1, y1, col, w=1.0):
        self.d.line([(x0 * S, y0 * S), (x1 * S, y1 * S)], fill=col, width=max(1, int(w * S)))


def ring(cv, cx, cy, ro, ri, pct, dark=False, glow=True, dots=True, taper=True):
    """环形进度：12 点起顺时针，渐变 + 圆头端点 + 端点小圆点"""
    p = cv.p
    W, H = cv.img.size
    yy, xx = np.mgrid[0:H, 0:W]
    x = (xx + 0.5) / S - cx
    y = (yy + 0.5) / S - cy
    d = np.hypot(x, y)
    aa = np.clip((ro - d) / 0.65, 0, 1) * np.clip((d - ri) / 0.65, 0, 1)
    ang = (np.degrees(np.arctan2(x, -y)) % 360.0) / 360.0
    on = ang <= pct

    def build(mask_on, c_from, c_to, peak_a):
        t = ang[..., None]
        col = np.array(c_from, np.float32) * (1 - t) + np.array(c_to, np.float32) * t
        a = aa * (peak_a / 255.0) * mask_on
        rgba = np.dstack([col, a * 255]).astype(np.uint8)
        return Image.fromarray(rgba, "RGBA")

    # 底环
    cv.comp(build(np.ones_like(ang), p["ring_track"], p["ring_track"], 235 if dark else 255))
    # 进度环
    prog = build(on.astype(np.float32), p["ring_from"], p["ring_to"], 255)
    if glow:
        gl = prog.filter(ImageFilter.GaussianBlur(S * (2.6 if dark else 1.6)))
        arr = np.asarray(gl).astype(np.float32)
        arr[..., 3] = np.clip(arr[..., 3] * (0.95 if dark else 0.45), 0, 255)
        cv.comp(Image.fromarray(arr.astype(np.uint8), "RGBA"))
    cv.comp(prog)

    if dots and pct > 0.02:
        rmid = (ro + ri) / 2.0
        rad = (ro - ri) / 2.0 * 0.62
        for frac, is_end in ((0.0, False), (pct, True)):
            a0 = frac * 2 * math.pi
            px = cx + math.sin(a0) * rmid
            py = cy - math.cos(a0) * rmid
            fill = p["ring_to"] if is_end else p["ring_from"]
            if dark:
                cv.d.ellipse([(px - rad - 1.1) * S, (py - rad - 1.1) * S,
                              (px + rad + 1.1) * S, (py + rad + 1.1) * S], fill=fill)
                cv.d.ellipse([(px - rad) * S, (py - rad) * S, (px + rad) * S, (py + rad) * S], fill=(242, 249, 255))
            else:
                cv.d.ellipse([(px - rad - 1.0) * S, (py - rad - 1.0) * S,
                              (px + rad + 1.0) * S, (py + rad + 1.0) * S], fill=mix(fill, (255, 255, 255), 0.35))
                cv.d.ellipse([(px - rad) * S, (py - rad) * S, (px + rad) * S, (py + rad) * S], fill=(255, 253, 250))


def finish(cv):
    out = cv.img
    if cv.p["dark"]:
        vig = Image.new("L", out.size, 0)
        ImageDraw.Draw(vig).rectangle((S * 2, S * 2, out.size[0] - S * 2, out.size[1] - S * 2), fill=255)
        vig = vig.filter(ImageFilter.GaussianBlur(S * 30))
        return Image.composite(out, Image.new("RGB", out.size, (5, 12, 22)), vig.point(lambda v: 70 + v * 185 // 255))
    return out


# ============ 示例数据 ============
CLK = "14:38:20.15"
CD = "02:51:39.85"
PCT = 0.643
STATE = "下午班"

CLOUD = ["....#####...", "..#########.", ".###########", "############", "############",
         ".##########.", "..########.."]
SUNNY = ["...####...", "..######..", ".########.", "##########", ".########.", "..######..", "...####..."]


def pix(cv, rows, x, y, col, px):
    for j, row in enumerate(rows):
        for i, ch in enumerate(row):
            if ch == "#":
                cv.d.rectangle([(x + i * px) * S, (y + j * px) * S,
                                (x + (i + 1) * px) * S - 1, (y + (j + 1) * px) * S - 1], fill=col)


def band(cv, x0, x1, y, h, frac, track, fg):
    cv.rr(x0, y, x1, y + h, h / 2, track)
    w = max(h, (x1 - x0) * frac)
    cv.rr(x0, y, x0 + w, y + h, h / 2, fg)


def date_row(cv, rx, y, p):
    """右对齐日期：数字用 bahnschrift，中文用雅黑，避免缺字"""
    s_cn, s_num = "周五", "12·25"
    wc = cv.tw(s_cn, cf(9))
    cv.text(rx, y, s_cn, cf(9), p["ink2"], anchor="rm")
    cv.text(rx - wc - 2.5, y, s_num, nf(9, "SemiBold"), p["ink3"], anchor="rm")


# ---------------- 竖版 240x320 ----------------
def portrait(key):
    p = PAL[key]
    cv = Skin(240, 320, p)
    dark = p["dark"]

    # 顶栏
    cv.rr(11, 8, 17, 14, 3.0, p["accent"])
    cv.text(23, 11, "尊贵的某先生", cf(11), p["ink"])
    date_row(cv, 232, 11, p)

    # 当前时间
    cv.card(6, 22, 234, 58, r=12)
    cv.text(120, 40, CLK, nf(26, "Bold SemiCondensed"), p["ink"], anchor="mm")
    for i in range(3):
        cv.rr(206 + i * 4.2, 46 + (2 - i) * 2.0, 208.4 + i * 4.2, 52, 1.0,
              mix(p["ink3"], p["accent"], 0.30 + i * 0.22))

    # 环形进度 + 倒计时（同一张主卡）
    cv.card(6, 64, 234, 204, r=14)
    ring(cv, 120, 104, 40, 32.5, PCT, dark=dark)
    cv.text(120, 98, "%d%%" % round(PCT * 100), nf(26, "Bold Condensed"), p["accent"], anchor="mm")
    cv.text(120, 116, "已上班", cf(9), p["ink2"], anchor="mm")
    cv.line(18, 146, 222, 146, p["sep"], 1.0)
    cv.text(18, 158, "距下班", cf(9), p["ink2"])
    cv.text(222, 158, "8:30 — 17:30", nf(8, "SemiBold"), p["ink3"], anchor="rm")
    cv.text(120, 182, CD, nf(24, "Bold SemiCondensed"), p["accent"], anchor="mm")

    # 天气
    cv.card(6, 210, 118, 268, r=12)
    cv.text(14, 221, "今日·江南", cf(9), p["ink2"])
    cv.text(14, 247, "16°", nf(32, "Bold Condensed"), p["temp"])
    pix(cv, CLOUD, 76, 228, p["blue"], 1.6)
    cv.text(94, 258, "多云", cf(9), p["ink2"], anchor="mm")

    cv.card(122, 210, 234, 268, r=12)
    cv.text(130, 221, "明日", cf(9), p["ink2"])
    cv.text(130, 246, "15-21°", nf(18, "Bold Condensed"), p["green"])
    pix(cv, SUNNY, 198, 230, p["gold"], 1.5)
    cv.text(194, 258, "晴", cf(9), p["ink2"], anchor="mm")

    # 退休三格
    cv.card(6, 274, 234, 314, r=12)
    items = [("距退休 天", "9731.01", p["accent"], 15, 6, 80),
             ("年", "26.64", p["blue"], 15, 84, 158),
             ("小时", "233544.28", p["pink"], 11, 162, 234)]
    for i, (lab, val, col, sz, x0, x1) in enumerate(items):
        if i:
            cv.line(x0 - 2, 280, x0 - 2, 308, p["sep"], 1.0)
        cv.text(x0 + 6, 281, lab, cf(8), p["ink3"])
        cv.text(x0 + 6, 298, val, nf(sz, "Bold Condensed"), col)
    return finish(cv).resize((240, 320), Image.LANCZOS)


# ---------------- 横版 320x240 ----------------
def landscape(key):
    p = PAL[key]
    cv = Skin(320, 240, p)
    dark = p["dark"]

    cv.rr(9, 11, 14, 16, 2.5, p["accent"])
    cv.text(18, 14, "尊贵的某先生", cf(10), p["ink"])
    date_row(cv, 311, 14, p)
    cv.text(160, 15, CLK, nf(21, "Bold SemiCondensed"), p["ink"], anchor="mm")

    # 左：环形 + 倒计时
    cv.card(6, 26, 150, 164, r=13)
    ring(cv, 78, 86, 36, 29.5, PCT, dark=dark)
    cv.text(78, 81, "%d%%" % round(PCT * 100), nf(22, "Bold Condensed"), p["accent"], anchor="mm")
    cv.text(78, 95, "已上班", cf(8), p["ink2"], anchor="mm")
    cv.text(78, 131, CD, nf(18, "Bold SemiCondensed"), p["accent"], anchor="mm")
    cv.text(16, 150, "距下班", cf(8), p["ink3"])
    cv.text(140, 150, "今天 17:30", cf(8), p["ink3"], anchor="rm")

    # 右：今日 / 明日
    cv.card(154, 26, 314, 100, r=13)
    cv.text(162, 37, "今日·江南", cf(9), p["ink2"])
    cv.text(162, 68, "16°", nf(32, "Bold Condensed"), p["temp"])
    pix(cv, CLOUD, 230, 40, p["blue"], 1.6)
    cv.text(256, 62, "多云", cf(9), p["ink2"], anchor="mm")

    cv.card(154, 106, 314, 164, r=13)
    cv.text(162, 117, "明日", cf(9), p["ink2"])
    cv.text(162, 143, "15-21°", nf(19, "Bold Condensed"), p["green"])
    pix(cv, SUNNY, 234, 118, p["gold"], 1.5)
    cv.text(256, 144, "晴", cf(9), p["ink2"], anchor="mm")

    # 底部：退休三格
    cv.card(6, 170, 314, 232, r=13)
    items = [("距退休 天 DAYS", "9731.01", p["accent"], 20, 6, 106),
             ("年 YRS", "26.64", p["blue"], 20, 110, 210),
             ("小时 HRS", "233544.28", p["pink"], 15, 214, 314)]
    for i, (lab, val, col, sz, x0, x1) in enumerate(items):
        if i:
            cv.line(x0 - 2, 180, x0 - 2, 222, p["sep"], 1.0)
        cv.text(x0 + 8, 182, lab, cf(8), p["ink3"])
        cv.text(x0 + 8, 210, val, nf(sz, "Bold Condensed"), col)
    return finish(cv).resize((320, 240), Image.LANCZOS)


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    for key, name in (("dawn", "日出云海"), ("dusk", "暮色湖面")):
        portrait(key).save(os.path.join(OUT, "主题_%s_竖.png" % name))
        landscape(key).save(os.path.join(OUT, "主题_%s_横.png" % name))
        print("ok", name)
