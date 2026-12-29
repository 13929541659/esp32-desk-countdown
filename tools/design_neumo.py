# -*- coding: utf-8 -*-
"""NEUMORPHIC（拟态风）—— 下班/退休倒计时固件 UI 设计稿（与 NEON PULSE 同一几何，只换皮肤）。
逻辑分辨率：竖版 240x320 / 横版 320x240，@4x 超采样渲染。仅设计稿，不参与固件编译。"""
import os, sys, math
from PIL import Image, ImageDraw, ImageFont, ImageFilter, ImageChops

S = 4
FDIR = r"C:\Windows\Fonts"

# ---------------- 调色板（浅色拟态） ----------------
BG_TOP   = (238, 242, 248)
BG_BOT   = (219, 226, 236)
PANEL    = (233, 238, 246)      # 凸起面板
PANEL2   = (228, 234, 243)      # 次面板
WELL     = (219, 226, 236)      # 凹陷
SHADOW   = (150, 162, 180)      # 外阴影
SHADOW_D = (150, 162, 180)      # 内阴影（左上）
HILITE   = (255, 255, 255)
TXT      = (42, 52, 68)
TXT2     = (104, 114, 132)
TXT3     = (150, 160, 176)
TEMP_C   = (214, 106, 66)
CLK_C    = (34, 44, 60)
TIMER_C  = (43, 70, 112)
LIME_C   = (40, 138, 102)
CYAN_C   = (74, 88, 168)
PINK_C   = (162, 86, 124)
AMBER_C  = (176, 138, 58)
VIOLET_C = (128, 118, 172)
MINT_C   = (56, 152, 122)
MAG_C    = (188, 108, 146)
TEAL_C   = (74, 122, 138)


def mix(c1, c2, t):
    return tuple(int(c1[i] + (c2[i] - c1[i]) * t) for i in range(3))


_fc = {}
def num_font(px, var="Bold Condensed"):
    k = ("n", px, var)
    if k not in _fc:
        f = ImageFont.truetype(os.path.join(FDIR, "bahnschrift.ttf"), int(round(px * S)))
        try:
            f.set_variation_by_name(var)
        except Exception:
            pass
        _fc[k] = f
    return _fc[k]


def cn_font(px):
    k = ("c", px)
    if k not in _fc:
        _fc[k] = ImageFont.truetype(os.path.join(FDIR, "msyhbd.ttc"), int(round(px * S)))
    return _fc[k]


