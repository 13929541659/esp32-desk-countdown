// ui.c —— 四套主题 × 两套版式
//   A) NEON PULSE 深空霓虹：1px 细描边 + 多层柔光晕（不用粗描边），数字白芯+色光
//   B) NEUMORPHIC 暗色拟态：深灰底 + 同色系凸起/凹陷，双向柔影
//   C) 暮色湖面（深色，默认）/ D) 日出云海（浅色）：三段分色环形上班进度 + 圆角柔影卡片
//   版式：竖 240x320 / 横 320x240，同一套图元，坐标不同
// 静态层（背景/面板/标签/芯片/槽底）画一次缓存 PSRAM，动态层每帧只擦写动态区；
// 推屏只推变化行带；时钟与主倒计时都走 20ms 快路径，点按先点亮再起播。
#include "ui.h"
#include "font.h"
#include "gen/voice_defs.h"
#include "bsp/bsp_disp.h"
#include "bsp/bsp_touch.h"
#include "tts.h"
#include "cfg.h"
#include "config.h"

#include "esp_log.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "esp_random.h"
#include "freertos/FreeRTOS.h"
#include "freertos/portmacro.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>

static const char *TAG = "ui";

// ---------- 调色板 ----------
#define rgb565(r, g, b) ((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)))

// 霓虹：深空蓝黑，线色亮、体色极暗（荧光才跳得出来）
#define N_BG0      rgb565(8, 9, 18)
#define N_BG1      rgb565(14, 11, 28)
#define N_PANEL    rgb565(12, 13, 26)
#define N_PANEL2   rgb565(9, 10, 20)
#define N_WELL     rgb565(5, 6, 12)
#define N_LINE     rgb565(48, 54, 92)
#define N_TXT      rgb565(238, 245, 255)
#define N_TXT2     rgb565(166, 178, 214)
#define N_TXT3     rgb565(108, 118, 156)
#define N_MAG      rgb565(255, 46, 151)
#define N_CYAN     rgb565(34, 240, 255)
#define N_TEAL     rgb565(26, 170, 186)
#define N_MINT     rgb565(46, 255, 166)
#define N_LIME     rgb565(190, 255, 70)
#define N_AMBER    rgb565(255, 201, 64)
#define N_PINK     rgb565(255, 122, 210)
#define N_VIOLET   rgb565(170, 140, 255)
#define N_ICE      rgb565(148, 202, 224)   // 时钟冷青灰：刻意压过主倒计时
#define N_ICE_D    rgb565(26, 58, 74)      // 时钟弱辉光

// 暗色拟态：深灰底 + 同色系凸起，靠亮边/暗边造体积
#define U_BG0      rgb565(32, 34, 41)
#define U_BG1      rgb565(17, 18, 22)
#define U_CARD     rgb565(36, 39, 48)
#define U_CARD2    rgb565(31, 34, 42)
#define U_WELL     rgb565(25, 27, 34)
#define U_DARK     rgb565(8, 9, 12)
#define U_LIGHT    rgb565(62, 68, 82)
#define U_TXT      rgb565(234, 239, 247)
#define U_TXT2     rgb565(154, 164, 182)
#define U_TXT3     rgb565(102, 110, 126)
#define U_TEMP     rgb565(255, 138, 91)
#define U_CLK      rgb565(172, 190, 212)   // 拟态时钟冷灰：低于主数字亮度
#define U_TIMER    rgb565(150, 198, 253)
#define U_MINT     rgb565(52, 211, 153)
#define U_MAG      rgb565(244, 114, 182)
#define U_CYAN     rgb565(72, 190, 250)
#define U_VIOLET   rgb565(170, 146, 252)
#define U_AMBER    rgb565(251, 191, 36)
#define U_LIME     rgb565(163, 230, 53)
#define U_PINK     rgb565(244, 132, 178)
#define U_TEAL     rgb565(94, 178, 200)

static inline void split565(uint16_t v, int *r, int *g, int *b)
{
    *r = (v >> 11) & 0x1F; *g = (v >> 5) & 0x3F; *b = v & 0x1F;
}
static inline uint16_t pack565(int r, int g, int b)
{
    if (r < 0) r = 0;
    if (r > 31) r = 31;
    if (g < 0) g = 0;
    if (g > 63) g = 63;
    if (b < 0) b = 0;
    if (b > 31) b = 31;
    return (uint16_t)((r << 11) | (g << 5) | b);
}
static uint16_t mix565(uint16_t a, uint16_t b, int t)
{
    int ar, ag, ab, br, bg, bb;
    split565(a, &ar, &ag, &ab); split565(b, &br, &bg, &bb);
    return pack565(ar + (br - ar) * t / 255, ag + (bg - ag) * t / 255, ab + (bb - ab) * t / 255);
}

// ---------- 状态 / 主题 ----------
static uint16_t STATE_NEON[6] = { N_VIOLET, N_MINT, N_MAG, N_PINK, N_LIME, N_AMBER };   // 下午改粉：与冷青时钟拉开色相
static uint16_t STATE_NEUMO[6] = { U_VIOLET, U_MINT, U_MAG, U_PINK, U_LIME, U_AMBER };   // 下午改粉
static const char *STATE_CN[6] = { "上班前", "上午班", "午休", "下午班", "已下班", "休息日" };
static const char *STATE_EN[6] = { "PRE-SHIFT", "MORNING", "LUNCH", "AFTERNOON", "OFF DUTY", "REST DAY" };

static uint16_t *s_fb = NULL;
static uint16_t *s_st = NULL;
static int s_fbw = LCD_H_RES, s_fbh = LCD_V_RES;
static bool s_land = false;
static ui_screen_t s_screen = UI_MAIN;
static ui_theme_t s_theme = UI_THEME_NEON;
static int s_skey = -1;
static void restore(int x0, int y0, int x1, int y1);

#define W (s_fbw)
#define H (s_fbh)

static app_clock_t s_clk;
static weather_t   s_w;

static inline bool neu(void) { return s_theme == UI_THEME_NEUMO; }
static inline bool th2(void) { return s_theme == UI_THEME_DAWN || s_theme == UI_THEME_DUSK; }
static inline uint16_t st_col(int i) { return neu() ? STATE_NEUMO[i] : STATE_NEON[i]; }
static inline uint16_t c_txt(void)  { return neu() ? U_TXT  : N_TXT; }
static inline uint16_t c_txt2(void) { return neu() ? U_TXT2 : N_TXT2; }
static inline uint16_t c_txt3(void) { return neu() ? U_TXT3 : N_TXT3; }

// ---------- 脏行带 ----------
static int s_dy0 = 1 << 20, s_dy1 = -1;
static inline void mark_rows(int y0, int y1)
{
    if (y0 < 0) y0 = 0;
    if (y1 > H) y1 = H;
    if (y0 < s_dy0) s_dy0 = y0;
    if (y1 > s_dy1) s_dy1 = y1;
}

// ---------- 基础图元 ----------
static void fb_fill(int x, int y, int w, int h, uint16_t col)
{
    int x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y;
    int x1 = x + w > W ? W : x + w, y1 = y + h > H ? H : y + h;
    if (x1 <= x0 || y1 <= y0) return;
    mark_rows(y0, y1);
    for (int j = y0; j < y1; j++) {
        uint16_t *row = s_fb + j * W;
        for (int i = x0; i < x1; i++) row[i] = col;
    }
}
static inline void fb_blend(int x, int y, uint16_t col, int a)
{
    if (x < 0 || x >= W || y < 0 || y >= H || a <= 0) return;
    if (a >= 255) { s_fb[y * W + x] = col; return; }
    s_fb[y * W + x] = mix565(s_fb[y * W + x], col, a);
}
static void glow_dot(int cx, int cy, int r, uint16_t col, int amt)
{
    int r2 = r * r;
    for (int dy = -r; dy <= r; dy++) {
        int py = cy + dy;
        if (py < 0 || py >= H) continue;
        for (int dx = -r; dx <= r; dx++) {
            int px = cx + dx;
            if (px < 0 || px >= W) continue;
            int d2 = dx * dx + dy * dy;
            if (d2 > r2) continue;
            int a = amt * (r2 - d2) / r2;
            if (a > 0) fb_blend(px, py, col, a);
        }
    }
}
static inline int iabs(int v) { return v < 0 ? -v : v; }
// 单像素平滑线（Bresenham）——细线才精致
static void line1(int x0, int y0, int x1, int y1, uint16_t col, int a)
{
    int dx = iabs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -iabs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        fb_blend(x0, y0, col, a);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}
static void path1(const int *xs, const int *ys, int n, int closed, uint16_t col, int a)
{
    int cnt = closed ? n : n - 1;
    for (int i = 0; i < cnt; i++)
        line1(xs[i], ys[i], xs[(i + 1) % n], ys[(i + 1) % n], col, a);
}
static int isqrt_i(int v)
{
    int r = 0;
    while ((r + 1) * (r + 1) <= v) r++;
    return r;
}
// 切角矩形顶点
static int chamfer_pts(int *xs, int *ys, int x0, int y0, int x1, int y1, int c, int m)
{
    int n = 0;
    if (m & 1) { xs[n] = x0; ys[n] = y0 + c; n++; xs[n] = x0 + c; ys[n] = y0; n++; }
    else { xs[n] = x0; ys[n] = y0; n++; }
    if (m & 2) { xs[n] = x1 - c; ys[n] = y0; n++; xs[n] = x1; ys[n] = y0 + c; n++; }
    else { xs[n] = x1; ys[n] = y0; n++; }
    if (m & 4) { xs[n] = x1; ys[n] = y1 - c; n++; xs[n] = x1 - c; ys[n] = y1; n++; }
    else { xs[n] = x1; ys[n] = y1; n++; }
    if (m & 8) { xs[n] = x0 + c; ys[n] = y1; n++; xs[n] = x0; ys[n] = y1 - c; n++; }
    else { xs[n] = x0; ys[n] = y1; n++; }
    return n;
}
static void chamfer_fill(int x0, int y0, int x1, int y1, int c, int m, uint16_t col)
{
    for (int y = y0; y <= y1; y++) {
        int xl = x0, xr = x1;
        if ((m & 1) && y - y0 < c) xl = x0 + (c - (y - y0));
        if ((m & 2) && y - y0 < c) xr = x1 - (c - (y - y0));
        if ((m & 8) && y1 - y < c) xl = x0 + (c - (y1 - y));
        if ((m & 4) && y1 - y < c) xr = x1 - (c - (y1 - y));
        fb_fill(xl, y, xr - xl + 1, 1, col);
    }
}
// 霓虹细描边 + 三层柔光（替代原来 2px 粗边，线细了荧光才明显）
static void neon_frame(int x0, int y0, int x1, int y1, int c, int m, uint16_t col, int glow)
{
    int xs[12], ys[12], n;
    if (glow > 0) {
        static const int GA[4] = { 0, 76, 38, 16 };
        int g = glow > 3 ? 3 : glow;
        for (int k = g; k >= 1; k--) {
            n = chamfer_pts(xs, ys, x0 - k, y0 - k, x1 + k, y1 + k, c + k, m);
            path1(xs, ys, n, 1, col, GA[k]);
        }
    }
    n = chamfer_pts(xs, ys, x0, y0, x1, y1, c, m);
    path1(xs, ys, n, 1, mix565(col, N_TXT, 70), 255);
    n = chamfer_pts(xs, ys, x0 + 1, y0 + 1, x1 - 1, y1 - 1, c, m);
    path1(xs, ys, n, 1, col, 54);
}
static void rr_fill(int x0, int y0, int x1, int y1, int r, uint16_t col)
{
    if (r < 1) { fb_fill(x0, y0, x1 - x0 + 1, y1 - y0 + 1, col); return; }
    for (int y = y0; y <= y1; y++) {
        int dy = 0;
        if (y < y0 + r) dy = y0 + r - y;
        else if (y > y1 - r) dy = y - (y1 - r);
        int dx = dy > 0 ? r - isqrt_i(r * r - dy * dy) : 0;
        fb_fill(x0 + dx, y, x1 - x0 - 2 * dx + 1, 1, col);
    }
}
// 圆角描边（ox/oy 偏移做内外柔边）
static void rr_edge(int x0, int y0, int x1, int y1, int r, int ox, int oy, uint16_t col, int a)
{
    for (int y = y0; y <= y1; y++) {
        int yy = y - oy;
        int dy = 0;
        if (yy < y0 + r) dy = y0 + r - yy;
        else if (yy > y1 - r) dy = yy - (y1 - r);
        if (dy < 0) dy = -dy;
        int dx = dy > 0 ? r - isqrt_i(r * r - dy * dy) : 0;
        fb_blend(x0 + ox + dx, y, col, a);
        fb_blend(x1 + ox - dx, y, col, a);
        if (y == y0 || y == y1) {
            for (int x = x0 + dx; x <= x1 - dx; x++) fb_blend(x, y, col, a);
        }
    }
}
// 暗色拟态：凸起卡片（内亮边 + 内暗边 + 外双层投影）
static void nm_card(int x0, int y0, int x1, int y1, int r, uint16_t body)
{
    rr_fill(x0 + 2, y0 + 3, x1 + 2, y1 + 3, r + 2, mix565(U_BG1, U_DARK, 150));
    rr_fill(x0 + 1, y0 + 2, x1 + 1, y1 + 2, r + 1, mix565(U_BG1, U_DARK, 90));
    rr_fill(x0, y0, x1, y1, r, body);
    rr_edge(x0, y0, x1, y1, r, -1, -1, U_LIGHT, 118);
    rr_edge(x0, y0, x1, y1, r, 1, 1, U_DARK, 120);
    // 顶部 2px 微亮，做出体积
    for (int y = y0 + 2; y < y0 + 4; y++)
        for (int x = x0 + r; x <= x1 - r; x++) fb_blend(x, y, U_LIGHT, 26);
}
// 暗色拟态：凹陷槽
static void nm_well(int x0, int y0, int x1, int y1, int r, uint16_t body)
{
    rr_fill(x0, y0, x1, y1, r, mix565(body, U_DARK, 92));
    rr_edge(x0, y0, x1, y1, r, 1, 1, U_DARK, 150);
    rr_edge(x0, y0, x1, y1, r, -1, -1, U_LIGHT, 86);
}
// 统一卡片
static void card(int x0, int y0, int x1, int y1, int cut, int m,
                 uint16_t body, uint16_t line, int glow)
{
    if (neu()) {
        nm_card(x0, y0, x1, y1, cut, body);
    } else {
        chamfer_fill(x0, y0, x1, y1, cut, m, body);
        neon_frame(x0, y0, x1, y1, cut, m, line, glow);
        // 内衬 1px 淡线，双线更精致
        int xs[12], ys[12];
        int n = chamfer_pts(xs, ys, x0 + 3, y0 + 3, x1 - 3, y1 - 3, cut > 3 ? cut - 2 : cut, m);
        path1(xs, ys, n, 1, mix565(line, N_PANEL, 190), 255);
    }
}
static void wellbox(int x0, int y0, int x1, int y1, int cut, int m, uint16_t body, uint16_t line, int glow)
{
    if (neu()) {
        nm_well(x0, y0, x1, y1, cut, body);
    } else {
        chamfer_fill(x0, y0, x1, y1, cut, m, body);
        neon_frame(x0, y0, x1, y1, cut, m, line, glow);
    }
}

