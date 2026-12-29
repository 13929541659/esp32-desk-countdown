# -*- coding: utf-8 -*-
"""解析 main/gen/font_data.c 的 4bpp 点阵字库，供图片修补脚本使用"""
import re
import numpy as np

C_PATH = r"C:\Users\Admin\WorkBuddy\countdown-esp32\esp32\main\gen\font_data.c"

class Fonts:
    def __init__(self, path=C_PATH):
        txt = open(path, encoding="utf-8", errors="ignore").read()
        # blob
        m = re.search(r"const uint8_t g_font_blob\[(\d+)\] = \{(.*?)\};", txt, re.S)
        n = int(m.group(1))
        vals = np.array(bytearray(int(v, 16) for v in re.findall(r"0x([0-9A-Fa-f]{2})", m.group(2))), np.uint8)
        assert len(vals) == n, (len(vals), n)
        self.blob = vals
        # faces 表
        fm = re.search(r"const font_face_t g_font_faces\[\] = \{(.*?)\};", txt, re.S)
        self.faces = []
        for size, asc, desc, mid, cnt, name in re.findall(
                r"\{\s*(\d+),\s*(\d+),\s*(\d+),\s*(\d+),\s*(\d+),\s*(\w+)\s*\}", fm.group(1)):
            self.faces.append(dict(size=int(size), asc=int(asc), desc=int(desc),
                                   mid=int(mid), cnt=int(cnt), name=name))
        # glyphs
        self.glyphs = {}
        for name, body in re.findall(r"const font_glyph_t (\w+)\[\] = \{(.*?)\n\};", txt, re.S):
            arr = np.zeros((len(re.findall(r"\{", body)), 7), np.int64)
            rows = re.findall(r"\{\s*(0X[0-9A-Fa-f]{4,6}),\s*(\d+),\s*(\d+),\s*(\d+),\s*(-?\d+),\s*(-?\d+),\s*(\d+)\s*\}", body)
            for i, r in enumerate(rows):
                arr[i] = [int(r[0], 16), int(r[1]), int(r[2]), int(r[3]),
                          int(r[4]), int(r[5]), int(r[6])]
            self.glyphs[name] = arr[:len(rows)]
        # 索引：face 名 -> dict cp->row
        self.idx = {}
        for f in self.faces:
            g = self.glyphs[f["name"]]
            self.idx[f["name"]] = {int(r[0]): r for r in g}
        self.order = [f["name"] for f in self.faces]

    def face_id(self, name):
        return self.order.index(name)

    def char_alpha(self, name, cp):
        """返回 (alpha[H,W] uint8 0..15, lx, ty, adv, w, h)"""
        r = self.idx[name].get(cp)
        if r is None:
            r = self.idx[name].get(0x25A1)
            if r is None:
                return None
        cp, off, w, h, lx, ty, adv = [int(v) for v in r]
        stride = (w + 1) // 2
        buf = self.blob[off:off + stride * h].reshape(h, stride)
        a = np.zeros((h, stride * 2), np.uint8)
        a[:, 0::2] = buf >> 4
        a[:, 1::2] = buf & 0x0F
        return a[:, :w], lx, ty, adv

    def width(self, name, text):
        w = 0
        for ch in text:
            g = self.char_alpha(name, ord(ch))
            if g:
                w += g[3]
        return w

    def chars(self, name):
        return sorted(self.idx[name].keys())

if __name__ == "__main__":
    f = Fonts()
    print("faces", [(x["name"], x["size"], x["cnt"]) for x in f.faces])
    for probe in ["某", "城", "东", "南", "沙", "本", "市", "区", "县", "邻"]:
        ok = {n: (ord(probe) in f.idx[n]) for n in ("g_glyphs_cn10", "g_glyphs_cn11", "g_glyphs_cn12")}
        print(probe, ok)
    cn10 = f.chars("g_glyphs_cn10")
    print("cn10 字数", len(cn10), "".join(chr(c) for c in cn10 if c > 0x2000))
