# -*- coding: utf-8 -*-
# NEON PULSE 字库生成器（v2）：多字号面 4bpp 灰阶点阵 C 表
#   - 数字 / 英文：Bahnschrift 可变字体各变体（Condensed 海报数字 / SemiCondensed 倒计时 / SemiBold 小字）
#   - 中文：微软雅黑 Bold（msyhbd.ttc），10px / 12px 两面
# 用法: python font_gen.py
import os, sys
sys.path.insert(0, r"C:\Users\Admin\AppData\Roaming\Python\Python313\site-packages")
from PIL import ImageFont, Image, ImageDraw

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GEN  = os.path.join(ROOT, "main", "gen")
os.makedirs(GEN, exist_ok=True)

FDIR = r"C:\Windows\Fonts"
BAHN = os.path.join(FDIR, "bahnschrift.ttf")
MSYH = os.path.join(FDIR, "msyhbd.ttc")

DIGITS = "0123456789"
UPPER  = "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
ASCII  = "".join(chr(c) for c in range(0x20, 0x7F))

# 各面字表
SET_BIG   = "0123456789:.°~-"                                  # 大号数字（时钟/倒计时/温度/退休读数）
SET_SMALL = UPPER + DIGITS + " :.~°-/·"                         # 小号标签（日期/TGT/TAP/DAYS/YRS/HRS）
# WiFi 名可能是大小写混排（206 / opacity），大字面需含字母，否则真机静默缺字
SET_SSID  = UPPER + UPPER.lower() + DIGITS + " :.°-_"           # SSID 大字（也用于时钟，必须含 : . °）
CN_SET = (ASCII + "·，□"
          "尊贵的谢先生今日南沙明上班前午休下已距离退天年小时语音播报中连接未密码状态配"
          "置返回主界晴多云阴雾毛雨冻大阵雪雷暴暂不可知还息放松次自扫描查设网络信强节"
          "成功失败新拟态霓虹主题切换报表场气用中好面点按"
          # —— 网页配置新字：称谓、性别/身份、配置屏 ——
          "女士大爷婆小哥男干部工人页热"
          # —— 常见姓氏（必须与 webcfg.c 的 SURNAMES 完全一致，否则真机静默缺字）——
          "王李张刘陈杨黄赵吴周徐孙马朱胡郭何高林罗郑梁宋唐许韩冯邓曹彭曾肖田董袁潘于蒋蔡"
          "余杜叶程苏魏吕丁任沈姚卢姜崔钟谭陆汪范金石廖贾夏韦付方白邹孟熊秦邱江尹薛闫段雷侯"
          "龙史陶黎贺顾毛郝龚邵万钱严覃武戴莫孔向汤")

# 姓名要支持自由输入：顶栏（cn11）收全 GB2312（一级 3755 + 二级 3008），覆盖 99% 以上中文姓名
def gb2312_all():
    out = []
    for hi in range(0xB0, 0xF8):
        for lo in range(0xA1, 0xFF):
            try:
                out.append(bytes([hi, lo]).decode("gb2312"))
            except UnicodeDecodeError:
                pass
    return "".join(out)

CN_FULL = CN_SET + gb2312_all()

# (字段名, 枚举名, 字体, 变体, 像素, 字表)
FACES = [
    ("as8",  "FACE_AS8",  BAHN, "SemiBold",            8,  SET_SMALL),
    ("as9",  "FACE_AS9",  BAHN, "SemiBold",            9,  SET_SMALL),
    ("as13", "FACE_AS13", BAHN, "Bold Condensed",      13, SET_BIG),
    ("as15", "FACE_AS15", BAHN, "Bold SemiCondensed",  15, SET_BIG),
    ("as16", "FACE_AS16", BAHN, "Bold Condensed",      16, SET_BIG),
    ("as17", "FACE_AS17", BAHN, "Bold SemiCondensed",  17, SET_BIG),
    ("as20", "FACE_AS20", BAHN, "Bold Condensed",      20, SET_BIG),
    ("as22", "FACE_AS22", BAHN, "Bold Condensed",      22, SET_BIG),
    ("as23", "FACE_AS23", BAHN, "Bold Condensed",      23, SET_BIG),
    ("as24", "FACE_AS24", BAHN, "Bold SemiCondensed",  24, SET_SSID),
    ("as27", "FACE_AS27", BAHN, "Bold SemiCondensed",  27, SET_SSID),
    ("as31", "FACE_AS31", BAHN, "Bold Condensed",      31, SET_BIG),
    ("as46", "FACE_AS46", BAHN, "Bold Condensed",      46, SET_BIG),
    ("as50", "FACE_AS50", BAHN, "Bold Condensed",      50, SET_BIG),
    ("cn10", "FACE_CN10", MSYH, None,                  10, CN_SET),
    ("cn11", "FACE_CN11", MSYH, None,                  11, CN_FULL),
    ("cn12", "FACE_CN12", MSYH, None,                  12, CN_SET),
]

