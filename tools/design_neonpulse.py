# -*- coding: utf-8 -*-
"""NEON PULSE —— 下班/退休倒计时固件 UI 重设计高保真 Mock（240x320 @4x 渲染）。
输出：主屏各状态 + WiFi 屏 + 展示板。仅设计稿，不参与固件编译。"""
import os, sys, math
from PIL import Image, ImageDraw, ImageFont, ImageFilter, ImageChops

S = 4                       # 超采样倍率：逻辑 240x320 → 960x1280
W, H = 240, 320
FDIR = r"C:\Windows\Fonts"

# ---------------- 调色板 ----------------
INK      = (5, 6, 13)
INK2     = (12, 8, 26)
PANEL    = (15, 15, 34)
PANEL2   = (11, 11, 26)
LINE     = (42, 46, 84)
LAV      = (198, 206, 240)
DIM      = (116, 126, 168)
DIMMER   = (62, 68, 100)
WHITE    = (240, 249, 255)
MAG      = (255, 46, 151)
PINK     = (255, 108, 205)
CYAN     = (34, 240, 255)
TEAL     = (26, 170, 186)
MINT     = (46, 255, 166)
LIME     = (158, 255, 70)
AMBER    = (255, 201, 64)
VIOLET   = (168, 138, 255)

def mix(c1, c2, t):
    return tuple(int(c1[i] + (c2[i] - c1[i]) * t) for i in range(3))

# ---------------- 字体 ----------------
_fc = {}
def num_font(px, var="Bold SemiCondensed"):
    k = ("n", px, var)
    if k not in _fc:
        f = ImageFont.truetype(os.path.join(FDIR, "bahnschrift.ttf"), int(round(px * S)))
        try:
            f.set_variation_by_name(var)
        except Exception:
            pass
        _fc[k] = f
    return _fc[k]

def cn_font(px, bold=True):
    k = ("c", px, bold)
    if k not in _fc:
        _fc[k] = ImageFont.truetype(os.path.join(FDIR, "msyhbd.ttc" if bold else "msyh.ttc"), int(round(px * S)))
    return _fc[k]

