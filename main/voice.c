// voice.c —— 离线语音片段库读取（多音色包 voice0..3.bin 内嵌）
#include "voice.h"
#include "gen/voice_defs.h"
#include "esp_log.h"
#include "nvs.h"
#include <string.h>

// 每套音色一个 bin（CMake EMBED_FILES 全部内嵌，按索引取）
extern const uint8_t voice0_bin_start[] asm("_binary_voice0_bin_start");
extern const uint8_t voice0_bin_end[]   asm("_binary_voice0_bin_end");
extern const uint8_t voice1_bin_start[] asm("_binary_voice1_bin_start");
extern const uint8_t voice1_bin_end[]   asm("_binary_voice1_bin_end");
extern const uint8_t voice2_bin_start[] asm("_binary_voice2_bin_start");
extern const uint8_t voice2_bin_end[]   asm("_binary_voice2_bin_end");
extern const uint8_t voice3_bin_start[] asm("_binary_voice3_bin_start");
extern const uint8_t voice3_bin_end[]   asm("_binary_voice3_bin_end");

static const uint8_t *const P_START[] = {
    voice0_bin_start, voice1_bin_start, voice2_bin_start, voice3_bin_start
};
static const uint8_t *const P_END[] = {
    voice0_bin_end, voice1_bin_end, voice2_bin_end, voice3_bin_end
};
static const char *const P_NAME[] = { "嗲妹", "甜妹", "温柔", "磁性" };

#define VOICE_PACKS  ((int)(sizeof(P_START) / sizeof(P_START[0])))
#define VOICE_NVS_NS "voice"
#define VOICE_NVS_KEY "pack"

static const char *TAG = "voice";
#define VOICE_HDR 12

static bool s_init = false, s_ok = false;
static uint32_t s_count = 0;
static size_t s_total = 0;
static const uint8_t *s_base = NULL;
static int s_pack = 0;                        // 默认：嗲妹

static uint32_t rd32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

int voice_pack_count(void) { return VOICE_PACKS; }
int voice_pack(void) { return s_pack; }
const char *voice_pack_name(int idx)
{
    if (idx < 0 || idx >= VOICE_PACKS) return "?";
    return P_NAME[idx];
}

static void load_pref(void)
{
    nvs_handle_t h;
    if (nvs_open(VOICE_NVS_NS, NVS_READONLY, &h) == ESP_OK) {
        uint8_t v = 0;
        if (nvs_get_u8(h, VOICE_NVS_KEY, &v) == ESP_OK && v < VOICE_PACKS) s_pack = v;
        nvs_close(h);
    }
}

bool voice_set_pack(int idx)
{
    if (idx < 0 || idx >= VOICE_PACKS) return false;
    if (idx == s_pack && s_ok) return false;
    nvs_handle_t h;
    if (nvs_open(VOICE_NVS_NS, NVS_READWRITE, &h) == ESP_OK) {
        nvs_set_u8(h, VOICE_NVS_KEY, (uint8_t)idx);
        nvs_commit(h);
        nvs_close(h);
    }
    s_pack = idx;
    s_init = false;                            // 重新解析新包
    s_ok = false;
    return true;
}

static void init_once(void)
{
    s_init = true;
    load_pref();
    const uint8_t *p0 = P_START[s_pack];
    s_total = (size_t)(P_END[s_pack] - p0);
    if (s_total < VOICE_HDR || memcmp(p0, "VOC1", 4) != 0) {
        ESP_LOGE(TAG, "bad magic pack=%d (size=%u)", s_pack, (unsigned)s_total);
        return;
    }
    s_count = rd32(p0 + 4);
    if (s_count != (uint32_t)V_CLIP_COUNT || VOICE_HDR + (size_t)s_count * 8 > s_total) {
        ESP_LOGE(TAG, "bad table count=%u expected=%u", (unsigned)s_count, (unsigned)V_CLIP_COUNT);
        return;
    }
    s_base = p0;
    s_ok = true;
    ESP_LOGI(TAG, "offline pack %d(%s) ready clips=%u bytes=%u",
             s_pack, P_NAME[s_pack], (unsigned)s_count, (unsigned)s_total);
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
