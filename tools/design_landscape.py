# -*- coding: utf-8 -*-
"""NEON PULSE 横版（320x240）设计稿：把竖屏界面统一改成横向驾驶舱布局。
沿用 design_neonpulse.py 的调色板/切角面板/辉光/像素图标等视觉语言，只重排版式。
输出：land_a.png（双栏驾驶舱）、land_b.png（横向三带）、land_board.png（对照展示板）。
仅设计稿，不参与固件编译。
"""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import design_neonpulse as np
from PIL import Image, ImageDraw, ImageFont

# 画布逻辑尺寸改为横向 320x240（超采样仍为 4x → 1280x960）
np.W, np.H = 320, 240
S = np.S

INK, INK2, PANEL, PANEL2 = np.INK, np.INK2, np.PANEL, np.PANEL2
LINE, LAV, DIM, DIMMER, WHITE = np.LINE, np.LAV, np.DIM, np.DIMMER, np.WHITE
MAG, PINK, CYAN, TEAL, MINT, LIME, AMBER, VIOLET = (
    np.MAG, np.PINK, np.CYAN, np.TEAL, np.MINT, np.LIME, np.AMBER, np.VIOLET)
mix = np.mix
chamfer_pts = np.chamfer_pts
brackets = np.brackets
caution_stripes = np.caution_stripes
pix_icon = np.pix_icon
sun_icon = np.sun_icon

num_font = np.num_font
cn_font = np.cn_font

# ---------------- 公共：顶栏 ----------------
def top_bar(cv, col=MINT, clock="16:35:52.47", date="12·28 MON", brand="尊贵的谢先生"):
    W = np.W
    for i in range(W):
        t = i / (W - 1)
        cc = mix(MAG, CYAN, t * 2) if t < 0.5 else mix(CYAN, MAG, (t - 0.5) * 2)
        cv.rect(i, 0, i + 1, 2, fill=cc)
    cv.poly([(13.5, 7), (18, 11.5), (13.5, 16), (9, 11.5)], fill=MAG)
    cv.glow_poly([(13.5, 7), (18, 11.5), (13.5, 16), (9, 11.5)], MAG, 1.1, gain=0.9)
    f = cn_font(11)
    a, b = "尊贵的", "谢先生"
    cv.text(22, 12, a, f, LAV, anchor="lm")
    cv.text(22 + cv.tw(a, f), 12, b, f, WHITE, anchor="lm", glow=mix(MAG, WHITE, 0.2))
    # 当前时间：24px + 百分位，同风格切角表框
    clock_f = num_font(24, "Bold SemiCondensed")
    cbox = chamfer_pts(100, 4, 258, 32, c=7, corners="tr,bl")
    cv.poly(cbox, fill=PANEL2)
    cv.poly(cbox, outline=mix(CYAN, INK, 0.3), width=1.0)
    cv.glow_poly(cbox, CYAN, 1.0, soft=True, gain=0.45)
    cv.text(176, 18, clock, clock_f, mix(CYAN, WHITE, 0.6), anchor="mm",
            glow=mix(CYAN, WHITE, 0.45), chroma=1.0)
    cv.text(np.W - 8, 12, date, num_font(9, "SemiBold"), LAV, anchor="rm")
    cv.rect(8, 34, np.W - 8, 35, fill=LINE)
    cv.rect(8, 34, 34, 35, fill=MAG)