// ---------- 文字 ----------
// 各字面「ink 视觉中心」相对 ascender 顶的 2 倍偏移（实测 PIL 包围盒，见 tools/measure_ink.py）
// 直接用 font_face_mid() 会把数字压低 4~5px（mid 是行高中线，非字形中心），造成压字
static int ink_mid2(font_face_id_t f)
{
    static const uint8_t M[17] = { 9, 10, 13, 14, 15, 16, 18, 21, 22, 23, 25, 28, 42, 45, 14, 16, 17 };
    int i = (int)f;
    if (i < 0 || i > 16) return 0;
    return M[i];
}
static int tw(const char *s, font_face_id_t f) { return font_text_width(s, f); }
static void t_lm(int x, int cy, const char *s, font_face_id_t f, uint16_t col)
{
    font_draw_text(s_fb, W, H, x, cy - (ink_mid2(f) + 1) / 2, s, col, f);
}
static void t_cm(int cx, int cy, const char *s, font_face_id_t f, uint16_t col)
{
    t_lm(cx - tw(s, f) / 2, cy, s, f, col);
}
static void t_rm(int xr, int cy, const char *s, font_face_id_t f, uint16_t col)
{
    t_lm(xr - tw(s, f), cy, s, f, col);
}
// 霓虹：白芯 + 8 向 2px 极暗 + 4 向 1px 中亮 = 真荧光层次；拟态：仅数字加 1px 暗影
static void fx_at(int x, int y, const char *s, font_face_id_t f,
                  uint16_t core, uint16_t glow, int chroma)
{
    (void)chroma;
    if (!neu()) {
        if (glow) {
            static const int8_t R2[8][2] = { { -2, 0 }, { 2, 0 }, { 0, -2 }, { 0, 2 },
                                             { -1, -1 }, { 1, 1 }, { -1, 1 }, { 1, -1 } };
            static const int8_t R1[4][2] = { { -1, 0 }, { 1, 0 }, { 0, -1 }, { 0, 1 } };
            uint16_t g2 = mix565(glow, N_BG1, 176);
            for (int i = 0; i < 8; i++)
                font_draw_text(s_fb, W, H, x + R2[i][0], y + R2[i][1], s, g2, f);
            uint16_t g1 = mix565(glow, N_BG1, 88);
            for (int i = 0; i < 4; i++)
                font_draw_text(s_fb, W, H, x + R1[i][0], y + R1[i][1], s, g1, f);
        }
    } else if (f < FACE_CN10) {
        font_draw_text(s_fb, W, H, x, y + 1, s, mix565(core, U_DARK, 190), f);
    }
    font_draw_text(s_fb, W, H, x, y, s, core, f);
}
static void fx_lm(int x, int cy, const char *s, font_face_id_t f, uint16_t core, uint16_t glow, int chroma)
{
    fx_at(x, cy - (ink_mid2(f) + 1) / 2, s, f, core, glow, chroma);
}
static void fx_cm(int cx, int cy, const char *s, font_face_id_t f, uint16_t core, uint16_t glow, int chroma)
{
    fx_at(cx - tw(s, f) / 2, cy - (ink_mid2(f) + 1) / 2, s, f, core, glow, chroma);
}
static void fx_lbase(int x, int by, const char *s, font_face_id_t f, uint16_t core, uint16_t glow, int chroma)
{
    fx_at(x, by - font_face_ascent(f), s, f, core, glow, chroma);
}
static void fx_rm(int xr, int cy, const char *s, font_face_id_t f, uint16_t core, uint16_t glow, int chroma)
{
    fx_at(xr - tw(s, f), cy - (ink_mid2(f) + 1) / 2, s, f, core, glow, chroma);
}

// ---------- 天气图标 ----------
static const char *ICON_CLOUD[8] = {
    ".......#####....", "....#########...", "...###########..", "..#############.",
    ".###############", "################", "################", ".##############.",
};
static const char *ICON_CLOUD_S[7] = {
    "....#####...", "..#########.", ".###########", "############",
    "############", ".##########.", "..########..",
};
static const char *ICON_RAIN[8] = {
    "....######....", "..############", ".##############", "################",
    "################", ".##############", "..#...#...#...", "...#...#...#..",
};
static const char *ICON_RAIN_S[7] = {
    "....######..", "..##########", ".###########", "############",
    "############", "..#..#..#...", ".#..#..#....",
};
static const char *ICON_SUN_S[11] = {
    "....#....#....",
    ".#...#....#.#.",
    "..#.......#...",
    "......##......",
    ".....####.....",
    "..############",
    "..############",
    ".....####.....",
    "......##......",
    "..#.......#...",
    ".#...#....#.#.",
};
enum { IC_CLOUD = 0, IC_CLOUD_S, IC_SUN, IC_RAIN, IC_RAIN_S };
static void draw_pix_icon(int kind, int x, int y, int px, uint16_t col)
{
    const char **rows; int nrows;
    switch (kind) {
    case IC_CLOUD_S: rows = ICON_CLOUD_S; nrows = 7;  break;
    case IC_RAIN:    rows = ICON_RAIN;    nrows = 8;  break;
    case IC_RAIN_S:  rows = ICON_RAIN_S;  nrows = 7;  break;
    case IC_SUN:     rows = ICON_SUN_S;   nrows = 11; break;
    default:         rows = ICON_CLOUD;   nrows = 8;  break;
    }
    for (int j = 0; j < nrows; j++) {
        const char *r = rows[j];
        for (int i = 0; r[i]; i++)
            if (r[i] == '#') fb_fill(x + i * px, y + j * px, px, px, col);
    }
}
static void draw_sun(int cx, int cy, int r, uint16_t col)
{
    glow_dot(cx, cy, r + 3, col, 54);
    for (int dy = -r; dy <= r; dy++)
        for (int dx = -r; dx <= r; dx++)
            if (dx * dx + dy * dy <= r * r) fb_blend(cx + dx, cy + dy, col, 235);
    static const int8_t RX[8] = { 1, 1, 0, -1, -1, -1, 0, 1 }, RY[8] = { 0, 1, 1, 1, 0, -1, -1, -1 };
    for (int k = 0; k < 8; k++) {
        int x0 = cx + RX[k] * (r + 2), y0 = cy + RY[k] * (r + 2);
        int x1 = cx + RX[k] * (r + 5), y1 = cy + RY[k] * (r + 5);
        line1(x0, y0, x1, y1, col, 200);
    }
}
static bool code_is_rain(int c) { return (c >= 51 && c <= 67) || (c >= 80 && c <= 82) || c >= 95; }
static bool code_is_snow(int c) { return (c >= 71 && c <= 77) || c == 85 || c == 86; }
static int icon_kind_for(int code, bool small)
{
    if (code == 0 || code == 1) return IC_SUN;
    if (code_is_rain(code) || code_is_snow(code)) return small ? IC_RAIN_S : IC_RAIN;
    return small ? IC_CLOUD_S : IC_CLOUD;
}
static void draw_icon_big(const weather_t *w, int x, int y, int cx, int cy, uint16_t col)
{
    if (icon_kind_for(w->code_now, false) == IC_SUN) draw_sun(cx, cy, 9, col);
    else draw_pix_icon(icon_kind_for(w->code_now, false), x, y, 2, col);
}

// ---------- 时间格式 ----------
static void split_hms(long sec, int *h, int *m, int *s)
{
    if (sec < 0) sec = 0;
    *h = (int)(sec / 3600); *m = (int)(sec % 3600 / 60); *s = (int)(sec % 60);
}
static int s_centi = 0;
void ui_set_centi(int c) { s_centi = c < 0 ? 0 : (c > 99 ? 99 : c); }
static void fmt_hms_cs(long sec, char *buf, size_t n)
{
    int h, m, s; split_hms(sec, &h, &m, &s);
    snprintf(buf, n, "%02d:%02d:%02d.%02d", h, m, s, s_centi);
}
static void fmt_span(long sec, char *buf, size_t n)
{
    int h, m, s; split_hms(sec, &h, &m, &s);
    if (h > 0) {
        if (m > 0)      snprintf(buf, n, "%d小时%d分%d秒", h, m, s);
        else if (s > 0) snprintf(buf, n, "%d小时%d秒", h, s);
        else            snprintf(buf, n, "%d小时", h);
    } else if (m > 0) {
        if (s > 0) snprintf(buf, n, "%d分%d秒", m, s);
        else       snprintf(buf, n, "%d分", m);
    } else {
        snprintf(buf, n, "%d秒", s);
    }
}
static int round_temp(float t) { return (int)(t + (t >= 0 ? 0.5f : -0.5f)); }
static int state_index(int st)
{
    switch (st) {
    case STATE_BEFORE_WORK: return 0;
    case STATE_MORNING:     return 1;
    case STATE_LUNCH:       return 2;
    case STATE_AFTERNOON:   return 3;
    case STATE_AFTER_WORK:  return 4;
    case STATE_REST:        return 5;
    default:                return 1;
    }
}

// ---------- 播报组句（在线整句 + 离线片段双通道） ----------
#define SPEAK_BUF 240
#define PLAN_MAX  28
typedef struct { char text[SPEAK_BUF]; uint16_t clips[PLAN_MAX]; int nclips; } speak_plan_t;

static void plan_add(speak_plan_t *p, uint16_t id) { if (p->nclips < PLAN_MAX) p->clips[p->nclips++] = id; }
static void plan_tens(speak_plan_t *p, int r, bool after_high)
{
    if (r < 20 && after_high) plan_add(p, (uint16_t)(V_T10 + (r - 10)));
    else plan_add(p, (uint16_t)(V_N00 + r));
}
static void plan_below_10000(speak_plan_t *p, int n)
{
    int a = n / 1000, b = (n / 100) % 10, r = n % 100;
    bool high = false;
    if (a > 0) { plan_add(p, (uint16_t)(V_N00 + a)); plan_add(p, V_U_THOUSAND); high = true; }
    if (b > 0) { plan_add(p, (uint16_t)(V_N00 + b)); plan_add(p, V_U_HUNDRED); high = true; }
    if (r > 0) {
        if (high && (r < 10 || b == 0)) plan_add(p, V_N00);
        if (r < 10) plan_add(p, (uint16_t)(V_N00 + r));
        else plan_tens(p, r, high);
    }
}
static void plan_num(speak_plan_t *p, int v)
{
    if (v < 0) { plan_add(p, V_S_MINUS); v = -v; }
    if (v < 100) { plan_add(p, (uint16_t)(V_N00 + v)); return; }
    if (v < 10000) { plan_below_10000(p, v); return; }
    if (v < 100000000) {
        int hi = v / 10000, lo = v % 10000;
        if (hi < 100) plan_add(p, (uint16_t)(V_N00 + hi));
        else plan_below_10000(p, hi);
        plan_add(p, V_U_TEN_THOUSAND);
        if (lo > 0) {
            if (lo < 1000) plan_add(p, V_N00);
            plan_below_10000(p, lo);
        }
        return;
    }
    char b[12];
    int n = snprintf(b, sizeof(b), "%d", v);
    for (int i = 0; i < n; i++)
        if (b[i] >= '0' && b[i] <= '9') plan_add(p, (uint16_t)(V_N00 + (b[i] - '0')));
}
static void plan_span(speak_plan_t *p, long sec)
{
    int h, m, s; split_hms(sec, &h, &m, &s);
    if (h > 0) { plan_num(p, h); plan_add(p, V_U_HOUR); }
    if (m > 0) { plan_num(p, m); plan_add(p, V_U_MIN); }
    if (s > 0 || (h == 0 && m == 0)) { plan_num(p, s); plan_add(p, V_U_SEC); }
}
static uint16_t cond_clip(int code)
{
    const char *t = weather_condition_text(code);
    for (int i = 0; i < V_COND_CNT; i++)
        if (strcmp(t, g_voice_text[V_COND_BASE + i]) == 0) return (uint16_t)(V_COND_BASE + i);
    return (uint16_t)(V_COND_BASE + V_COND_CNT - 1);
}
static uint16_t pick_care(uint16_t base, int cnt, const char **out)
{
    static uint16_t last = 0xFFFF;
    int i = (int)(esp_random() % (uint32_t)cnt);
    if (cnt > 1 && (uint16_t)(base + i) == last)
        i = (i + 1 + (int)(esp_random() % (uint32_t)(cnt - 1))) % cnt;
    uint16_t id = (uint16_t)(base + i);
    last = id;
    if (out) *out = g_voice_text[id];
    return id;
}
#define PICK_CARE(name, out) pick_care(V_CARE_##name##_BASE, V_CARE_##name##_CNT, out)

enum { BLK_NONE = -1, BLK_CLOCK = 0, BLK_TODAY, BLK_TOMORROW, BLK_COUNTDOWN,
       BLK_RETIRE_DAYS, BLK_RETIRE_YEARS, BLK_RETIRE_HOURS };
static int s_speak_blk = BLK_NONE;
static int s_pending_blk = BLK_NONE;

// 点时钟报时（不念小数）
static void speak_clock(void)
{
    speak_plan_t p = {0};
    int h = s_clk.now.tm_hour, mi = s_clk.now.tm_min;
    if (s_clk.now.tm_year + 1900 < 2025) {
        snprintf(p.text, sizeof(p.text), "还没有对上时间");
        plan_add(&p, V_S_WX_NA);
        if (tts_speak_plan(p.text, p.clips, p.nclips)) { s_speak_blk = BLK_CLOCK; }
        return;
    }
    if (mi == 0)
        snprintf(p.text, sizeof(p.text), "现在是%d点整", h);
    else
        snprintf(p.text, sizeof(p.text), "现在是%d点%d分", h, mi);
    plan_add(&p, V_S_NOW);
    plan_num(&p, h);
    plan_add(&p, V_U_CLOCK);
    // 整点只报“现在是X点”，不再追加片段（旧版误加 V_S_DAYS “天”，会念成“9点天”）
    if (mi != 0) { plan_num(&p, mi); plan_add(&p, V_U_MIN); }
    if (tts_speak_plan(p.text, p.clips, p.nclips)) s_speak_blk = BLK_CLOCK;
}

