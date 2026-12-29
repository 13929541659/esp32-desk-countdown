// voice.c —— 离线语音片段库读取（内嵌 voice.bin）
#include "voice.h"
#include "gen/voice_defs.h"
#include "esp_log.h"
#include <string.h>

extern const uint8_t voice_bin_start[] asm("_binary_voice_bin_start");
extern const uint8_t voice_bin_end[] asm("_binary_voice_bin_end");

static const char *TAG = "voice";
#define VOICE_HDR 12

static bool s_init = false, s_ok = false;
static uint32_t s_count = 0;
static size_t s_total = 0;
static const uint8_t *s_base = NULL;

static uint32_t rd32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void init_once(void)
{
    s_init = true;
    s_total = (size_t)(voice_bin_end - voice_bin_start);
    if (s_total < VOICE_HDR || memcmp(voice_bin_start, "VOC1", 4) != 0) {
        ESP_LOGE(TAG, "bad magic (size=%u)", (unsigned)s_total);
        return;
    }
    s_count = rd32(voice_bin_start + 4);
    if (s_count != (uint32_t)V_CLIP_COUNT || VOICE_HDR + (size_t)s_count * 8 > s_total) {
        ESP_LOGE(TAG, "bad table count=%u expected=%u", (unsigned)s_count, (unsigned)V_CLIP_COUNT);
        return;
    }
    s_base = voice_bin_start;
    s_ok = true;
    ESP_LOGI(TAG, "offline pack ready clips=%u bytes=%u", (unsigned)s_count, (unsigned)s_total);
}

bool voice_get_clip(uint16_t id, const uint8_t **ptr, uint32_t *len)
{
    if (!s_init) init_once();
    if (!s_ok || id >= s_count) return false;
    const uint8_t *e = s_base + VOICE_HDR + (size_t)id * 8;
    uint32_t off = rd32(e), l = rd32(e + 4);
    if (l == 0 || (size_t)off + l > s_total) return false;
    *ptr = s_base + off;
    *len = l;
    return true;
}

uint16_t voice_clip_count(void)
{
    if (!s_init) init_once();
    return (uint16_t)s_count;
}