// tts.h —— 语音播报：在线链路可信时走百度 gettts 流式（预缓冲+keep-alive+最近一句缓存），
//          弱网/未预热/无网/在线失败立即回退内嵌离线语音包（片段拼接播放），点按即播
#pragma once
#include <stdbool.h>
#include <stdint.h>

void tts_init(void);

// 异步播报（立即返回，断网也能播报）：
//   text   ：在线整句文本（可为 ""）
//   clips  ：离线片段 id 序列（可为 NULL）
//   nclips ：片段个数（0..TTS_MAX_CLIPS=28）
// 在线链路可信时用在线整句，否则直接离线片段；忙时排队只保留最后一条。
bool tts_speak_plan(const char *text, const uint16_t *clips, int nclips);
bool tts_busy(void);

// 连接保活/预热（主循环低频调用，非阻塞）：空闲时每 ~12s 续命一次 TLS 连接并记录链路快慢。
void tts_warm(void);

// 整点提示音「嘟」（约 150ms）；正在播报时返回 false（由调用方稍后重试）。
bool tts_beep(void);

// 通用提示音：任意频率（100~4000Hz）/时长（30~400ms），同样在播报中返回 false。
bool tts_beep_f(int freq_hz, int ms);