def load_font(path, var, px):
    f = ImageFont.truetype(path, px)
    if var:
        f.set_variation_by_name(var)
    return f

def pack_glyph(font, ch, pad=6):
    size = font.size
    img = Image.new("L", (size + pad * 2, size + pad * 2), 0)
    d = ImageDraw.Draw(img)
    d.text((pad, pad), ch, font=font, fill=255)
    bbox = img.getbbox()
    adv = int(round(font.getlength(ch)))
    if bbox is None:
        return 0, 0, 0, 0, adv, b"", False
    l, t, r, b = bbox
    crop = img.crop(bbox)
    w, h = crop.size
    lx = l - pad
    ty = t - pad
    stride = (w + 1) // 2
    bits = bytearray(stride * h)
    for y in range(h):
        for x in range(w):
            a = crop.getpixel((x, y)) >> 4
            bi = y * stride + x // 2
            if x & 1:
                bits[bi] |= a
            else:
                bits[bi] |= (a << 4)
    return w, h, lx, ty, adv, bytes(bits), True

def main():
    faces_data = []
    blob = bytearray()
    missing = []
    for field, enum, path, var, px, chars in FACES:
        font = load_font(path, var, px)
        asc, desc = font.getmetrics()
        mid = int(round((asc - desc) / 2.0))     # 以 ascender 顶为原点时，视觉中线的 y 偏移（锚点 lm → la 换算）
        glyphs = []
        seen = set()
        for ch in sorted(set(chars), key=ord):
            if ord(ch) == 0x20:
                adv = int(round(font.getlength(" ")))
                glyphs.append((0x20, 0, 0, 0, 0, adv, len(blob), 0))
                continue
            w, h, lx, ty, adv, bits, ok = pack_glyph(font, ch)
            if not ok:
                missing.append((field, ch))
            off = len(blob)
            blob += bits
            glyphs.append((ord(ch), w, h, lx, ty, adv, off, len(bits)))
        faces_data.append((field, enum, px, asc, desc, mid, glyphs))

    hdr = ["// 自动生成，请勿手改。tools/font_gen.py（v2 NEON PULSE 多字号面），4bpp 灰阶点阵。",
           "#pragma once", "#include <stdint.h>", "#include <stddef.h>", "",
           "typedef struct {",
           "    uint32_t cp;",
           "    uint32_t off;",
           "    uint8_t  w, h;",
           "    int8_t   lx, ty;",
           "    uint8_t  adv;",
           "} font_glyph_t;", "",
           "typedef struct {",
           "    int      size;",
           "    int      ascent;",
           "    int      descent;",
           "    int      mid;       // 视觉中线相对 ascender 顶的偏移（text_mid 用）",
           "    int      count;",
           "    const font_glyph_t *glyphs;",
           "} font_face_t;", "",
           "typedef enum {"]
    for i, (field, enum, *_rest) in enumerate(faces_data):
        hdr.append(f"    {enum} = {i},")
    hdr.append("    FACE_COUNT")
    hdr.append("} font_face_id_t;")
    hdr += ["", "extern const uint8_t g_font_blob[];",
            "extern const font_face_t g_font_faces[];", ""]
    with open(os.path.join(GEN, "font_data.h"), "w", encoding="utf-8") as f:
        f.write("\n".join(hdr))

    out = ["// 自动生成，请勿手改。tools/font_gen.py（v2 NEON PULSE），4bpp 灰阶。",
           '#include "font_data.h"', "",
           f"const uint8_t g_font_blob[{len(blob)}] = {{"]
    line = []
    for i, b in enumerate(blob):
        line.append(f"0x{b:02X}")
        if len(line) == 16:
            out.append("    " + ", ".join(line) + ",")
            line = []
    if line:
        out.append("    " + ", ".join(line) + ",")
    out += ["};", ""]
    for field, enum, px, asc, desc, mid, glyphs in faces_data:
        out.append(f"static const font_glyph_t g_glyphs_{field}[] = {{")
        for (cp, w, h, lx, ty, adv, off, _n) in glyphs:
            out.append(f"    {{ {cp:#06X}, {off}, {w}, {h}, {lx}, {ty}, {adv} }},")
        out += ["};", ""]
    out.append("const font_face_t g_font_faces[] = {")
    for field, enum, px, asc, desc, mid, glyphs in faces_data:
        out.append(f"    {{ {px}, {asc}, {desc}, {mid}, {len(glyphs)}, g_glyphs_{field} }},")
    out += ["};", ""]
    with open(os.path.join(GEN, "font_data.c"), "w", encoding="utf-8") as f:
        f.write("\n".join(out))

    print(f"faces={len(faces_data)} blob={len(blob)}B")
    for field, enum, px, asc, desc, mid, glyphs in faces_data:
        print(f"  {field:5s} {px:2d}px asc={asc} desc={desc} mid={mid} glyphs={len(glyphs)}")
    if missing:
        print("MISSING GLYPHS:", missing)

if __name__ == "__main__":
    main()