# ---------------- 画布 ----------------
class Canvas:
    def __init__(self):
        w, h = W * S, H * S
        # 背景：竖向渐变 + 轻微斜向辉光
        g = Image.new("RGB", (1, h))
        px = g.load()
        for y in range(h):
            t = y / (h - 1)
            c1 = mix((7, 8, 20), (13, 8, 30), min(1.0, t * 1.25))
            px[0, y] = c1
        self.img = g.resize((w, h), Image.BILINEAR)
        # 放射光斑（右上品红 / 左下青）
        rad = Image.new("RGB", (w, h), (0, 0, 0))
        rd = ImageDraw.Draw(rad)
        rd.ellipse((w * 0.55, -h * 0.15, w * 1.25, h * 0.42), fill=(70, 10, 48))
        rd.ellipse((-w * 0.35, h * 0.62, w * 0.45, h * 1.2), fill=(6, 46, 66))
        rad = rad.filter(ImageFilter.GaussianBlur(S * 26))
        self.img = ImageChops.screen(self.img, rad)
        self.d = ImageDraw.Draw(self.img)
        self.g_soft = Image.new("RGB", (w, h), (0, 0, 0))
        self.g_tight = Image.new("RGB", (w, h), (0, 0, 0))
        self.gs = ImageDraw.Draw(self.g_soft)
        self.gt = ImageDraw.Draw(self.g_tight)

    # ---- 基础形状（逻辑坐标） ----
    def _p(self, pts):
        return [(x * S, y * S) for x, y in pts]

    def poly(self, pts, fill=None, outline=None, width=1.0):
        pp = self._p(pts)
        if fill:
            self.d.polygon(pp, fill=fill)
        if outline:
            self.d.line(pp + [pp[0]], fill=outline, width=max(1, int(round(width * S))), joint="curve")

    def rect(self, x0, y0, x1, y1, fill=None, outline=None, width=1.0, r=0):
        box = (x0 * S, y0 * S, x1 * S - 1, y1 * S - 1)
        if fill:
            self.d.rectangle(box, fill=fill)
        if outline:
            self.d.rectangle(box, outline=outline, width=max(1, int(round(width * S))))

    def alpha_poly(self, pts, rgba):
        ov = Image.new("RGBA", self.img.size, (0, 0, 0, 0))
        ImageDraw.Draw(ov).polygon(self._p(pts), fill=rgba)
        self.img = Image.alpha_composite(self.img.convert("RGBA"), ov).convert("RGB")
        self.d = ImageDraw.Draw(self.img)

    def alpha_rect(self, x0, y0, x1, y1, rgba):
        self.alpha_poly([(x0, y0), (x1, y0), (x1, y1), (x0, y1)], rgba)

    def line(self, x0, y0, x1, y1, fill, width=1.0):
        self.d.line(self._p([(x0, y0), (x1, y1)]), fill=fill, width=max(1, int(round(width * S))))

    def glow_poly(self, pts, col, width=1.2, soft=False, gain=1.0):
        c = tuple(min(255, int(v * gain)) for v in col)
        tgt = self.gs if soft else self.gt
        pp = self._p(pts)
        tgt.line(pp + [pp[0]], fill=c, width=max(1, int(round(width * S))), joint="curve")

    def glow_rect(self, x0, y0, x1, y1, col, soft=False, gain=1.0):
        self.glow_poly([(x0, y0), (x1, y0), (x1, y1), (x0, y1)], col, 1.0, soft, gain)

    def glow_line(self, x0, y0, x1, y1, col, width=1.0, soft=False, gain=1.0):
        c = tuple(min(255, int(v * gain)) for v in col)
        tgt = self.gs if soft else self.gt
        tgt.line(self._p([(x0, y0), (x1, y1)]), fill=c, width=max(1, int(round(width * S))))

    def glow_dot(self, x, y, r, col, soft=False, gain=1.0):
        c = tuple(min(255, int(v * gain)) for v in col)
        tgt = self.gs if soft else self.gt
        tgt.ellipse(((x - r) * S, (y - r) * S, (x + r) * S, (y + r) * S), fill=c)

    # ---- 文本 ----
    def text(self, x, y, s, font, fill, anchor="lm", glow=None, chroma=0.0, soft=True, gwidth=0.0):
        if chroma:
            dx, dy = chroma, chroma * 0.55
            self.d.text(((x + dx) * S, (y + dy) * S), s, font=font, fill=mix(fill, CYAN, 0.65), anchor=anchor)
            self.d.text(((x - dx) * S, (y - dy) * S), s, font=font, fill=mix(fill, MAG, 0.65), anchor=anchor)
        self.d.text((x * S, y * S), s, font=font, fill=fill, anchor=anchor)
        if glow:
            tgt = self.gs if soft else self.gt
            tgt.text((x * S, y * S), s, font=font, fill=glow, anchor=anchor)

    def tw(self, s, font):
        return self.d.textlength(s, font=font) / S

    # ---- 收尾：辉光合成 + 扫描线 + 暗角 ----
    def finish(self):
        out = self.img.copy()
        for layer, rad, gain in ((self.g_soft, 2.6, 0.95), (self.g_tight, 0.75, 1.0)):
            b = layer.filter(ImageFilter.GaussianBlur(rad * S))
            if gain != 1.0:
                b = b.point(lambda v, g=gain: min(255, int(v * g)))
            out = ImageChops.screen(out, b)
        w, h = out.size
        # 扫描线（每 3 逻辑像素 1 行压暗）
        scan = Image.new("RGBA", (w, h), (0, 0, 0, 0))
        sd = ImageDraw.Draw(scan)
        for y in range(0, H, 3):
            sd.rectangle((0, y * S, w, y * S + S - 1), fill=(0, 0, 0, 30))
        out = Image.alpha_composite(out.convert("RGBA"), scan).convert("RGB")
        # 暗角
        vig = Image.new("L", (w, h), 0)
        vd = ImageDraw.Draw(vig)
        vd.rectangle((S * 2, S * 2, w - S * 2, h - S * 2), fill=255)
        vig = vig.filter(ImageFilter.GaussianBlur(S * 22))
        dark = Image.new("RGB", (w, h), (0, 0, 0))
        out = Image.composite(out, dark, vig.point(lambda v: 110 + v * 145 // 255))
        return out

# ---------------- 形状工具 ----------------
def chamfer_pts(x0, y0, x1, y1, c=8, corners="tr,bl"):
    corners = set(corners.split(","))
    pts = []
    # 顺时针，从左上开始
    if "tl" in corners:
        pts += [(x0, y0 + c), (x0 + c, y0)]
    else:
        pts += [(x0, y0)]
    if "tr" in corners:
        pts += [(x1 - c, y0), (x1, y0 + c)]
    else:
        pts += [(x1, y0)]
    if "br" in corners:
        pts += [(x1, y1 - c), (x1 - c, y1)]
    else:
        pts += [(x1, y1)]
    if "bl" in corners:
        pts += [(x0 + c, y1), (x0, y1 - c)]
    else:
        pts += [(x0, y1)]
    return pts

def brackets(cv, x0, y0, x1, y1, col, L=5, t=1.0, inset=0):
    x0 -= inset; y0 -= inset; x1 += inset; y1 += inset
    for pts in (((x0, y0), (x0 + L, y0)), ((x0, y0), (x0, y0 + L)),
                ((x1, y0), (x1 - L, y0)), ((x1, y0), (x1, y0 + L)),
                ((x0, y1), (x0, y1 - L)), ((x0, y1), (x0 + L, y1)),
                ((x1, y1), (x1 - L, y1)), ((x1, y1), (x1, y1 - L))):
        cv.line(pts[0][0], pts[0][1], pts[1][0], pts[1][1], col, t)

def caution_stripes(cv, x0, y0, x1, y1, step=6.0, col_a=MAG, col_b=(30, 10, 34)):
    """45° 警示斜纹带（带边界裁剪）"""
    band_h = y1 - y0
    ov = Image.new("RGBA", cv.img.size, (0, 0, 0, 0))
    od = ImageDraw.Draw(ov)
    od.rectangle((x0 * S, y0 * S, x1 * S, y1 * S), fill=col_b + (255,))
    k = -band_h
    idx = 0
    while k < (x1 - x0):
        ax, bx = x0 + k, x0 + k + step * 0.5
        pts = [(ax, y1), (bx, y1), (bx + band_h, y0), (ax + band_h, y0)]
        if idx % 2 == 0:
            od.polygon(cv._p(pts), fill=col_a + (235,))
        idx += 1
        k += step * 0.5
    # 用矩形蒙版裁剪
    mask = Image.new("L", cv.img.size, 0)
    ImageDraw.Draw(mask).rectangle((x0 * S, y0 * S, x1 * S, y1 * S), fill=255)
    cv.img = Image.composite(Image.alpha_composite(cv.img.convert("RGBA"), ov).convert("RGB"), cv.img, mask)
    cv.d = ImageDraw.Draw(cv.img)

# ---------------- 像素天气图标 ----------------
ICONS = {
    "cloud": [
        ".......#####....",
        "....#########...",
        "...###########..",
        "..#############.",
        ".###############",
        "################",
        "################",
        ".##############.",
    ],
    "sun": [
        ".....#.....",
        "..#..###..#",
        "...#.###.#.",
        "..#########",
        ".##..###..##",
        ".####.#.####",
        "..#########",
        "...#.###.#.",
        "..#..###..#",
        ".....#.....",
    ],
    "rain": [
        "....######....",
        "..############",
        ".##############",
        "################",
        "################",
        ".##############",
        "..#...#...#...",
        "...#...#...#..",
    ],
}

def sun_icon(cv, x, y, r, col, rays=8):
    """矢量太阳：实心圆 + 8 道光线（比像素图更清晰）"""
    for k in range(rays):
        a = k * (2 * math.pi / rays) + math.pi / rays * 0
        for seg in ((r + 2.6, r + 4.4),):
            x0 = x + math.cos(a) * (r + 2.2)
            y0 = y + math.sin(a) * (r + 2.2)
            x1 = x + math.cos(a) * (r + 5.6)
            y1 = y + math.sin(a) * (r + 5.6)
            cv.line(x0, y0, x1, y1, col, 1.5)
            cv.glow_rect(min(x0, x1) - 0.5, min(y0, y1) - 0.5,
                         max(x0, x1) + 0.5, max(y0, y1) + 0.5, col, soft=True, gain=0.45)
    cv.glow_dot(x, y, r, col, soft=False, gain=1.0)
    cv.glow_dot(x, y, r + 2.5, col, soft=True, gain=0.5)

def pix_icon(cv, name, x, y, col, px=2.0, glow=True, gain=0.8):
    rows = ICONS[name]
    for j, row in enumerate(rows):
        for i, ch in enumerate(row):
            if ch == "#":
                cv.rect(x + i * px, y + j * px, x + (i + 1) * px, y + (j + 1) * px, fill=col)
                if glow:
                    cv.glow_rect(x + i * px, y + j * px, x + (i + 1) * px, y + (j + 1) * px, col,
                                 soft=False, gain=gain)

# ---------------- 主界面 ----------------
def render_main(state="morning"):
    cv = Canvas()

    CFG = {
        "morning":   dict(cn="上午班", en="MORNING SHIFT", col=MINT,   timer="02:14:30.28",
                          sub=[("距下午下班", cn_font(12), LAV), (" 07:14:30", num_font(17), MINT)],
                          ns=10 * 3600 + 15 * 60 + 30, idx="01/03", speaking=False, icon="cloud"),
        "lunch":     dict(cn="午休", en="LUNCH BREAK", col=MAG, timer="00:44:50.51",
                          sub=[("距下午下班", cn_font(12), LAV), (" 04:44:50", num_font(17), MAG)],
                          ns=12 * 3600 + 45 * 60 + 10, idx="02/03", speaking=False, icon="cloud"),
        "afternoon": dict(cn="下午班", en="AFTERNOON SHIFT", col=CYAN, timer="02:10:00.07",
                          sub=[("距下午下班", cn_font(12), LAV), (" 02:10:00", num_font(17), CYAN)],
                          ns=15 * 3600 + 20 * 60, idx="03/03", speaking=True, icon="cloud"),
        "prework":   dict(cn="上班前", en="PRE-SHIFT", col=VIOLET, timer="00:40:00.93",
                          sub=[("距中午下班", cn_font(12), LAV), (" 04:40:00", num_font(17), VIOLET)],
                          ns=7 * 3600 + 50 * 60, idx="00/03", speaking=False, icon="cloud"),
        "rest":      dict(cn="休息日", en="REST DAY", col=AMBER, timer="56:30:12.34",
                          sub=[("今日休息，好好放松", cn_font(12), AMBER)],
                          ns=None, idx="--/--", speaking=False, icon="cloud"),
    }
    c = CFG[state]
    col = c["col"]

    # ===== 顶栏：品牌行 + 时钟行（时钟带百分位，与倒计时同款字体）=====
    for i in range(W):
        t = i / (W - 1)
        cc = mix(MAG, CYAN, t * 2) if t < 0.5 else mix(CYAN, MAG, (t - 0.5) * 2)
        cv.rect(i, 0, i + 1, 2, fill=cc)
    cv.poly([(13.5, 7.5), (18, 12), (13.5, 16.5), (9, 12)], fill=MAG)
    cv.glow_poly([(13.5, 7.5), (18, 12), (13.5, 16.5), (9, 12)], MAG, 1.2, gain=0.9)
    f_brand = cn_font(11)
    cv.text(22, 12, "尊贵的", f_brand, LAV, anchor="lm")
    cv.text(22 + cv.tw("尊贵的", f_brand), 12, "谢先生", f_brand, WHITE, anchor="lm",
            glow=mix(MAG, WHITE, 0.2))
    cv.text(232, 12, "12·25 FRI", num_font(9, "SemiBold"), LAV, anchor="rm")

    # 当前时间：27px + 百分位，同风格切角表框
    clk_f = num_font(27, "Bold SemiCondensed")
    clk_s = "16:35:52.47"
    cbox = chamfer_pts(8, 18, 232, 56, c=10, corners="tr,bl")
    cv.poly(cbox, fill=PANEL2)
    cv.poly(cbox, outline=mix(CYAN, INK, 0.3), width=1.0)
    cv.glow_poly(cbox, CYAN, 1.0, soft=True, gain=0.45)
    cv.text(112, 37, clk_s, clk_f, mix(CYAN, WHITE, 0.6), anchor="mm",
            glow=mix(CYAN, WHITE, 0.45), chroma=1.0)
    # 信号柱（表框内右侧）
    for i, hh in enumerate((3, 5, 7, 9)):
        cv.rect(203 + i * 3.2, 50 - hh, 203 + i * 3.2 + 2.1, 50,
                fill=col if i < 3 else mix(col, DIMMER, 0.55))
    cv.glow_rect(203, 41, 216, 50, col, soft=True, gain=0.4)
    cv.rect(8, 58, 232, 59, fill=LINE)
    cv.rect(8, 58, 34, 59, fill=MAG)

    # ===== 天气带：今日（大温度 + 天气）/ 明日（同高，窄）=====
    ta = chamfer_pts(8, 64, 176, 132, c=10, corners="tr,bl")
    cv.poly(ta, fill=PANEL)
    cv.poly(ta, outline=(30, 120, 140), width=1.0)
    cv.glow_poly(ta, CYAN, 1.0, soft=True, gain=0.55)
    cv.glow_poly(ta, CYAN, 0.7, soft=False, gain=0.35)
    cv.text(16, 73, "今日·南沙", cn_font(11), LAV, anchor="lm")
    tf_t = num_font(46, "Bold SemiCondensed")
    cv.text(15, 78, "14", tf_t, WHITE, anchor="lt",
            glow=mix(CYAN, WHITE, 0.4), chroma=1.4)
    cv.text(15 + cv.tw("14", tf_t) - 1, 83, "°", num_font(23, "Bold SemiCondensed"),
            mix(CYAN, WHITE, 0.5), anchor="lt", glow=mix(CYAN, WHITE, 0.3), soft=True)
    cv.text(104, 73, "NOW", num_font(7.5, "SemiBold"), TEAL, anchor="lm")
    sun_icon(cv, 140, 92, 9, CYAN) if c["icon"] == "sun" else pix_icon(cv, c["icon"], 124, 84, CYAN, px=2.0, gain=0.62)
    cv.text(140, 120, "阴", cn_font(11), mix(CYAN, WHITE, 0.25), anchor="mm")

    tb = chamfer_pts(180, 64, 232, 132, c=8, corners="tl,br")
    cv.poly(tb, fill=PANEL2)
    cv.poly(tb, outline=(64, 62, 130), width=1.0)
    cv.glow_poly(tb, VIOLET, 0.9, soft=True, gain=0.3)
    cv.text(186, 73, "明日", cn_font(9.5), LAV, anchor="lm")
    cv.text(186, 84, "7~15°", num_font(13, "Bold SemiCondensed"), mix(VIOLET, WHITE, 0.55),
            anchor="lt", glow=mix(VIOLET, MAG, 0.35), soft=True)
    pix_icon(cv, "cloud", 204, 104, VIOLET, px=1.1, gain=0.5)
    cv.text(186, 108, "阴", cn_font(9.5), LAV, anchor="lm")

    # ===== 上班倒计时（逻辑不变）=====
    core = chamfer_pts(8, 136, 232, 212, c=12, corners="tr,bl")
    cv.poly(core, fill=PANEL2)
    cv.poly(core, outline=col, width=1.2)
    cv.glow_poly(core, col, 1.3, soft=True, gain=0.8)
    cv.glow_poly(core, col, 0.8, soft=False, gain=0.6)
    brackets(cv, 15, 141, 225, 207, (90, 230, 245) if col != CYAN else (150, 250, 255), L=5, t=0.8)
    cv.glow_dot(120, 172, 44, tuple(int(v * 0.13) for v in col), soft=True)

    chip_txt = c["cn"]
    chip_f = cn_font(11)
    cw = cv.tw(chip_txt, chip_f) + 14
    chip = [(16 + 4, 139), (16 + cw + 4, 139), (16 + cw, 153), (16, 153)]
    cv.poly(chip, fill=col)
    cv.glow_poly(chip, col, 1.0, soft=True, gain=0.7)
    cv.text(16 + cw / 2 + 2, 146, chip_txt, chip_f, INK, anchor="mm")
    cv.text(16 + cw + 9, 146.5, c["en"], num_font(8, "Bold"), mix(col, WHITE, 0.15), anchor="lm")
    cv.text(224, 146.5, c["idx"], num_font(9, "SemiBold"), DIM, anchor="rm")

    rest = (state == "rest")
    cv.text(120, 171, c["timer"], num_font(31, "Bold SemiCondensed"),
            (150, 160, 190) if rest else WHITE, anchor="mm",
            glow=mix(col, WHITE, 0.25), chroma=0.8 if rest else 1.3)

    # 能量条（18 格半小时）
    x_start = 16
    segs = [(x_start, 89, 8), (x_start + 89 + 4, 22, 2), (x_start + 89 + 4 + 22 + 4, 89, 8)]
    segcols = [MINT, MAG, CYAN]
    am_in, am_out, pm_in, pm_out = 8 * 3600 + 1800, 12 * 3600 + 1800, 13 * 3600 + 1800, 17 * 3600 + 1800
    ns = c["ns"]
    by = 200
    bh = 8
    for si, (sx, sw, n) in enumerate(segs):
        cw_ = (sw - (n - 1)) / n
        for k in range(n):
            cx0 = sx + k * (cw_ + 1)
            cx1 = cx0 + cw_
            scol = segcols[si]
            if si == 0:
                t0 = am_in + k * 1800; t1 = t0 + 1800
            elif si == 1:
                t0 = am_out + k * 1800; t1 = t0 + 1800
            else:
                t0 = pm_in + k * 1800; t1 = t0 + 1800
            frac = 0.0
            if ns is not None:
                if ns >= t1: frac = 1.0
                elif ns > t0: frac = (ns - t0) / 1800.0
            if frac <= 0:
                cv.poly([(cx0, by), (cx1, by), (cx1, by + bh), (cx0, by + bh)],
                        fill=mix(PANEL2, scol, 0.17), outline=mix(PANEL2, scol, 0.34), width=0.7)
            else:
                fw = cw_ * frac
                cv.rect(cx0, by, cx0 + fw, by + bh, fill=scol)
                cv.rect(cx0, by, cx0 + fw, by + 2, fill=mix(scol, WHITE, 0.55))
                cv.rect(cx0, by, cx0 + fw, by + bh, fill=None, outline=mix(scol, WHITE, 0.2), width=0.5)
                cv.glow_rect(cx0, by, cx0 + fw, by + bh, scol, soft=True, gain=0.55)
                if frac < 1.0:
                    hx = cx0 + fw
                    cv.rect(hx - 1.2, by - 3, hx + 1.6, by + bh + 3, fill=WHITE)
                    cv.glow_dot(hx, by + bh / 2, 4.2, WHITE, soft=False, gain=1.0)
                    cv.glow_dot(hx, by + bh / 2, 8, scol, soft=True, gain=0.9)

    # 副倒计时（居中混排）
    parts = c["sub"]
    total = sum(cv.tw(s, f) for s, f, _ in parts)
    px_ = 120 - total / 2
    for s, f, cc in parts:
        cv.text(px_, 193, s, f, cc, anchor="lm", glow=mix(cc, col, 0.5) if cc != LAV else None,
                soft=True)
        px_ += cv.tw(s, f)

    # ===== 退休区：年 / 天 / 小时 三块（各自可点，点哪个报哪个）=====
    # 天（主块）
    da = chamfer_pts(8, 216, 140, 292, c=10, corners="tr,bl")
    cv.poly(da, fill=PANEL2)
    cv.poly(da, outline=mix(LIME, INK, 0.55), width=1.0)
    cv.glow_poly(da, LIME, 0.9, soft=True, gain=0.4)
    caution_stripes(cv, 8, 216, 15, 292, step=7.0)
    cv.text(20, 224, "距退休", cn_font(10), LAV, anchor="lm")
    cv.text(52, 224.5, "天 // DAYS", cn_font(8), DIM, anchor="lm")
    cv.text(132, 224, "TAP", num_font(7, "Bold"), DIM, anchor="rm")
    cv.text(18, 278, "8040.27", num_font(31, "Bold Condensed"), LIME, anchor="ls",
            glow=LIME, chroma=1.2)

    # 年（小块）
    ya = chamfer_pts(144, 216, 232, 252, c=7, corners="tl,br")
    cv.poly(ya, fill=PANEL2)
    cv.poly(ya, outline=mix(CYAN, INK, 0.6), width=1.0)
    cv.glow_poly(ya, CYAN, 0.8, soft=True, gain=0.3)
    cv.text(150, 223, "年 // YRS", cn_font(7.5), DIM, anchor="lm")
    cv.text(228, 223, "TAP", num_font(6.5, "Bold"), DIM, anchor="rm")
    cv.text(228, 248, "21.98", num_font(20, "Bold Condensed"), CYAN, anchor="rs",
            glow=mix(CYAN, WHITE, 0.3), chroma=0.7)

    # 小时（小块）
    ha = chamfer_pts(144, 256, 232, 292, c=7, corners="tl,br")
    cv.poly(ha, fill=PANEL2)
    cv.poly(ha, outline=mix(PINK, INK, 0.6), width=1.0)
    cv.glow_poly(ha, PINK, 0.8, soft=True, gain=0.3)
    cv.text(150, 263, "小时 // HRS", cn_font(7.5), DIM, anchor="lm")
    cv.text(228, 263, "TAP", num_font(6.5, "Bold"), DIM, anchor="rm")
    cv.text(228, 288, "192966.01", num_font(16, "Bold Condensed"), mix(PINK, WHITE, 0.2), anchor="rs",
            glow=mix(PINK, MAG, 0.4), chroma=0.7)

    # ===== 底部状态栏 =====
    cv.rect(8, 296, 232, 297, fill=LINE)
    if c["speaking"]:
        for i, hh in enumerate((3, 7, 10, 6, 9, 4)):
            cv.rect(12 + i * 3.2, 309 - hh / 2, 12 + i * 3.2 + 1.8, 309 + hh / 2, fill=col)
        cv.glow_rect(12, 303, 34, 315, col, soft=True, gain=0.5)
        cv.text(40, 309, "语音播报中", cn_font(10.5), col, anchor="lm")
    else:
        cv.glow_dot(15, 309, 2.2, MINT, soft=False, gain=0.8)
        cv.glow_dot(15, 309, 4.2, MINT, soft=True, gain=0.55)
        cv.rect(14.2, 308.2, 15.8, 309.8, fill=(235, 255, 245))
        cv.text(22, 309, "WiFi 已连接", cn_font(10.5), LAV, anchor="lm")
    cv.text(232, 309, "TGT 2049·01·02", num_font(8, "SemiBold"), DIM, anchor="rm")
    return cv.finish()

# ---------------- WiFi 屏 ----------------
def render_wifi():
    cv = Canvas()
    for i in range(W):
        t = i / (W - 1)
        cc = mix(MAG, CYAN, t) if t < 0.5 else mix(CYAN, MAG, (t - 0.5) * 2)
        cv.rect(i, 0, i + 1, 2, fill=cc)
    cv.poly([(13.5, 8), (18, 12.5), (13.5, 17), (9, 12.5)], fill=CYAN)
    cv.glow_poly([(13.5, 8), (18, 12.5), (13.5, 17), (9, 12.5)], CYAN, 1.2, gain=0.8)
    cv.text(22, 13, "NET//UPLINK", num_font(11, "Bold"), WHITE, anchor="lm", glow=mix(CYAN, WHITE, 0.2))
    cv.text(232, 13, "WiFi 配置", cn_font(10.5), LAV, anchor="rm")
    cv.rect(8, 24, 232, 25, fill=LINE)
    cv.rect(8, 24, 30, 25, fill=CYAN)

    # 端口列表
    rows = [("01", "206", "ONLINE", True), ("02", "opacity", "STANDBY", False)]
    y = 40
    for idx, ssid, st, on in rows:
        colr = MINT if on else VIOLET
        p = chamfer_pts(8, y, 232, y + 78, c=10, corners="tr,bl" if on else "tl,br")
        cv.poly(p, fill=PANEL if on else PANEL2)
        cv.poly(p, outline=colr if on else LINE, width=1.1 if on else 0.9)
        cv.glow_poly(p, colr, 1.1, soft=True, gain=0.7 if on else 0.3)
        brackets(cv, 14, y + 6, 226, y + 72, mix(colr, WHITE, 0.2) if on else DIMMER, L=4, t=0.7)
        cv.text(20, y + 20, idx, num_font(10, "Bold"), colr if on else DIM, anchor="lm")
        cv.text(36, y + 24, "SSID", num_font(8.5, "SemiBold"), DIM, anchor="lm")
        cv.text(36, y + 46, ssid, num_font(27, "Bold SemiCondensed"), WHITE if on else LAV, anchor="lm",
                glow=mix(colr, WHITE, 0.3) if on else None, chroma=0.9 if on else 0)
        # 右侧状态
        if on:
            chip = [(160, y + 14), (222, y + 14), (218, y + 29), (156, y + 29)]
            cv.poly(chip, fill=MINT)
            cv.glow_poly(chip, MINT, 1.0, soft=True, gain=0.6)
            cv.text(189, y + 21.5, st, num_font(8.5, "Bold"), INK, anchor="mm")
            for i, hh in enumerate((4, 7, 10, 13)):
                cv.rect(164 + i * 5, y + 60 - hh, 164 + i * 5 + 3.4, y + 60, fill=MINT if i < 4 else DIMMER)
        else:
            cv.text(222, y + 46, st, num_font(11, "Bold"), DIM, anchor="rm")
        cv.text(20, y + 64, "密码 ******", cn_font(9.5), DIM, anchor="lm")
        y += 88

    # 状态行
    cv.text(20, 216, "状态", cn_font(9.5), DIM, anchor="lm")
    cv.text(52, 216, "已连接 · 206", cn_font(11), MINT, anchor="lm", glow=mix(MINT, WHITE, 0.3))
    # 装饰警示条纹带
    caution_stripes(cv, 8, 240, 232, 250, step=10.0, col_a=mix(MAG, INK, 0.25), col_b=mix(CYAN, INK, 0.75))

    # 返回按钮
    btn = [(8, 264), (232, 264), (222, 308), (18, 308)]
    cv.poly(btn, fill=PANEL2)
    cv.poly(btn, outline=CYAN, width=1.1)
    cv.glow_poly(btn, CYAN, 1.1, soft=True, gain=0.55)
    tri = [(54, 280), (54, 292), (64, 286)]
    cv.poly(tri, fill=CYAN)
    cv.glow_poly(tri, CYAN, 0.8, soft=True, gain=0.5)
    cv.text(128, 286, "返回主界面", cn_font(13), WHITE, anchor="mm", glow=mix(CYAN, WHITE, 0.35))

    cv.text(232, 316, "UPLINK v2 // SECURE", num_font(7, "SemiBold"), DIM, anchor="rm")
    return cv.finish()

# ---------------- 展示板 ----------------
BOARD_BG = (9, 9, 16)
def board_title(d, x, y, title, sub):
    d.text((x, y), title, font=ImageFont.truetype(os.path.join(FDIR, "msyhbd.ttc"), 30), fill=(240, 246, 255))
    d.text((x + 2, y + 42), sub, font=ImageFont.truetype(os.path.join(FDIR, "msyhbd.ttc"), 15), fill=(140, 150, 190))

if __name__ == "__main__":
    outdir = sys.argv[1] if len(sys.argv) > 1 else r"C:\Users\Admin\AppData\Local\Temp"
    os.makedirs(outdir, exist_ok=True)
    screens = {}
    for st in ("morning", "lunch", "afternoon", "prework", "rest"):
        screens[st] = render_main(st)
        screens[st].save(os.path.join(outdir, f"np_{st}.png"))
    screens["wifi"] = render_wifi()
    screens["wifi"].save(os.path.join(outdir, "np_wifi.png"))

    # 展示板 1：主屏四状态
    sc = 0.72
    tw_, th_ = int(960 * sc), int(1280 * sc)
    items = [("morning", "MORNING · 上午班"), ("lunch", "LUNCH · 午休"), ("afternoon", "AFTERNOON · 下午班 · 语音播报中"), ("rest", "REST DAY · 休息日")]
    pad, top = 30, 120
    bw = pad + len(items) * (tw_ + pad)
    bh = top + th_ + 86
    board = Image.new("RGB", (bw, bh), BOARD_BG)
    d = ImageDraw.Draw(board)
    board_title(d, pad + 4, 30, "NEON PULSE // 霓虹脉冲", "下班 / 退休倒计时 · 主屏四状态高保真设计稿（240×320 三倍放大）")
    for i, (k, cap) in enumerate(items):
        x = pad + i * (tw_ + pad)
        im = screens[k].resize((tw_, th_), Image.LANCZOS)
        board.paste(im, (x, top))
        d.rectangle((x - 1, top - 1, x + tw_, top + th_), outline=(50, 52, 86))
        d.text((x + tw_ // 2, top + th_ + 26), cap, font=ImageFont.truetype(os.path.join(FDIR, "msyhbd.ttc"), 18), fill=(200, 208, 240), anchor="mm")
    p1 = os.path.join(outdir, "np_board_states.png")
    board.save(p1)

    # 展示板 2：上班前 / 播报中 / WiFi 屏
    items2 = [("prework", "PRE-SHIFT · 上班前"), ("afternoon", "SPEAKING · 播报中高亮"), ("wifi", "NET://UPLINK · WiFi 屏")]
    bw2 = pad + len(items2) * (tw_ + pad)
    board2 = Image.new("RGB", (bw2, bh), BOARD_BG)
    d2 = ImageDraw.Draw(board2)
    board_title(d2, pad + 4, 30, "NEON PULSE // 交互与次屏", "上班前 / 语音播报中（声波柱 + 边框高亮）/ WiFi 配置屏")
    for i, (k, cap) in enumerate(items2):
        x = pad + i * (tw_ + pad)
        im = screens[k].resize((tw_, th_), Image.LANCZOS)
        board2.paste(im, (x, top))
        d2.rectangle((x - 1, top - 1, x + tw_, top + th_), outline=(50, 52, 86))
        d2.text((x + tw_ // 2, top + th_ + 26), cap, font=ImageFont.truetype(os.path.join(FDIR, "msyhbd.ttc"), 18), fill=(200, 208, 240), anchor="mm")
    p2 = os.path.join(outdir, "np_board_extra.png")
    board2.save(p2)
    print("saved", p1, p2)

