# -*- coding: utf-8 -*-
"""NEON PULSE 静态底图生成器（固件资源）
- 用与设计稿完全相同的绘制代码（design_neonpulse.Canvas）渲染「静态层」：
  背景渐变 / 放射光斑 / 扫描线 / 暗角 / 面板切角 / 括标 / 辉光 / 标签文字 / 幽灵能量格 / 警示斜纹
- 动态层（倒计时数字、能量填充、温度、状态芯片中文、底部状态等）留给固件逐帧绘制
- 4x 超采样渲染 → LANCZOS 降采样到 240x320 → RGB565 小端 → main/gen/ui_bg.bin
  顺序: prework, morning, lunch, afternoon, afterwork, rest, wifi（每帧 240*320*2 = 153600B）
- 同时输出 main/gen/ui_layout.h（Python/C 共用版式常量）与 PNG 预览（tools/design_preview/bg/）
用法: python ui_bg_gen.py
"""
import os, sys, json
sys.path.insert(0, r"C:\Users\Admin\AppData\Roaming\Python\Python313\site-packages")
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from PIL import Image, ImageDraw
import design_neonpulse as np
from design_neonpulse import (Canvas, mix, num_font, cn_font, chamfer_pts, brackets,
                              caution_stripes, S, W, H,
                              INK, INK2, PANEL, PANEL2, LINE, LAV, DIM, DIMMER, WHITE,
                              MAG, PINK, CYAN, TEAL, MINT, LIME, AMBER, VIOLET)

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GEN  = os.path.join(ROOT, "main", "gen")
PREV = os.path.join(ROOT, "tools", "design_preview", "bg")
os.makedirs(GEN, exist_ok=True)
os.makedirs(PREV, exist_ok=True)

ORDER = ["prework", "morning", "lunch", "afternoon", "afterwork", "rest", "wifi"]

# 状态配色 / 文案（与固件枚举一一对应）
STATE_CFG = {
    "prework":   dict(cn="上班前", en="PRE-SHIFT",       col=VIOLET, idx="00/03", status=0, chip_chars=3),
    "morning":   dict(cn="上午班", en="MORNING SHIFT",   col=MINT,   idx="01/03", status=1, chip_chars=3),
    "lunch":     dict(cn="午休",   en="LUNCH BREAK",     col=MAG,    idx="02/03", status=2, chip_chars=2),
    "afternoon": dict(cn="下午班", en="AFTERNOON SHIFT", col=CYAN,   idx="03/03", status=3, chip_chars=3),
    "afterwork": dict(cn="已下班", en="OFF DUTY",        col=LIME,   idx="--/--", status=4, chip_chars=3),
    "rest":      dict(cn="休息日", en="REST DAY",        col=AMBER,  idx="--/--", status=5, chip_chars=3),
}

# ---------------- 版式常量（逻辑 240x320）----------------
L = dict(
    # 头部
    DATE_X=232, DATE_CY=13,
    TIME_X=105, TIME_CY=13,
    # 今日卡
    TEMP_X=14, TEMP_CY=60,
    COND_A_CX=128, COND_A_CY=86,
    ICON_A_X=110, ICON_A_Y=48,
    # 明日卡
    RNG_X=162, RNG_CY=62,
    COND_B_X=162, COND_B_CY=86,
    ICON_B_X=203, ICON_B_Y=78,
    # PULSE CORE
    CORE_Y0=106, CORE_Y1=230,
    CHIP_CY=120,
    TIMER_CX=120, TIMER_CY=150,
    BAR_Y=178, BAR_H=10, BAR_X1=16, BAR_X2=108, BAR_X3=134, BAR_CW=10, BAR_GAP=1,
    SUB_CX=120, SUB_CY=211,
    # 退休条幅
    DAYS_X=22, DAYS_BASE_Y=289,
    HRS_X=232, HRS_CY=266,
    YEARS_X=232, YEARS_CY=288,
    # 底部状态栏
    FOOT_CY=309, FOOT_DOT_X=15, FOOT_TXT_X=22,
    SPEAK_X0=12, SPEAK_TXT_X=40,
    TGT_X=232, TGT_Y=309,
    # WiFi 屏
    WIFI_ROW_Y0=40, WIFI_ROW_DY=88, WIFI_ROW_H=78,
    WIFI_IDX_X=20, WIFI_IDX_DY=20,
    WIFI_SSID_X=36, WIFI_SSID_DY=42,
    WIFI_ST_X=222, WIFI_ST_DY=46,
    WIFI_CHIP_CX=189, WIFI_CHIP_DY=21.5,
    WIFI_SIG_X=164, WIFI_SIG_DY=60,
    WIFI_STATUS_X=52, WIFI_STATUS_CY=216,
)
# 交互命中区（新版块坐标）
L.update(HIT_STATUS_Y=298, HIT_RETIRE_Y=232, HIT_CORE_Y=102, HIT_TODAY_X1=152)

