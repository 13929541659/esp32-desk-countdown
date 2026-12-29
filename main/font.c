// font.c —— 4bpp 灰阶点阵字库查询与绘制（RGB565，边缘抗锯齿混合），多字号面显式指定。
#include "font.h"
#include "gen/font_data.h"
#include <string.h>

static const font_glyph_t *find_glyph(const font_face_t *f, uint32_t cp)
{
    int lo = 0, hi = f->count - 1;
    while (lo <= hi) {
        int mid = (lo + hi) >> 1;
        uint32_t c = f->glyphs[mid].cp;
        if (c == cp) return &f->glyphs[mid];
        if (c < cp) lo = mid + 1; else hi = mid - 1;
    }
    return NULL;
}

static int decode_utf8(const char *s, int i, int n, uint32_t *cp)
{
    uint8_t c = (uint8_t)s[i];
    if (c < 0x80) { *cp = c; return 1; }
    if ((c & 0xE0) == 0xC0 && i + 1 < n) {
        *cp = ((c & 0x1F) << 6) | ((uint8_t)s[i + 1] & 0x3F); return 2;
    }
    if ((c & 0xF0) == 0xE0 && i + 2 < n) {
        *cp = ((c & 0x0F) << 12) | (((uint8_t)s[i + 1] & 0x3F) << 6) | ((uint8_t)s[i + 2] & 0x3F);
        return 3;
    }
    *cp = c; return 1;
}

static inline void split565(uint16_t v, int *r, int *g, int *b)
{
    *r = (v >> 11) & 0x1F;
    *g = (v >> 5)  & 0x3F;
    *b =  v & 0x1F;
}

static inline uint16_t pack565(int r, int g, int b)
{
    return (uint16_t)(((r & 0x1F) << 11) | ((g & 0x3F) << 5) | (b & 0x1F));
}

// 按 alpha(0..15) 把前景 fg 混合到背景 bg。
static inline uint16_t blend(uint16_t bg, uint16_t fg, int a)
{
    if (a == 0) return bg;
    if (a >= 15) return fg;
    int br, bg_, bb, fr, fg_, fb;
    split565(bg, &br, &bg_, &bb);
    split565(fg, &fr, &fg_, &fb);
    int r = br + (fr - br) * a / 15;
    int g = bg_ + (fg_ - bg_) * a / 15;
    int b = bb + (fb - bb) * a / 15;
    return pack565(r, g, b);
}

static void draw_glyph(uint16_t *buf, int W, int H, int x, int y,
                       const font_glyph_t *g, uint16_t color)
{
    int stride = (g->w + 1) / 2;
    for (int gy = 0; gy < g->h; gy++) {
        for (int gx = 0; gx < g->w; gx++) {
            uint8_t byte = g_font_blob[g->off + gy * stride + gx / 2];
            int a = (gx & 1) ? (byte & 0x0F) : (byte >> 4);
            if (a == 0) continue;
            int px = x + g->lx + gx;
            int py = y + g->ty + gy;
            if (px >= 0 && px < W && py >= 0 && py < H)
                buf[py * W + px] = blend(buf[py * W + px], color, a);
        }
    }
}

int font_draw_text(uint16_t *buf, int W, int H, int x, int y,
                   const char *utf8, uint16_t color, font_face_id_t face)
{
    if (face < 0 || face >= FACE_COUNT) return x;
    const font_face_t *f = &g_font_faces[face];
    int n = (int)strlen(utf8);
    int i = 0, pen = x;
    while (i < n) {
        uint32_t cp;
        int step = decode_utf8(utf8, i, n, &cp);
        i += step;
        const font_glyph_t *g = find_glyph(f, cp);
        if (!g) g = find_glyph(f, 0x25A1);   // 字库没这个字 → 画 □，避免静默空白
        if (g) {
            draw_glyph(buf, W, H, pen, y, g, color);
            pen += g->adv;
        }
    }
    return pen;
}

int font_text_width(const char *utf8, font_face_id_t face)
{
    if (face < 0 || face >= FACE_COUNT) return 0;
    const font_face_t *f = &g_font_faces[face];
    int n = (int)strlen(utf8);
    int i = 0, w = 0;
    while (i < n) {
        uint32_t cp;
        int step = decode_utf8(utf8, i, n, &cp);
        i += step;
        const font_glyph_t *g = find_glyph(f, cp);
        if (!g) g = find_glyph(f, 0x25A1);
        if (g) w += g->adv;
    }
    return w;
}

int font_face_mid(font_face_id_t face)
{
    if (face < 0 || face >= FACE_COUNT) return 0;
    return g_font_faces[face].mid;
}

int font_face_ascent(font_face_id_t face)
{
    if (face < 0 || face >= FACE_COUNT) return 0;
    return g_font_faces[face].ascent;
}