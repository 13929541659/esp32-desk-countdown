// voice.h —— 离线语音片段库（多音色：main/gen/voice0..3.bin，CMake EMBED_FILES 内嵌进 app）
// voiceN.bin 格式：magic "VOC1" | u32 count | u32 reserved | count×[u32 offset,u32 len] | MP3 数据（小端）
// 每套音色是同一份文案的完整包，切换只是换索引，运行时零成本。
#pragma once
#include <stdbool.h>
#include <stdint.h>

// 取第 id 段 MP3 的存储位置与长度（直接在 flash 映射区解码，不拷贝）
bool voice_get_clip(uint16_t id, const uint8_t **ptr, uint32_t *len);
uint16_t voice_clip_count(void);

// 音色包：当前索引 / 总数 / 名称；切换会写 NVS，下次开机沿用
int         voice_pack(void);
int         voice_pack_count(void);
bool        voice_set_pack(int idx);
const char *voice_pack_name(int idx);
