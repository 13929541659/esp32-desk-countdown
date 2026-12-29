# -*- coding: utf-8 -*-
"""GitHub 宣传图去敏：姓名/地名/退休日期/SSID/倒计时数字 → 虚构值
   在 1x 帧缓冲域用固件同款 4bpp 点阵字库重绘；先按像素定位旧文字，再同锚点重绘
"""
import os
import sys
import numpy as np
from PIL import Image, ImageDraw

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from fontread import Fonts

ROOT = r"C:\Users\Admin\WorkBuddy\countdown-esp32\esp32"
IMG = os.path.join(ROOT, "docs", "images")
OUT = os.path.join(ROOT, "tools", "_scrub_out")
os.makedirs(OUT, exist_ok=True)
F = Fonts()

OLD_NAME, NEW_NAME = "谢先生", "某先生"
OLD_CITY, NEW_CITY = "南沙", "江南"
OLD_SSID, NEW_SSID = "206", "007"
OLD_TGT, NEW_TGT = "TGT 2049·01·02", "TGT 2053·08·20"
OLD_DAYS, NEW_DAYS = "8039.28", "9731.01"
OLD_YRS, NEW_YRS = "22.01", "26.64"
OLD_HRS, NEW_HRS = "192942.78", "233544.28"
BG1, DARK = (17, 18, 22), (10, 11, 14)

def pack565(arr):
    r = (arr[..., 0].astype(np.uint16) >> 3)
    g = (arr[..., 1].astype(np.uint16) >> 2)
    b = (arr[..., 2].astype(np.uint16) >> 3)
    return (r << 11) | (g << 5) | b

def unpack565(c):
    c = c.astype(np.uint16)
    r = ((c >> 11) & 0x1F)
    g = ((c >> 5) & 0x3F)
    b = (c & 0x1F)
    return np.stack([(r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2)], -1).astype(np.uint8)

def rgb565(px):
    return ((int(px[0]) >> 3) << 11) | ((int(px[1]) >> 2) << 5) | (int(px[2]) >> 3)