def top_bar(cv):
    for i in range(W):
        t = i / (W - 1)
        cc = mix(MAG, CYAN, t) if t < 0.5 else mix(CYAN, MAG, (t - 0.5) * 2)
        cv.rect(i, 0, i + 1, 2, fill=cc)

# ---------------- 主屏静态层 ----------------
def static_main(state):
    cv = Canvas()
    c = STATE_CFG[state]
    col = c["col"]

    # ===== 顶部：品牌行 =====
    top_bar(cv)
    cv.poly([(13.5, 8), (18, 12.5), (13.5, 17), (9, 12.5)], fill=MAG)
    cv.glow_poly([(13.5, 8), (18, 12.5), (13.5, 17), (9, 12.5)], MAG, 1.2, gain=0.9)
    f_brand = cn_font(12)
    cv.text(22, 13, "尊贵的", f_brand, LAV, anchor="lm")
    cv.text(22 + cv.tw("尊贵的", f_brand), 13, "谢先生", f_brand, WHITE, anchor="lm",
            glow=mix(MAG, WHITE, 0.2))
    for i, hh in enumerate((3, 5, 7, 9)):
        cv.rect(168 + i * 3.4, 17 - hh, 168 + i * 3.4 + 2.2, 17, fill=col if i < 3 else mix(col, DIMMER, 0.55))
    cv.glow_rect(168, 14, 181, 17, col, soft=True, gain=0.4)
    # 日期（动态）留空
    cv.rect(8, 24, 232, 25, fill=LINE)
    cv.rect(8, 24, 30, 25, fill=MAG)

    # ===== 今日卡 =====
    ta = chamfer_pts(8, 29, 150, 100, c=9, corners="tr,bl")
    cv.poly(ta, fill=PANEL)
    cv.poly(ta, outline=(30, 120, 140), width=1.0)
    cv.glow_poly(ta, CYAN, 1.0, soft=True, gain=0.55)
    cv.glow_poly(ta, CYAN, 0.7, soft=False, gain=0.35)
    cv.text(16, 39, "今日·南沙", cn_font(11), LAV, anchor="lm")
    cv.text(16, 92, "NOW", num_font(7.5, "SemiBold"), TEAL, anchor="lm")

    # ===== 明日卡 =====
    tb = chamfer_pts(154, 29, 232, 100, c=9, corners="tl,br")
    cv.poly(tb, fill=PANEL2)
    cv.poly(tb, outline=(64, 62, 130), width=1.0)
    cv.glow_poly(tb, VIOLET, 0.9, soft=True, gain=0.35)
    cv.text(162, 39, "明日", cn_font(11), LAV, anchor="lm")

    # ===== PULSE CORE =====
    core = chamfer_pts(8, 106, 232, 230, c=12, corners="tr,bl")
    cv.poly(core, fill=PANEL2)
    cv.poly(core, outline=col, width=1.2)
    cv.glow_poly(core, col, 1.3, soft=True, gain=0.8)
    cv.glow_poly(core, col, 0.8, soft=False, gain=0.6)
    brackets(cv, 15, 113, 225, 223, (90, 230, 245) if col != CYAN else (150, 250, 255), L=5, t=0.8)
    cv.glow_dot(120, 150, 44, tuple(int(v * 0.13) for v in col), soft=True)

    # 状态芯片底（文字动态）
    chip_txt = c["cn"]
    cw = cv.tw(chip_txt, cn_font(11.5)) + 16
    chip = [(16 + 4, 112), (16 + cw + 4, 112), (16 + cw, 127), (16, 127)]
    cv.poly(chip, fill=col)
    cv.glow_poly(chip, col, 1.0, soft=True, gain=0.7)
    cv.text(16 + cw + 10, 120, c["en"], num_font(8.5, "Bold"), mix(col, WHITE, 0.15), anchor="lm")
    cv.text(224, 120, c["idx"], num_font(9, "SemiBold"), DIM, anchor="rm")

    # 幽灵能量格（18 格：上午 8 / 午休 2 / 下午 8），已填充格由固件覆盖
    segs = [(L["BAR_X1"], 8, MINT), (L["BAR_X2"], 2, MAG), (L["BAR_X3"], 8, CYAN)]
    for sx, n, scol in segs:
        for k in range(n):
            cx0 = sx + k * (L["BAR_CW"] + L["BAR_GAP"])
            cx1 = cx0 + L["BAR_CW"]
            cv.poly([(cx0, L["BAR_Y"]), (cx1, L["BAR_Y"]), (cx1, L["BAR_Y"] + L["BAR_H"]), (cx0, L["BAR_Y"] + L["BAR_H"])],
                    fill=mix(PANEL2, scol, 0.17), outline=mix(PANEL2, scol, 0.34), width=0.7)
    # 刻度
    cv.text(16, 191.5, "08:30", num_font(8.5, "SemiBold"), DIM, anchor="lt")
    cv.text(103, 191.5, "12:30", num_font(8.5, "SemiBold"), DIM, anchor="rt")
    cv.text(133, 191.5, "13:30", num_font(8.5, "SemiBold"), DIM, anchor="lt")
    cv.text(224, 191.5, "17:30", num_font(8.5, "SemiBold"), DIM, anchor="rt")
    for tx in (16, 105, 131, 224):
        cv.rect(tx - 0.4, 188, tx + 0.4, 190.5, fill=DIM)

    # ===== 退休条幅静态部分 =====
    caution_stripes(cv, 8, 236, 19, 292, step=7.0)
    cv.text(24, 243, "距退休", cn_font(11.5), LAV, anchor="lm")
    cv.text(61, 243.5, "// DAYS", num_font(8.5, "SemiBold"), DIM, anchor="lm")
    cv.line(114, 238, 108, 291, LINE, 1.0)
    cv.line(114.8, 238, 108.8, 291, mix(VIOLET, WHITE, 0.25), 0.5)
    cv.text(232, 243, "小时 // HRS", cn_font(9.5), DIM, anchor="rm")

    # ===== 底部状态栏静态部分 =====
    cv.rect(8, 296, 232, 297, fill=LINE)
    cv.text(232, 309, "TGT 2049·01·02", num_font(8, "SemiBold"), DIM, anchor="rm")

    out = cv.finish()
    return out, cw