class Neu:
    def __init__(self, w, h):
        self.W, self.H = w, h
        W, H = w * S, h * S
        g = Image.new("RGB", (1, H))
        px = g.load()
        for y in range(H):
            px[0, y] = mix(BG_TOP, BG_BOT, y / (H - 1))
        self.img = g.resize((W, H), Image.BILINEAR)
        # 左上柔光，让平面不死板
        rad = Image.new("RGB", (W, H), (0, 0, 0))
        ImageDraw.Draw(rad).ellipse((-W * 0.35, -H * 0.4, W * 0.85, H * 0.55), fill=(26, 27, 29))
        rad = rad.filter(ImageFilter.GaussianBlur(S * 34))
        self.img = ImageChops.add(self.img, rad)
        self.d = ImageDraw.Draw(self.img)

    def _comp(self, layer):
        self.img = Image.alpha_composite(self.img.convert("RGBA"), layer).convert("RGB")
        self.d = ImageDraw.Draw(self.img)

    def _mask(self, box, r, grow=0):
        m = Image.new("L", self.img.size, 0)
        ImageDraw.Draw(m).rounded_rectangle(
            [box[0] - grow * S, box[1] - grow * S, box[2] + grow * S, box[3] + grow * S], r, fill=255)
        return m

    def card(self, x0, y0, x1, y1, r=10, depth=3.0, blur=8.0,
             body=PANEL, sh=SHADOW, hi=HILITE, sh_a=120, hi_a=190):
        """凸起卡片：右下柔影 + 左上内高光"""
        box = [x0 * S, y0 * S, x1 * S - 1, y1 * S - 1]
        rad = int(r * S)
        if sh_a:
            layer = Image.new("RGBA", self.img.size, (0, 0, 0, 0))
            ImageDraw.Draw(layer).rounded_rectangle(
                [box[0] + depth * S, box[1] + depth * S, box[2] + depth * S, box[3] + depth * S],
                rad, fill=sh + (sh_a,))
            layer = layer.filter(ImageFilter.GaussianBlur(blur * S * 0.5))
            self._comp(layer)
        self.d.rounded_rectangle(box, rad, fill=body)
        if hi_a:
            layer = Image.new("RGBA", self.img.size, (0, 0, 0, 0))
            ImageDraw.Draw(layer).rounded_rectangle(
                [box[0] - depth * 0.5 * S, box[1] - depth * 0.5 * S,
                 box[2] - depth * 0.5 * S, box[3] - depth * 0.5 * S],
                rad, outline=hi + (hi_a,), width=max(1, int(1.3 * S)))
            layer = layer.filter(ImageFilter.GaussianBlur(1.5 * S))
            a = layer.split()[3]
            a = Image.composite(a, Image.new("L", self.img.size, 0), self._mask(box, rad, grow=0.5))
            layer.putalpha(a)
            self._comp(layer)

    def well(self, x0, y0, x1, y1, r=10, depth=2.6, blur=6.0,
             body=WELL, dk=SHADOW_D, lt=HILITE, dk_a=95, lt_a=210):
        """凹陷槽：左上内影 + 右下内高光"""
        box = [x0 * S, y0 * S, x1 * S - 1, y1 * S - 1]
        rad = int(r * S)
        self.d.rounded_rectangle(box, rad, fill=body)
        m = self._mask(box, rad)
        for col, a, dx, dy in ((dk, dk_a, depth, depth), (lt, lt_a, -depth, -depth)):
            layer = Image.new("RGBA", self.img.size, (0, 0, 0, 0))
            ImageDraw.Draw(layer).rounded_rectangle(
                [box[0] + dx * S, box[1] + dy * S, box[2] + dx * S, box[3] + dy * S],
                rad, outline=col + (a,), width=max(1, int(2.2 * S)))
            layer = layer.filter(ImageFilter.GaussianBlur(blur * S * 0.45))
            al = layer.split()[3]
            layer.putalpha(Image.composite(al, Image.new("L", self.img.size, 0), m))
            self._comp(layer)

    def text(self, x, y, s, font, fill, anchor="lm", emboss=0.0):
        if emboss:
            self.d.text(((x + emboss) * S, (y + emboss) * S), s, font=font,
                        fill=mix(fill, (255, 255, 255), 0.55), anchor=anchor)
        self.d.text((x * S, y * S), s, font=font, fill=fill, anchor=anchor)

    def tw(self, s, font):
        return self.d.textlength(s, font=font) / S

    def line(self, x0, y0, x1, y1, fill, width=1.0):
        self.d.line([(x0 * S, y0 * S), (x1 * S, y1 * S)], fill=fill, width=max(1, int(width * S)))

    def fill(self, x0, y0, x1, y1, col):
        self.d.rectangle([x0 * S, y0 * S, x1 * S - 1, y1 * S - 1], fill=col)

    def rr(self, x0, y0, x1, y1, r, col):
        self.d.rounded_rectangle([x0 * S, y0 * S, x1 * S - 1, y1 * S - 1], int(r * S), fill=col)

    def finish(self):
        # 细微纸面颗粒 + 暗角（很轻，保持拟态干净）
        out = self.img
        vig = Image.new("L", out.size, 0)
        ImageDraw.Draw(vig).rectangle((S * 1, S * 1, out.size[0] - S * 1, out.size[1] - S * 1), fill=255)
        vig = vig.filter(ImageFilter.GaussianBlur(S * 26))
        dark = Image.new("RGB", out.size, (188, 196, 208))
        return Image.composite(out, dark, vig.point(lambda v: 40 + v * 215 // 255))


# ---------------- 像素/矢量图标 ----------------
CLOUD = [".......#####....", "....#########...", "...###########..", "..#############.",
         ".###############", "################", "################", ".##############."]
CLOUD_S = ["....#####...", "..#########.", ".###########", "############", "############",
           ".##########.", "..########.."]
RAIN = ["....######....", "..############", ".##############", "################", "################",
        ".##############", "..#...#...#...", "...#...#...#.."]
RAIN_S = ["....######..", "..##########", ".###########", "############", "############",
          "..#..#..#...", ".#..#..#...."]


def pix_icon(cv, rows, x, y, col, px):
    for j, row in enumerate(rows):
        for i, ch in enumerate(row):
            if ch == "#":
                cv.fill(x + i * px, y + j * px, x + (i + 1) * px, y + (j + 1) * px, col)


def sun_icon(cv, x, y, r, col):
    cv.d.ellipse([(x - r) * S, (y - r) * S, (x + r) * S, (y + r) * S], fill=col)
    for k in range(8):
        a = k * math.pi / 4
        cv.line(x + math.cos(a) * (r + 2.4), y + math.sin(a) * (r + 2.4),
                x + math.cos(a) * (r + 6.0), y + math.sin(a) * (r + 6.0), col, 1.4)


# ---------------- 竖版 240x320 ----------------
def render_port(state="morning", speaking=False):
    W, H = 240, 320
    cv = Neu(W, H)

    CFG = {
        "morning":   dict(cn="上午班", col=MINT_C,   timer="02:14:30.28", sub="距下午下班", subv=" 07:14:30", ns=10 * 3600 + 15 * 60 + 30),
        "lunch":     dict(cn="午休",   col=MAG_C,    timer="00:44:50.51", sub="距下午下班", subv=" 04:44:50", ns=12 * 3600 + 45 * 60 + 10),
        "afternoon": dict(cn="下午班", col=CYAN_C,   timer="02:10:00.07", sub="距下午下班", subv=" 02:10:00", ns=15 * 3600 + 20 * 60),
        "prework":   dict(cn="上班前", col=VIOLET_C, timer="00:40:00.93", sub="距中午下班", subv=" 04:40:00", ns=7 * 3600 + 50 * 60),
        "rest":      dict(cn="休息日", col=AMBER_C,  timer="56:30:12.34", sub="距下次上班", subv=" 08:12:44", ns=None),
    }
    c = CFG[state]
    col = c["col"]

    # 顶栏：状态点 + 品牌 + 日期
    cv.rr(11, 8, 16, 13, 2.5, col)
    cv.text(22, 12, "尊贵的谢先生", cn_font(11), TXT, anchor="lm", emboss=0.35)
    cv.text(232, 12, "12·25 FRI", num_font(9, "SemiBold"), TXT2, anchor="rm")

    # 当前时间：凹陷表框（嵌入式数码管观感）
    cv.well(8, 18, 232, 56, r=12, depth=3.0, blur=7.0)
    cv.text(112, 37, "16:35:52.47", num_font(27, "Bold SemiCondensed"), CLK_C, anchor="mm")
    for i in range(3):
        cv.rr(204 + i * 4.4, 43 + (2 - i) * 2.2, 206.6 + i * 4.4, 50, 1.0, mix(TXT3, col, 0.35))

    # 今日 / 明日（同上下边）
    cv.card(8, 64, 176, 132, r=12)
    cv.text(16, 74, "今日·南沙", cn_font(10), TXT2, anchor="lm")
    ft = num_font(46, "Bold Condensed")
    cv.text(15, 79, "14", ft, TEMP_C, anchor="lt", emboss=0.6)
    cv.text(15 + cv.tw("14", ft) - 1, 84, "°", num_font(23, "Bold Condensed"), TEMP_C, anchor="lt", emboss=0.5)
    cv.text(106, 74, "NOW", num_font(7.5, "SemiBold"), TXT3, anchor="lm")
    pix_icon(cv, CLOUD, 124, 84, TEAL_C, 2.0)
    cv.text(140, 118, "阴", cn_font(11), TEAL_C, anchor="mm", emboss=0.4)

    cv.card(180, 64, 232, 132, r=10, body=PANEL2)
    cv.text(186, 74, "明日", cn_font(10), TXT2, anchor="lm")
    cv.text(186, 84, "7~15°", num_font(13, "Bold Condensed"), VIOLET_C, anchor="lt", emboss=0.4)
    pix_icon(cv, CLOUD_S, 204, 104, mix(TEAL_C, (255, 255, 255), 0.25), 1.45)
    cv.text(186, 110, "阴", cn_font(10), TXT2, anchor="lm")

    # 上班倒计时（CORE）
    cv.card(8, 136, 232, 212, r=14)
    chip_f = cn_font(11)
    cw = cv.tw(c["cn"], chip_f) + 13
    cv.rr(16, 139, 16 + cw, 153, 4, col)
    cv.text(16 + cw / 2 + 1, 146, c["cn"], chip_f, (252, 253, 255), anchor="mm")
    cv.text(16 + cw + 8, 146.5, {"morning": "MORNING SHIFT", "lunch": "LUNCH BREAK",
                                 "afternoon": "AFTERNOON SHIFT", "prework": "PRE-SHIFT",
                                 "rest": "REST DAY"}[state], num_font(8, "Bold"), TXT3, anchor="lm")
    cv.text(224, 146.5, "01/03" if state != "rest" else "--/--", num_font(9, "SemiBold"), TXT3, anchor="rm")

    cv.text(120, 171, c["timer"], num_font(31, "Bold Condensed"),
            mix(TXT, col, 0.35) if state == "rest" else TIMER_C, anchor="mm", emboss=0.5)

    # 能量条（凹槽 + 实色段）
    by, bh, x0 = 202, 9, 16
    cv.well(x0, by - 1, 224, by + bh + 1, r=4, depth=1.6, blur=3.0, dk_a=70, lt_a=150)
    segs = [(0, 89, 8), (93, 22, 2), (119, 89, 8)]
    segcols = [MINT_C, MAG_C, CYAN_C]
    am_in, am_out, pm_in = 8 * 3600 + 1800, 12 * 3600 + 1800, 13 * 3600 + 1800
    ns = c["ns"]
    for si, (sx, sw, n) in enumerate(segs):
        cw_ = (sw - (n - 1)) / n
        for k in range(n):
            ax = x0 + sx + k * (cw_ + 1)
            if si == 0: t0 = am_in + k * 1800
            elif si == 1: t0 = am_out + k * 1800
            else: t0 = pm_in + k * 1800
            frac = 0.0
            if ns is not None:
                if ns >= t0 + 1800: frac = 1.0
                elif ns > t0: frac = (ns - t0) / 1800.0
            if frac > 0:
                cv.rr(ax, by, ax + cw_ * frac, by + bh, 2, segcols[si])

    # 副倒计时（居中混排）
    fp = cn_font(12)
    fv = num_font(17, "Bold SemiCondensed")
    total = cv.tw(c["sub"], fp) + cv.tw(c["subv"], fv)
    px_ = 120 - total / 2
    cv.text(px_, 194, c["sub"], fp, TXT2, anchor="lm", emboss=0.3)
    cv.text(px_ + cv.tw(c["sub"], fp), 194, c["subv"], fv, mix(TXT, col, 0.45), anchor="lm")

    # 退休三块（天 / 年 / 小时，各自可点）
    cv.card(8, 216, 140, 292, r=12)
    cv.text(21, 225, "距退休", cn_font(10), TXT2, anchor="lm", emboss=0.3)
    lbx = 21 + cv.tw("距退休", cn_font(10)) + 4
    cv.text(lbx, 225.5, "天", cn_font(9), TXT3, anchor="lm")
    cv.text(lbx + cv.tw("天", cn_font(9)) + 3, 225.5, "// DAYS", num_font(8), TXT3, anchor="lm")
    cv.text(132, 225, "TAP", num_font(7, "Bold"), TXT3, anchor="rm")
    cv.text(18, 272, "8040.27", num_font(31, "Bold Condensed"), LIME_C, anchor="ls", emboss=0.5)

    cv.card(144, 216, 232, 252, r=10, body=PANEL2)
    cv.text(150, 224, "年", cn_font(8.5), TXT3, anchor="lm")
    cv.text(150 + cv.tw("年", cn_font(8.5)) + 3, 224.5, "// YRS", num_font(7.5), TXT3, anchor="lm")
    cv.text(228, 224, "TAP", num_font(6.5, "Bold"), TXT3, anchor="rm")
    cv.text(228, 250, "21.98", num_font(20, "Bold Condensed"), CYAN_C, anchor="rs", emboss=0.4)

    cv.card(144, 256, 232, 292, r=10, body=PANEL2)
    cv.text(150, 264, "小时", cn_font(8.5), TXT3, anchor="lm")
    cv.text(150 + cv.tw("小时", cn_font(8.5)) + 3, 264.5, "// HRS", num_font(7.5), TXT3, anchor="lm")
    cv.text(228, 264, "TAP", num_font(6.5, "Bold"), TXT3, anchor="rm")
    cv.text(228, 288, "192966.01", num_font(16, "Bold Condensed"), PINK_C, anchor="rs", emboss=0.35)

    # 底栏
    cv.line(8, 296, 232, 296, mix(SHADOW, (255, 255, 255), 0.35), 0.8)
    if speaking:
        for i, hh in enumerate((3, 7, 10, 6, 9, 4)):
            cv.rr(12 + i * 3.2, 309 - hh / 2, 12 + i * 3.2 + 1.8, 309 + hh / 2, 0.9, col)
        cv.text(40, 309, "语音播报中", cn_font(10), col, anchor="lm")
    else:
        cv.rr(12, 306, 18, 312, 3, MINT_C)
        cv.text(23, 309, "WiFi 已连接", cn_font(10), TXT2, anchor="lm")
    cv.text(232, 309, "TGT 2049·01·02", num_font(8, "SemiBold"), TXT3, anchor="rm")
    return cv.finish()


# ---------------- 横版 320x240 ----------------
def render_land(state="morning", speaking=False):
    W, H = 320, 240
    cv = Neu(W, H)
    CFG = {
        "morning":   dict(cn="上午班", col=MINT_C,   timer="02:38:48.16", sub="距下午下班", subv=" 07:38:48", ns=10 * 3600 + 15 * 60 + 30, en="MORNING SHIFT", idx="01/03"),
        "afternoon": dict(cn="下午班", col=CYAN_C,   timer="02:10:00.07", sub="距下午下班", subv=" 02:10:00", ns=15 * 3600 + 20 * 60, en="AFTERNOON SHIFT", idx="03/03"),
        "rest":      dict(cn="休息日", col=AMBER_C,  timer="56:30:12.34", sub="距下次上班", subv=" 08:12:44", ns=None, en="REST DAY", idx="--/--"),
    }
    c = CFG[state]
    col = c["col"]

    # 顶栏
    cv.rr(11, 8, 16, 13, 2.5, col)
    cv.text(22, 12, "尊贵的谢先生", cn_font(11), TXT, anchor="lm", emboss=0.35)
    cv.well(100, 4, 258, 32, r=9, depth=2.4, blur=5.5)
    cv.text(176, 18, "16:35:52.47", num_font(24, "Bold SemiCondensed"), CLK_C, anchor="mm")
    cv.text(312, 12, "12·28 MON", num_font(9, "SemiBold"), TXT2, anchor="rm")

    # 今日 / 明日（同上下边）
    cv.card(8, 38, 204, 104, r=12)
    cv.text(14, 48, "今日·南沙", cn_font(10), TXT2, anchor="lm")
    cv.text(96, 48, "NOW", num_font(7.5, "SemiBold"), TXT3, anchor="lm")
    fT = num_font(50, "Bold Condensed")
    cv.text(13, 53, "10", fT, TEMP_C, anchor="lt", emboss=0.7)
    cv.text(13 + cv.tw("10", fT) - 1, 58, "°", num_font(24, "Bold Condensed"), TEMP_C, anchor="lt", emboss=0.5)
    sun_icon(cv, 112, 76, 9, (206, 152, 62))
    cv.text(154, 70, "晴", cn_font(11), TXT, anchor="lm", emboss=0.4)

    cv.card(208, 38, 312, 104, r=10, body=PANEL2)
    cv.text(214, 48, "明日", cn_font(10), TXT2, anchor="lm")
    cv.text(214, 58, "15~19°", num_font(17, "Bold Condensed"), VIOLET_C, anchor="lt", emboss=0.5)
    pix_icon(cv, CLOUD, 286, 60, mix(TEAL_C, (255, 255, 255), 0.25), 1.3)
    cv.text(214, 86, "多云", cn_font(11), TXT2, anchor="lm")

    # CORE
    cv.card(8, 108, 312, 178, r=14)
    chip_f = cn_font(11)
    cw = cv.tw(c["cn"], chip_f) + 13
    cv.rr(14, 112, 14 + cw, 126, 4, col)
    cv.text(14 + cw / 2 + 1, 119, c["cn"], chip_f, (252, 253, 255), anchor="mm")
    cv.text(14 + cw + 8, 119, c["en"], num_font(8, "Bold"), TXT3, anchor="lm")
    cv.text(306, 119, c["idx"], num_font(9, "SemiBold"), TXT3, anchor="rm")
    cv.text(160, 139, c["timer"], num_font(31, "Bold Condensed"),
            mix(TXT, col, 0.35) if state == "rest" else TIMER_C, anchor="mm", emboss=0.5)

    # 副倒计时（居中混排）
    fps = cn_font(10)
    fvs = num_font(15, "Bold SemiCondensed")
    tot2 = cv.tw(c["sub"], fps) + cv.tw(c["subv"], fvs)
    qx = 160 - tot2 / 2
    cv.text(qx, 159, c["sub"], fps, TXT2, anchor="lm", emboss=0.3)
    cv.text(qx + cv.tw(c["sub"], fps), 159, c["subv"], fvs, mix(TXT, col, 0.45), anchor="lm")

    by, bh, x0 = 169, 7, 18
    cv.well(x0, by - 1, 302, by + bh + 1, r=4, depth=1.6, blur=3.0, dk_a=70, lt_a=150)
    segs = [(0, 120, 10), (124, 30, 2), (158, 120, 10)]
    segcols = [MINT_C, MAG_C, CYAN_C]
    am_in, am_out, pm_in = 8 * 3600 + 1800, 12 * 3600 + 1800, 13 * 3600 + 1800
    ns = c["ns"]
    for si, (sx, sw, n) in enumerate(segs):
        cw_ = (sw - (n - 1)) / n
        for k in range(n):
            ax = x0 + sx + k * (cw_ + 1)
            if si == 0: t0 = am_in + k * 1800
            elif si == 1: t0 = am_out + k * 1800
            else: t0 = pm_in + k * 1800
            frac = 0.0
            if ns is not None:
                if ns >= t0 + 1800: frac = 1.0
                elif ns > t0: frac = (ns - t0) / 1800.0
            if frac > 0:
                cv.rr(ax, by, ax + cw_ * frac, by + bh, 2, segcols[si])

    # 退休三块
    cv.card(8, 182, 126, 220, r=10)
    lt = 15
    cv.text(lt, 189, "距退休", cn_font(9), TXT3, anchor="lm")
    lt += cv.tw("距退休", cn_font(9)) + 3
    cv.text(lt, 189.5, "天", cn_font(8.5), TXT3, anchor="lm")
    lt += cv.tw("天", cn_font(8.5)) + 2
    cv.text(lt, 189.5, "// DAYS", num_font(7.5), TXT3, anchor="lm")
    cv.text(118, 189, "TAP", num_font(6.5, "Bold"), TXT3, anchor="rm")
    cv.text(14, 212, "8040.27", num_font(22, "Bold Condensed"), LIME_C, anchor="ls", emboss=0.45)

    cv.card(130, 182, 196, 220, r=10, body=PANEL2)
    cv.text(136, 189, "年", cn_font(8.5), TXT3, anchor="lm")
    cv.text(136 + cv.tw("年", cn_font(8.5)) + 2, 189.5, "// YRS", num_font(7.5), TXT3, anchor="lm")
    cv.text(190, 189, "TAP", num_font(6.5, "Bold"), TXT3, anchor="rm")
    cv.text(190, 212, "21.98", num_font(20, "Bold Condensed"), CYAN_C, anchor="rs", emboss=0.4)

    cv.card(200, 182, 312, 220, r=10, body=PANEL2)
    cv.text(206, 189, "小时", cn_font(8.5), TXT3, anchor="lm")
    cv.text(206 + cv.tw("小时", cn_font(8.5)) + 2, 189.5, "// HRS", num_font(7.5), TXT3, anchor="lm")
    cv.text(306, 189, "TAP", num_font(6.5, "Bold"), TXT3, anchor="rm")
    cv.text(306, 212, "192966.01", num_font(17, "Bold Condensed"), PINK_C, anchor="rs", emboss=0.35)

    cv.line(8, 224, 312, 224, mix(SHADOW, (255, 255, 255), 0.35), 0.8)
    if speaking:
        for i, hh in enumerate((3, 7, 10, 6, 9, 4)):
            cv.rr(12 + i * 3.2, 232 - hh / 2, 12 + i * 3.2 + 1.8, 232 + hh / 2, 0.9, col)
        cv.text(40, 232, "语音播报中", cn_font(10), col, anchor="lm")
    else:
        cv.rr(12, 229, 18, 235, 3, MINT_C)
        cv.text(23, 232, "WiFi 已连接 · 206", cn_font(10), TXT2, anchor="lm")
    cv.text(312, 232, "TGT 2049·01·02", num_font(8, "SemiBold"), TXT3, anchor="rm")
    return cv.finish()


def render_wifi_port():
    W, H = 240, 320
    cv = Neu(W, H)
    cv.rr(11, 8, 16, 13, 2.5, TEAL_C)
    cv.text(22, 12, "NET//UPLINK", num_font(11, "Bold"), TXT, anchor="lm", emboss=0.35)
    cv.text(232, 12, "WiFi 配置", cn_font(10), TXT2, anchor="rm")
    cv.line(8, 24, 232, 24, mix(SHADOW, (255, 255, 255), 0.3), 0.8)

    rows = [("206", "ONLINE", True), ("opacity", "STANDBY", False)]
    y = 36
    for ssid, st, on in rows:
        cv.card(8, y, 232, y + 78, r=12, body=PANEL if on else PANEL2)
        cv.text(20, y + 22, ssid, num_font(24, "Bold SemiCondensed"),
                TXT if on else TXT2, anchor="lm", emboss=0.5 if on else 0)
        if on:
            cv.rr(180, y + 14, 222, y + 30, 4, MINT_C)
            cv.text(201, y + 22, st, num_font(8, "Bold"), (252, 253, 255), anchor="mm")
            for i, hh in enumerate((4, 7, 10, 13)):
                cv.rr(184 + i * 5, y + 60 - hh, 187.4 + i * 5, y + 60, 1, MINT_C)
        else:
            cv.text(222, y + 22, st, num_font(9, "Bold"), TXT3, anchor="rm")
        cv.text(20, y + 64, "密码 ******", cn_font(9), TXT3, anchor="lm")
        y += 88

    cv.text(20, 214, "状态", cn_font(10), TXT3, anchor="lm")
    cv.text(48, 214, "已连接 · 206", cn_font(11), MINT_C, anchor="lm", emboss=0.35)

    cv.card(8, 262, 232, 300, r=14)
    cv.text(120, 281, "返回主界面", cn_font(13), TXT, anchor="mm", emboss=0.4)
    cv.text(232, 314, "UPLINK v2", num_font(7, "SemiBold"), TXT3, anchor="rm")
    return cv.finish()


BOARD_BG = (24, 28, 36)
if __name__ == "__main__":
    outdir = sys.argv[1] if len(sys.argv) > 1 else r"C:\Users\Admin\AppData\Local\Temp"
    os.makedirs(outdir, exist_ok=True)
    p_morning = render_port("morning", False)
    p_speak = render_port("afternoon", True)
    p_rest = render_port("rest", False)
    p_wifi = render_wifi_port()
    l_morning = render_land("morning", False)
    l_speak = render_land("afternoon", True)
    for n, im in (("nm_port_morning", p_morning), ("nm_port_speaking", p_speak),
                  ("nm_port_rest", p_rest), ("nm_port_wifi", p_wifi),
                  ("nm_land_morning", l_morning), ("nm_land_speaking", l_speak)):
        im.save(os.path.join(outdir, n + ".png"))

    # 对比板：左竖版、右横版
    sc = 0.52
    pw, ph = int(960 * sc), int(1280 * sc)
    lw, lh = int(1280 * sc), int(960 * sc)
    pad, top = 34, 96
    bw = pad * 3 + pw + lw
    bh = top + max(ph, lh + 40) + 70
    board = Image.new("RGB", (bw, bh), BOARD_BG)
    d = ImageDraw.Draw(board)
    f_t = ImageFont.truetype(os.path.join(FDIR, "msyhbd.ttc"), 30)
    f_s = ImageFont.truetype(os.path.join(FDIR, "msyhbd.ttc"), 15)
    d.text((pad, 26), "NEUMORPHIC // 拟态风（第二主题）", font=f_t, fill=(244, 247, 252))
    d.text((pad + 2, 64), "与霓虹同几何 · 浅色凸凹质感 · 竖版 240×320 / 横版 320×240", font=f_s, fill=(150, 160, 182))
    board.paste(p_morning.resize((pw, ph), Image.LANCZOS), (pad, top))
    board.paste(l_morning.resize((lw, lh), Image.LANCZOS), (pad * 2 + pw, top))
    d.text((pad + pw // 2, top + ph + 24), "竖版 240×320", font=f_s, fill=(210, 218, 232), anchor="mm")
    d.text((pad * 2 + pw + lw // 2, top + lh + 24), "横版 320×240", font=f_s, fill=(210, 218, 232), anchor="mm")
    board.save(os.path.join(outdir, "nm_board.png"))

    # 双主题对比：霓虹 vs 拟态（竖版 + 横版）
    ref_p = os.path.join(os.path.dirname(os.path.abspath(__file__)), "design_preview", "v5")
    items = []
    try:
        items.append((Image.open(os.path.join(ref_p, "np_afternoon.png")), "霓虹 · 竖版"))
        items.append((p_morning, "拟态 · 竖版"))
        items.append((Image.open(os.path.join(ref_p, "land_b.png")), "霓虹 · 横版"))
        items.append((l_morning, "拟态 · 横版"))
    except Exception as e:
        print("ref missing", e)
    if len(items) == 4:
        sc2 = 0.40
        sw, shh = int(960 * sc2), int(1280 * sc2)
        lwid, lhei = int(1280 * sc2), int(960 * sc2)
        px0, pt = 28, 92
        cellw = max(sw, lwid) + 26
        bw2 = px0 * 2 + cellw * 4
        bh2 = pt + max(shh, lhei) + 56
        b2 = Image.new("RGB", (bw2, bh2), BOARD_BG)
        d2 = ImageDraw.Draw(b2)
        d2.text((px0, 24), "THEME A / THEME B —— 两套主题，BOOT 键循环切换", font=f_t, fill=(244, 247, 252))
        d2.text((px0 + 2, 62), "同一套信息几何，霓虹（深色赛博）与拟态（浅色凸凹）；每套都有横竖两版，共 4 屏", font=f_s, fill=(150, 160, 182))
        for i, (im, cap) in enumerate(items):
            im2 = im.resize((sw, shh) if im.size[0] < im.size[1] else (lwid, lhei), Image.LANCZOS)
            x = px0 + i * cellw + (cellw - im2.size[0]) // 2
            b2.paste(im2, (x, pt))
            d2.text((px0 + i * cellw + cellw // 2, pt + im2.size[1] + 22), cap, font=f_s,
                    fill=(212, 220, 234), anchor="mm")
        b2.save(os.path.join(outdir, "nm_vs_neon.png"))
        print("saved boards")
    print("saved", outdir)


