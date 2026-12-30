# -*- coding: utf-8 -*-
"""两套新主题设计稿 v2（分色环形进度条）
   —— 环按 上午 / 午休 / 下午 三段分色 + 段间留缝，已走过的段实色，当前段走到位置，未走暗色。
   逻辑分辨率 竖 240x320 / 横 320x240，@4x 超采样。仅设计稿，不参与固件编译。"""
import os, math
import numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageFilter
import PIL.ImageChops as ImageChops

S = 4
FDIR = r"C:\Windows\Fonts"
OUT = r"C:\Users\Admin\Doubao\chats\2026-12-25\new-chat-1"

S1 = (0.0, 4 / 9)
S2 = (4 / 9, 5 / 9)
S3 = (5 / 9, 1.0)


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


PAL = {
    "dawn": dict(
        bg_top=(252, 240, 228), bg_bot=(244, 226, 210),
        card=(255, 253, 249), card2=(255, 250, 243),
        sh=(214, 186, 160), hi=(255, 255, 255),
        ink=(59, 41, 32), ink2=(146, 116, 98), ink3=(186, 160, 142),
        ring_track=(240, 224, 208),
        accent=(196, 104, 63), accent2=(214, 128, 78),
        blue=(92, 138, 176), green=(72, 148, 118), gold=(198, 142, 56),
        pink=(190, 96, 110), temp=(206, 90, 50), sep=(238, 220, 202),
        dark=False,
    ),
    "dusk": dict(
        bg_top=(8, 18, 30), bg_bot=(14, 34, 56),
        card=(19, 35, 54), card2=(22, 40, 62),
        sh=(4, 10, 18), hi=(90, 150, 200),
        ink=(232, 244, 255), ink2=(146, 180, 210), ink3=(96, 130, 162),
        ring_track=(26, 44, 66),
        accent=(159, 214, 247), accent2=(108, 186, 232),
        blue=(108, 178, 232), green=(82, 199, 196), gold=(224, 180, 92),
        pink=(168, 142, 214), temp=(255, 168, 116), sep=(34, 56, 82),
        dark=True,
    ),
}
SEGS = {
    "dawn": [((232, 168, 110), (192, 106, 58)),    # 上午 琥珀
             ((216, 140, 150), (176, 88, 108)),    # 午休 玫瑰
             ((152, 174, 204), (86, 122, 164))],   # 下午 赭蓝
    "dusk": [((208, 240, 255), (88, 158, 210)),    # 上午 冰青
             ((198, 182, 244), (118, 100, 196)),   # 午休 淡紫
             ((140, 226, 218), (58, 156, 152))],   # 下午 薄荷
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
        rad = Image.new("RGB", (W, H), (0, 0, 0))
        c = (10, 26, 44) if pal["dark"] else (26, 20, 14)
        ImageDraw.Draw(rad).ellipse((-W * 0.45, -H * 0.42, W * 0.9, H * 0.5), fill=c)
        rad = rad.filter(ImageFilter.GaussianBlur(S * 36))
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
        layer = Image.new("RGBA", self.img.size, (0, 0, 0, 0))
        ImageDraw.Draw(layer).rounded_rectangle(
            [box[0] + depth * S * 0.7, box[1] + depth * S, box[2] + depth * S * 0.7, box[3] + depth * S],
            rad, fill=p["sh"] + (150 if not p["dark"] else 215,))
        layer = layer.filter(ImageFilter.GaussianBlur(blur * S * 0.5))
        self.comp(layer)
        self.d.rounded_rectangle(box, rad, fill=body)
        layer = Image.new("RGBA", self.img.size, (0, 0, 0, 0))
        a = 68 if p["dark"] else 200
        ImageDraw.Draw(layer).rounded_rectangle(box, rad, outline=p["hi"] + (a,), width=max(1, int(1.1 * S)))
        layer = layer.filter(ImageFilter.GaussianBlur(0.8 * S))
        layer.putalpha(Image.composite(layer.split()[3], Image.new("L", self.img.size, 0),
                                       self.mask([x0, y0, x1, y1], r, 0.2)))
        self.comp(layer)
        if p["dark"]:
            layer = Image.new("RGBA", self.img.size, (0, 0, 0, 0))
            ImageDraw.Draw(layer).rounded_rectangle(
                [box[0] + 2 * S, box[1] + 1 * S, box[2] - 2 * S, box[1] + 3 * S], S, fill=p["hi"] + (24,))
            layer = layer.filter(ImageFilter.GaussianBlur(1.4 * S))
            layer.putalpha(Image.composite(layer.split()[3], Image.new("L", self.img.size, 0),
                                           self.mask([x0, y0, x1, y1], r)))
            self.comp(layer)

    def text(self, x, y, s, font, fill, anchor="lm"):
        self.d.text((x * S, y * S), s, font=font, fill=fill, anchor=anchor)

    def tw(self, s, font):
        return self.d.textlength(s, font=font) / S

    def rr(self, x0, y0, x1, y1, r, col):
        self.d.rounded_rectangle([x0 * S, y0 * S, x1 * S - 1, y1 * S - 1], int(r * S), fill=col)

    def line(self, x0, y0, x1, y1, col, w=1.0):
        self.d.line([(x0 * S, y0 * S), (x1 * S, y1 * S)], fill=col, width=max(1, int(w * S)))


def ring_seg(cv, cx, cy, ro, ri, prog, key, dark=False, gap=2.4, glow=True):
    p = cv.p
    W, H = cv.img.size
    yy, xx = np.mgrid[0:H, 0:W]
    x = (xx + 0.5) / S - cx
    y = (yy + 0.5) / S - cy
    d = np.hypot(x, y)
    aa = np.clip((ro - d) / 0.65, 0, 1) * np.clip((d - ri) / 0.65, 0, 1)
    deg = np.degrees(np.arctan2(x, -y)) % 360.0
    ang = deg / 360.0
    bands = [(S1, SEGS[key][0]), (S2, SEGS[key][1]), (S3, SEGS[key][2])]
    for (f0, f1), (cf_, ct_) in bands:
        lo, hi = f0 * 360 + gap * 0.5, f1 * 360 - gap * 0.5
        m = ((deg >= lo) & (deg <= hi)).astype(np.float32)
        cdk = mix(cf_, p["ring_track"], 0.88) if dark else mix(cf_, p["card"], 0.85)
        rgba = np.dstack([np.repeat(np.array(cdk, np.float32)[None, None, :], H, 0).repeat(W, 1),
                          (aa * m * (238 if dark else 255))[..., None]]).astype(np.uint8)
        cv.comp(Image.fromarray(rgba, "RGBA"))
        tl = np.clip((deg - lo) / max(1e-6, (hi - lo)), 0, 1)[..., None]
        col = np.array(cf_, np.float32) * (1 - tl) + np.array(ct_, np.float32) * tl
        on = (ang <= prog).astype(np.float32) * m
        alpha = aa * on
        if alpha.max() > 0.01:
            img = Image.fromarray(np.dstack([col, alpha * 255]).astype(np.uint8), "RGBA")
            if glow:
                gl = img.filter(ImageFilter.GaussianBlur(S * (2.4 if dark else 1.5)))
                arr = np.asarray(gl).astype(np.float32)
                arr[..., 3] = np.clip(arr[..., 3] * (0.92 if dark else 0.36), 0, 255)
                cv.comp(Image.fromarray(arr.astype(np.uint8), "RGBA"))
            cv.comp(img)
    rmid = (ro + ri) / 2.0
    rad = (ro - ri) / 2.0 * 0.62
    for frac, is_end in ((0.0, False), (prog, True)):
        a0 = frac * 2 * math.pi
        px_ = cx + math.sin(a0) * rmid
        py_ = cy - math.cos(a0) * rmid
        si = 0 if frac < S1[1] else (1 if frac < S2[1] else 2)
        base = SEGS[key][si][1] if is_end else SEGS[key][si][0]
        cv.d.ellipse([(px_ - rad - 1.1) * S, (py_ - rad - 1.1) * S,
                      (px_ + rad + 1.1) * S, (py_ + rad + 1.1) * S], fill=mix(base, p["ink"], 0.35))
        cv.d.ellipse([(px_ - rad) * S, (py_ - rad) * S, (px_ + rad) * S, (py_ + rad) * S],
                     fill=(248, 252, 255) if dark else (255, 253, 250))


def legend(cv, cx, y, items, fpx=8, dot=2.6, gap=4.0):
    font = cf(fpx)
    ws = [cv.tw(t, font) for _, t in items]
    total = sum(dot * 2 + 1.6 + w for w in ws) + gap * (len(items) - 1)
    x = cx - total / 2
    for (col, txt), w in zip(items, ws):
        cv.d.ellipse([x * S, (y - dot) * S, (x + dot * 2) * S, (y + dot) * S], fill=col)
        x += dot * 2 + 1.6
        cv.text(x, y, txt, font, cv.p["ink2"])
        x += w + gap


def finish(cv):
    out = cv.img
    if cv.p["dark"]:
        vig = Image.new("L", out.size, 0)
        ImageDraw.Draw(vig).rectangle((S * 2, S * 2, out.size[0] - S * 2, out.size[1] - S * 2), fill=255)
        vig = vig.filter(ImageFilter.GaussianBlur(S * 30))
        return Image.composite(out, Image.new("RGB", out.size, (5, 12, 22)), vig.point(lambda v: 70 + v * 185 // 255))
    return out


CLK = "14:38:20.15"
CD = "02:51:39.85"
PROG = 0.6815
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


def date_row(cv, rx, y, p):
    s_cn, s_num = "周五", "12·25"
    wc = cv.tw(s_cn, cf(9))
    cv.text(rx, y, s_cn, cf(9), p["ink2"], anchor="rm")
    cv.text(rx - wc - 2.5, y, s_num, nf(9, "SemiBold"), p["ink3"], anchor="rm")


def seg_pcts():
    return [int(round(max(0.0, min(1.0, (PROG - f0) / (f1 - f0))) * 100)) for f0, f1 in (S1, S2, S3)]


def portrait(key, raw=False):
    p = PAL[key]
    cv = Skin(240, 320, p)
    dark = p["dark"]

    cv.rr(11, 8, 17, 14, 3.0, SEGS[key][2][1])
    cv.text(23, 11, "尊贵的某先生", cf(11), p["ink"])
    date_row(cv, 232, 11, p)

    cv.card(6, 22, 234, 58, r=12)
    cv.text(120, 40, CLK, nf(26, "Bold SemiCondensed"), p["ink"], anchor="mm")
    for i in range(3):
        cv.rr(206 + i * 4.2, 46 + (2 - i) * 2.0, 208.4 + i * 4.2, 52, 1.0,
              mix(p["ink3"], SEGS[key][2][1], 0.30 + i * 0.22))

    cv.card(6, 64, 234, 210, r=14)
    ring_seg(cv, 120, 101, 36, 26, PROG, key, dark=dark)
    cv.text(120, 95, "%d%%" % round(PROG * 100), nf(25, "Bold Condensed"), SEGS[key][2][1], anchor="mm")
    cv.text(120, 111, STATE, cf(9), p["ink2"], anchor="mm")
    a, b, c = seg_pcts()
    legend(cv, 120, 150, [(SEGS[key][0][1], "上午 %d" % a),
                          (SEGS[key][1][1], "午休 %d" % b),
                          (SEGS[key][2][1], "下午 %d" % c)], fpx=8)
    cv.line(18, 164, 222, 164, p["sep"], 1.0)
    cv.text(18, 176, "距下班", cf(9), p["ink2"])
    cv.text(222, 176, "8:30 — 17:30", nf(8, "SemiBold"), p["ink3"], anchor="rm")
    cv.text(120, 194, CD, nf(23, "Bold SemiCondensed"), p["accent"], anchor="mm")

    cv.card(6, 214, 118, 268, r=12)
    cv.text(14, 224, "今日·江南", cf(9), p["ink2"])
    cv.text(14, 249, "16°", nf(30, "Bold Condensed"), p["temp"])
    pix(cv, CLOUD, 76, 229, p["blue"], 1.6)
    cv.text(94, 259, "多云", cf(9), p["ink2"], anchor="mm")

    cv.card(122, 214, 234, 268, r=12)
    cv.text(130, 224, "明日", cf(9), p["ink2"])
    cv.text(130, 248, "15-21°", nf(17, "Bold Condensed"), p["green"])
    pix(cv, SUNNY, 198, 231, p["gold"], 1.5)
    cv.text(194, 259, "晴", cf(9), p["ink2"], anchor="mm")

    cv.card(6, 272, 234, 314, r=12)
    items = [("距退休 天", "9731.01", p["accent"], 15, 6, 80),
             ("年", "26.64", p["blue"], 15, 84, 158),
             ("小时", "233544.28", p["pink"], 11, 162, 234)]
    for i, (lab, val, col, sz, x0, x1) in enumerate(items):
        if i:
            cv.line(x0 - 2, 278, x0 - 2, 308, p["sep"], 1.0)
        cv.text(x0 + 6, 280, lab, cf(8), p["ink3"])
        cv.text(x0 + 6, 297, val, nf(sz, "Bold Condensed"), col)
    out = finish(cv)
    if raw:
        return out
    return out.resize((240, 320), Image.LANCZOS)


def landscape(key):
    p = PAL[key]
    cv = Skin(320, 240, p)
    dark = p["dark"]

    cv.rr(9, 11, 14, 16, 2.5, SEGS[key][2][1])
    cv.text(18, 14, "尊贵的某先生", cf(10), p["ink"])
    date_row(cv, 311, 14, p)
    cv.text(160, 15, CLK, nf(21, "Bold SemiCondensed"), p["ink"], anchor="mm")

    cv.card(6, 26, 150, 168, r=13)
    ring_seg(cv, 78, 74, 31, 23, PROG, key, dark=dark)
    cv.text(78, 69, "%d%%" % round(PROG * 100), nf(20, "Bold Condensed"), SEGS[key][2][1], anchor="mm")
    cv.text(78, 81, STATE, cf(8), p["ink2"], anchor="mm")
    a, b, c = seg_pcts()
    legend(cv, 78, 117, [(SEGS[key][0][1], "上午%d" % a),
                         (SEGS[key][1][1], "午休%d" % b),
                         (SEGS[key][2][1], "下午%d" % c)], fpx=8, dot=2.0, gap=2.6)
    cv.text(78, 137, CD, nf(17, "Bold SemiCondensed"), SEGS[key][2][1], anchor="mm")
    cv.text(16, 156, "距下班", cf(8), p["ink3"])
    cv.text(140, 156, "今天 17:30", cf(8), p["ink3"], anchor="rm")

    cv.card(154, 26, 314, 100, r=13)
    cv.text(162, 37, "今日·江南", cf(9), p["ink2"])
    cv.text(162, 68, "16°", nf(32, "Bold Condensed"), p["temp"])
    pix(cv, CLOUD, 230, 40, p["blue"], 1.6)
    cv.text(256, 62, "多云", cf(9), p["ink2"], anchor="mm")

    cv.card(154, 106, 314, 168, r=13)
    cv.text(162, 117, "明日", cf(9), p["ink2"])
    cv.text(162, 145, "15-21°", nf(19, "Bold Condensed"), p["green"])
    pix(cv, SUNNY, 234, 120, p["gold"], 1.5)
    cv.text(256, 146, "晴", cf(9), p["ink2"], anchor="mm")

    cv.card(6, 174, 314, 232, r=13)
    items = [("距退休 天 DAYS", "9731.01", p["accent"], 19, 6, 106),
             ("年 YRS", "26.64", p["blue"], 19, 110, 210),
             ("小时 HRS", "233544.28", p["pink"], 15, 214, 314)]
    for i, (lab, val, col, sz, x0, x1) in enumerate(items):
        if i:
            cv.line(x0 - 2, 184, x0 - 2, 222, p["sep"], 1.0)
        cv.text(x0 + 8, 186, lab, cf(8), p["ink3"])
        cv.text(x0 + 8, 212, val, nf(sz, "Bold Condensed"), col)
    return finish(cv).resize((320, 240), Image.LANCZOS)


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    for key, name in (("dawn", "日出云海"), ("dusk", "暮色湖面")):
        portrait(key).save(os.path.join(OUT, "主题_%s_竖.png" % name))
        landscape(key).save(os.path.join(OUT, "主题_%s_横.png" % name))
        print("ok", name, seg_pcts())

    # 环形卡 2x 特写（浅/深并排），方便看清分段与配色
    box = (6 * S, 64 * S, 234 * S, 210 * S)
    zw, zh = (234 - 6) * 2, (210 - 64) * 2
    zs = []
    for key in ("dawn", "dusk"):
        zs.append(portrait(key, raw=True).crop(box).resize((zw, zh), Image.LANCZOS))
    pad, top = 26, 52
    canvas = Image.new("RGB", (pad * 3 + zw * 2, top + zh + pad), (250, 247, 243))
    d = ImageDraw.Draw(canvas)
    d.text((pad, 14), "环形分段进度 · 上午 / 午休 / 下午 三段分色（特写 2x）",
           font=ImageFont.truetype(os.path.join(FDIR, "msyhbd.ttc"), 16), fill=(40, 32, 26))
    for i, z in enumerate(zs):
        canvas.paste(z, (pad + i * (zw + pad), top))
    canvas.save(os.path.join(OUT, "新主题_环形特写.png"))
    print("zoom ok")