# ---------------- 公共：能量条（8/2/8 格，半小时一格） ----------------
def energy_bar(cv, x0, x1, by, bh, ns, cols=(MINT, MAG, CYAN), head=True):
    am_in, am_out, pm_in, pm_out = 8 * 3600 + 1800, 12 * 3600 + 1800, 13 * 3600 + 1800, 17 * 3600 + 1800
    gap = 4.0
    seg_ns = (8, 2, 8)
    total_units = sum(seg_ns)
    inner = (x1 - x0) - gap * 2
    cw = (inner - (total_units - 1)) / total_units
    x = x0
    for si, n in enumerate(seg_ns):
        scol = cols[si]
        for k in range(n):
            cx0, cx1 = x, x + cw
            if si == 0:
                t0 = am_in + k * 1800
            elif si == 1:
                t0 = am_out + k * 1800
            else:
                t0 = pm_in + k * 1800
            t1 = t0 + 1800
            frac = 0.0
            if ns is not None:
                if ns >= t1: frac = 1.0
                elif ns > t0: frac = (ns - t0) / 1800.0
            if frac <= 0:
                cv.poly([(cx0, by), (cx1, by), (cx1, by + bh), (cx0, by + bh)],
                        fill=mix(PANEL2, scol, 0.17), outline=mix(PANEL2, scol, 0.34), width=0.7)
            else:
                fw = cw * frac
                cv.rect(cx0, by, cx0 + fw, by + bh, fill=scol)
                cv.rect(cx0, by, cx0 + fw, by + 2, fill=mix(scol, WHITE, 0.55))
                cv.glow_rect(cx0, by, cx0 + fw, by + bh, scol, soft=True, gain=0.5)
                cv.glow_rect(cx0, by, cx0 + fw, by + bh, scol, soft=False, gain=0.3)
                if frac < 1.0 and head:
                    hx = cx0 + fw
                    cv.rect(hx - 1.0, by - 2.5, hx + 1.4, by + bh + 2.5, fill=WHITE)
                    cv.glow_dot(hx, by + bh / 2, 4.2, WHITE, soft=False, gain=1.0)
                    cv.glow_dot(hx, by + bh / 2, 8, scol, soft=True, gain=0.9)
            x = cx1 + 1
        x += gap

def time_marks(cv, xs, by):
    # xs: [(x, "l"/"r", "08:30"), ...]
    for lx, anchor_, s in xs:
        cv.rect(lx - 0.4, by, lx + 0.4, by + 2.4, fill=DIM)
        cv.text(lx, by + 3, s, num_font(8, "SemiBold"), DIM, anchor=("lt" if anchor_ == "l" else "rt"))

