// font.h —— NEON PULSE 多字号面 4bpp 灰阶点阵字库 API
//   face 由 gen/font_data.h 的 font_face_id_t 指定（数字/英文 Bahnschrift 各变体 + 中文雅黑 Bold 10/12px）
//   绘制坐标 (x, y)：x 为笔位左缘，y 为 ascender 顶（与 PIL anchor "la" 一致）
#pragma once
#include <stdint.h>
#include "gen/font_data.h"

// 返回绘制结束后的笔位 x；y 为 ascender 顶
int font_draw_text(uint16_t *buf, int W, int H, int x, int y,
                   const char *utf8, uint16_t color, font_face_id_t face);
int font_text_width(const char *utf8, font_face_id_t face);
// 视觉中线相对 ascender 顶的偏移（"lm" 锚点换算：y0 = cy - mid）
int font_face_mid(font_face_id_t face);
int font_face_ascent(font_face_id_t face);