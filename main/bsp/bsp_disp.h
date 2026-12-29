// bsp_disp.h —— ILI9341V 240x320 SPI 屏（可切 320x240 横屏）
#pragma once
#include <stdint.h>
#include <stdbool.h>

int  bsp_disp_init(void);
// 推送 [y0, y1) 行、整宽；内部按 band 分带，带间阻塞等 DMA 完成。
int  bsp_disp_flush_rows(const uint16_t *buf, int w, int y0, int y1);
// 切换方向：false=竖版 240x320，true=横版 320x240（MADCTL 交换行列）。切完需整屏重绘。
int  bsp_disp_set_land(bool land);
bool bsp_disp_is_land(void);