static void speak_today(void)
{
    speak_plan_t p = {0};
    if (!s_w.valid) {
        snprintf(p.text, sizeof(p.text), "天气暂不可用");
        plan_add(&p, V_S_WX_NA);
        if (tts_speak_plan(p.text, p.clips, p.nclips)) s_speak_blk = BLK_TODAY;
        return;
    }
    int c = (int)s_w.code_now;
    const char *care = NULL; uint16_t cid;
    if (code_is_rain(c))          cid = PICK_CARE(TODAY_RAIN, &care);
    else if (code_is_snow(c))     cid = PICK_CARE(TODAY_SNOW, &care);
    else if (s_w.temp_now <= 12)  cid = PICK_CARE(TODAY_COLD, &care);
    else if (s_w.temp_now >= 32)  cid = PICK_CARE(TODAY_HOT, &care);
    else                          cid = PICK_CARE(TODAY_MILD, &care);
    snprintf(p.text, sizeof(p.text), "广州南沙现在温度%.0f度，天气%s，%s",
             s_w.temp_now, weather_condition_text(c), care);
    plan_add(&p, V_S_TODAY_PRE); plan_num(&p, round_temp(s_w.temp_now));
    plan_add(&p, V_S_DEG_COND); plan_add(&p, cond_clip(c)); plan_add(&p, cid);
    if (tts_speak_plan(p.text, p.clips, p.nclips)) s_speak_blk = BLK_TODAY;
}
static void speak_tomorrow(void)
{
    speak_plan_t p = {0};
    if (!s_w.valid) {
        snprintf(p.text, sizeof(p.text), "明日天气暂不可用");
        plan_add(&p, V_S_WX_TMR_NA);
        if (tts_speak_plan(p.text, p.clips, p.nclips)) s_speak_blk = BLK_TOMORROW;
        return;
    }
    int c = (int)s_w.code_tom;
    const char *care = NULL; uint16_t cid;
    if (code_is_rain(c))                        cid = PICK_CARE(TMR_RAIN, &care);
    else if (code_is_snow(c))                   cid = PICK_CARE(TMR_SNOW, &care);
    else if (s_w.tmax_tom - s_w.tmin_tom >= 8)  cid = PICK_CARE(TMR_DIFF, &care);
    else if (s_w.tmax_tom >= 32)                cid = PICK_CARE(TMR_HOT, &care);
    else                                        cid = PICK_CARE(TMR_OK, &care);
    snprintf(p.text, sizeof(p.text), "广州南沙明天预计%.0f至%.0f度，天气%s，%s",
             s_w.tmin_tom, s_w.tmax_tom, weather_condition_text(c), care);
    plan_add(&p, V_S_TOMORROW_PRE); plan_num(&p, round_temp(s_w.tmin_tom));
    plan_add(&p, V_S_TO); plan_num(&p, round_temp(s_w.tmax_tom));
    plan_add(&p, V_S_DEG_COND); plan_add(&p, cond_clip(c)); plan_add(&p, cid);
    if (tts_speak_plan(p.text, p.clips, p.nclips)) s_speak_blk = BLK_TOMORROW;
}
static void speak_countdown(void)
{
    char a[24], b[24], c[24];
    speak_plan_t p = {0};
    const char *care = NULL; uint16_t cid;
    switch (s_clk.state) {
    case STATE_BEFORE_WORK:
        fmt_span(s_clk.main_sec, a, sizeof(a));
        fmt_span(s_clk.aux_sec, b, sizeof(b));
        fmt_span(s_clk.pm_end_sec, c, sizeof(c));
        cid = PICK_CARE(PREWORK, &care);
        snprintf(p.text, sizeof(p.text), "距离上午上班还有%s，距离中午下班还有%s，距离下午下班还有%s，%s", a, b, c, care);
        plan_add(&p, V_S_DIST_AM_IN);    plan_span(&p, s_clk.main_sec);
        plan_add(&p, V_S_DIST_NOON_OUT); plan_span(&p, s_clk.aux_sec);
        plan_add(&p, V_S_DIST_PM_OUT);   plan_span(&p, s_clk.pm_end_sec);
        plan_add(&p, cid);
        break;
    case STATE_MORNING:
        fmt_span(s_clk.main_sec, a, sizeof(a));
        fmt_span(s_clk.aux_sec, b, sizeof(b));
        cid = PICK_CARE(MORNING, &care);
        snprintf(p.text, sizeof(p.text), "距离中午下班还有%s，距离下午下班还有%s，%s", a, b, care);
        plan_add(&p, V_S_DIST_NOON_OUT); plan_span(&p, s_clk.main_sec);
        plan_add(&p, V_S_DIST_PM_OUT);   plan_span(&p, s_clk.aux_sec);
        plan_add(&p, cid);
        break;
    case STATE_LUNCH:
        fmt_span(s_clk.main_sec, a, sizeof(a));
        fmt_span(s_clk.aux_sec, b, sizeof(b));
        cid = PICK_CARE(LUNCH, &care);
        snprintf(p.text, sizeof(p.text), "距离下午上班还有%s，距离下午下班还有%s，%s", a, b, care);
        plan_add(&p, V_S_DIST_PM_IN);  plan_span(&p, s_clk.main_sec);
        plan_add(&p, V_S_DIST_PM_OUT); plan_span(&p, s_clk.aux_sec);
        plan_add(&p, cid);
        break;
    case STATE_AFTERNOON:
        fmt_span(s_clk.main_sec, a, sizeof(a));
        cid = PICK_CARE(AFTERNOON, &care);
        snprintf(p.text, sizeof(p.text), "距离下午下班还有%s，%s", a, care);
        plan_add(&p, V_S_DIST_PM_OUT); plan_span(&p, s_clk.main_sec);
        plan_add(&p, cid);
        break;
    case STATE_AFTER_WORK:
        fmt_span(s_clk.main_sec, a, sizeof(a));
        fmt_span(s_clk.to_work_sec, b, sizeof(b));
        cid = PICK_CARE(AFTERWORK, &care);
        snprintf(p.text, sizeof(p.text), "已下班%s，距离下次上班还有%s，%s", a, b, care);
        plan_add(&p, V_S_OFF_DONE);       plan_span(&p, s_clk.main_sec);
        plan_add(&p, V_S_DIST_NEXT_WORK); plan_span(&p, s_clk.to_work_sec);
        plan_add(&p, cid);
        break;
    case STATE_REST:
    default:
        cid = PICK_CARE(REST, &care);
        snprintf(p.text, sizeof(p.text), "%s", care);
        plan_add(&p, cid);
        break;
    }
    if (tts_speak_plan(p.text, p.clips, p.nclips)) s_speak_blk = BLK_COUNTDOWN;
}
static void speak_retire_part(int part)
{
    speak_plan_t p = {0};
    const char *care = NULL;
    uint16_t cid = PICK_CARE(RETIRE, &care);
    if (part == BLK_RETIRE_YEARS) {
        int yrs = (int)(s_clk.retire_days / 365.25f);
        int mon = (int)((s_clk.retire_days - yrs * 365.25f) / 30.4f);
        if (mon < 0) mon = 0;
        snprintf(p.text, sizeof(p.text), "距离退休还有%d年%d个月，%s", yrs, mon, care);
        plan_add(&p, V_S_RETIRE_PRE);
        plan_num(&p, yrs); plan_add(&p, V_U_YEAR);
        if (mon > 0) { plan_num(&p, mon); plan_add(&p, V_U_MONTH); }
        plan_add(&p, cid);
    } else if (part == BLK_RETIRE_HOURS) {
        snprintf(p.text, sizeof(p.text), "距离退休还有%d小时，%s", s_clk.retire_hours, care);
        plan_add(&p, V_S_RETIRE_PRE);
        plan_num(&p, s_clk.retire_hours);
        plan_add(&p, V_U_HOUR);
        plan_add(&p, cid);
    } else {
        snprintf(p.text, sizeof(p.text), "距离退休还有%d天，%s", s_clk.retire_days, care);
        plan_add(&p, V_S_RETIRE_PRE);
        plan_num(&p, s_clk.retire_days);
        plan_add(&p, V_S_DAYS);
        plan_add(&p, cid);
    }
    if (tts_speak_plan(p.text, p.clips, p.nclips)) s_speak_blk = part;
}

// ============================================================================
// 静态层
// ============================================================================
static void paint_bg(void)
{
    for (int y = 0; y < H; y++) {
        uint16_t base = neu() ? mix565(U_BG0, U_BG1, y * 255 / (H - 1))
                              : mix565(N_BG0, N_BG1, y * 255 / (H - 1));
        uint16_t *row = s_fb + y * W;
        for (int x = 0; x < W; x++) row[x] = base;
    }
    mark_rows(0, H);
    if (neu()) {
        // 左上极淡柔光，给暗色拟态一点方向性
        for (int y = 0; y < H * 60 / 100; y++)
            for (int x = 0; x < W; x++) {
                int tx = (x * 256) / (W * 7 / 10 + 1), ty = (y * 256) / (H * 6 / 10 + 1);
                int t = tx + ty;
                if (t < 190) fb_blend(x, y, U_LIGHT, (190 - t) * 22 / 190);
            }
    } else {
        for (int y = 0; y < H; y++) {
            for (int x = 0; x < W; x++) {
                int dx = (x - W * 92 / 100), dy = (y - H / 14);
                int d2 = (dx * dx) / 9 + dy * dy;
                if (d2 < 150 * 150) fb_blend(x, y, N_MAG, (150 - isqrt_i(d2)) * 46 / 150);
                dx = (x - W / 22); dy = (y - H * 82 / 100);
                d2 = (dx * dx) / 9 + dy * dy;
                if (d2 < 120 * 120) fb_blend(x, y, N_TEAL, (120 - isqrt_i(d2)) * 34 / 120);
            }
        }
        for (int y = 0; y < H; y += 3) {
            uint16_t *row = s_fb + y * W;
            for (int x = 0; x < W; x++) row[x] = mix565(row[x], N_BG1, 26);
        }
    }
}
// 顶栏 1px 渐变细线
static void paint_topline(void)
{
    if (neu()) {
        for (int x = 0; x < W; x++) fb_blend(x, 0, U_LIGHT, 70);
        for (int x = 0; x < W; x++) fb_blend(x, 1, U_DARK, 70);
    } else {
        for (int x = 0; x < W; x++) {
            int t = x * 255 / (W - 1);
            uint16_t cc = t < 128 ? mix565(N_MAG, N_CYAN, t * 2) : mix565(N_CYAN, N_VIOLET, (t - 128) * 2);
            fb_blend(x, 0, cc, 210);
            fb_blend(x, 1, cc, 70);
        }
    }
}
// 品牌：菱形点 + 尊贵的/谢先生
static void paint_brand(int y, uint16_t col)
{
    (void)col;
    if (neu()) {
        rr_fill(10, y - 2, 15, y + 2, 3, U_CYAN);
    } else {
        int cx = 13, cy = y;
        for (int d = -3; d <= 3; d++) {
            int w = 3 - (d < 0 ? -d : d);
            if (w > 0) fb_blend(cx - w, cy + d, N_MAG, 235);
            if (w > 0) fb_blend(cx + w, cy + d, N_MAG, 235);
        }
        glow_dot(cx, cy, 7, N_MAG, 70);
    }
    const char *a = "尊贵的", *b = cfg_name();
    int x = 21;
    t_lm(x, y, a, FACE_CN11, neu() ? U_TXT2 : N_TXT2);
    x += tw(a, FACE_CN11);
    t_lm(x, y, b, FACE_CN11, neu() ? U_TXT : N_TXT);
}

// ---------- 能量条（18 格，段数与每格时长按配置作息等比分配） ----------
#define SLOT_N 18
typedef struct { int x0, x1, y0, y1, gw, pitch; } slot_t;
static const int SEG_GAP = 4;

// 运行时按 cfg 作息算出：每段格数 / 每段起始秒 / 每格秒数
static int s_seg_n[3]  = { 8, 2, 8 };
static int s_seg_t0[3] = { 8 * 3600 + 1800, 12 * 3600 + 1800, 13 * 3600 + 1800 };
static int s_seg_sp[3] = { 1800, 1800, 1800 };
static bool s_seg_ready = false;

static void seg_calc(void)
{
    int w0 = cfg_wsec(0), w1 = cfg_wsec(1), w2 = cfg_wsec(2), w3 = cfg_wsec(3);
    int dur[3] = { w1 - w0, w2 - w1, w3 - w2 };
    int base[3] = { w0, w1, w2 };
    int total = 0;
    for (int i = 0; i < 3; i++) {
        if (dur[i] < 60) dur[i] = 60;        // 极端配置兜底：至少 1 分钟
        total += dur[i];
    }
    int n[3], sum = 0;
    for (int i = 0; i < 3; i++) {
        n[i] = (int)((long)SLOT_N * dur[i] / total + 0.5);
        if (n[i] < 1) n[i] = 1;
        sum += n[i];
    }
    // 修正总数到 SLOT_N：补/减给时长最长的那段
    int big = 0;
    for (int i = 1; i < 3; i++) if (dur[i] > dur[big]) big = i;
    n[big] += SLOT_N - sum;
    if (n[big] < 1) n[big] = 1;

    for (int i = 0; i < 3; i++) {
        s_seg_n[i]  = n[i];
        s_seg_t0[i] = base[i];
        s_seg_sp[i] = dur[i] / n[i];
        if (s_seg_sp[i] < 1) s_seg_sp[i] = 1;
    }
    s_seg_ready = true;
}

static void seg_ensure(void)
{
    if (!s_seg_ready) seg_calc();
}

static slot_t slot_geom(void)
{
    slot_t s;
    if (s_land) { s.x0 = 21; s.x1 = 295; s.y0 = 174; s.y1 = 182; s.gw = 14; s.pitch = 15; }
    else        { s.x0 = 18; s.x1 = 218; s.y0 = 210; s.y1 = 220; s.gw = 10; s.pitch = 11; }
    return s;
}
static int seg_start_x(const slot_t *s, int si)
{
    int x = s->x0;
    for (int i = 0; i < si; i++) x += s_seg_n[i] * s->pitch + SEG_GAP;
    return x;
}
// 静态：槽底 + 18 个暗格
static void paint_slot(void)
{
    seg_ensure();
    slot_t s = slot_geom();
    int c = s_land ? 4 : 4;
    if (neu()) {
        nm_well(s.x0 - 4, s.y0 - 3, s.x1 + 4, s.y1 + 2, 7, U_WELL);
    } else {
        chamfer_fill(s.x0 - 4, s.y0 - 3, s.x1 + 4, s.y1 + 2, 4, 1 | 4, N_WELL);
        neon_frame(s.x0 - 4, s.y0 - 3, s.x1 + 4, s.y1 + 2, 4, 1 | 4, N_LINE, 1);
    }
    for (int si = 0; si < 3; si++) {
        int sx = seg_start_x(&s, si);
        for (int k = 0; k < s_seg_n[si]; k++) {
            int ax = sx + k * s.pitch;
            if (neu()) rr_fill(ax, s.y0, ax + s.gw - 1, s.y1, 3, mix565(U_WELL, U_DARK, 60));
            else {
                chamfer_fill(ax, s.y0, ax + s.gw - 1, s.y1, 2, 1 | 4, mix565(N_WELL, N_LINE, 70));
            }
        }
    }
    (void)c;
}
// 动态：按当前时刻填充
static void draw_energy(void)
{
    seg_ensure();
    slot_t s = slot_geom();
    int ns = s_clk.now.tm_hour * 3600 + s_clk.now.tm_min * 60 + s_clk.now.tm_sec;
    static const uint16_t COL_N[3] = { N_MINT, N_MAG, N_CYAN };
    static const uint16_t COL_U[3] = { U_MINT, U_MAG, U_CYAN };
    for (int si = 0; si < 3; si++) {
        int sx = seg_start_x(&s, si);
        uint16_t col = neu() ? COL_U[si] : COL_N[si];
        int sp = s_seg_sp[si];
        for (int k = 0; k < s_seg_n[si]; k++) {
            int t0 = s_seg_t0[si] + k * sp;
            int ax = sx + k * s.pitch;
            int frac = 0;
            if (s_clk.state == STATE_REST) frac = 0;
            else if (ns >= t0 + sp) frac = s.gw;
            else if (ns > t0) frac = (ns - t0) * s.gw / sp;
            if (frac <= 0) continue;
            if (neu()) {
                rr_fill(ax, s.y0, ax + frac - 1, s.y1, 3, col);
                rr_edge(ax, s.y0, ax + frac - 1, s.y1, 3, -1, -1, U_LIGHT, 60);
            } else {
                chamfer_fill(ax, s.y0, ax + frac - 1, s.y1, 2, 1 | 4, mix565(col, N_PANEL, 60));
                for (int x = ax; x < ax + frac; x++) fb_blend(x, s.y0, col, 235);
                for (int x = ax; x < ax + frac; x++) fb_blend(x, s.y1, col, 130);
                if (frac >= s.gw) {
                    chamfer_fill(ax, s.y0, ax + frac - 1, s.y1, 2, 1 | 4, mix565(col, N_PANEL, 80));
                }
            }
        }
    }
}

// ---------- 竖版静态 240x320 ----------
#define P_BRAND_Y    8
#define P_CLK_X0     8
#define P_CLK_Y0     20
#define P_CLK_X1     230
#define P_CLK_Y1     60
#define P_CLK        8, 20, 230, 60
#define P_WIFI_OPEN  168, 304, 232, 320      // 底栏右侧 TGT 处：进 WiFi 屏
#define P_WIFI_BACK  8, 186, 232, 320        // WiFi 状态卡到底边：整片返回
#define P_TODAY      8, 66, 164, 130
#define P_TMR        168, 66, 232, 130
#define P_CORE       8, 136, 230, 228
#define P_DAYS       8, 230, 136, 302
#define P_YEAR       140, 230, 230, 264
#define P_HOUR       140, 266, 230, 302

// 芯片：宽度 = 文字宽 + 对称内边距，文字严格居中；底色半透明，暗调不刺眼
static int chip(int x0, int cy, const char *cn, uint16_t col)
{
    int tw_cn = tw(cn, FACE_CN11);
    int w = tw_cn + 14;
    if (neu()) {
        rr_fill(x0, cy - 6, x0 + w - 1, cy + 6, 6, mix565(U_CARD, col, 62));
        rr_edge(x0, cy - 6, x0 + w - 1, cy + 6, 6, -1, -1, col, 150);
    } else {
        chamfer_fill(x0, cy - 6, x0 + w - 1, cy + 6, 4, 1 | 2 | 4 | 8, mix565(N_BG0, col, 46));
        neon_frame(x0, cy - 6, x0 + w - 1, cy + 6, 4, 1 | 2 | 4 | 8, col, 2);
    }
    t_cm(x0 + w / 2 + 1, cy, cn, FACE_CN11, neu() ? col : mix565(col, N_TXT, 238));
    return w;
}