# ---------------- 方案 A：双栏驾驶舱 ----------------
def render_a():
    cv = np.Canvas()
    col = MINT
    top_bar(cv, col)

    # ===== 左栏：今日 / 明日 =====
    ta = chamfer_pts(8, 28, 104, 122, c=9, corners="tr,bl")
    cv.poly(ta, fill=PANEL)
    cv.poly(ta, outline=(30, 120, 140), width=1.0)
    cv.glow_poly(ta, CYAN, 1.0, soft=True, gain=0.55)
    cv.text(14, 37, "今日·南沙", cn_font(10.5), LAV, anchor="lm")
    cv.text(13, 47, "10°", num_font(32, "Bold SemiCondensed"), WHITE, anchor="lt",
            glow=mix(CYAN, WHITE, 0.35), chroma=1.2)
    pix_icon(cv, "sun", 68, 49, CYAN, px=1.7, gain=0.6)
    cv.text(76, 96, "晴", cn_font(10.5), mix(CYAN, WHITE, 0.25), anchor="mm")
    cv.text(14, 110, "NOW", num_font(7.5, "SemiBold"), TEAL, anchor="lm")

    tb = chamfer_pts(8, 126, 104, 198, c=9, corners="tl,br")
    cv.poly(tb, fill=PANEL2)
    cv.poly(tb, outline=(64, 62, 130), width=1.0)
    cv.glow_poly(tb, VIOLET, 0.9, soft=True, gain=0.35)
    cv.text(14, 135, "明日", cn_font(10.5), LAV, anchor="lm")
    cv.text(13, 148, "15~19°", num_font(17, "Bold SemiCondensed"), mix(VIOLET, WHITE, 0.55),
            anchor="lt", glow=mix(VIOLET, MAG, 0.35))
    pix_icon(cv, "cloud", 60, 154, VIOLET, px=1.6, gain=0.55)
    cv.text(14, 186, "多云", cn_font(10.5), LAV, anchor="lm")

    # ===== 右栏：PULSE CORE =====
    core = chamfer_pts(108, 28, 312, 150, c=11, corners="tr,bl")
    cv.poly(core, fill=PANEL2)
    cv.poly(core, outline=col, width=1.2)
    cv.glow_poly(core, col, 1.2, soft=True, gain=0.8)
    cv.glow_poly(core, col, 0.7, soft=False, gain=0.55)
    brackets(cv, 114, 33, 306, 145, mix(col, WHITE, 0.35), L=5, t=0.8)
    cv.glow_dot(210, 92, 46, tuple(int(v * 0.13) for v in col), soft=True)

    chip_f = cn_font(11)
    chip_txt = "上午班"
    cw = cv.tw(chip_txt, chip_f) + 16
    chip = [(114, 33), (114 + cw + 4, 33), (114 + cw, 47), (110, 47)]
    cv.poly(chip, fill=col)
    cv.glow_poly(chip, col, 1.0, soft=True, gain=0.7)
    cv.text(110 + cw / 2 + 4, 40, chip_txt, chip_f, INK, anchor="mm")
    cv.text(110 + cw + 14, 40.5, "MORNING SHIFT", num_font(8.5, "Bold"), mix(col, WHITE, 0.15), anchor="lm")
    cv.text(306, 40.5, "01/03", num_font(9, "SemiBold"), DIM, anchor="rm")

    cv.text(210, 78, "02:38:48", num_font(38, "Bold SemiCondensed"), WHITE, anchor="mm",
            glow=mix(col, WHITE, 0.25), chroma=1.6)
    sub = [("距下午下班 ", cn_font(10), LAV), ("07:38:48", num_font(12, "SemiBold"), MINT)]
    tot = sum(cv.tw(s, f) for s, f, _ in sub)
    sx = 210 - tot / 2
    for s, f, cc in sub:
        cv.text(sx, 104, s, f, cc, anchor="lm")
        sx += cv.tw(s, f)

    energy_bar(cv, 116, 304, 118, 10, 9 * 3600 + 51 * 60 + 12)
    time_marks(cv, ((116, "l", "08:30"), (201, "r", "12:30"), (219, "l", "13:30"), (304, "r", "17:30")), 131)

    # ===== 退役条幅 =====
    rb = chamfer_pts(108, 154, 312, 206, c=10, corners="bl,tr")
    cv.poly(rb, fill=PANEL2)
    cv.poly(rb, outline=(70, 70, 120), width=0.9)
    caution_stripes(cv, 112, 158, 121, 202, step=7.0)
    cv.text(126, 163, "距退休", cn_font(10.5), LAV, anchor="lm")
    cv.text(163, 163.5, "// DAYS", num_font(8.5, "SemiBold"), DIM, anchor="lm")
    cv.text(126, 199, "8040", num_font(31, "Bold Condensed"), LIME, anchor="ls",
            glow=LIME, chroma=1.3)
    cv.line(206, 158, 200, 202, LINE, 1.0)
    cv.line(206.7, 158, 200.7, 202, mix(VIOLET, WHITE, 0.25), 0.5)
    cv.text(306, 163, "小时 // HRS", cn_font(9.5), DIM, anchor="rm")
    cv.text(306, 194, "192974", num_font(21, "Bold Condensed"), PINK, anchor="rs",
            glow=mix(PINK, MAG, 0.4), chroma=0.8)
    cv.text(306, 202, "22.0 YEARS LEFT", num_font(7.5, "SemiBold"), DIM, anchor="rm")

    # ===== 底部状态栏 =====
    cv.rect(8, 210, 312, 211, fill=LINE)
    cv.glow_dot(15, 224, 2.0, MINT, soft=False, gain=0.8)
    cv.glow_dot(15, 224, 4.0, MINT, soft=True, gain=0.55)
    cv.text(22, 224, "WiFi 已连接", cn_font(10.5), LAV, anchor="lm")
    cv.text(306, 224, "TGT 2049·01·02", num_font(8, "SemiBold"), DIM, anchor="rm")
    return cv.finish()


