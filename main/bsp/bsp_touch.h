// bsp_touch.h —— FT6336G 电容触摸 → 点按事件队列（事件坐标已换算成当前 UI 逻辑坐标）
#pragma once
#include <stdint.h>
#include <stdbool.h>

typedef struct {
    int16_t x, y;
} touch_event_t;

int  bsp_touch_init(void);
bool bsp_touch_next_event(touch_event_t *ev);
// 屏幕转成横版（320x240）后，触摸原始坐标需换行换列再入队
void bsp_touch_set_land(bool land);
// 调试：最近一次点按的原始/换算坐标 + 点按序号（用于校正横版映射）
uint32_t bsp_touch_tap_seq(void);
void     bsp_touch_last_tap(int16_t *rx, int16_t *ry, int16_t *ux, int16_t *uy);