def mix565(a, b, t):
    ar, ag, ab = (a >> 11) & 0x1F, (a >> 5) & 0x3F, a & 0x1F
    br, bg, bb = (b >> 11) & 0x1F, (b >> 5) & 0x3F, b & 0x1F
    return (((ar + (br - ar) * t // 256) & 0x1F) << 11) | (((ag + (bg - ag) * t // 256) & 0x3F) << 5) | ((ab + (bb - ab) * t // 256) & 0x1F)

def draw_text(cv, x, y, text, face, col):
    H, W = cv.shape
    pen = x
    for ch in text:
        g = F.char_alpha(face, ord(ch))
        if not g:
            continue
        a, lx, ty, adv = g
        h, w = a.shape
        ys, xs = np.mgrid[0:h, 0:w]
        py = ys + y + ty
        px = xs + pen + lx
        ok = (py >= 0) & (py < H) & (px >= 0) & (px < W) & (a > 0)
        if not ok.any():
            pen += adv
            continue
        av = a[ok].astype(np.int32)
        bg = cv[py[ok], px[ok]].astype(np.int32)
        fr, fg, fb = (col >> 11) & 0x1F, (col >> 5) & 0x3F, col & 0x1F
        br, bgg, bb = (bg >> 11) & 0x1F, (bg >> 5) & 0x3F, bg & 0x1F
        r = br + (fr - br) * av // 15
        g2 = bgg + (fg - bgg) * av // 15
        b2 = bb + (fb - bb) * av // 15
        out = np.where(av >= 15, col, ((r & 0x1F) << 11) | ((g2 & 0x3F) << 5) | (b2 & 0x1F))
        cv[py[ok], px[ok]] = out.astype(np.uint16)
        pen += adv
    return pen

def metrics(text, face):
    pen = 0
    x0 = y0 = 10 ** 9
    x1 = y1 = -10 ** 9
    for ch in text:
        g = F.char_alpha(face, ord(ch))
        if not g:
            continue
        a, lx, ty, adv = g
        ys, xs = np.nonzero(a)
        if len(xs):
            x0 = min(x0, pen + lx + xs.min()); x1 = max(x1, pen + lx + xs.max())
            y0 = min(y0, ty + ys.min()); y1 = max(y1, ty + ys.max())
        pen += adv
    return pen, (x0, y0, x1, y1)

def fx(cv, x, y, text, face, core, theme):
    if theme == "neon":
        g2 = mix565(core, rgb565(BG1), 176)
        g1 = mix565(core, rgb565(BG1), 88)
        for dx, dy in ((-2, 0), (2, 0), (0, -2), (0, 2), (-1, -1), (1, 1), (-1, 1), (1, -1)):
            draw_text(cv, x + dx, y + dy, text, face, g2)
        for dx, dy in ((-1, 0), (1, 0), (0, -1), (0, 1)):
            draw_text(cv, x + dx, y + dy, text, face, g1)
    elif theme == "neu":
        draw_text(cv, x, y + 1, text, face, mix565(core, rgb565(DARK), 190))
    draw_text(cv, x, y, text, face, core)

def search_ink(cv, x0, x1, y0, y1):
    """在窗口内找比局部背景亮的像素 bbox（返回绝对坐标），无则 None"""
    H, W = cv.shape
    x0 = max(0, x0); y0 = max(0, y0); x1 = min(W - 1, x1); y1 = min(H - 1, y1)
    reg = cv[y0:y1 + 1, x0:x1 + 1]
    rgb = np.stack([((reg >> 11) & 31) * 8, ((reg >> 5) & 63) * 4, (reg & 31) * 8], -1).astype(np.int32)
    lum = rgb.sum(-1)
    border = np.concatenate([rgb[0], rgb[-1]])
    bl = int(np.median(border.sum(-1)))
    m = lum > bl + 26
    if not m.any():
        return None
    ys, xs = np.nonzero(m)
    return (x0 + xs.min(), y0 + ys.min(), x0 + xs.max(), y0 + ys.max())

def erase(cv, box, pad_x=3, pad_y=4, thr=9, rounds=3):
    """逐行水平插值擦字：只替换比行背景更亮的像素，保留卡片边框/扫描线纹理"""
    H, W = cv.shape
    x0 = max(0, box[0] - pad_x); y0 = max(0, box[1] - pad_y)
    x1 = min(W - 1, box[2] + pad_x); y1 = min(H - 1, box[3] + pad_y)
    for _ in range(rounds):
        for y in range(y0, y1 + 1):
            row = cv[y, x0:x1 + 1]
            r = ((row >> 11) & 0x1F).astype(np.int32) * 8
            g = ((row >> 5) & 0x3F).astype(np.int32) * 4
            b = (row & 0x1F).astype(np.int32) * 8
            lum = r + g + b
            base = int(np.percentile(lum, 25))
            m = lum > base + thr
            if not m.any():
                continue
            xs = np.arange(len(row))
            ok = ~m
            if ok.sum() >= 2:
                nr = np.interp(xs, xs[ok], r[ok]).astype(np.uint16)
                ng = np.interp(xs, xs[ok], g[ok]).astype(np.uint16)
                nb = np.interp(xs, xs[ok], b[ok]).astype(np.uint16)
                pack = (((nr >> 3) & 0x1F) << 11) | (((ng >> 2) & 0x3F) << 5) | ((nb >> 3) & 0x1F)
                row[m] = pack[m]
                cv[y, x0:x1 + 1] = row
    return

def top_color(cv, box):
    x0, y0, x1, y1 = box
    reg = cv[max(0, y0):y1 + 1, max(0, x0):x1 + 1]
    rgb = np.stack([((reg >> 11) & 31), ((reg >> 5) & 63), (reg & 31)], -1).astype(np.int32)
    lum = rgb[..., 0] * 8 + rgb[..., 1] * 4 + rgb[..., 2] * 8
    flat = reg.reshape(-1)
    idx = np.argsort(lum.reshape(-1))[-max(6, len(flat) // 150):]
    return int(np.bincount(flat[idx]).argmax())

def fill_block(cv, box, pad=3):
    """把 box 区域用左右相邻像素逐行线性插值填平（保留扫描线与渐变）"""
    H, W = cv.shape
    x0, y0, x1, y1 = box
    x0 = max(0, x0 - pad); y0 = max(0, y0 - pad)
    x1 = min(W - 1, x1 + pad); y1 = min(H - 1, y1 + pad)
    lx = max(0, x0 - 1); rx = min(W - 1, x1 + 1)
    L = cv[y0:y1 + 1, lx].astype(np.int32); R = cv[y0:y1 + 1, rx].astype(np.int32)
    lr, lg, lb = (L >> 11) & 31, (L >> 5) & 63, L & 31
    rr, rg, rb = (R >> 11) & 31, (R >> 5) & 63, R & 31
    w = max(1, x1 - x0 + 1)
    t = np.arange(w, dtype=np.int32)[None, :]
    r = lr[:, None] + (rr - lr)[:, None] * t // max(1, w)
    g = lg[:, None] + (rg - lg)[:, None] * t // max(1, w)
    b = lb[:, None] + (rb - lb)[:, None] * t // max(1, w)
    cv[y0:y1 + 1, x0:x1 + 1] = (((r & 31) << 11) | ((g & 63) << 5) | (b & 31)).astype(np.uint16)

def build(w, land):
    cn11, cn10, as8 = "g_glyphs_cn11", "g_glyphs_cn10", "g_glyphs_as8"
    it = []
    if not land:
        it.append(dict(tag="brand", face=cn11, kind="lm", ax=21, ay=8, glow=False,
                       text="尊贵的" + NEW_NAME, fbox=(20, 0, 112, 20)))
        it.append(dict(tag="city", face=cn10, kind="lm", ax=16, ay=74, glow=False,
                       text="今日·" + NEW_CITY, fbox=(14, 66, 92, 82)))
        it.append(dict(tag="tgt", old=OLD_TGT, new=NEW_TGT, face=as8, kind="rm", ax=232, ay=310, glow=False))
        it.append(dict(tag="days", old=OLD_DAYS, new=NEW_DAYS, face="g_glyphs_as31", kind="lb", ax=18, ay=294, glow=True))
        it.append(dict(tag="yrs", old=OLD_YRS, new=NEW_YRS, face="g_glyphs_as20", kind="rm", ax=224, ay=250, glow=True))
        it.append(dict(tag="hrs", old=OLD_HRS, new=NEW_HRS, face="g_glyphs_as16", kind="rm", ax=222, ay=290, glow=True))
    else:
        it.append(dict(tag="brand", face=cn11, kind="lm", ax=14, ay=14, glow=False,
                       text="尊贵的" + NEW_NAME, fbox=(12, 0, 102, 20)))
        it.append(dict(tag="city", face=cn10, kind="lm", ax=14, ay=50, glow=False,
                       text="今日·" + NEW_CITY, fbox=(12, 42, 88, 58)))
        it.append(dict(tag="tgt", old=OLD_TGT, new=NEW_TGT, face=as8, kind="rm", ax=312, ay=235, glow=False))
        it.append(dict(tag="days", old=OLD_DAYS, new=NEW_DAYS, face="g_glyphs_as20", kind="lb", ax=14, ay=226, glow=True))
        it.append(dict(tag="yrs", old=OLD_YRS, new=NEW_YRS, face="g_glyphs_as20", kind="rm", ax=188, ay=219, glow=True))
        it.append(dict(tag="hrs", old=OLD_HRS, new=NEW_HRS, face="g_glyphs_as17", kind="rm", ax=306, ay=220, glow=True))
        it.append(dict(tag="ssid", old=OLD_SSID, new=NEW_SSID, face=cn10, kind="lm",
                      ax=23 + F.width(cn10, "WiFi 已连接 · "), ay=235, glow=False))
    for e in it:
        asc = [f["asc"] for f in F.faces if f["name"] == e["face"]][0]
        e["asc"] = asc
        if e.get("text"):
            adv_o, ink_o = metrics(e["text"], e["face"])
            adv_n, ink_n = adv_o, ink_o
            e["old_new_same"] = True
        else:
            adv_o, ink_o = metrics(e["old"], e["face"])
            adv_n, ink_n = metrics(e["new"], e["face"])
        e["adv"], e["ink"] = adv_n, ink_n
        boxes = []
        for adv, ink in ((adv_o, ink_o), (adv_n, ink_n)):
            x = e["ax"] if e["kind"] in ("lm", "lb") else e["ax"] - adv
            y = e["ay"] - asc if e["kind"] == "lb" else int(round(e["ay"] - (ink[1] + ink[3]) / 2.0))
            boxes.append((x + ink[0], y + ink[1], x + ink[2], y + ink[3]))
        e["bx0"] = min(b[0] for b in boxes); e["by0"] = min(b[1] for b in boxes)
        e["bx1"] = max(b[2] for b in boxes); e["by1"] = max(b[3] for b in boxes)
    return it

def process(src, theme, annotate_only=False):
    a2 = np.asarray(Image.open(src).convert("RGB"))
    cv = pack565(a2[0::2, 0::2])
    items = build(cv.shape[1], cv.shape[1] == 320)
    if annotate_only:
        ann = Image.fromarray(a2.copy())
        dr = ImageDraw.Draw(ann)
        for e in items:
            dr.rectangle([e["bx0"] * 2, e["by0"] * 2, e["bx1"] * 2, e["by1"] * 2], outline=(255, 0, 0))
            dr.text((e["bx0"] * 2, e["by0"] * 2 - 10), e["tag"], fill=(255, 90, 90))
        return ann
    cv0 = cv.copy()
    for e in items:
        box = e["fbox"] if e.get("fbox") else (e["bx0"], e["by0"], e["bx1"], e["by1"])
        core = top_color(cv0, (max(0, box[0] - 4), max(0, box[1] - 4), min(cv.shape[1] - 1, box[2] + 4), min(cv.shape[0] - 1, box[3] + 4)))
        fill_block(cv, box, pad=1 if e.get("fbox") else 3)
        if e.get("text"):
            txt, ink = e["text"], e["ink"]
            x, y = e["ax"], int(round(e["ay"] - (ink[1] + ink[3]) / 2.0))
        else:
            txt, ink = e["new"], e["ink"]
            x = e["ax"] if e["kind"] in ("lm", "lb") else e["ax"] - e["adv"]
            y = int(round(e["ay"] - (ink[1] + ink[3]) / 2.0)) if e["kind"] != "lb" else e["ay"] - e["asc"]
        fx(cv, x, y, txt, e["face"], core, theme if e["glow"] else "plain")
        c888 = unpack565(np.array([core], np.uint16))[0]
        print("  %-5s box=(%d,%d,%d,%d) draw(%d,%d) core=%s" % (
            e["tag"], box[0], box[1], box[2], box[3], x, y, tuple(int(v) for v in c888)))
    out = np.repeat(np.repeat(unpack565(cv), 2, 0), 2, 1)
    return Image.fromarray(out)

FILES = [("ui-neon-portrait.png", "neon"), ("ui-neon-landscape.png", "neon"),
         ("ui-neumo-portrait.png", "neu"), ("ui-neumo-landscape.png", "neu")]
mode = sys.argv[1] if len(sys.argv) > 1 else "annotate"
for fn, theme in FILES:
    print("==", fn)
    img = process(os.path.join(IMG, fn), theme, annotate_only=(mode == "annotate"))
    img.save(os.path.join(OUT, ("ann_" if mode == "annotate" else "") + fn))
print("ok ->", OUT)