# ---------------- WiFi 屏静态层 ----------------
def static_wifi():
    cv = Canvas()
    top_bar(cv)
    cv.poly([(13.5, 8), (18, 12.5), (13.5, 17), (9, 12.5)], fill=CYAN)
    cv.glow_poly([(13.5, 8), (18, 12.5), (13.5, 17), (9, 12.5)], CYAN, 1.2, gain=0.8)
    cv.text(22, 13, "NET//UPLINK", num_font(11, "Bold"), WHITE, anchor="lm", glow=mix(CYAN, WHITE, 0.2))
    cv.text(232, 13, "WiFi 配置", cn_font(10.5), LAV, anchor="rm")
    cv.rect(8, 24, 232, 25, fill=LINE)
    cv.rect(8, 24, 30, 25, fill=CYAN)

    # 两张中性端口卡（激活态由固件叠加：描边 + ONLINE 芯片 + 信号条）
    y = 40
    for on_shape in (True, False):
        p = chamfer_pts(8, y, 232, y + 78, c=10, corners="tr,bl" if on_shape else "tl,br")
        cv.poly(p, fill=PANEL2)
        cv.poly(p, outline=LINE, width=0.9)
        brackets(cv, 14, y + 6, 226, y + 72, DIMMER, L=4, t=0.7)
        cv.text(36, y + 24, "SSID", num_font(8.5, "SemiBold"), DIM, anchor="lm")
        cv.text(20, y + 64, "密码 ******", cn_font(9.5), DIM, anchor="lm")
        y += 88

    cv.text(20, 216, "状态", cn_font(9.5), DIM, anchor="lm")
    caution_stripes(cv, 8, 240, 232, 250, step=10.0, col_a=mix(MAG, INK, 0.25), col_b=mix(CYAN, INK, 0.75))

    btn = [(8, 264), (232, 264), (222, 308), (18, 308)]
    cv.poly(btn, fill=PANEL2)
    cv.poly(btn, outline=CYAN, width=1.1)
    cv.glow_poly(btn, CYAN, 1.1, soft=True, gain=0.55)
    tri = [(54, 280), (54, 292), (64, 286)]
    cv.poly(tri, fill=CYAN)
    cv.glow_poly(tri, CYAN, 0.8, soft=True, gain=0.5)
    cv.text(128, 286, "返回主界面", cn_font(13), WHITE, anchor="mm", glow=mix(CYAN, WHITE, 0.35))
    cv.text(232, 313, "UPLINK v2 // SECURE", num_font(7, "SemiBold"), DIM, anchor="rm")
    return cv.finish()