# ---------------- 方案 B：横向三带 ----------------
def render_b():
    cv = np.Canvas()
    col = MINT
    top_bar(cv, col)

    # 带 1：今日（宽、大温度）+ 明日（同高、窄、小字）
    ta = chamfer_pts(8, 38, 204, 104, c=9, corners="tr,bl")
    cv.poly(ta, fill=PANEL)
    cv.poly(ta, outline=(30, 120, 140), width=1.0)
    cv.glow_poly(ta, CYAN, 1.0, soft=True, gain=0.55)
    cv.text(14, 47, "今日·南沙", cn_font(10.5), LAV, anchor="lm")
    cv.text(96, 47, "NOW", num_font(7, "SemiBold"), TEAL, anchor="lm")
    tf_t = num_font(50, "Bold SemiCondensed")
    cv.text(13, 52, "10", tf_t, WHITE, anchor="lt",
            glow=mix(CYAN, WHITE, 0.35), chroma=1.3)
    cv.text(13 + cv.tw("10", tf_t) - 1, 57, "°", num_font(24, "Bold SemiCondensed"),
            mix(CYAN, WHITE, 0.5), anchor="lt", glow=mix(CYAN, WHITE, 0.3), soft=True)
    sun_icon(cv, 112, 76, 9, CYAN)
    cv.text(154, 70, "晴", cn_font(11), mix(CYAN, WHITE, 0.25), anchor="mm")

    tb = chamfer_pts(208, 38, 312, 104, c=8, corners="tl,br")
    cv.poly(tb, fill=PANEL2)
    cv.poly(tb, outline=(64, 62, 130), width=1.0)
    cv.glow_poly(tb, VIOLET, 0.9, soft=True, gain=0.3)
    cv.text(214, 47, "明日", cn_font(10), LAV, anchor="lm")
    cv.text(214, 58, "15~19°", num_font(17, "Bold SemiCondensed"), mix(VIOLET, WHITE, 0.55),
            anchor="lt", glow=mix(VIOLET, MAG, 0.35), soft=True)
    pix_icon(cv, "cloud", 286, 60, VIOLET, px=1.3, gain=0.5)
    cv.text(214, 90, "多云", cn_font(10), LAV, anchor="lm")

    # 带 2：PULSE CORE 贯通（含能量条）
    core = chamfer_pts(8, 108, 312, 178, c=12, corners="tr,bl")
    cv.poly(core, fill=PANEL2)
    cv.poly(core, outline=col, width=1.2)
    cv.glow_poly(core, col, 1.3, soft=True, gain=0.8)
    cv.glow_poly(core, col, 0.8, soft=False, gain=0.55)
    brackets(cv, 15, 113, 305, 174, mix(col, WHITE, 0.35), L=5, t=0.8)
    cv.glow_dot(160, 140, 50, tuple(int(v * 0.13) for v in col), soft=True)

    chip_f = cn_font(11)
    chip_txt = "上午班"
    cw = cv.tw(chip_txt, chip_f) + 16
    chip = [(18, 112), (18 + cw + 4, 112), (18 + cw, 126), (14, 126)]
    cv.poly(chip, fill=col)
    cv.glow_poly(chip, col, 1.0, soft=True, gain=0.7)
    cv.text(14 + cw / 2 + 4, 119, chip_txt, chip_f, INK, anchor="mm")
    cv.text(14 + cw + 14, 119.5, "MORNING SHIFT", num_font(8.5, "Bold"), mix(col, WHITE, 0.15), anchor="lm")
    cv.text(302, 119.5, "01/03", num_font(9, "SemiBold"), DIM, anchor="rm")

    cv.text(160, 142, "02:38:48.16", num_font(31, "Bold SemiCondensed"), WHITE, anchor="mm",
            glow=mix(col, WHITE, 0.25), chroma=1.4)
    sub = [("距下午下班 ", cn_font(10), LAV), ("07:38:48", num_font(12, "SemiBold"), MINT)]
    tot = sum(cv.tw(s, f) for s, f, _ in sub)
    sx = 160 - tot / 2
    for s, f, cc in sub:
        cv.text(sx, 161, s, f, cc, anchor="lm")
        sx += cv.tw(s, f)
    energy_bar(cv, 18, 302, 168, 8, 10 * 3600 + 15 * 60 + 30, head=True)

    # 带 3：退休三块（年 / 天 / 小时 各自一块，点哪个报哪个）
    # 天（主块）
    da = chamfer_pts(8, 182, 126, 220, c=8, corners="tr,bl")
    cv.poly(da, fill=PANEL2)
    cv.poly(da, outline=mix(LIME, INK, 0.55), width=1.0)
    cv.glow_poly(da, LIME, 0.9, soft=True, gain=0.4)
    caution_stripes(cv, 8, 182, 15, 220, step=6.5)
    cv.text(20, 187, "距退休", cn_font(9), LAV, anchor="lm")
    cv.text(52, 187.5, "天 // DAYS", cn_font(7.5), DIM, anchor="lm")
    cv.text(120, 187, "TAP", num_font(6.5, "Bold"), DIM, anchor="rm")
    cv.text(15, 216, "8040.27", num_font(22, "Bold Condensed"), LIME, anchor="ls",
            glow=LIME, chroma=1.2)

    # 年
    ya = chamfer_pts(130, 182, 196, 220, c=7, corners="tl,br")
    cv.poly(ya, fill=PANEL2)
    cv.poly(ya, outline=mix(CYAN, INK, 0.6), width=1.0)
    cv.glow_poly(ya, CYAN, 0.8, soft=True, gain=0.3)
    cv.text(136, 187, "年 // YRS", cn_font(7.5), DIM, anchor="lm")
    cv.text(190, 187, "TAP", num_font(6.5, "Bold"), DIM, anchor="rm")
    cv.text(190, 216, "21.98", num_font(20, "Bold Condensed"), CYAN, anchor="rs",
            glow=mix(CYAN, WHITE, 0.3), chroma=0.7)

    # 小时
    ha = chamfer_pts(200, 182, 312, 220, c=7, corners="tl,br")
    cv.poly(ha, fill=PANEL2)
    cv.poly(ha, outline=mix(PINK, INK, 0.6), width=1.0)
    cv.glow_poly(ha, PINK, 0.8, soft=True, gain=0.3)
    cv.text(206, 187, "小时 // HRS", cn_font(7.5), DIM, anchor="lm")
    cv.text(306, 187, "TAP", num_font(6.5, "Bold"), DIM, anchor="rm")
    cv.text(306, 216, "192966.01", num_font(17, "Bold Condensed"), mix(PINK, WHITE, 0.2), anchor="rs",
            glow=mix(PINK, MAG, 0.4), chroma=0.7)

    # 底栏：WiFi 状态 + 退休目标日
    cv.rect(8, 224, 312, 225, fill=LINE)
    cv.glow_dot(15, 232, 2.0, MINT, soft=False, gain=0.8)
    cv.glow_dot(15, 232, 3.8, MINT, soft=True, gain=0.5)
    cv.text(22, 232, "WiFi 已连接 · 206", cn_font(9.5), LAV, anchor="lm")
    cv.text(312, 232, "TGT 2049·01·02", num_font(8, "SemiBold"), DIM, anchor="rm")
    return cv.finish()