// 时钟表框内衬：霓虹=内侧 1px 冷光细线；拟态=顶部内影+底部微亮，加深凹陷感
static void clock_deco(int x0, int y0, int x1, int y1)
{
    if (neu()) {
        for (int x = x0 + 10; x <= x1 - 10; x++) fb_blend(x, y0 + 1, U_DARK, 80);
        for (int x = x0 + 10; x <= x1 - 10; x++) fb_blend(x, y0 + 2, U_DARK, 40);
        for (int x = x0 + 10; x <= x1 - 10; x++) fb_blend(x, y1 - 1, U_LIGHT, 26);
    } else {
        int xs[12], ys[12];
        int n = chamfer_pts(xs, ys, x0 + 4, y0 + 4, x1 - 4, y1 - 4, 7, 2 | 8);
        path1(xs, ys, n, 1, N_CYAN, 84);
    }
}
static void static_port(int st)
{
    uint16_t col = st_col(st);
    paint_bg();
    paint_topline();
    paint_brand(P_BRAND_Y, col);

    wellbox(P_CLK_X0, P_CLK_Y0, P_CLK_X1, P_CLK_Y1, neu() ? 12 : 10, 2 | 8,
            neu() ? U_WELL : N_WELL, neu() ? U_LIGHT : N_CYAN, neu() ? 0 : 2);
    clock_deco(P_CLK_X0, P_CLK_Y0, P_CLK_X1, P_CLK_Y1);

    card(P_TODAY, neu() ? 12 : 8, 2 | 8, neu() ? U_CARD : N_PANEL, neu() ? U_LIGHT : N_CYAN, neu() ? 0 : 2);
    t_lm(16, 74, "今日·南沙", FACE_CN10, c_txt2());
    t_rm(156, 74, "NOW", FACE_AS8, neu() ? U_TXT3 : N_TEAL);

    card(P_TMR, neu() ? 12 : 8, 1 | 4, neu() ? U_CARD2 : N_PANEL2, neu() ? U_LIGHT : N_VIOLET, neu() ? 0 : 1);
    t_lm(176, 74, "明日", FACE_CN10, c_txt2());

    card(P_CORE, neu() ? 16 : 12, 2 | 8, neu() ? U_CARD : N_PANEL2, neu() ? U_LIGHT : col, neu() ? 0 : 3);
    const char *cn = STATE_CN[st], *en = STATE_EN[st];
    int cw = chip(16, 148, cn, col);
    t_lm(16 + cw + 8, 148, en, FACE_AS8, neu() ? U_TXT3 : mix565(col, N_TXT, 90));
    char idxb[8];
    if (st == 5)      snprintf(idxb, sizeof(idxb), "--/--");
    else              snprintf(idxb, sizeof(idxb), "%02d/03", st + 1);
    t_rm(222, 148, idxb, FACE_AS9, c_txt3());

    paint_slot();

    card(P_DAYS, neu() ? 12 : 10, 2 | 8, neu() ? U_CARD : N_PANEL2,
         neu() ? U_LIGHT : mix565(N_LIME, N_BG1, 90), neu() ? 0 : 2);
    t_lm(18, 240, "距退休", FACE_CN10, c_txt2());
    int lbx = 18 + tw("距退休", FACE_CN10) + 4;
    t_lm(lbx, 240, "天", FACE_CN10, c_txt3());
    t_lm(lbx + tw("天", FACE_CN10) + 3, 240, "DAYS", FACE_AS8, c_txt3());
    t_rm(128, 240, "TAP", FACE_AS8, c_txt3());

    card(P_YEAR, neu() ? 10 : 7, 1 | 4, neu() ? U_CARD2 : N_PANEL2,
         neu() ? U_LIGHT : mix565(N_CYAN, N_BG1, 110), neu() ? 0 : 1);
    t_lm(148, 238, "年", FACE_CN10, c_txt3());
    t_lm(148 + tw("年", FACE_CN10) + 3, 238, "YRS", FACE_AS8, c_txt3());
    t_rm(224, 238, "TAP", FACE_AS8, c_txt3());

    card(P_HOUR, neu() ? 10 : 7, 1 | 4, neu() ? U_CARD2 : N_PANEL2,
         neu() ? U_LIGHT : mix565(N_PINK, N_BG1, 110), neu() ? 0 : 1);
    t_lm(148, 274, "小时", FACE_CN10, c_txt3());
    t_lm(148 + tw("小时", FACE_CN10) + 3, 274, "HRS", FACE_AS8, c_txt3());
    t_rm(224, 274, "TAP", FACE_AS8, c_txt3());

    if (neu()) fb_fill(8, 306, 224, 1, mix565(U_DARK, U_CARD, 60));
    else       fb_fill(8, 306, 224, 1, N_LINE);
}

// ---------- 横版静态 320x240 ----------
#define L_CLK_X0     118
#define L_CLK_Y0     4
#define L_CLK_X1     268
#define L_CLK_Y1     34
#define L_TODAY      8, 40, 202, 108
#define L_TMR        206, 40, 312, 108
#define L_CORE       8, 112, 312, 190
#define L_DAYS       8, 192, 124, 228
#define L_YEAR       128, 192, 194, 228
#define L_HOUR       198, 192, 312, 228
#define L_CLK        118, 4, 268, 34
#define L_WIFI_OPEN  196, 233, 320, 240      // 右下角 TGT 行：进 WiFi 屏（加宽好点）
#define L_WIFI_BACK  8, 160, 312, 240        // WiFi 状态卡到底边：整片返回

// ---------- 新主题布局（暮色湖面 / 日出云海）----------
// 显示区 / 播报高亮框 / 点按热区 三者共用，改版式只改这里
#define Q2_TOP_Y     11
#define Q2_CLK       6, 22, 234, 58
#define Q2_CORE      6, 64, 234, 210
#define Q2_TODAY     6, 214, 118, 268
#define Q2_TMR       122, 214, 234, 268
#define Q2_RET       6, 272, 234, 314        // 退休整卡（内部三格靠两条竖线分开）
#define Q2_DAYS      6, 272, 80, 314
#define Q2_YEAR      84, 272, 158, 314
#define Q2_HOUR      162, 272, 234, 314
#define Q2_WIFI_HIT  150, 0, 234, 22         // 顶栏右半（日期处）：进 WiFi 屏

#define R2_TOP_Y     14
#define R2_CORE      6, 26, 150, 168
#define R2_TODAY     154, 26, 314, 100
#define R2_TMR       154, 106, 314, 168
#define R2_RET       6, 174, 314, 232        // 退休整卡
#define R2_DAYS      6, 174, 106, 232
#define R2_YEAR      110, 174, 210, 232
#define R2_HOUR      214, 174, 314, 232
#define R2_CLK_HIT   100, 2, 220, 26         // 顶栏中间时钟
#define R2_WIFI_HIT  240, 0, 314, 26

// 环几何（外缘与图例/文字之间留足空隙，避免环内文字压弧）
#define Q2_RCX 120
#define Q2_RCY 112
#define Q2_RO  43
#define Q2_RI  33
#define R2_RCX 78
#define R2_RCY 74
#define R2_RO  42
#define R2_RI  32


static void static_land(int st)
{
    uint16_t col = st_col(st);
    paint_bg();
    paint_topline();
    paint_brand(14, col);

    wellbox(L_CLK_X0, L_CLK_Y0, L_CLK_X1, L_CLK_Y1, neu() ? 9 : 8, 2 | 8,
            neu() ? U_WELL : N_WELL, neu() ? U_LIGHT : N_CYAN, neu() ? 0 : 2);
    clock_deco(L_CLK_X0, L_CLK_Y0, L_CLK_X1, L_CLK_Y1);

    card(L_TODAY, neu() ? 14 : 10, 2 | 8, neu() ? U_CARD : N_PANEL, neu() ? U_LIGHT : N_CYAN, neu() ? 0 : 2);
    t_lm(14, 50, "今日·南沙", FACE_CN10, c_txt2());
    t_rm(196, 50, "NOW", FACE_AS8, neu() ? U_TXT3 : N_TEAL);

    card(L_TMR, neu() ? 12 : 8, 1 | 4, neu() ? U_CARD2 : N_PANEL2, neu() ? U_LIGHT : N_VIOLET, neu() ? 0 : 1);
    t_lm(212, 50, "明日", FACE_CN10, c_txt2());

    card(L_CORE, neu() ? 16 : 12, 2 | 8, neu() ? U_CARD : N_PANEL2, neu() ? U_LIGHT : col, neu() ? 0 : 3);
    const char *cn = STATE_CN[st], *en = STATE_EN[st];
    int cw = chip(16, 120, cn, col);
    t_lm(16 + cw + 8, 120, en, FACE_AS8, neu() ? U_TXT3 : mix565(col, N_TXT, 90));
    char idx[8];
    if (st == 5) snprintf(idx, sizeof(idx), "--/--");
    else         snprintf(idx, sizeof(idx), "%02d/03", st + 1);
    t_rm(304, 120, idx, FACE_AS9, c_txt3());

    paint_slot();

    card(L_DAYS, neu() ? 12 : 8, 2 | 8, neu() ? U_CARD : N_PANEL2,
         neu() ? U_LIGHT : mix565(N_LIME, N_BG1, 90), neu() ? 0 : 2);
    int lx = 14;
    t_lm(lx, 200, "距退休", FACE_CN10, c_txt3());
    lx += tw("距退休", FACE_CN10) + 3;
    t_lm(lx, 200, "天", FACE_CN10, c_txt3());
    lx += tw("天", FACE_CN10) + 2;
    t_lm(lx, 200, "DAYS", FACE_AS8, c_txt3());
    t_rm(116, 200, "TAP", FACE_AS8, c_txt3());

    card(L_YEAR, neu() ? 10 : 8, 2 | 8, neu() ? U_CARD2 : N_PANEL2,
         neu() ? U_LIGHT : mix565(N_CYAN, N_BG1, 110), neu() ? 0 : 1);
    t_lm(134, 200, "年", FACE_CN10, c_txt3());
    t_lm(134 + tw("年", FACE_CN10) + 2, 200, "YRS", FACE_AS8, c_txt3());
    t_rm(188, 200, "TAP", FACE_AS8, c_txt3());

    card(L_HOUR, neu() ? 10 : 8, 2 | 8, neu() ? U_CARD2 : N_PANEL2,
         neu() ? U_LIGHT : mix565(N_PINK, N_BG1, 110), neu() ? 0 : 1);
    t_lm(204, 200, "小时", FACE_CN10, c_txt3());
    t_lm(204 + tw("小时", FACE_CN10) + 2, 200, "HRS", FACE_AS8, c_txt3());
    t_rm(306, 200, "TAP", FACE_AS8, c_txt3());

    if (neu()) fb_fill(8, 234, 304, 1, mix565(U_DARK, U_CARD, 55));
    else       fb_fill(8, 234, 304, 1, N_LINE);
}

// ---------- WiFi 配置屏静态 ----------
static void static_wifi(bool land)
{
    paint_bg();
    paint_topline();
    uint16_t col = neu() ? U_TEAL : N_CYAN;
    if (land) {
        paint_brand(14, col);
        t_rm(312, 14, "NET//UPLINK", FACE_CN10, c_txt2());
        card(8, 38, 312, 96, neu() ? 12 : 10, 2 | 8, neu() ? U_CARD : N_PANEL, neu() ? U_LIGHT : col, neu() ? 0 : 2);
        card(8, 102, 312, 160, neu() ? 12 : 10, 2 | 8, neu() ? U_CARD2 : N_PANEL2, neu() ? U_LIGHT : col, 0);
        card(8, 166, 312, 236, neu() ? 12 : 10, 1 | 4, neu() ? U_CARD : N_PANEL2, neu() ? U_LIGHT : col, neu() ? 0 : 1);
    } else {
        paint_brand(8, col);
        card(8, 34, 232, 104, neu() ? 12 : 10, 2 | 8, neu() ? U_CARD : N_PANEL, neu() ? U_LIGHT : col, neu() ? 0 : 2);
        card(8, 110, 232, 180, neu() ? 12 : 10, 2 | 8, neu() ? U_CARD2 : N_PANEL2, neu() ? U_LIGHT : col, 0);
        card(8, 186, 232, 276, neu() ? 12 : 10, 1 | 4, neu() ? U_CARD : N_PANEL2, neu() ? U_LIGHT : col, neu() ? 0 : 1);
    }
}
static void dyn_wifi(const net_status_t *net, bool land)
{
    restore(0, 0, W, H);
    app_cfg_t *cfg = cfg_get();
    uint16_t okc = neu() ? U_MINT : N_MINT;
    bool on = (net->state == NET_CONNECTED);
    uint16_t stc = on ? okc : (neu() ? U_AMBER : N_AMBER);
    char ip[24];
    net_ip_str(ip, sizeof(ip));

    if (land) {
        fx_at(20, 62, cfg->ssid, FACE_AS24, c_txt(), neu() ? 0 : okc, 0);
        t_rm(304, 60, on ? "已连接" : net_state_text(), FACE_CN11, stc);
        t_lm(20, 122, "网页设置", FACE_CN10, c_txt3());
        fx_at(66, 120, ip, FACE_AS13, c_txt2(), neu() ? 0 : N_CYAN, 0);
        t_lm(20, 146, "热点", FACE_CN10, c_txt3());
        t_lm(50, 146, "COUNTDOWN-SETUP", FACE_AS9, c_txt3());
        t_cm(160, 206, "返回主界面 (点按)", FACE_CN12, c_txt());
    } else {
        fx_at(20, 60, cfg->ssid, FACE_AS27, c_txt(), neu() ? 0 : okc, 0);
        t_lm(20, 94, on ? "已连接" : net_state_text(), FACE_CN11, stc);
        t_rm(224, 94, on ? "ONLINE" : "STANDBY", FACE_AS9, stc);
        t_lm(20, 126, "网页设置", FACE_CN10, c_txt3());
        fx_at(20, 148, ip, FACE_AS15, c_txt2(), neu() ? 0 : N_CYAN, 0);
        t_lm(20, 172, "热点", FACE_CN10, c_txt3());
        t_lm(52, 172, "COUNTDOWN-SETUP", FACE_AS9, c_txt3());
        t_cm(120, 236, "返回主界面 (点按)", FACE_CN12, c_txt());
    }
}

// ============================================================================
// 动态层
// ============================================================================
static const char *WD[7] = { "SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT" };