def to_rgb565(img):
    im = img.resize((W, H), Image.LANCZOS)
    b = bytearray()
    for (r, g, bl) in list(im.getdata()):
        v = ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (bl >> 3)
        b += bytes((v & 0xFF, v >> 8))
    return bytes(b)

def emit_header(chip_cx):
    lines = ["// 自动生成，请勿手改。tools/ui_bg_gen.py —— NEON PULSE 版式常量与底图索引", "#pragma once", ""]
    for k, v in L.items():
        lines.append(f"#define UI_{k} {v}")
    lines.append("")
    for st in ORDER:
        if st == "wifi":
            continue
        lines.append(f"#define UI_CHIP_CX_{st.upper()} {int(round(chip_cx[st]))}")
    lines += ["",
              "// 底图（RGB565 小端，240x320，每张 153600B），由 CMake EMBED_FILES 嵌入 flash 只读数据段",
              "typedef enum {",
              "    BG_PREWORK = 0, BG_MORNING, BG_LUNCH, BG_AFTERNOON, BG_AFTERWORK, BG_REST, BG_WIFI, BG_COUNT",
              "} ui_bg_id_t;",
              "#define UI_BG_BYTES (240 * 320 * 2)", ""]
    with open(os.path.join(GEN, "ui_layout.h"), "w", encoding="utf-8") as f:
        f.write("\n".join(lines))

def main():
    blob = bytearray()
    chip_cx = {}
    sheet = []
    for st in ORDER:
        if st == "wifi":
            img = static_wifi()
        else:
            img, cw = static_main(st)
            chip_cx[st] = round(16 + cw / 2 + 2, 1)
        small = img.resize((W, H), Image.LANCZOS)
        small.save(os.path.join(PREV, f"bg_{st}.png"))
        sheet.append((st, small))
        blob += to_rgb565(img)
    assert len(blob) == 7 * UI_BG_BYTES if False else len(blob) == 7 * 240 * 320 * 2, len(blob)
    with open(os.path.join(GEN, "ui_bg.bin"), "wb") as f:
        f.write(blob)
    emit_header(chip_cx)

    # 联系人预览板（4 倍放大）
    sc = 3
    pad = 24
    bw = pad + len(sheet) * (W * sc + pad)
    bh = pad + H * sc + pad
    board = Image.new("RGB", (bw, bh), (9, 9, 16))
    for i, (name, im) in enumerate(sheet):
        board.paste(im.resize((W * sc, H * sc), Image.NEAREST), (pad + i * (W * sc + pad), pad))
    board.save(os.path.join(PREV, "_sheet_bg.png"))
    print("ui_bg.bin", len(blob), "bytes;  chip_cx:", chip_cx)

if __name__ == "__main__":
    main()