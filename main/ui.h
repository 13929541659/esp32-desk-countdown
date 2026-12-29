// ui.h —— 双主题（NEON PULSE 霓虹 / NEUMORPHIC 拟态）× 双版式（竖 240x320 / 横 320x240）
#pragma once
#include <stdbool.h>
#include "clock.h"
#include "weather.h"
#include "net.h"

typedef enum {
    UI_MAIN = 0,
    UI_WIFI,
} ui_screen_t;

typedef enum {
    UI_THEME_NEON = 0,      // 深色赛博霓虹
    UI_THEME_NEUMO = 1,     // 浅色拟态（凸凹柔光）
    UI_THEME_COUNT
} ui_theme_t;

void ui_init(void);
void ui_set_screen(ui_screen_t s);
ui_screen_t ui_current(void);

// 切换版式：false=竖版 240x320，true=横版 320x240；内部同时转屏与触摸映射
void ui_set_land(bool land);
bool ui_is_land(void);

// 切换主题：内部重建静态层，需整屏重绘
void ui_set_theme(ui_theme_t t);
ui_theme_t ui_theme(void);

// 主循环每拍同步一次时钟副本（WiFi 屏顶栏时钟也用它）
void ui_set_clock(const app_clock_t *c);
// 主倒计时末两位百分位（0-99），每 50ms 更新，仅用于显示
void ui_set_centi(int c);

// 绘制各屏（写入帧缓冲，不推屏）
void ui_draw_main(const app_clock_t *clk, const weather_t *w, const net_status_t *net);
void ui_draw_wifi(const net_status_t *net);
// 快路径：只刷新主倒计时数字（50ms 一拍，推屏只推数字带）
void ui_draw_tick(const app_clock_t *clk);

// 触摸分发（只登记意图并立即点亮高亮，播报由 ui_service_tap 执行，保证点击即刷新）
void ui_handle_tap(int x, int y);
// 执行上一拍登记的点按播报（主循环在重绘+推屏之后调用）
void ui_service_tap(void);

// 把帧缓冲（按变化的行带）推到 LCD
void ui_flush(void);

// 调试：帧缓冲以 base64 文本经 stdout 输出（PC 端 fb_dump_decode.py 解码成截图）
void ui_dump_frame(void);