static void restore(int x0, int y0, int x1, int y1)
{
    if (!s_st) return;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > W) x1 = W;
    if (y1 > H) y1 = H;
    if (x1 <= x0 || y1 <= y0) return;
    for (int y = y0; y < y1; y++) {
        memcpy(s_fb + y * W + x0, s_st + y * W + x0, (size_t)(x1 - x0) * sizeof(uint16_t));
    }
    mark_rows(y0, y1);
}
// 霓虹 CRT 扫描线：每 3 行压 1 行，模拟老显像管
static void crt_scan(int cx, int cy, int w, int h)
{
    if (neu()) return;
    int x0 = cx - w / 2, x1 = cx + w / 2;
    int y0 = cy - h / 2, y1 = cy + h / 2;
    if (x0 < 2) x0 = 2;
    if (x1 > W - 2) x1 = W - 2;
    if (y0 < 2) y0 = 2;
    if (y1 > H - 2) y1 = H - 2;
    for (int y = y0; y <= y1; y += 3)
        for (int x = x0; x <= x1; x++) fb_blend(x, y, 0x0000, 56);
}
static void draw_timer(uint16_t col, bool rest, int cx, int cy, font_face_id_t f)
{
    char hms[24];
    fmt_hms_cs(s_clk.main_sec, hms, sizeof(hms));
    if (rest) fx_cm(cx, cy, hms, f, neu() ? U_AMBER : N_AMBER, neu() ? 0 : N_AMBER, 0);
    else      fx_cm(cx, cy, hms, f, neu() ? U_TIMER : col,
                    neu() ? 0 : mix565(col, N_TXT, 95), 0);
    crt_scan(cx, cy, tw(hms, f), f == FACE_AS31 ? 26 : 20);
}
static void draw_clock(int cx, int cy, font_face_id_t f)
{
    char ts[20];
    if (s_clk.now.tm_year + 1900 < 2025) snprintf(ts, sizeof(ts), "--:--:--.--");
    else snprintf(ts, sizeof(ts), "%02d:%02d:%02d.%02d", s_clk.now.tm_hour, s_clk.now.tm_min,
                  s_clk.now.tm_sec, s_centi);
    fx_cm(cx, cy, ts, f, neu() ? U_CLK : N_ICE, neu() ? 0 : N_ICE_D, 0);
    crt_scan(cx, cy, tw(ts, f), 22);

    // 时钟卡内右上：上行 月-日，下行 星期缩写（上下分列）
    char d1[16], d2[8];
    if (s_clk.now.tm_year + 1900 < 2025) { snprintf(d1, sizeof(d1), "--:--"); snprintf(d2, sizeof(d2), "---"); }
    else {
        snprintf(d1, sizeof(d1), "%02d-%02d", s_clk.now.tm_mon + 1, s_clk.now.tm_mday);
        snprintf(d2, sizeof(d2), "%s", WD[s_clk.now.tm_wday % 7]);
    }
    if (s_land) {
        t_rm(254, 16, d1, FACE_AS8, c_txt2());
        t_rm(254, 26, d2, FACE_AS8, c_txt3());
    } else {
        t_rm(220, 34, d1, FACE_AS13, c_txt2());
        t_rm(220, 51, d2, FACE_AS9, c_txt3());
    }
}
static void sub_line(const app_clock_t *c, char *lbl, size_t ln, char *val, size_t vn, bool *has)
{
    *has = true; lbl[0] = 0; val[0] = 0;
    switch (c->state) {
    case STATE_BEFORE_WORK: snprintf(lbl, ln, "距中午下班"); fmt_hms_cs(c->aux_sec, val, vn); break;
    case STATE_MORNING:
    case STATE_LUNCH:       snprintf(lbl, ln, "距下午下班"); fmt_hms_cs(c->aux_sec, val, vn); break;
    case STATE_AFTER_WORK:  snprintf(lbl, ln, "距下次上班"); fmt_hms_cs(c->to_work_sec, val, vn); break;
    case STATE_AFTERNOON: {
        app_cfg_t *cfg = cfg_get();
        *has = false;
        snprintf(lbl, ln, "今天 %02d:%02d 下班", cfg->w[3][0], cfg->w[3][1]);
        break;
    }
    default:
        *has = false; snprintf(lbl, ln, "今日休息，好好放松"); break;
    }
}
static void draw_footer(const net_status_t *net, uint16_t col, bool land)
{
    int y = land ? 235 : 310;
    int x_end = land ? 304 : 224;
    restore(8, y - 6, x_end, y + 6);
    if (tts_busy()) {
        static const int base[6] = { 3, 7, 10, 6, 9, 4 };
        int phase = (int)((esp_timer_get_time() / 110000) % 6);
        for (int i = 0; i < 6; i++) {
            int hh = base[(i + phase) % 6];
            if (neu()) rr_fill(12 + i * 4, y - hh / 2, 13 + i * 4, y + hh / 2, 1, col);
            else       fb_fill(12 + i * 4, y - hh / 2, 2, hh, col);
        }
        t_lm(40, y, "语音播报中", FACE_CN10, col);
    } else {
        bool on = (net->state == NET_CONNECTED);
        uint16_t dotc = on ? (neu() ? U_MINT : N_MINT) : (neu() ? U_AMBER : N_AMBER);
        int dx = 15;
        if (neu()) rr_fill(dx - 3, y - 3, dx + 3, y + 3, 4, dotc);
        else {
            glow_dot(dx, y, 6, dotc, 80);
            for (int d = -2; d <= 2; d++) fb_fill(dx - 2, y + d, 5, 1, dotc);
            for (int d = -1; d <= 1; d++) fb_fill(dx + d, y - 2, 1, 5, dotc);
        }
        char line[80];
        if (on && land) snprintf(line, sizeof(line), "WiFi 已连接 · %s", net->ssid);
        else            snprintf(line, sizeof(line), "WiFi %s", net_state_text());
        t_lm(23, y, line, FACE_CN10, on ? c_txt2() : c_txt3());
    }
    char tgt[32];
    snprintf(tgt, sizeof(tgt), "TGT %04d·%02d·%02d",
             s_clk.retire_y, s_clk.retire_m, s_clk.retire_d);
    t_rm(land ? 312 : 232, y, tgt, FACE_AS8, c_txt3());
}
// ---------------------------------------------------------------------------
// 播报高亮：每帧"擦边带 → 重描边 → 光斑绕一圈"，播报结束后整条框擦净
// 只擦描边所在的窄边带（±4px），不碰卡片内部，所以不会把动态数字刷回静态旧值
// ---------------------------------------------------------------------------
#define HL_GAP   4
#define HL_MIN_R 8
typedef struct { int x0, y0, x1, y1, r, cut, m; } fbox_t;
static fbox_t s_hl_box;
static int s_hl_blk = BLK_NONE;
static int s_hl_phase = 0;

// 区块 → 外框几何（全部取自布局宏，布局改了自动跟随）
static bool frame_box(int blk, bool land, fbox_t *b)
{
    if (blk == BLK_NONE) return false;
    b->cut = 8; b->m = 2 | 8; b->r = 10;
    if (th2()) {                            // 新主题：圆角描边
        b->cut = 0; b->m = 0;
        if (land) {
            switch (blk) {
            case BLK_CLOCK:        { int q[4] = { R2_CLK_HIT }; b->x0=q[0]; b->y0=q[1]; b->x1=q[2]; b->y1=q[3]; b->r = 8;  break; }
            case BLK_TODAY:        { int q[4] = { R2_TODAY };   b->x0=q[0]; b->y0=q[1]; b->x1=q[2]; b->y1=q[3]; b->r = 13; break; }
            case BLK_TOMORROW:     { int q[4] = { R2_TMR };     b->x0=q[0]; b->y0=q[1]; b->x1=q[2]; b->y1=q[3]; b->r = 13; break; }
            case BLK_COUNTDOWN:    { int q[4] = { R2_CORE };    b->x0=q[0]; b->y0=q[1]; b->x1=q[2]; b->y1=q[3]; b->r = 13; break; }
            case BLK_RETIRE_DAYS:  { int q[4] = { R2_DAYS };    b->x0=q[0]; b->y0=q[1]; b->x1=q[2]; b->y1=q[3]; b->r = 13; break; }
            case BLK_RETIRE_YEARS: { int q[4] = { R2_YEAR };    b->x0=q[0]; b->y0=q[1]; b->x1=q[2]; b->y1=q[3]; b->r = 13; break; }
            default:               { int q[4] = { R2_HOUR };    b->x0=q[0]; b->y0=q[1]; b->x1=q[2]; b->y1=q[3]; b->r = 13; break; }
            }
        } else {
            switch (blk) {
            case BLK_CLOCK:        { int q[4] = { Q2_CLK };     b->x0=q[0]; b->y0=q[1]; b->x1=q[2]; b->y1=q[3]; b->r = 12; break; }
            case BLK_TODAY:        { int q[4] = { Q2_TODAY };   b->x0=q[0]; b->y0=q[1]; b->x1=q[2]; b->y1=q[3]; b->r = 12; break; }
            case BLK_TOMORROW:     { int q[4] = { Q2_TMR };     b->x0=q[0]; b->y0=q[1]; b->x1=q[2]; b->y1=q[3]; b->r = 12; break; }
            case BLK_COUNTDOWN:    { int q[4] = { Q2_CORE };    b->x0=q[0]; b->y0=q[1]; b->x1=q[2]; b->y1=q[3]; b->r = 14; break; }
            case BLK_RETIRE_DAYS:  { int q[4] = { Q2_DAYS };    b->x0=q[0]; b->y0=q[1]; b->x1=q[2]; b->y1=q[3]; b->r = 12; break; }
            case BLK_RETIRE_YEARS: { int q[4] = { Q2_YEAR };    b->x0=q[0]; b->y0=q[1]; b->x1=q[2]; b->y1=q[3]; b->r = 12; break; }
            default:               { int q[4] = { Q2_HOUR };    b->x0=q[0]; b->y0=q[1]; b->x1=q[2]; b->y1=q[3]; b->r = 12; break; }
            }
        }
        return true;
    }
    if (land) {                             // 老主题：切角卡片
        switch (blk) {
        case BLK_CLOCK:        { int q[4] = { L_CLK_X0, L_CLK_Y0, L_CLK_X1, L_CLK_Y1 }; b->x0=q[0]; b->y0=q[1]; b->x1=q[2]; b->y1=q[3]; b->cut = 8;  break; }
        case BLK_TODAY:        { int q[4] = { L_TODAY };   b->x0=q[0]; b->y0=q[1]; b->x1=q[2]; b->y1=q[3]; b->cut = 8;  break; }
        case BLK_TOMORROW:     { int q[4] = { L_TMR };     b->x0=q[0]; b->y0=q[1]; b->x1=q[2]; b->y1=q[3]; b->cut = 8;  b->m = 1 | 4; break; }
        case BLK_COUNTDOWN:    { int q[4] = { L_CORE };    b->x0=q[0]; b->y0=q[1]; b->x1=q[2]; b->y1=q[3]; b->cut = 12; break; }
        case BLK_RETIRE_DAYS:  { int q[4] = { L_DAYS };    b->x0=q[0]; b->y0=q[1]; b->x1=q[2]; b->y1=q[3] - 2; b->cut = 10; break; }
        case BLK_RETIRE_YEARS: { int q[4] = { L_YEAR };    b->x0=q[0]; b->y0=q[1]; b->x1=q[2]; b->y1=q[3] - 2; b->cut = 7;  b->m = 1 | 4; break; }
        default:               { int q[4] = { L_HOUR };    b->x0=q[0]; b->y0=q[1]; b->x1=q[2]; b->y1=q[3] - 2; b->cut = 7;  b->m = 1 | 4; break; }
        }
    } else {
        switch (blk) {
        case BLK_CLOCK:        { int q[4] = { P_CLK_X0, P_CLK_Y0, P_CLK_X1, P_CLK_Y1 }; b->x0=q[0]; b->y0=q[1]; b->x1=q[2]; b->y1=q[3]; b->cut = 10; break; }
        case BLK_TODAY:        { int q[4] = { P_TODAY };   b->x0=q[0]; b->y0=q[1]; b->x1=q[2]; b->y1=q[3]; b->cut = 8;  break; }
        case BLK_TOMORROW:     { int q[4] = { P_TMR };     b->x0=q[0]; b->y0=q[1]; b->x1=q[2]; b->y1=q[3]; b->cut = 8;  b->m = 1 | 4; break; }
        case BLK_COUNTDOWN:    { int q[4] = { P_CORE };    b->x0=q[0]; b->y0=q[1]; b->x1=q[2]; b->y1=q[3]; b->cut = 12; break; }
        case BLK_RETIRE_DAYS:  { int q[4] = { P_DAYS };    b->x0=q[0]; b->y0=q[1]; b->x1=q[2]; b->y1=q[3]; b->cut = 10; break; }
        case BLK_RETIRE_YEARS: { int q[4] = { P_YEAR };    b->x0=q[0]; b->y0=q[1]; b->x1=q[2]; b->y1=q[3]; b->cut = 7;  b->m = 1 | 4; break; }
        default:               { int q[4] = { P_HOUR };    b->x0=q[0]; b->y0=q[1]; b->x1=q[2]; b->y1=q[3]; b->cut = 7;  b->m = 1 | 4; break; }
        }
    }
    b->r = b->cut + 2;                      // 拟态柔光比卡片圆角大 2px
    return true;
}

// 播报高亮的擦除：不再从静态层 restore，而是把"画框前"的像素存一份快照，
// 下一帧原样写回。原因：边带/四角与卡片内容重叠是常态（横版"距退休天"的数字
// 就贴着卡片左下圆角），从静态层恢复会把那里的动态数字擦成卡片底色，
// 而 dyn 已经画完不会再补 —— 屏幕上就像"多出一个白框压住了字"。
// 快照最大约 9.1k 像素（横版整宽卡 306×66），12288 够用。
#define HL_SNAP_PX 12288
#define HL_SNAP_RECTS 8
typedef struct { int16_t x0, y0, x1, y1; int off; } snap_r_t;
static snap_r_t s_sr[HL_SNAP_RECTS];
static uint16_t s_snap[HL_SNAP_PX];
static int s_srn, s_snp;

static void snap_save(int x0, int y0, int x1, int y1)
{
    if (!s_fb) return;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > W) x1 = W;
    if (y1 > H) y1 = H;
    if (x1 <= x0 || y1 <= y0) return;
    int w = x1 - x0, n = w * (y1 - y0);
    if (s_srn >= HL_SNAP_RECTS || s_snp + n > HL_SNAP_PX) return;
    s_sr[s_srn].x0 = (int16_t)x0; s_sr[s_srn].y0 = (int16_t)y0;
    s_sr[s_srn].x1 = (int16_t)x1; s_sr[s_srn].y1 = (int16_t)y1;
    s_sr[s_srn].off = s_snp;
    for (int y = y0; y < y1; y++) {
        memcpy(&s_snap[s_snp], s_fb + y * W + x0, (size_t)w * sizeof(uint16_t));
        s_snp += w;
    }
    s_srn++;
}

// 把上一帧存下的像素写回，等于擦掉上一帧的描边与光斑
static void snap_put(void)
{
    for (int i = 0; i < s_srn; i++) {
        int w = s_sr[i].x1 - s_sr[i].x0, off = s_sr[i].off;
        for (int y = s_sr[i].y0; y < s_sr[i].y1; y++) {
            memcpy(s_fb + y * W + s_sr[i].x0, &s_snap[off], (size_t)w * sizeof(uint16_t));
            off += w;
        }
        mark_rows(s_sr[i].y0, s_sr[i].y1);
    }
    s_srn = 0;
    s_snp = 0;
}

// 记录即将被描边/光斑覆盖的区域（画框之前调用）；覆盖范围与 frame_glow/spark 一致
static void frame_snap(const fbox_t *b)
{
    int x0 = b->x0, y0 = b->y0, x1 = b->x1, y1 = b->y1;
    int g = HL_GAP;
    int c = (b->cut > b->r ? b->cut : b->r) + g + 2;
    snap_save(x0, y0 - g, x1 + 1, y0 + g + 1);             // 上带（整宽）
    snap_save(x0, y1 - g, x1 + 1, y1 + g + 1);             // 下带
    snap_save(x0 - g, y0 + g + 1, x0 + g + 1, y1 - g);     // 左带
    snap_save(x1 - g, y0 + g + 1, x1 + g + 1, y1 - g);     // 右带
    snap_save(x0 - g, y0 - g, x0 + c, y0 + c);             // 四角方块（弧 + 光斑拐弯）
    snap_save(x1 - c, y0 - g, x1 + g + 1, y0 + c);
    snap_save(x0 - g, y1 - c, x0 + c, y1 + g + 1);
    snap_save(x1 - c, y1 - c, x1 + g + 1, y1 + g + 1);
}

// 描边（霓虹=荧光外扩；拟态=圆角柔光；新主题=圆角柔光）
static void frame_glow(const fbox_t *b, uint16_t col)
{
    int x0 = b->x0, y0 = b->y0, x1 = b->x1, y1 = b->y1;
    if (th2()) {
        // 只外扩 2px：浅色主题下外扩太宽会让描边看起来像"卡片上多套了一个框"
        for (int k = 2; k >= 1; k--)
            rr_edge(x0 - k, y0 - k, x1 + k, y1 + k, b->r + k, 0, 0, col, (uint8_t)(34 - k * 10));
        rr_edge(x0, y0, x1, y1, b->r, 0, 0, col, 225);
    } else if (neu()) {
        for (int k = 3; k >= 1; k--)
            rr_edge(x0 - k, y0 - k, x1 + k, y1 + k, b->r, 0, 0, col, (uint8_t)(52 - k * 8));
        rr_edge(x0, y0, x1, y1, b->r, 0, 0, col, 210);
        rr_edge(x0 - 1, y0 - 1, x1 + 1, y1 + 1, b->r + 1, 0, 0, col, 110);
    } else {
        neon_frame(x0, y0, x1, y1, b->cut, b->m, col, 3);
    }
}

