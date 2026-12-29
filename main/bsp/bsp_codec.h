// bsp_codec.h —— ES8311 音频 codec（ES3C28P 板载；喇叭播放 + 小智上行录音）
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

int  bsp_codec_init(void);
bool bsp_codec_ready(void);

// 阻塞写满整块 PCM（int16 单声道）；false = 驱动报错/未就绪。
bool bsp_codec_write(const void *data, size_t bytes);

// 阻塞读满 max_samples 个 int16（16k 单声道麦克风）；返回实际样本数。
int  bsp_codec_read(int16_t *out, int max_samples);

// 切换采样率（按解码得到的采样率动态调整）
bool bsp_codec_set_rate(uint32_t rate);
uint32_t bsp_codec_rate(void);
void bsp_codec_set_volume(int percent);