# ---------------- 方案 W：WiFi 配置屏（横版，与主屏同一套语言） ----------------
def render_w():
    cv = np.Canvas()
    col = CYAN
    W = np.W

    # 顶栏（同主屏结构，品牌换成链路标识）
    for i in range(W):
        t = i / (W - 1)
        cc = mix(MAG, CYAN, t * 2) if t < 0.5 else mix(CYAN, MAG, (t - 0.5) * 2)
        cv.rect(i, 0, i + 1, 2, fill=cc)
    cv.poly([(13.5, 7), (18, 11.5), (13.5, 16), (9, 11.5)], fill=MAG)
    cv.glow_poly([(13.5, 7), (18, 11.5), (13.5, 16), (9, 11.5)], MAG, 1.1, gain=0.9)
    cv.text(22, 12, "NET://UPLINK", num_font(13, "Bold"), WHITE, anchor="lm",
            glow=mix(CYAN, WHITE, 0.25))
    # 当前时间：同主屏切角表框（24px + 百分位）
    clock_f = num_font(24, "Bold SemiCondensed")
    cbox = chamfer_pts(100, 4, 258, 32, c=7, corners="tr,bl")
    cv.poly(cbox, fill=PANEL2)
    cv.poly(cbox, outline=mix(CYAN, INK, 0.3), width=1.0)
    cv.glow_poly(cbox, CYAN, 1.0, soft=True, gain=0.45)
    cv.text(176, 18, "16:35:52.47", clock_f, mix(CYAN, WHITE, 0.6), anchor="mm",
            glow=mix(CYAN, WHITE, 0.45), chroma=1.0)
    cv.text(W - 8, 12, "v1 // SECURE", num_font(8.5, "SemiBold"), DIM, anchor="rm")
    cv.rect(8, 34, W - 8, 35, fill=LINE)
    cv.rect(8, 34, 34, 35, fill=MAG)

    # 两张 AP 卡横排
    aps = (("01", "206", "ONLINE", MINT, (8, 42, 156, 114), "tr,bl", 4, True),
           ("02", "opacity", "STANDBY", VIOLET, (164, 42, 312, 114), "tl,br", 2, False))
    for idx, ssid, st, acc, (x0, y0, x1, y1), corners, bars, live in aps:
        pts = chamfer_pts(x0, y0, x1, y1, c=9, corners=corners)
        cv.poly(pts, fill=PANEL if live else PANEL2)
        cv.poly(pts, outline=mix(PANEL2, acc, 0.75) if live else (64, 62, 130), width=1.0)
        cv.glow_poly(pts, acc, 1.1 if live else 0.6, soft=True, gain=0.62 if live else 0.3)
        # 序号
        cv.text(x0 + 6, y0 + 10, idx, num_font(9, "Bold"), acc, anchor="lm")
        cv.rect(x0 + 6, y0 + 14, x0 + 18, y0 + 14.8, fill=mix(acc, INK, 0.45))
        # SSID
        cv.text(x0 + 6, y0 + 30, ssid, num_font(20, "Bold SemiCondensed"),
                WHITE if live else mix(VIOLET, WHITE, 0.55), anchor="lm",
                glow=mix(acc, WHITE, 0.3) if live else mix(VIOLET, WHITE, 0.25), chroma=1.0)
        # 状态点 + 文字
        dy = y1 - 13
        cv.glow_dot(x0 + 8, dy, 1.8, acc, soft=False, gain=0.8 if live else 0.4)
        cv.glow_dot(x0 + 8, dy, 3.6, acc, soft=True, gain=0.5 if live else 0.22)
        cv.text(x0 + 15, dy, st, num_font(8.5, "Bold"), mix(acc, WHITE, 0.25) if live else DIM, anchor="lm")
        # 信号格（5 格，柱状）
        for k in range(5):
            bh = 3 + k * 2.6
            bx = x1 - 8 - (5 - k) * 4.2 + 1.2
            cv.rect(bx, dy + 3 - bh, bx + 3.0, dy + 3, fill=acc if k < bars else mix(PANEL2, acc, 0.22))
        cv.glow_rect(x1 - 8 - 5 * 4.2, dy - 9, x1 - 6, dy + 3, acc, soft=True,
                     gain=0.35 if live else 0.18)

    # 当前链路条
    st_pts = chamfer_pts(8, 120, 312, 156, c=8, corners="tr,bl")
    cv.poly(st_pts, fill=PANEL2)
    cv.poly(st_pts, outline=(30, 120, 140), width=1.0)
    cv.glow_poly(st_pts, CYAN, 0.9, soft=True, gain=0.45)
    cv.text(16, 138, "当前链路", cn_font(10), LAV, anchor="lm")
    cv.text(78, 138, "已连接 · 206", cn_font(11.5), mix(MINT, WHITE, 0.2), anchor="lm",
            glow=mix(MINT, WHITE, 0.2))
    cv.text(196, 138, "// 自动重连", cn_font(9.5), DIM, anchor="lm")
    cv.text(304, 138, "WPA2", num_font(8.5, "SemiBold"), DIM, anchor="rm")

    # 返回按钮
    bt = chamfer_pts(8, 162, 312, 204, c=10, corners="tl,br")
    cv.poly(bt, fill=mix(INK, MINT, 0.10))
    cv.poly(bt, outline=mix(MINT, INK, 0.25), width=1.1)
    cv.glow_poly(bt, MINT, 1.0, soft=True, gain=0.45)
    cv.text(24, 183, "<", num_font(15, "Bold"), MINT, anchor="lm", glow=MINT)
    cv.text(160, 183, "返回主界面", cn_font(14), WHITE, anchor="mm", glow=mix(MINT, WHITE, 0.2))
    cv.text(296, 183, "TAP", num_font(8.5, "Bold"), mix(MINT, WHITE, 0.2), anchor="rm")

    # 底栏
    cv.rect(8, 218, 312, 219, fill=LINE)
    cv.text(16, 231, "UPLINK v1 // SECURE", num_font(8.5, "SemiBold"), DIM, anchor="lm")
    cv.text(304, 231, "SCAN · 2 AP", num_font(8, "SemiBold"), DIMMER, anchor="rm")
    return cv.finish()