// 沿圆角矩形周长取点：t=0 从上边左端起，顺时针一圈回到自己
static void frame_point(const fbox_t *b, int t, int *px, int *py)
{
    int x0 = b->x0, y0 = b->y0, x1 = b->x1, y1 = b->y1;
    int w = x1 - x0, h = y1 - y0;
    int r = b->r;
    if (r * 2 > w - 4) r = (w - 4) / 2;
    if (r * 2 > h - 4) r = (h - 4) / 2;
    if (r < HL_MIN_R) r = HL_MIN_R;
    float arc = 1.5707963f * (float)r;
    float total = 2.0f * (float)(w - 2 * r) + 2.0f * (float)(h - 2 * r) + 4.0f * arc;
    float p = total * (float)(t % 1000) / 1000.0f;
    float seg = (float)(w - 2 * r);
    if (p < seg) { *px = x0 + r + (int)p; *py = y0; return; }
    p -= seg;
    if (p < arc) { float a = -1.5707963f + p / (float)r;
        *px = x1 - r + (int)(cosf(a) * (float)r + 0.5f); *py = y0 + r + (int)(sinf(a) * (float)r + 0.5f); return; }
    p -= arc;
    seg = (float)(h - 2 * r);
    if (p < seg) { *px = x1; *py = y0 + r + (int)p; return; }
    p -= seg;
    if (p < arc) { float a = p / (float)r;
        *px = x1 - r + (int)(cosf(a) * (float)r + 0.5f); *py = y1 - r + (int)(sinf(a) * (float)r + 0.5f); return; }
    p -= arc;
    seg = (float)(w - 2 * r);
    if (p < seg) { *px = x1 - r - (int)p; *py = y1; return; }
    p -= seg;
    if (p < arc) { float a = 1.5707963f + p / (float)r;
        *px = x0 + r + (int)(cosf(a) * (float)r + 0.5f); *py = y1 - r + (int)(sinf(a) * (float)r + 0.5f); return; }
    p -= arc;
    seg = (float)(h - 2 * r);
    if (p < seg) { *px = x0; *py = y1 - r - (int)p; return; }
    p -= arc;
    float a = 3.1415926f + p / (float)r;
    *px = x0 + r + (int)(cosf(a) * (float)r + 0.5f);
    *py = y0 + r + (int)(sinf(a) * (float)r + 0.5f);
}

// 光斑：中心提亮到接近白，外圈回落到主题色
// 只画贴边的那部分（距某条边 <= HL_GAP 且不冲出外扩框），保证完全落在
// frame_clear 的擦除带里 —— 否则光斑内侧半边会在播报结束后留残点
static void spark(const fbox_t *b, int x, int y, uint16_t col, int bright)
{
    uint16_t hot = mix565(col, rgb565(255, 255, 255), 175);
    int rad = 4, g = HL_GAP;
    int xa = b->x0 - g, xb = b->x1 + g, ya = b->y0 - g, yb = b->y1 + g;
    for (int dy = -rad; dy <= rad; dy++)
        for (int dx = -rad; dx <= rad; dx++) {
            int px = x + dx, py = y + dy;
            int d2 = dx * dx + dy * dy;
            if (d2 > rad * rad + 1) continue;
            if (px < xa || px > xb || py < ya || py > yb) continue;             // 冲出外扩框
            if (px > b->x0 + g && px < b->x1 - g &&
                py > b->y0 + g && py < b->y1 - g) continue;                     // 落进卡片内部
            int a = (bright * (rad * rad + 2 - d2)) / (rad * rad + 2);
            if (a > 240) a = 240;
            if (a < 24) continue;
            uint16_t c = (a >= 190) ? hot : mix565(col, hot, a / 2);
            fb_blend(px, py, c, a);
        }
}

static void draw_speaking(int blk, uint16_t col, bool land)
{
    snap_put();                              // 先把上一帧的描边/光斑按快照擦回去
    fbox_t b;
    if (blk == BLK_NONE || !frame_box(blk, land, &b)) {
        s_hl_blk = BLK_NONE;
        return;                              // 播报结束：整条框已擦净，回到普通卡片
    }
    if (blk != s_hl_blk || b.x0 != s_hl_box.x0 || b.y0 != s_hl_box.y0 ||
        b.x1 != s_hl_box.x1 || b.y1 != s_hl_box.y1 || b.r != s_hl_box.r) {
        s_hl_box = b;
        s_hl_blk = blk;
        s_hl_phase = 0;
    }
    frame_snap(&b);                          // 记下画框前的像素，供下一帧擦除
    // col 已由调用方按主题调好（浅色主题掺墨压深，避免在奶白卡上泛白成多余的一圈）
    frame_glow(&b, col);                     // 重描边（播报期间一直亮）
    int px, py;
    frame_point(&b, s_hl_phase, &px, &py);   // 光斑 + 两段拖尾，串成流星
    spark(&b, px, py, col, 235);
    frame_point(&b, s_hl_phase - 14, &px, &py);
    spark(&b, px, py, col, 110);
    frame_point(&b, s_hl_phase - 28, &px, &py);
    spark(&b, px, py, col, 55);
    s_hl_phase += 30;
    if (s_hl_phase >= 1000) s_hl_phase -= 1000;
}



// 竖版动态
static void dyn_port(const net_status_t *net)
{
    int st = state_index(s_clk.state);
    uint16_t col = st_col(st);
    uint16_t temp_c = neu() ? U_TEMP : N_TXT;
    uint16_t cond_c = neu() ? U_TEAL : mix565(N_CYAN, N_TXT, 80);

    restore(P_CLK_X0 + 2, P_CLK_Y0 + 2, P_CLK_X1 - 2, P_CLK_Y1 - 2);
    draw_clock(119, 40, FACE_AS27);

    restore(10, 84, 162, 130);
    if (s_w.valid) {
        char t[8];
        snprintf(t, sizeof(t), "%d", round_temp(s_w.temp_now));
        fx_lbase(14, 118, t, FACE_AS50, temp_c, neu() ? 0 : U_TEMP, 0);
        t_lm(14 + tw(t, FACE_AS50) - 2, 96, "°", FACE_AS22, temp_c);
        draw_icon_big(&s_w, 112, 84, 128, 93, cond_c);
        t_cm(114, 116, weather_condition_text(s_w.code_now), FACE_CN11, cond_c);
    } else {
        t_cm(92, 99, "天气不可用", FACE_CN12, c_txt3());
    }

    restore(170, 84, 230, 130);
    if (s_w.valid) {
        char t[16];
        snprintf(t, sizeof(t), "%d~%d", round_temp(s_w.tmin_tom), round_temp(s_w.tmax_tom));
        fx_lm(176, 90, t, FACE_AS13, neu() ? U_VIOLET : mix565(N_VIOLET, N_TXT, 90), neu() ? 0 : N_VIOLET, 0);
        t_lm(176 + tw(t, FACE_AS13) + 1, 92, "°", FACE_AS9, neu() ? U_VIOLET : mix565(N_VIOLET, N_TXT, 90));
        draw_pix_icon(icon_kind_for(s_w.code_tom, true), 184, 102, 1, mix565(cond_c, c_txt3(), 60));
        t_lm(176, 116, weather_condition_text(s_w.code_tom), FACE_CN10, c_txt2());
    } else {
        t_lm(176, 84, "--", FACE_AS13, c_txt3());
        t_lm(176, 116, "未知", FACE_CN10, c_txt3());
    }

    restore(10, 156, 230, 192);
    draw_timer(col, st == 5, 119, 174, FACE_AS31);

    restore(10, 191, 230, 208);
    char lbl[40], val[16]; bool has;
    sub_line(&s_clk, lbl, sizeof(lbl), val, sizeof(val), &has);
    if (has) {
        int w1 = tw(lbl, FACE_CN10), w2 = tw(val, FACE_AS15);
        int x0 = 119 - (w1 + 3 + w2) / 2;
        t_lm(x0, 199, lbl, FACE_CN10, c_txt2());
        t_lm(x0 + w1 + 4, 199, val, FACE_AS15, neu() ? mix565(U_TXT, col, 70) : mix565(col, N_TXT, 185));
    } else {
        t_cm(119, 199, lbl, FACE_CN10, neu() ? mix565(U_TXT, col, 70) : mix565(col, N_TXT, 185));
    }

    restore(12, 206, 228, 228);
    draw_energy();

    char num[24];
    restore(10, 262, 136, 304);
    snprintf(num, sizeof(num), "%.2f", (double)s_clk.retire_sec / 86400.0);
    fx_lbase(18, 294, num, FACE_AS31, neu() ? U_LIME : N_LIME, neu() ? 0 : N_LIME, 0);

    restore(142, 236, 230, 264);
    snprintf(num, sizeof(num), "%.2f", s_clk.retire_days / 365.25f);
    fx_rm(224, 250, num, FACE_AS20, neu() ? U_CYAN : N_CYAN, neu() ? 0 : N_CYAN, 0);

    restore(142, 270, 230, 304);
    snprintf(num, sizeof(num), "%.2f", (double)s_clk.retire_sec / 3600.0);
    fx_rm(222, 290, num, FACE_AS16, neu() ? U_PINK : N_PINK, neu() ? 0 : N_PINK, 0);

    draw_footer(net, col, false);
}

// 横版动态
static void dyn_land(const net_status_t *net)
{
    int st = state_index(s_clk.state);
    uint16_t col = st_col(st);
    uint16_t temp_c = neu() ? U_TEMP : N_TXT;
    uint16_t cond_c = neu() ? U_TEAL : mix565(N_CYAN, N_TXT, 80);

    restore(L_CLK_X0 + 2, L_CLK_Y0 + 2, L_CLK_X1 - 2, L_CLK_Y1 - 2);
    draw_clock(176, 19, FACE_AS22);

    restore(10, 58, 200, 110);
    if (s_w.valid) {
        char t[8];
        snprintf(t, sizeof(t), "%d", round_temp(s_w.temp_now));
        fx_lbase(12, 100, t, FACE_AS50, temp_c, neu() ? 0 : U_TEMP, 0);
        t_lm(12 + tw(t, FACE_AS50) - 2, 80, "°", FACE_AS22, temp_c);
        draw_icon_big(&s_w, 96, 62, 110, 74, cond_c);
        t_lm(140, 96, weather_condition_text(s_w.code_now), FACE_CN11, neu() ? U_TXT : N_TXT);
    } else {
        t_cm(104, 76, "天气不可用", FACE_CN12, c_txt3());
    }

    restore(208, 58, 312, 110);
    if (s_w.valid) {
        char t[16];
        snprintf(t, sizeof(t), "%d~%d", round_temp(s_w.tmin_tom), round_temp(s_w.tmax_tom));
        fx_at(212, 62, t, FACE_AS17, neu() ? U_VIOLET : mix565(N_VIOLET, N_TXT, 90), neu() ? 0 : N_VIOLET, 0);
        t_lm(212 + tw(t, FACE_AS17) + 1, 68, "°", FACE_AS9, neu() ? U_VIOLET : mix565(N_VIOLET, N_TXT, 90));
        draw_pix_icon(icon_kind_for(s_w.code_tom, false), 284, 64, 1, mix565(cond_c, c_txt3(), 60));
        t_lm(212, 92, weather_condition_text(s_w.code_tom), FACE_CN11, c_txt2());
    } else {
        t_lm(212, 68, "--", FACE_AS17, c_txt3());
        t_lm(212, 88, "未知", FACE_CN11, c_txt3());
    }

    restore(12, 130, 308, 154);
    draw_timer(col, st == 5, 160, 143, FACE_AS24);

    restore(60, 156, 260, 173);
    char lbl[40], val[16]; bool has;
    sub_line(&s_clk, lbl, sizeof(lbl), val, sizeof(val), &has);
    if (has) {
        int w1 = tw(lbl, FACE_CN10), w2 = tw(val, FACE_AS15);
        int x0 = 160 - (w1 + 3 + w2) / 2;
        t_lm(x0, 163, lbl, FACE_CN10, c_txt2());
        t_lm(x0 + w1 + 4, 163, val, FACE_AS15, neu() ? mix565(U_TXT, col, 70) : mix565(col, N_TXT, 185));
    } else {
        t_cm(160, 163, lbl, FACE_CN10, neu() ? mix565(U_TXT, col, 70) : mix565(col, N_TXT, 185));
    }

    restore(16, 172, 300, 192);
    draw_energy();

    char num[24];
    restore(10, 204, 124, 232);
    snprintf(num, sizeof(num), "%.2f", (double)s_clk.retire_sec / 86400.0);
    fx_lbase(14, 226, num, FACE_AS20, neu() ? U_LIME : N_LIME, neu() ? 0 : N_LIME, 0);

    restore(130, 204, 194, 232);
    snprintf(num, sizeof(num), "%.2f", s_clk.retire_days / 365.25f);
    fx_rm(188, 219, num, FACE_AS20, neu() ? U_CYAN : N_CYAN, neu() ? 0 : N_CYAN, 0);

    restore(200, 204, 312, 232);
    snprintf(num, sizeof(num), "%.2f", (double)s_clk.retire_sec / 3600.0);
    fx_rm(306, 220, num, FACE_AS17, neu() ? U_PINK : N_PINK, neu() ? 0 : N_PINK, 0);

    draw_footer(net, col, true);
}

// ============================================================================
// 主题 C/D：暮色湖面（深，默认）/ 日出云海（浅）
//   主视觉 = 环形上班进度，环按 上午 / 午休 / 下午 三段分色（段间留缝），
//   已走段实色、当前段走到实时端点、未走段极淡底环；环外保留完整下班倒计时。
// ============================================================================
typedef struct {
    uint16_t bg0, bg1, card, sh, hi, ink, ink2, ink3, accent, temp,
             blue, green, gold, pink, sep, track;
    uint16_t s1[2], s2[2], s3[2];
    bool dark;
} skin_t;

static const skin_t SKIN_DAWN = {
    rgb565(252, 240, 228), rgb565(243, 224, 207), rgb565(255, 253, 249),
    rgb565(214, 186, 160), rgb565(255, 255, 255),
    rgb565(59, 41, 32), rgb565(140, 110, 92), rgb565(168, 140, 120),
    rgb565(196, 104, 63), rgb565(206, 90, 50),
    rgb565(92, 138, 176), rgb565(72, 148, 118), rgb565(198, 142, 56),
    rgb565(190, 96, 110), rgb565(234, 214, 195), rgb565(226, 205, 186),
    { rgb565(232, 168, 110), rgb565(192, 106, 58) },
    { rgb565(216, 140, 150), rgb565(176, 88, 108) },
    { rgb565(152, 174, 204), rgb565(86, 122, 164) },
    false,
};
static const skin_t SKIN_DUSK = {
    rgb565(8, 18, 30), rgb565(14, 34, 56), rgb565(19, 35, 54),
    rgb565(4, 10, 18), rgb565(90, 150, 200),
    rgb565(232, 244, 255), rgb565(146, 180, 210), rgb565(96, 130, 162),
    rgb565(159, 214, 247), rgb565(255, 168, 116),
    rgb565(108, 178, 232), rgb565(82, 199, 196), rgb565(224, 180, 92),
    rgb565(168, 142, 214), rgb565(34, 56, 82), rgb565(26, 44, 66),
    { rgb565(208, 240, 255), rgb565(88, 158, 210) },
    { rgb565(198, 182, 244), rgb565(118, 100, 196) },
    { rgb565(140, 226, 218), rgb565(58, 156, 152) },
    true,
};

static inline const skin_t *skin(void) { return s_theme == UI_THEME_DAWN ? &SKIN_DAWN : &SKIN_DUSK; }

