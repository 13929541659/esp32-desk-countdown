# -*- coding: utf-8 -*-
"""NEON PULSE 主视觉海报（设计提案展示板）。依赖 design_neonpulse.py 的屏渲染。"""
import os, sys
from PIL import Image, ImageDraw, ImageFont, ImageFilter, ImageChops

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import design_neonpulse as np

FDIR = r"C:\Windows\Fonts"
BW, BH = 1800, 1970
INK = (8, 8, 15)

def BF(px, var="Bold Condensed"):
    f = ImageFont.truetype(os.path.join(FDIR, "bahnschrift.ttf"), px)
    f.set_variation_by_name(var)
    return f

def CF(px, bold=True):
    return ImageFont.truetype(os.path.join(FDIR, "msyhbd.ttc" if bold else "msyh.ttc"), px)

def render_hero(screens, outdir):
    bg = Image.new("RGB", (BW, BH), INK)
    g = Image.new("RGB", (1, BH))
    gp = g.load()
    for y in range(BH):
        t = y / (BH - 1)
        gp[0, y] = np.mix((11, 9, 26), (7, 7, 15), min(1.0, t * 1.15))
    bg = g.resize((BW, BH))
    rad = Image.new("RGB", (BW, BH), (0, 0, 0))
    rd = ImageDraw.Draw(rad)
    rd.ellipse((BW * 0.52, -BH * 0.12, BW * 1.15, BH * 0.40), fill=(64, 10, 50))
    rd.ellipse((-BW * 0.25, BH * 0.52, BW * 0.42, BH * 1.08), fill=(6, 40, 60))
    rd.ellipse((BW * 0.30, BH * 0.66, BW * 0.78, BH * 1.02), fill=(18, 30, 14))
    rad = rad.filter(ImageFilter.GaussianBlur(220))
    bg = ImageChops.screen(bg, rad)

    d = ImageDraw.Draw(bg)

    # ---------- 顶部 ----------
    d.rectangle((56, 44, 82, 70), outline=np.MAG, width=3)
    d.line((56, 44, 82, 70), fill=np.MAG, width=3)
    d.text((100, 42), "UI REDESIGN PROPOSAL   //   ESP32-S3 · 240×320 · CYBER SHIFT OS   //   v2", font=BF(22, "SemiBold"), fill=(150, 160, 205))
    d.text((BW - 56, 42), "确认稿 · 待编码", font=CF(22), fill=np.AMBER, anchor="ra")

    # ---------- 巨型标题 ----------
    tf = BF(178, "Bold Condensed")
    tx, ty = 48, 72
    tm = Image.new("L", (BW, BH), 0)
    ImageDraw.Draw(tm).text((tx, ty), "NEON PULSE", font=tf, fill=255)
    tb = tm.getbbox()
    echo = Image.new("RGB", (BW, BH), (0, 0, 0))
    ImageDraw.Draw(echo).text((tx + 11, ty + 11), "NEON PULSE", font=tf, fill=np.mix(np.MAG, (0, 0, 0), 0.1))
    grad = Image.new("RGB", (BW, BH), (0, 0, 0))
    gd = grad.load()
    for x in range(tb[0], tb[2] + 1):
        t = (x - tb[0]) / max(1, tb[2] - tb[0])
        c = np.mix(np.LIME, np.CYAN, t * 2) if t < 0.5 else np.mix(np.CYAN, (250, 244, 255), (t - 0.5) * 2)
        for y in range(tb[1], tb[3] + 1):
            gd[x, y] = c
    bg.paste(echo, (0, 0), tm)
    bg.paste(grad, (0, 0), tm)
    gl = Image.new("RGB", (BW, BH), (0, 0, 0))
    ImageDraw.Draw(gl).text((tx, ty), "NEON PULSE", font=tf, fill=tuple(int(v * 0.5) for v in np.mix(np.CYAN, np.LIME, 0.3)))
    bg = ImageChops.screen(bg, gl.filter(ImageFilter.GaussianBlur(22)))
    bg = ImageChops.screen(bg, gl.filter(ImageFilter.GaussianBlur(64)).point(lambda v: v * 6 // 10))
    d = ImageDraw.Draw(bg)

    d.rectangle((56, 274, 67, 340), fill=np.MAG)
    d.text((86, 262), "霓虹脉冲 · 工位生存终端", font=CF(50), fill=(242, 249, 255))
    d.text((88, 334), "赛博朋克  /  HUD 仪表  /  故障美学  /  能量脉冲  /  海报级排版", font=CF(23, False), fill=(162, 172, 212))
    d.line((56, 392, BW - 56, 392), fill=(52, 56, 96), width=2)
    d.line((56, 392, 168, 392), fill=np.MAG, width=4)

    # ---------- 中央：主屏（下午班 · 播报中）----------
    sw, sh = 787, 1049
    fx0, fy0 = 481, 430
    sx, sy, k = 507, 458, 3.28
    fx1, fy1 = sx + sw + 26, sy + sh + 28
    # 机身辉光
    halo = Image.new("RGB", (BW, BH), (0, 0, 0))
    ImageDraw.Draw(halo).rounded_rectangle((fx0 + 2, fy0 + 2, fx1 - 2, fy1 - 2), radius=46,
                                           outline=np.mix(np.CYAN, np.MAG, 0.45), width=12)
    bg = ImageChops.screen(bg, halo.filter(ImageFilter.GaussianBlur(26)))
    d = ImageDraw.Draw(bg)
    d.rounded_rectangle((fx0, fy0, fx1, fy1), radius=48, fill=(15, 15, 28), outline=(68, 72, 124), width=3)
    d.rounded_rectangle((fx0 + 9, fy0 + 9, fx1 - 9, fy1 - 9), radius=41, outline=(38, 40, 74), width=2)
    scr = screens["afternoon"].resize((sw, sh), Image.LANCZOS)
    mask = Image.new("L", (sw, sh), 0)
    ImageDraw.Draw(mask).rounded_rectangle((0, 0, sw - 1, sh - 1), radius=18, fill=255)
    bg.paste(scr, (sx, sy), mask)
    d.rounded_rectangle((sx - 2, sy - 2, sx + sw + 2, sy + sh + 2), radius=20, outline=(60, 64, 110), width=2)
    d.ellipse((BW // 2 - 5, fy0 + 14, BW // 2 + 5, fy0 + 24), fill=(30, 32, 56), outline=(70, 74, 120))

    d.text((BW // 2, fy1 + 22), "主屏 · 下午班 · 语音播报中（240×320 四倍渲染，机身仅为展示示意）",
           font=CF(23), fill=(190, 200, 235), anchor="ma")
    d.text((BW // 2, fy1 + 62), "实现路线：静态底图预渲染进 PSRAM + 动态数字 / 能量条实时合成，保持 20ms 触摸响应",
           font=CF(19, False), fill=(120, 132, 175), anchor="ma")

    def pill(x, y, num, col):
        d.rectangle((x, y, x + 46, y + 46), fill=np.mix(col, INK, 0.80), outline=col, width=2)
        d.text((x + 23, y + 22), num, font=BF(30, "Bold"), fill=col, anchor="mm")

    # ---------- 左侧标注 ----------
    def ann_left(x, y, num, title, lines, col, target):
        pill(x, y, num, col)
        d.text((x + 58, y - 3), title, font=CF(29), fill=(240, 246, 255))
        yy = y + 44
        for ln in lines:
            d.text((x + 58, yy), ln, font=CF(19.5, False), fill=(160, 170, 208))
            yy += 29
        pts = [(x + 58 + 344, y + 23), (x + 58 + 368, y + 23), target]
        d.line(pts, fill=np.mix(col, (70, 74, 116), 0.5), width=2)
        d.ellipse((target[0] - 6, target[1] - 6, target[0] + 6, target[1] + 6), fill=col)

    def P(lx, ly):
        return (int(sx + lx * k), int(sy + ly * k))

    lx0 = 56
    items = [
        ("01", "脉冲核心 PULSE CORE",
         ["18 格能量条，三层作息一眼看尽：", "上午薄荷绿 → 午休荧光粉 → 下午电光青；", "炽白火花能量头逐格推进，是整屏的心跳。"],
         np.MINT, P(19, 183)),
        ("02", "故障色散大数字",
         ["白字叠加青/品红错位重影，故障美学签名；", "43px 窄体字撑满面板，时间一眼锁定。"],
         np.CYAN, P(30, 152)),
        ("03", "斜切 HUD 面板",
         ["45° 切角 + 四角括标 + 扫描线，硬核机甲；", "四块可点区域各自成舱，点按即播。"],
         np.VIOLET, P(15, 110)),
        ("04", "状态语义色",
         ["上午绿 / 午休粉 / 下午青 / 休息琥珀，", "同步到面板描边、状态芯片与顶部信号条。"],
         np.MAG, P(64, 211)),
    ]
    y = 442
    for num, title, lines, col, tgt in items:
        ann_left(lx0, y, num, title, lines, col, tgt)
        y += 222

    # ---------- 右侧标注 ----------
    def ann_right(x, y, num, title, lines, col, target):
        pill(x, y, num, col)
        d.text((x + 58, y - 3), title, font=CF(29), fill=(240, 246, 255))
        yy = y + 44
        for ln in lines:
            d.text((x + 58, yy), ln, font=CF(19.5, False), fill=(160, 170, 208))
            yy += 29
        pts = [(x - 12, y + 23), (x - 36, y + 23), target]
        d.line(pts, fill=np.mix(col, (70, 74, 116), 0.5), width=2)
        d.ellipse((target[0] - 6, target[1] - 6, target[0] + 6, target[1] + 6), fill=col)

    rx = 1352
    ann_right(rx, 452, "05", "巨型退休条幅",
              ["左：荧光绿 8043 天，海报级巨字；", "右：荧光粉 193032 小时，右对齐；", "警示斜纹带 + 斜切线，倒计时宣言。"],
              np.LIME, P(206, 268))
    ann_right(rx, 664, "06", "点按即播 · 声波反馈",
              ["点区块：边框高亮 + 声波柱跳动；", "流式 TTS 首字 0.5~1.5 秒出声，", "整点还会响一声 880Hz 轻「嘟」。"],
              np.CYAN, P(230, 150))

    # 07 WiFi 次屏
    wy = 880
    pill(rx, wy, "07", np.MAG)
    d.text((rx + 58, wy - 3), "WiFi 次屏 UPLINK", font=CF(29), fill=(240, 246, 255))
    d.text((rx + 58, wy + 44), "端口式热点卡 + ONLINE 芯片，", font=CF(19.5, False), fill=(160, 170, 208))
    d.text((rx + 58, wy + 73), "斜纹警示带延续终端口风，点按返回。", font=CF(19.5, False), fill=(160, 170, 208))
    tw_, th_ = 272, 363
    thumb = screens["wifi"].resize((tw_, th_), Image.LANCZOS)
    tx2 = rx + (380 - tw_) // 2
    ty2 = wy + 120
    d.rounded_rectangle((tx2 - 10, ty2 - 10, tx2 + tw_ + 10, ty2 + th_ + 10), radius=22, fill=(15, 15, 28), outline=(62, 66, 116), width=2)
    thm = Image.new("L", (tw_, th_), 0)
    ImageDraw.Draw(thm).rounded_rectangle((0, 0, tw_ - 1, th_ - 1), radius=12, fill=255)
    bg.paste(thumb, (tx2, ty2), thm)

    # ---------- 底部：色彩规范 ----------
    d = ImageDraw.Draw(bg)
    d.line((56, 1642, BW - 56, 1642), fill=(52, 56, 96), width=2)
    d.text((56, 1664), "COLOR SYSTEM", font=BF(28, "SemiBold"), fill=np.CYAN)
    d.text((300, 1668), "// 色彩规范", font=CF(26), fill=(222, 230, 255))
    chips = [("INK", "#05060D", np.INK, (210, 216, 240), "底色"),
             ("MAGENTA", "#FF2E97", np.MAG, (20, 10, 20), "午休 / 警示"),
             ("CYAN", "#22F0FF", np.CYAN, (8, 18, 24), "下午 / 天气"),
             ("MINT", "#2EFFA6", np.MINT, (8, 22, 16), "上午 / 在线"),
             ("LIME", "#9EFF46", np.LIME, (10, 22, 8), "退休天数"),
             ("AMBER", "#FFC940", np.AMBER, (24, 16, 4), "休息日")]
    cw, gap = 265, 20
    for i, (nm, hx, colr, txt, role) in enumerate(chips):
        x = 56 + i * (cw + gap)
        d.rounded_rectangle((x, 1722, x + cw, 1798), radius=12, fill=colr, outline=(70, 74, 120), width=2)
        d.text((x + cw - 14, 1760), hx, font=BF(24, "Bold"), fill=txt, anchor="rm")
        d.text((x + 4, 1810), nm, font=BF(22, "SemiBold"), fill=(226, 232, 255))
        d.text((x + 4 + int(d.textlength(nm, font=BF(22, "SemiBold"))) + 12, 1812), role, font=CF(17, False), fill=(130, 140, 180))
    d.text((56, 1880), "PULSE//24  ·  NEON PULSE DESIGN v2  ·  确认后进入固件实现：新增 4bpp 字库字号 + 预渲染装饰底图 + 屏上合成",
           font=CF(19, False), fill=(110, 120, 160))

    # 全局细扫描线
    scan = Image.new("RGBA", (BW, BH), (0, 0, 0, 0))
    sd = ImageDraw.Draw(scan)
    for yy in range(0, BH, 4):
        sd.rectangle((0, yy, BW, yy + 1), fill=(0, 0, 0, 14))
    bg = Image.alpha_composite(bg.convert("RGBA"), scan).convert("RGB")

    out = os.path.join(outdir, "np_hero.png")
    bg.save(out)
    return out

if __name__ == "__main__":
    outdir = sys.argv[1] if len(sys.argv) > 1 else r"C:\Users\Admin\AppData\Local\Temp\np_design"
    screens = {k: np.render_main(k) for k in ("morning", "lunch", "afternoon", "prework", "rest")}
    screens["wifi"] = np.render_wifi()
    print("saved", render_hero(screens, outdir))