# ---------------- 展示板 ----------------
def board(imgs, captions, title, sub, out):
    sc = 0.60
    tw_, th_ = int(np.W * S * sc), int(np.H * S * sc)
    pad, top = 24, 96
    bw = pad + len(imgs) * (tw_ + pad)
    bh = top + th_ + 60
    b = Image.new("RGB", (bw, bh), (9, 9, 16))
    d = ImageDraw.Draw(b)
    f1 = ImageFont.truetype(os.path.join(np.FDIR, "msyhbd.ttc"), 26)
    f2 = ImageFont.truetype(os.path.join(np.FDIR, "msyh.ttc"), 14)
    f3 = ImageFont.truetype(os.path.join(np.FDIR, "msyhbd.ttc"), 15)
    d.text((pad + 2, 24), title, font=f1, fill=(240, 246, 255))
    d.text((pad + 3, 58), sub, font=f2, fill=(140, 150, 190))
    for i, im in enumerate(imgs):
        x = pad + i * (tw_ + pad)
        b.paste(im.resize((tw_, th_), Image.LANCZOS), (x, top))
        d.rectangle((x - 1, top - 1, x + tw_, top + th_), outline=(50, 52, 86))
        d.text((x + tw_ // 2, top + th_ + 22), captions[i], font=f3, fill=(200, 208, 240), anchor="mm")
    b.save(out)
    return out


if __name__ == "__main__":
    outdir = sys.argv[1] if len(sys.argv) > 1 else os.path.join(
        os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "tools", "design_preview", "landscape")
    os.makedirs(outdir, exist_ok=True)
    b = render_b()
    w = render_w()
    pb = os.path.join(outdir, "land_b.png")
    pw = os.path.join(outdir, "land_w.png")
    b.save(pb)
    w.save(pw)
    b.resize((np.W * 2, np.H * 2), Image.LANCZOS).save(os.path.join(outdir, "land_b_2x.png"))
    w.resize((np.W * 2, np.H * 2), Image.LANCZOS).save(os.path.join(outdir, "land_w_2x.png"))
    board([b, w], ["主屏｜横向三带（新版）", "WiFi 屏｜同风格横版"],
          "NEON PULSE // 横版 320×240", "横版定稿 · 大时钟 + 今日大字温度 / 明日小卡",
          os.path.join(outdir, "land_board.png"))
    print("saved", pb, pw)