static void rr_fill_a(int x0, int y0, int x1, int y1, int r, uint16_t col, int a)
{
    if (r < 1) { for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) fb_blend(x, y, col, a); return; }
    for (int y = y0; y <= y1; y++) {
        int dy = 0;
        if (y < y0 + r) dy = y0 + r - y;
        else if (y > y1 - r) dy = y - (y1 - r);
        int dx = dy > 0 ? r - isqrt_i(r * r - dy * dy) : 0;
        for (int x = x0 + dx; x <= x1 - dx; x++) fb_blend(x, y, col, a);
    }
}
// 圆角柔影卡片：投影 → 体 → 1px 亮边（深色另加顶部受光）
static void sk_card(int x0, int y0, int x1, int y1, int r)
{
    const skin_t *k = skin();
    for (int k2 = 3; k2 >= 1; k2--)
        rr_fill_a(x0 - k2, y0 + k2, x1 + k2, y1 + k2 + 1, r + k2, k->sh, k->dark ? 26 : 16);
    rr_fill(x0, y0, x1, y1, r, k->card);
    rr_edge(x0, y0, x1, y1, r, -1, -1, k->hi, k->dark ? 44 : 120);
    if (k->dark) {
        for (int x = x0 + r; x <= x1 - r; x++) fb_blend(x, y0 + 1, k->hi, 18);
    }
}
static void paint_bg2(void)
{
    const skin_t *k = skin();
    for (int y = 0; y < H; y++) {
        uint16_t base = mix565(k->bg0, k->bg1, y * 255 / (H - 1));
        uint16_t *row = s_fb + y * W;
        for (int x = 0; x < W; x++) row[x] = base;
    }
    for (int y = 0; y < H * 45 / 100; y++)
        for (int x = 0; x < W; x++) {
            int tx = (x * 256) / (W * 6 / 10 + 1), ty = (y * 256) / (H * 4 / 10 + 1);
            int t = tx + ty;
            if (t < 200) fb_blend(x, y, k->hi, (200 - t) * (k->dark ? 26 : 52) / 200);
        }
    mark_rows(0, H);
}

// ---- 三段进度：按作息等比映射到整环 ----
static int s2_f1x1000, s2_f2x1000;
static void seg2_bounds(void)
{
    int t0 = (int)cfg_wsec(0), t1 = (int)cfg_wsec(1), t2 = (int)cfg_wsec(2), t3 = (int)cfg_wsec(3);
    int tot = t3 - t0;
    if (tot < 60) tot = 60;
    int f1 = (t1 - t0) * 1000 / tot, f2 = (t2 - t0) * 1000 / tot;
    if (f1 < 30) f1 = 30;
    if (f2 < f1 + 20) f2 = f1 + 20;
    if (f2 > 970) f2 = 970;
    s2_f1x1000 = f1;
    s2_f2x1000 = f2;
}
static float prog2(void)
{
    app_cfg_t *c = cfg_get();
    int t0 = (int)cfg_wsec(0), t3 = (int)cfg_wsec(3);
    int ns = s_clk.now.tm_hour * 3600 + s_clk.now.tm_min * 60 + s_clk.now.tm_sec;
    if (s_clk.state == STATE_REST || s_clk.state == STATE_BEFORE_WORK) return 0.0f;
    if (s_clk.state == STATE_AFTER_WORK) return 1.0f;
    (void)c;
    int tot = t3 - t0;
    if (tot <= 0) return 0.0f;
    float v = (float)(ns - t0) / (float)tot;
    if (v < 0.0f) v = 0.0f;
    if (v > 1.0f) v = 1.0f;
    return v;
}
static inline const uint16_t *seg2_cols(int i, const skin_t *k)
{
    return i == 0 ? k->s1 : (i == 1 ? k->s2 : k->s3);
}

static void dot2(int cx, int cy, int r, uint16_t edge, uint16_t fill)
{
    for (int dy = -r - 1; dy <= r + 1; dy++)
        for (int dx = -r - 1; dx <= r + 1; dx++)
            if (dx * dx + dy * dy <= (r + 1) * (r + 1)) fb_blend(cx + dx, cy + dy, edge, 255);
    for (int dy = -r; dy <= r; dy++)
        for (int dx = -r; dx <= r; dx++)
            if (dx * dx + dy * dy <= r * r) fb_blend(cx + dx, cy + dy, fill, 255);
}
// 环形：三段渐变 + 段间细缝 + 未走底环；prog 0..1（0 在 12 点，顺时针）
static void ring2(int cx, int cy, int ro, int ri, float prog)
{
    const skin_t *k = skin();
    int gap = 1.2f * 0.5f * 0.0f;   // 占位，实际用下面 1.2 度
    (void)gap;
    float f1 = s2_f1x1000 / 1000.0f, f2 = s2_f2x1000 / 1000.0f;
    float pg = prog * 1000.0f;
    for (int y = cy - ro; y <= cy + ro; y++) {
        if (y < 0 || y >= H) continue;
        for (int x = cx - ro; x <= cx + ro; x++) {
            if (x < 0 || x >= W) continue;
            int dx = x - cx, dy = y - cy;
            int d2 = dx * dx + dy * dy;
            if (d2 > ro * ro || d2 < ri * ri) continue;
            float d = sqrtf((float)d2);
            float aa = 1.0f;
            float vo = ro - 0.5f - d;               // 外缘
            float vi = d - (ri - 0.5f);             // 内缘
            if (vo < aa) aa = vo;
            if (vi < aa) aa = vi;
            if (aa <= 0.05f) continue;
            float ang = atan2f((float)dx, -(float)dy) * 57.2957795f;
            if (ang < 0.0f) ang += 360.0f;
            float a01 = ang / 360.0f;
            int si = (a01 < f1) ? 0 : ((a01 < f2) ? 1 : 2);
            float lo = ((si == 0) ? 0.0f : ((si == 1) ? f1 : f2)) * 360.0f + 1.2f;
            float hi = ((si == 0) ? f1 : ((si == 1) ? f2 : 1.0f)) * 360.0f - 1.2f;
            float al = ang - lo + 0.5f, ah = hi - ang + 0.5f;
            if (al < aa) aa = al;
            if (ah < aa) aa = ah;
            if (aa <= 0.05f) continue;
            const uint16_t *c2 = seg2_cols(si, k);
            uint16_t col;
            if (a01 * 1000.0f <= pg) {
                float t = (ang - lo) / (hi - lo);
                col = mix565(c2[0], c2[1], (int)(t * 255.0f));
            } else {
                col = mix565(c2[0], k->dark ? k->track : k->card, k->dark ? 214 : 210);
            }
            fb_blend(x, y, col, (int)(aa * 255.0f));
        }
    }
    // 端点：起点 + 当前进度（落在当前段色上）
    int rmid = (ro + ri) / 2;
    int rad = (ro - ri) * 62 / 200;
    if (rad < 2) rad = 2;
    float ends[2] = { 0.0f, prog };
    for (int e = 0; e < 2; e++) {
        float a = ends[e] * 6.2831853f;
        int px = cx + (int)(sinf(a) * rmid + 0.5f);
        int py = cy - (int)(cosf(a) * rmid + 0.5f);
        float ap = ends[e];
        int se = (ap < f1) ? 0 : ((ap < f2) ? 1 : 2);
        const uint16_t *c2 = seg2_cols(se, k);
        uint16_t base = (e == 0) ? c2[0] : c2[1];
        dot2(px, py, rad, mix565(base, k->ink, 90), k->dark ? rgb565(232, 244, 255) : rgb565(255, 255, 255));
    }
}

// 时钟（只数字 / 数字+日期）
static void clk2_num(int cx, int cy, font_face_id_t f)
{
    char ts[20];
    if (s_clk.now.tm_year + 1900 < 2025) snprintf(ts, sizeof(ts), "--:--:--.--");
    else snprintf(ts, sizeof(ts), "%02d:%02d:%02d%s", s_clk.now.tm_hour, s_clk.now.tm_min,
                  s_clk.now.tm_sec, "");
    t_cm(cx, cy, ts, f, skin()->ink);
}
static void clk2_date(int xr, int cy)
{
    const skin_t *k = skin();
    char d1[16], d2[8];
    if (s_clk.now.tm_year + 1900 < 2025) { snprintf(d1, sizeof(d1), "--:--"); snprintf(d2, sizeof(d2), "---"); }
    else {
        snprintf(d1, sizeof(d1), "%02d-%02d", s_clk.now.tm_mon + 1, s_clk.now.tm_mday);
        snprintf(d2, sizeof(d2), "%s", WD[s_clk.now.tm_wday % 7]);
    }
    int w2 = tw(d2, FACE_AS9);
    t_rm(xr, cy, d2, FACE_AS9, k->ink3);
    t_rm(xr - w2 - 4, cy, d1, FACE_AS9, k->ink2);
}
// 顶栏：状态点（WiFi）+ 尊贵的X先生
static void top2(int y, int x0, const net_status_t *net)
{
    const skin_t *k = skin();
    bool on = (net && net->state == NET_CONNECTED);
    uint16_t dc = on ? (k->dark ? k->green : k->green) : k->gold;
    for (int dy = -3; dy <= 3; dy++)
        for (int dx = -3; dx <= 3; dx++)
            if (dx * dx + dy * dy <= 9) fb_blend(x0 + dx, y + dy, dc, 255);
    char b[64];
    snprintf(b, sizeof(b), "尊贵的%s", cfg_name());
    t_lm(x0 + 12, y, b, FACE_CN11, k->ink);
}

// 环外那行大数字的口径：上班时段一律“距今日下班”，下班后改成“距下次上班”
// （标签画在静态层，状态变了会整屏重建，动态层只刷数字）
static const char *off_lbl(void)
{
    switch (s_clk.state) {
    case STATE_AFTER_WORK: return "距上班";
    case STATE_REST:       return "休息中";
    default:               return "距下班";
    }
}
static int64_t off_sec(void)
{
    switch (s_clk.state) {
    case STATE_AFTER_WORK: return s_clk.to_work_sec;
    case STATE_REST:       return 0;
    default:               return s_clk.pm_end_sec;
    }
}

// ---- 静态层 ----
#define SKCARD(q, rr) do { int _q4[4] = { q }; sk_card(_q4[0], _q4[1], _q4[2], _q4[3], rr); } while (0)

static void static2(int st)
{
    const skin_t *k = skin();
    seg2_bounds();
    paint_bg2();
    if (s_land) {
        SKCARD(R2_CORE, 13); SKCARD(R2_TODAY, 13); SKCARD(R2_TMR, 13); SKCARD(R2_RET, 13);
        // 环底环（未走部分）先打底，动态层只补已走部分
        ring2(R2_RCX, R2_RCY, R2_RO, R2_RI, 0.0f);
        t_lm(162, 37, "今日·南沙", FACE_CN10, k->ink2);
        t_lm(162, 117, "明日", FACE_CN10, k->ink2);
        t_lm(16, 156, off_lbl(), FACE_CN10, k->ink2);
        app_cfg_t *c = cfg_get();
        char sp[24];
        snprintf(sp, sizeof(sp), "%02d:%02d-%02d:%02d", c->w[0][0], c->w[0][1], c->w[3][0], c->w[3][1]);
        t_rm(142, 156, sp, FACE_AS9, k->ink3);
        fb_fill(108, 182, 1, 42, k->sep);
        fb_fill(212, 182, 1, 42, k->sep);
        t_lm(14, 186, "距退休", FACE_CN10, k->ink3);
        t_lm(14 + tw("距退休", FACE_CN10) + 3, 186, "天", FACE_CN10, k->ink3);
        t_lm(118, 186, "年", FACE_CN10, k->ink3);
        t_lm(222, 186, "小时", FACE_CN10, k->ink3);
    } else {
        SKCARD(Q2_CLK, 12); SKCARD(Q2_CORE, 14);
        SKCARD(Q2_TODAY, 12); SKCARD(Q2_TMR, 12); SKCARD(Q2_RET, 12);
        ring2(Q2_RCX, Q2_RCY, Q2_RO, Q2_RI, 0.0f);
        t_lm(14, 224, "今日·南沙", FACE_CN10, k->ink2);
        t_lm(130, 224, "明日", FACE_CN10, k->ink2);
        t_lm(18, 176, off_lbl(), FACE_CN10, k->ink2);
        app_cfg_t *c = cfg_get();
        char sp[24];
        snprintf(sp, sizeof(sp), "%02d:%02d-%02d:%02d", c->w[0][0], c->w[0][1], c->w[3][0], c->w[3][1]);
        t_rm(222, 176, sp, FACE_AS9, k->ink3);
        fb_fill(18, 164, 204, 1, k->sep);
        fb_fill(82, 278, 1, 30, k->sep);
        fb_fill(160, 278, 1, 30, k->sep);
        t_lm(12, 280, "距退休", FACE_CN10, k->ink3);
        t_lm(12 + tw("距退休", FACE_CN10) + 2, 280, "天", FACE_CN10, k->ink3);
        t_lm(90, 280, "年", FACE_CN10, k->ink3);
        t_lm(168, 280, "小时", FACE_CN10, k->ink3);
    }
    (void)st;
}

// ---- 动态层 ----
static int s2_pct = -1, s2_st = -1;

static void dial2(int cx, int cy, int ro, int ri, bool land)
{
    const skin_t *k = skin();
    float prog = prog2();
    int pct = (int)(prog * 1000.0f + 0.5f);
    int st = state_index(s_clk.state);
    if (pct == s2_pct && st == s2_st) return;
    s2_pct = pct;
    s2_st = st;

    int box = ro + 3;
    restore(cx - box, cy - box, cx + box + 1, cy + box + 1);
    ring2(cx, cy, ro, ri, prog);

    // 中心：总百分比 + 当前时段名
    // 注意：AS 系列点阵面只收了数字和 : . - ° 等 15 个字形，没有 '%'（会画成空白），
    //      百分号改从 CN11 面取（GB2312 全字符面里含 '%'）
    char pc[8];
    snprintf(pc, sizeof(pc), "%d", (int)(prog * 100.0f + 0.5f));
    float f1 = s2_f1x1000 / 1000.0f, f2 = s2_f2x1000 / 1000.0f;
    int si = (prog < f1) ? 0 : ((prog < f2) ? 1 : 2);
    const uint16_t *c2 = seg2_cols(si, k);
    int wp = tw("%", FACE_CN11);
    if (land) {
        int wn = tw(pc, FACE_AS20);
        int x0 = cx - (wn + wp) / 2;
        t_lm(x0, cy - 6, pc, FACE_AS20, c2[1]);
        t_lm(x0 + wn + 1, cy - 1, "%", FACE_CN11, c2[1]);
        t_cm(cx, cy + 11, STATE_CN[st], FACE_CN10, k->ink3);
    } else {
        int wn = tw(pc, FACE_AS22);
        int x0 = cx - (wn + wp) / 2;
        t_lm(x0, cy - 8, pc, FACE_AS22, c2[1]);
        t_lm(x0 + wn + 1, cy - 3, "%", FACE_CN11, c2[1]);
        t_cm(cx, cy + 13, STATE_CN[st], FACE_CN12, k->ink3);
    }
}

static void weather2(bool land, const weather_t *w)
{
    const skin_t *k = skin();
    if (land) {
        restore(158, 44, 312, 98);
        if (w->valid) {
            char t[8];
            snprintf(t, sizeof(t), "%d", round_temp(w->temp_now));
            fx_lbase(162, 92, t, FACE_AS31, k->temp, 0, 0);
            t_lm(162 + tw(t, FACE_AS31) - 3, 74, "°", FACE_AS17, k->temp);
            draw_pix_icon(icon_kind_for(w->code_now, false), 232, 42, 2, k->blue);
            t_cm(256, 76, weather_condition_text(w->code_now), FACE_CN10, k->ink2);
        } else {
            t_cm(232, 68, "天气不可用", FACE_CN12, k->ink3);
        }
        restore(158, 110, 312, 166);
        if (w->valid) {
            char t[16];
            snprintf(t, sizeof(t), "%d-%d", round_temp(w->tmin_tom), round_temp(w->tmax_tom));
            t_lm(162, 134, t, FACE_AS17, k->green);
            draw_pix_icon(icon_kind_for(w->code_tom, false), 232, 120, 2, k->gold);
            t_cm(256, 148, weather_condition_text(w->code_tom), FACE_CN10, k->ink2);
        } else {
            t_lm(162, 132, "--", FACE_AS17, k->ink3);
        }
    } else {
        restore(10, 230, 116, 266);
        if (w->valid) {
            char t[8];
            snprintf(t, sizeof(t), "%d", round_temp(w->temp_now));
            fx_lbase(14, 258, t, FACE_AS31, k->temp, 0, 0);
            t_lm(14 + tw(t, FACE_AS31) - 3, 244, "°", FACE_AS17, k->temp);
            draw_pix_icon(icon_kind_for(w->code_now, true), 70, 232, 2, k->blue);
            t_cm(94, 258, weather_condition_text(w->code_now), FACE_CN10, k->ink2);
        } else {
            t_cm(62, 248, "天气不可用", FACE_CN12, k->ink3);
        }
        restore(126, 230, 232, 266);
        if (w->valid) {
            char t[16];
            snprintf(t, sizeof(t), "%d-%d", round_temp(w->tmin_tom), round_temp(w->tmax_tom));
            t_lm(130, 246, t, FACE_AS17, k->green);
            draw_pix_icon(icon_kind_for(w->code_tom, true), 190, 232, 2, k->gold);
            t_cm(200, 258, weather_condition_text(w->code_tom), FACE_CN10, k->ink2);
        } else {
            t_lm(130, 246, "--", FACE_AS17, k->ink3);
        }
    }
}

