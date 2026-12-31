# -*- coding: utf-8 -*-
"""扫描帧里的"白色实心方块"（疑似遮字的白框）。用法: python tools/analyze_white.py <dir>..."""
import os, sys, glob
from PIL import Image


def blocks(path):
    im = Image.open(path).convert("RGB")
    w, h = im.size
    px = im.load()
    # 白色/近白掩码
    mask = [[False] * w for _ in range(h)]
    for y in range(h):
        for x in range(w):
            r, g, b = px[x, y]
            if r >= 225 and g >= 225 and b >= 225:
                mask[y][x] = True
    seen = [[False] * w for _ in range(h)]
    out = []
    for y in range(h):
        for x in range(w):
            if mask[y][x] and not seen[y][x]:
                stack = [(x, y)]
                seen[y][x] = True
                x0 = x1 = x
                y0 = y1 = y
                cnt = 0
                while stack:
                    cx, cy = stack.pop()
                    cnt += 1
                    x0 = min(x0, cx); x1 = max(x1, cx)
                    y0 = min(y0, cy); y1 = max(y1, cy)
                    for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                        nx, ny = cx + dx, cy + dy
                        if 0 <= nx < w and 0 <= ny < h and mask[ny][nx] and not seen[ny][nx]:
                            seen[ny][nx] = True
                            stack.append((nx, ny))
                bw = x1 - x0 + 1
                bh = y1 - y0 + 1
                if bw >= 5 and bh >= 5 and cnt >= 0.6 * bw * bh:
                    out.append((x0, y0, bw, bh, cnt))
    return out


def main():
    files = []
    for a in sys.argv[1:]:
        files += sorted(glob.glob(os.path.join(a, "*_2x.png")))
    for f in files:
        bs = blocks(f)
        if bs:
            # 只报出现在左下半区或面积较大的
            keep = [b for b in bs if b[4] >= 30]
            if keep:
                print(os.path.relpath(f), keep[:8])


if __name__ == "__main__":
    main()
