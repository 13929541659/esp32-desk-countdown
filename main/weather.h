// weather.h —— 中国天气网（南沙 101280112）天气：今日实况 + 次日气温/天气（不含风速、湿度）
#pragma once
#include <stdbool.h>

typedef struct {
    bool  valid;
    float temp_now;      // 当前气温 ℃（实况）
    int   code_now;      // 内部简化天气码
    float tmax_tom;      // 次日最高温 ℃
    float tmin_tom;      // 次日最低温 ℃
    int   code_tom;      // 次日内部简化天气码
} weather_t;

void  weather_fetch(weather_t *w);
// 内部简化天气码 → 短中文文案（晴/多云/阴/雾/毛毛雨/小雨/中雨/大雨/阵雨/雪/雷暴…）
const char *weather_condition_text(int code);