// 环外大数字的取时刻度见上面的 off_lbl / off_sec
static void retires2(bool land)
{
    const skin_t *k = skin();
    char num[24];
    if (land) {
        restore(12, 190, 104, 230);
        snprintf(num, sizeof(num), "%.2f", (double)s_clk.retire_sec / 86400.0);
        fx_lbase(14, 220, num, FACE_AS20, k->gold, 0, 0);
        restore(116, 190, 208, 230);
        snprintf(num, sizeof(num), "%.2f", s_clk.retire_days / 365.25f);
        fx_lbase(118, 220, num, FACE_AS20, k->blue, 0, 0);
        restore(220, 190, 313, 230);
        snprintf(num, sizeof(num), "%.2f", (double)s_clk.retire_sec / 3600.0);
        fx_lbase(222, 219, num, FACE_AS15, k->pink, 0, 0);
    } else {
        restore(10, 286, 82, 312);
        snprintf(num, sizeof(num), "%.2f", (double)s_clk.retire_sec / 86400.0);
        fx_lbase(12, 304, num, FACE_AS15, k->gold, 0, 0);
        restore(86, 286, 160, 312);
        snprintf(num, sizeof(num), "%.2f", s_clk.retire_days / 365.25f);
        fx_lbase(90, 304, num, FACE_AS15, k->blue, 0, 0);
        restore(164, 286, 233, 312);
        snprintf(num, sizeof(num), "%.2f", (double)s_clk.retire_sec / 3600.0);
        fx_lbase(164, 304, num, FACE_AS13, k->pink, 0, 0);
    }
}

static void dyn2(const net_status_t *net, bool full)
{
    const skin_t *k = skin();
    char buf[24];
    if (s_land) {
        restore(4, 2, 96, 26);                  // 顶栏左（状态点+名字）
        top2(R2_TOP_Y, 9, net);
        restore(96, 2, 226, 28);                // 顶栏时钟
        clk2_num(168, 14, FACE_AS17);
        restore(240, 0, 316, 26);               // 顶栏右（日期；也是 WiFi 入口）
        clk2_date(311, 14);
        if (full) {
            char hms[24];
            fmt_hms_cs(off_sec(), hms, sizeof(hms));
            restore(14, 124, 142, 151);
            t_cm(78, 137, hms, FACE_AS17, k->accent);
        }
    } else {
        restore(6, 0, 148, 22);
        top2(Q2_TOP_Y, 11, net);
        restore(148, 0, 234, 22);
        clk2_date(232, Q2_TOP_Y);
        restore(8, 24, 232, 56);                // 时钟卡内数字
        clk2_num(120, 40, FACE_AS27);
        if (full) {
            char hms[24];
            fmt_hms_cs(off_sec(), hms, sizeof(hms));
            restore(14, 178, 228, 206);
            t_cm(120, 193, hms, FACE_AS23, k->accent);
        }
    }
    dial2(s_land ? R2_RCX : Q2_RCX, s_land ? R2_RCY : Q2_RCY,
          s_land ? R2_RO : Q2_RO, s_land ? R2_RI : Q2_RI, s_land);
    weather2(s_land, &s_w);
    retires2(s_land);
    (void)buf;
}

static void tick2(void)
{
    if (s_land) {
        restore(96, 2, 226, 28);
        clk2_num(168, 14, FACE_AS17);
        char hms[24];
        fmt_hms_cs(off_sec(), hms, sizeof(hms));
        restore(14, 124, 142, 151);
        t_cm(78, 137, hms, FACE_AS17, skin()->accent);
    } else {
        restore(8, 24, 232, 56);
        clk2_num(120, 40, FACE_AS27);
        char hms[24];
        fmt_hms_cs(off_sec(), hms, sizeof(hms));
        restore(14, 178, 228, 206);
        t_cm(120, 193, hms, FACE_AS23, skin()->accent);
    }
}

// ============================================================================
// 静态层缓存 / 入口
// ============================================================================
static int static_key(void)
{
    return (int)s_theme * 1000 + (s_land ? 100 : 0) + (s_screen == UI_WIFI ? 10 : 0) + state_index(s_clk.state);
}
static void build_static(void)
{
    int st = state_index(s_clk.state);
    if (s_screen == UI_WIFI) static_wifi(s_land);
    else if (th2())          static2(st);
    else if (s_land)         static_land(st);
    else                     static_port(st);
    if (s_st) memcpy(s_st, s_fb, (size_t)W * H * sizeof(uint16_t));
    s_srn = 0; s_snp = 0;            // 整屏重建会把旧描边一起覆盖，旧快照作废
    s_skey = static_key();
    s2_pct = -1;                     // 静态层重建后强制重画环
    s2_st = -1;
}

void ui_draw_main(const app_clock_t *clk, const weather_t *w, const net_status_t *net)
{
    s_clk = *clk; s_w = *w;
    if (!tts_busy() && s_pending_blk == BLK_NONE) s_speak_blk = BLK_NONE;
    int key = static_key();
    // 只有静态层真的变了才整屏重建 + 推全屏；平时只由动态区的 restore 累积行带。
    // （旧版每秒 memcpy 153KB + 推满屏，是"画面慢半拍"的主要来源）
    if (key != s_skey) build_static();
    if (th2())            dyn2(net, true);
    else if (s_land)      dyn_land(net);
    else                  dyn_port(net);
    uint16_t spc;
    if (th2()) {
        const skin_t *k = skin();
        // 浅色主题：accent 直接描边在奶白卡片上会"泛白"，掺墨色压深一档再画
        spc = k->dark ? k->accent : mix565(k->accent, k->ink, 95);
    } else {
        spc = st_col(state_index(s_clk.state));
    }
    draw_speaking(s_speak_blk, spc, s_land);
}

// 快路径：时钟 + 主倒计时（都带百分位，20ms 一拍）
void ui_draw_tick(const app_clock_t *clk)
{
    s_clk = *clk;
    if (!s_st) return;
    if (s_screen != UI_MAIN) return;
    if (th2()) { tick2(); return; }
    int st = state_index(s_clk.state);
    uint16_t col = st_col(st);
    if (s_land) {
        restore(L_CLK_X0 + 2, L_CLK_Y0 + 2, L_CLK_X1 - 2, L_CLK_Y1 - 2);
        draw_clock(176, 19, FACE_AS22);
        restore(12, 130, 308, 154);
        draw_timer(col, st == 5, 160, 143, FACE_AS24);
    } else {
        restore(P_CLK_X0 + 2, P_CLK_Y0 + 2, P_CLK_X1 - 2, P_CLK_Y1 - 2);
        draw_clock(119, 40, FACE_AS27);
        restore(10, 156, 230, 192);
        draw_timer(col, st == 5, 119, 174, FACE_AS31);
    }
}

void ui_draw_wifi(const net_status_t *net)
{
    int key = static_key();
    if (key != s_skey) build_static();
    dyn_wifi(net, s_land);
}

// ---------- 版式 / 主题 / 屏 ----------
void ui_set_land(bool land)
{
    if (land == s_land) return;
    s_land = land;
    s_fbw = land ? LCD_V_RES : LCD_H_RES;
    s_fbh = land ? LCD_H_RES : LCD_V_RES;
    s_skey = -1;
    bsp_disp_set_land(land);
    bsp_touch_set_land(land);
    if (s_fb) memset(s_fb, 0, (size_t)s_fbw * s_fbh * sizeof(uint16_t));
    ESP_LOGI(TAG, "layout -> %s %dx%d", land ? "LAND" : "PORT", s_fbw, s_fbh);
}
bool ui_is_land(void) { return s_land; }

void ui_set_theme(ui_theme_t t)
{
    if (t == s_theme) return;
    s_theme = t;
    s_skey = -1;
    if (s_fb) memset(s_fb, 0, (size_t)s_fbw * s_fbh * sizeof(uint16_t));
    ESP_LOGI(TAG, "theme -> %s", t == UI_THEME_NEUMO ? "NEUMO" : (t == UI_THEME_NEON ? "NEON" :
             (t == UI_THEME_DAWN ? "DAWN" : "DUSK")));
}
ui_theme_t ui_theme(void) { return s_theme; }

void ui_set_clock(const app_clock_t *c) { s_clk = *c; }
void ui_set_screen(ui_screen_t s) { if (s != s_screen) s_skey = -1; s_screen = s; }
ui_screen_t ui_current(void) { return s_screen; }

// ---------- 触摸 ----------
typedef struct { int x0, y0, x1, y1, blk; } hit_t;
#define HIT_PUT(q, b) do { int _q[4] = { q }; h[k++] = (hit_t){ _q[0], _q[1], _q[2], _q[3], b }; } while (0)
static void hit_blocks(hit_t *h, int *n)
{
    int k = 0;
    if (s_screen == UI_WIFI) {
        // 返回：状态卡连同底部空白整片可点，怎么点都能回主屏
        if (s_land) HIT_PUT(L_WIFI_BACK, 100);
        else        HIT_PUT(P_WIFI_BACK, 100);
        *n = k; return;
    }
    if (th2()) {
        if (s_land) {
            HIT_PUT(R2_CLK_HIT, BLK_CLOCK);
            HIT_PUT(R2_TODAY, BLK_TODAY);
            HIT_PUT(R2_TMR, BLK_TOMORROW);
            HIT_PUT(R2_CORE, BLK_COUNTDOWN);
            HIT_PUT(R2_DAYS, BLK_RETIRE_DAYS);
            HIT_PUT(R2_YEAR, BLK_RETIRE_YEARS);
            HIT_PUT(R2_HOUR, BLK_RETIRE_HOURS);
            HIT_PUT(R2_WIFI_HIT, 101);
        } else {
            HIT_PUT(Q2_CLK, BLK_CLOCK);
            HIT_PUT(Q2_TODAY, BLK_TODAY);
            HIT_PUT(Q2_TMR, BLK_TOMORROW);
            HIT_PUT(Q2_CORE, BLK_COUNTDOWN);
            HIT_PUT(Q2_DAYS, BLK_RETIRE_DAYS);
            HIT_PUT(Q2_YEAR, BLK_RETIRE_YEARS);
            HIT_PUT(Q2_HOUR, BLK_RETIRE_HOURS);
            HIT_PUT(Q2_WIFI_HIT, 101);
        }
        *n = k; return;
    }
    if (s_land) {
        HIT_PUT(L_CLK, BLK_CLOCK);
        HIT_PUT(L_TODAY, BLK_TODAY);
        HIT_PUT(L_TMR, BLK_TOMORROW);
        HIT_PUT(L_CORE, BLK_COUNTDOWN);
        HIT_PUT(L_DAYS, BLK_RETIRE_DAYS);
        HIT_PUT(L_YEAR, BLK_RETIRE_YEARS);
        HIT_PUT(L_HOUR, BLK_RETIRE_HOURS);
        HIT_PUT(L_WIFI_OPEN, 101);
    } else {
        HIT_PUT(P_CLK, BLK_CLOCK);
        HIT_PUT(P_TODAY, BLK_TODAY);
        HIT_PUT(P_TMR, BLK_TOMORROW);
        HIT_PUT(P_CORE, BLK_COUNTDOWN);
        HIT_PUT(P_DAYS, BLK_RETIRE_DAYS);
        HIT_PUT(P_YEAR, BLK_RETIRE_YEARS);
        HIT_PUT(P_HOUR, BLK_RETIRE_HOURS);
        HIT_PUT(P_WIFI_OPEN, 101);
    }
    *n = k;
}
void ui_handle_tap(int x, int y)
{
    hit_t h[9];
    int n = 0;
    hit_blocks(h, &n);
    for (int i = 0; i < n; i++) {
        if (x >= h[i].x0 && x < h[i].x1 && y >= h[i].y0 && y < h[i].y1) {
            if (h[i].blk == 100) { ui_set_screen(UI_MAIN); s_pending_blk = BLK_NONE; return; }
            if (h[i].blk == 101) { ui_set_screen(UI_WIFI); s_pending_blk = BLK_NONE; return; }
            s_pending_blk = h[i].blk;
            s_speak_blk = h[i].blk;
            ESP_LOGI(TAG, "tap blk=%d at %d,%d", h[i].blk, x, y);
            return;
        }
    }
    ESP_LOGI(TAG, "tap miss %d,%d", x, y);
}
void ui_service_tap(void)
{
    int b = s_pending_blk;
    if (b == BLK_NONE) return;
    s_pending_blk = BLK_NONE;
    switch (b) {
    case BLK_CLOCK:        speak_clock(); break;
    case BLK_TODAY:        speak_today(); break;
    case BLK_TOMORROW:     speak_tomorrow(); break;
    case BLK_COUNTDOWN:    speak_countdown(); break;
    case BLK_RETIRE_DAYS:
    case BLK_RETIRE_YEARS:
    case BLK_RETIRE_HOURS: speak_retire_part(b); break;
    default: break;
    }
}

void ui_init(void)
{
    size_t bytes = (size_t)LCD_V_RES * LCD_H_RES * sizeof(uint16_t);
    s_fb = (uint16_t *)heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    s_st = (uint16_t *)heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!s_fb) { ESP_LOGE(TAG, "fb alloc failed"); return; }
    memset(s_fb, 0, bytes);
    if (!s_st) ESP_LOGW(TAG, "static layer alloc failed, full redraw mode");
    else memset(s_st, 0, bytes);
    s_screen = UI_MAIN;
    s_skey = -1;
    ESP_LOGI(TAG, "ui init fb=%p st=%p free_psram=%u", s_fb, s_st,
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
}

void ui_flush(void)
{
    if (s_dy0 >= s_dy1) return;
    int y0 = s_dy0, y1 = s_dy1;
    if (y0 < 0) y0 = 0;
    if (y1 > H) y1 = H;
    s_dy0 = 1 << 20;
    s_dy1 = -1;
    bsp_disp_flush_rows(s_fb, W, y0, y1);
}

void ui_dump_frame(void)
{
    static const char B64[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    if (!s_fb) return;
    esp_log_level_set("*", ESP_LOG_NONE);
    printf("\nFBDUMP_BEGIN %d %d\n", W, H);
    const uint8_t *p = (const uint8_t *)s_fb;
    size_t total = (size_t)W * H * 2;
    char line[124];
    int li = 0;
    for (size_t i = 0; i < total; i += 3) {
        uint32_t v = (uint32_t)p[i] << 16;
        bool h1 = (i + 1 < total), h2 = (i + 2 < total);
        if (h1) v |= (uint32_t)p[i + 1] << 8;
        if (h2) v |= (uint32_t)p[i + 2];
        line[li++] = B64[(v >> 18) & 63];
        line[li++] = B64[(v >> 12) & 63];
        line[li++] = h1 ? B64[(v >> 6) & 63] : '=';
        line[li++] = h2 ? B64[v & 63] : '=';
        if (li >= 120) { line[li] = '\n'; fwrite(line, 1, (size_t)li + 1, stdout); li = 0; }
    }
    if (li) { line[li] = '\n'; fwrite(line, 1, (size_t)li + 1, stdout); }
    fflush(stdout);
    printf("\nFBDUMP_END\n");
    fflush(stdout);
    esp_log_level_set("*", ESP_LOG_INFO);
}



