// voice.h —— 离线语音片段库（main/gen/voice.bin，CMake EMBED_FILES 内嵌进 app）
// voice.bin 格式：magic "VOC1" | u32 count | u32 reserved | count×[u32 offset,u32 len] | MP3 数据（小端）
#pragma once
#include <stdbool.h>
#include <stdint.h>

// 取第 id 段 MP3 的存储位置与长度（直接在 flash 映射区解码，不拷贝）
bool voice_get_clip(uint16_t id, const uint8_t **ptr, uint32_t *len);
uint16_t voice_clip_count(void);