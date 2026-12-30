// tts.c —— 在线 TTS 语音播报（百度翻译 gettts，整句 MP3：MPEG2 64kbps / 16kHz 单声道）
// 不卡顿的要点：
//   ① 下载与播放解耦：独立下载任务用 keep-alive HTTP 把整句 MP3 顺序写进 PSRAM 固定缓冲，
//      播放侧起播前先预缓冲 TTS_PREBUFFER 字节（≈0.6s 音频），网络抖动只消耗缓冲，不断音；
//   ② keep-alive 复用 TLS 连接，省掉每次握手；连接失效时下载任务立即换新连接重试一次；
//   ③ 最近一句整段 MP3 留在 PSRAM，同一句（天气 / 退休等）再点直接回放（零网络）；
//   ④ 语速用百度 spd 参数（config.h 的 TTS_SPEED，7≈1.5 倍速），下载体积同步减少 1/3；
//   ⑤ 连接保活预热：主循环低频调用 tts_warm()，空闲时用极小请求把 TLS 连接续热；
//      保活请求带短超时，撞上点按时最多只占住连接 0.8s，不会拖慢播报。
// 播报中再次点按只保留最后一句排队；另提供整点提示音 tts_beep()。
#include "tts.h"
#include "net.h"
#include "voice.h"
#include "bsp/bsp_codec.h"
#include "config.h"

#include "esp_log.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "decoder/impl/esp_mp3_dec.h"
#include "esp_audio_types.h"

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>

static const char *TAG = "tts";

#define TTS_TEXT_MAX 240
#define TTS_URL_FMT  "https://fanyi.baidu.com/gettts?lan=zh&text=%s&spd=%d&source=web"
#define TTS_BUF_MAX  (400 * 1024)     // 单句 MP3 上限（约 45s @ spd=7）
#define TTS_PREBUFFER (5 * 1024)      // 起播前预缓冲 ≈0.6s 音频
#define TTS_DL_STACK  6144
#define TTS_WORK_STACK 7168
#define TTS_HTTP_TIMEOUT_MS 3500
#define TTS_WARM_TIMEOUT_MS 800       // 保活请求短超时：撞上点按也不长时间占连接
#define TTS_WARM_INTERVAL_MS 12000    // 连接保活心跳间隔（小于服务端空闲关闭时间）
#define TTS_WARM_FAST_MS 300          // 保活响应快于该值才认为在线链路值得走
#define TTS_UA "Mozilla/5.0 (Windows NT 10.0; Win64; x64)"
#define TTS_WARM_URL "https://fanyi.baidu.com/gettts?lan=zh&text=%E5%97%AF&spd=7&source=web"
#define TTS_MAX_CLIPS 28              // 单次播报离线片段上限（最长“上班前”约 22 段）

typedef struct {
    char     text[TTS_TEXT_MAX + 1];
    uint16_t clips[TTS_MAX_CLIPS];
    uint8_t  nclips;
} tts_job_t;

static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
static volatile bool s_busy = false;
static bool s_has_pending = false;
static tts_job_t s_pending;

static esp_http_client_handle_t s_cli = NULL;
static SemaphoreHandle_t s_http_mux = NULL;  // 串行使用 s_cli（下载 / 保活心跳）
static volatile bool s_warm_running = false;
static volatile bool s_warm_fast = false;       // 最近一次保活成功且耗时短 → 在线链路可信
static volatile TickType_t s_warm_ok_tick = 0;
static TickType_t s_warm_last = 0;

// 最近一次成功合成的 MP3（PSRAM），同一句直接回放
static uint8_t *s_cache = NULL;
static size_t   s_cache_len = 0;
static char     s_cache_key[TTS_TEXT_MAX + 1];

// 当前句子下载缓冲（PSRAM 固定地址，下载任务写、播放任务读）
static uint8_t *s_dl_buf = NULL;
static volatile size_t s_dl_len = 0;        // 已下载字节数
static volatile int    s_dl_state = 0;      // 0=下载中 1=完成 2=失败
static SemaphoreHandle_t s_dl_sem = NULL;   // 下载进度/结束通知

// 解码缓冲放静态区，不占任务栈
static int16_t s_pcm[4096];

static size_t url_encode(const char *in, char *out, size_t cap)
{
    static const char HEX[] = "0123456789ABCDEF";
    size_t o = 0;
    for (const unsigned char *p = (const unsigned char *)in; *p && o + 4 < cap; p++) {
        if ((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') ||
            (*p >= '0' && *p <= '9') || *p == '-' || *p == '_' ||
            *p == '.' || *p == '~') {
            out[o++] = (char)*p;
        } else if (*p == ' ') {
            out[o++] = '%'; out[o++] = '2'; out[o++] = '0';
        } else {
            out[o++] = '%'; out[o++] = HEX[*p >> 4]; out[o++] = HEX[*p & 15];
        }
    }
    out[o] = 0;
    return o;
}

// 一帧解码结果 → 混单声道 / 切采样率 / 写 ES8311
static bool play_pcm(int16_t *pcm, size_t n, uint8_t channel, uint32_t sample_rate,
                     uint32_t *cur_rate, bool *played)
{
    if (channel == 2) {
        if (n % 2) return false;
        n /= 2;
        for (size_t i = 0; i < n; i++)
            pcm[i] = (int16_t)(((int32_t)pcm[2 * i] + pcm[2 * i + 1]) / 2);
    } else if (channel != 1) {
        return false;
    }
    uint32_t rate = sample_rate ? sample_rate : AUDIO_RATE;
    if (rate != *cur_rate) {
        bsp_codec_set_rate(rate);
        *cur_rate = rate;
    }
    size_t off = 0;
    while (off < n) {
        size_t c = n - off;
        if (c > 2048) c = 2048;
        if (!bsp_codec_write(pcm + off, c * sizeof(int16_t))) return false;
        off += c;
        *played = true;
    }
    return true;
}

// 复用 / 新建 keep-alive 客户端（调用方必须持有 s_http_mux）
static bool cli_prepare(const char *url)
{
    if (!s_cli) {
        esp_http_client_config_t cfg = {
            .url = url,
            .timeout_ms = TTS_HTTP_TIMEOUT_MS,
            .crt_bundle_attach = esp_crt_bundle_attach,
            .keep_alive_enable = true,
            .keep_alive_idle = 30,
        };
        s_cli = esp_http_client_init(&cfg);
        if (!s_cli) return false;
        esp_http_client_set_header(s_cli, "User-Agent", TTS_UA);
    } else if (esp_http_client_set_url(s_cli, url) != ESP_OK) {
        return false;
    }
    return true;
}

// 失败后销毁客户端（连接可能已脏）；调用方必须持有 s_http_mux
static void cli_drop(bool opened)
{
    if (!s_cli) return;
    if (opened) esp_http_client_close(s_cli);
    esp_http_client_cleanup(s_cli);
    s_cli = NULL;
}

// 下载任务：把整句 MP3 顺序写入 s_dl_buf，每读到一批 give 一次信号量。
// 复用连接若已被服务端悄悄关闭（首包前就失败且耗时很短），立刻丢弃并用新连接重试一次，
// 避免“旧连接失败 → 哑等重试”把点按延迟拖到数秒。
static void dl_task(void *arg)
{
    char *url = (char *)arg;
    int state = 2;
    int64_t tw0 = esp_timer_get_time();

    xSemaphoreTake(s_http_mux, portMAX_DELAY);
    int wait_ms = (int)((esp_timer_get_time() - tw0) / 1000);
    if (wait_ms > 50) ESP_LOGI(TAG, "dl wait mux %d ms", wait_ms);

    for (int attempt = 0; attempt < 2; attempt++) {
        int64_t t0_us = esp_timer_get_time();
        bool opened = false;
        state = 2;
        s_dl_len = 0;
        if (!cli_prepare(url)) {
            ESP_LOGW(TAG, "http prepare failed");
        } else if (esp_http_client_open(s_cli, 0) != ESP_OK) {
            ESP_LOGW(TAG, "http open failed");
        } else {
            opened = true;
            if (esp_http_client_fetch_headers(s_cli) < 0) {
                ESP_LOGW(TAG, "http headers failed");
            } else if (esp_http_client_get_status_code(s_cli) != 200) {
                ESP_LOGW(TAG, "http status=%d", esp_http_client_get_status_code(s_cli));
            } else {
                state = 1;
                for (;;) {
                    size_t len = s_dl_len;
                    if (len >= TTS_BUF_MAX) { ESP_LOGW(TAG, "buf full (%u)", (unsigned)len); state = 2; break; }
                    int rd = esp_http_client_read(s_cli, (char *)s_dl_buf + len, (int)(TTS_BUF_MAX - len));
                    if (rd < 0) { ESP_LOGW(TAG, "http read err %d", rd); state = 2; break; }
                    if (rd == 0) break;              // 本句数据读完
                    s_dl_len = len + (size_t)rd;
                    xSemaphoreGive(s_dl_sem);
                }
            }
        }
        if (state == 1) break;
        int elapsed_ms = (int)((esp_timer_get_time() - t0_us) / 1000);
        cli_drop(opened);                        // 失败：连接可能已脏，关掉重建
        if (attempt == 0 && s_dl_len == 0 && elapsed_ms < 1200) {
            ESP_LOGW(TAG, "retry fresh after %d ms", elapsed_ms);
            continue;
        }
        break;
    }
    xSemaphoreGive(s_http_mux);
    s_dl_state = state;
    xSemaphoreGive(s_dl_sem);
    free(url);
    vTaskDelete(NULL);
}

// 连接保活：用极小的“嗯”在同一连接上做一次完整请求，让 DNS/TLS/会话票据始终热着，
// 避免空闲被服务端断开后，点按再从头握手。请求短超时，点按到来时最多只等一小会。
static void warm_task(void *arg)
{
    (void)arg;
    xSemaphoreTake(s_http_mux, portMAX_DELAY);
    if (s_busy) {                            // 期间来了点按：不碰连接，直接让位
        xSemaphoreGive(s_http_mux);
        s_warm_running = false;
        vTaskDelete(NULL);
        return;
    }
    bool ok = false, opened = false;
    int64_t t0_us = esp_timer_get_time();
    if (cli_prepare(TTS_WARM_URL)) {
        esp_http_client_set_timeout_ms(s_cli, TTS_WARM_TIMEOUT_MS);
        if (esp_http_client_open(s_cli, 0) == ESP_OK) {
            opened = true;
            if (esp_http_client_fetch_headers(s_cli) >= 0 &&
                esp_http_client_get_status_code(s_cli) == 200) {
                char tmp[256];
                int total = 0;
                for (;;) {
                    int rd = esp_http_client_read(s_cli, tmp, sizeof(tmp));
                    if (rd < 0) break;
                    if (rd == 0) { ok = true; break; }
                    if ((total += rd) > 32768) break;
                }
            }
        }
    }
    int warm_ms = (int)((esp_timer_get_time() - t0_us) / 1000);
    if (ok) {
        esp_http_client_set_timeout_ms(s_cli, TTS_HTTP_TIMEOUT_MS);
        s_warm_fast = (warm_ms <= TTS_WARM_FAST_MS);
        s_warm_ok_tick = xTaskGetTickCount();
        ESP_LOGI(TAG, "warm ok %d ms persistent=%d fast=%d",
                 warm_ms, (int)esp_http_client_is_persistent_connection(s_cli), (int)s_warm_fast);
    } else {
        s_warm_fast = false;
        ESP_LOGW(TAG, "warm fail, reset client");
        cli_drop(opened);
    }
    xSemaphoreGive(s_http_mux);
    s_warm_running = false;
    vTaskDelete(NULL);
}

// 主循环低频调用（非阻塞）：WiFi 已连接且空闲时，每 ~12s 预热 / 续命一次 TTS 连接
void tts_warm(void)
{
    if (s_busy || s_warm_running || !s_http_mux) return;
    TickType_t now = xTaskGetTickCount();
    if (s_warm_last != 0 && now - s_warm_last < pdMS_TO_TICKS(TTS_WARM_INTERVAL_MS)) return;
    net_status_t n = net_get_status();
    if (n.state != NET_CONNECTED || !n.time_synced) return;
    s_warm_last = now;
    s_warm_running = true;
    if (xTaskCreate(warm_task, "tts_warm", TTS_DL_STACK, NULL, 2, NULL) != pdPASS)
        s_warm_running = false;
}

// 统一播放核心：从 MP3 缓冲解码写 codec。
// fixed=true  → 整段已就绪（size 为总长，缓存回放）；
// fixed=false → 边下边播（total 取 s_dl_len，追平则等下载信号量，下载结束即收尾）。
static bool play_core(const uint8_t *mp3, size_t size, bool live, bool *played_out, int64_t t0_us, int *starve_out)
{
    void *dec = NULL;
    if (esp_mp3_dec_open(NULL, 0, &dec) != ESP_AUDIO_ERR_OK) return false;
    esp_audio_dec_info_t info = {0};
    uint32_t cur_rate = 0;
    size_t off = 0;
    bool ok = true, played = false;
    int idle = 0, starve = 0;

    for (;;) {
        size_t total = live ? s_dl_len : size;
        int st = live ? s_dl_state : 1;
        size_t avail = total > off ? total - off : 0;
        if (avail == 0) {
            if (st != 0) break;              // 下载结束（成功或失败）且已耗尽
            starve++;                        // 播放追平下载端：等新数据（不计为断音，只要不频繁）
            xSemaphoreTake(s_dl_sem, pdMS_TO_TICKS(100));
            continue;
        }
        esp_audio_dec_in_raw_t raw = { .buffer = (uint8_t *)mp3 + off, .len = (uint32_t)avail };
        esp_audio_dec_out_frame_t out = { .buffer = (uint8_t *)s_pcm, .len = sizeof(s_pcm) };
        esp_audio_err_t e = esp_mp3_dec_decode(dec, &raw, &out, &info);
        if (raw.consumed) { off += raw.consumed; idle = 0; }
        else idle++;

        if (e == ESP_AUDIO_ERR_OK && out.decoded_size) {
            if (out.decoded_size > sizeof(s_pcm) || (out.decoded_size % sizeof(int16_t))) { ok = false; break; }
            bool was_played = played;
            if (!play_pcm(s_pcm, out.decoded_size / sizeof(int16_t), info.channel, info.sample_rate,
                          &cur_rate, &played)) { ok = false; break; }
            if (!was_played && played && t0_us > 0) {
                ESP_LOGI(TAG, "first pcm after %d ms", (int)((esp_timer_get_time() - t0_us) / 1000));
                t0_us = 0;
            }
        } else if (e != ESP_AUDIO_ERR_OK && e != ESP_AUDIO_ERR_CONTINUE && e != ESP_AUDIO_ERR_DATA_LACK) {
            ok = false; break;
        }

        if (raw.consumed == 0) {
            bool need_more = (out.decoded_size == 0 || e != ESP_AUDIO_ERR_OK);
            if (live && st == 0 && need_more) {
                xSemaphoreTake(s_dl_sem, pdMS_TO_TICKS(100));   // 等下载端补数据（解码器保留半帧）
                if (idle > 300) { ok = false; break; }          // 约 30s 无进展：放弃
            } else if (idle >= 16) {
                ok = false; break;                              // 末尾残帧：丢弃
            }
        }
    }
    esp_mp3_dec_close(dec);
    if (played_out) *played_out = played;
    if (starve_out) *starve_out = starve;
    return ok;
}

// 播报一句：命中缓存直接回放；否则下载任务 + 播放任务并行，播完把整段缓冲转交缓存
static bool play_text(const char *text)
{
    bool played = false;
    if (s_cache && s_cache_len && strcmp(text, s_cache_key) == 0) {
        if (play_core(s_cache, s_cache_len, false, &played, 0, NULL) && played) {
            ESP_LOGI(TAG, "cache replay bytes=%u", (unsigned)s_cache_len);
            return true;
        }
    }

    char enc[TTS_TEXT_MAX * 3 + 1];
    char url[TTS_TEXT_MAX * 3 + 128];
    url_encode(text, enc, sizeof(enc));
    snprintf(url, sizeof(url), TTS_URL_FMT, enc, TTS_SPEED);

    if (!s_dl_sem) s_dl_sem = xSemaphoreCreateBinary();
    if (!s_dl_sem) return false;
    uint8_t *buf = (uint8_t *)heap_caps_malloc(TTS_BUF_MAX, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!buf) { ESP_LOGW(TAG, "buf alloc failed"); return false; }
    char *url_arg = strdup(url);
    if (!url_arg) { free(buf); return false; }

    s_dl_buf = buf;
    s_dl_len = 0;
    s_dl_state = 0;
    xSemaphoreTake(s_dl_sem, 0);
    if (xTaskCreate(dl_task, "tts_dl", TTS_DL_STACK, url_arg, 4, NULL) != pdPASS) {
        free(url_arg); free(buf);
        s_dl_buf = NULL;
        return false;
    }

    int64_t t0_us = esp_timer_get_time();
    // 起播前预缓冲：攒够 TTS_PREBUFFER 字节或下载已结束/失败
    while (s_dl_len < TTS_PREBUFFER && s_dl_state == 0)
        xSemaphoreTake(s_dl_sem, pdMS_TO_TICKS(50));

    bool ok = false;
    int starve = 0;
    int64_t tp = esp_timer_get_time();
    if (s_dl_len > 0) ok = play_core(buf, 0, true, &played, t0_us, &starve);
    int play_ms = (int)((esp_timer_get_time() - tp) / 1000);
    // 等下载任务收尾（正常早已读完；异常时 http 超时也会结束），之后才能安全释放/转交缓冲
    while (s_dl_state == 0) xSemaphoreTake(s_dl_sem, pdMS_TO_TICKS(100));

    bool success = ok && played;
    if (success && s_dl_state == 1) {
        free(s_cache);
        s_cache = buf;
        s_cache_len = s_dl_len;
        snprintf(s_cache_key, sizeof(s_cache_key), "%s", text);
        buf = NULL;
        ESP_LOGI(TAG, "stream ok bytes=%u play_ms=%d starve=%d persistent=%d",
                 (unsigned)s_cache_len, play_ms, starve, (int)(s_cli ? esp_http_client_is_persistent_connection(s_cli) : 0));
    } else if (success) {
        ESP_LOGI(TAG, "stream ok bytes=%u (partial, not cached)", (unsigned)s_dl_len);
    } else {
        ESP_LOGW(TAG, "stream fail ok=%d played=%d dl=%d bytes=%u",
                 ok, played, s_dl_state, (unsigned)s_dl_len);
    }
    s_dl_buf = NULL;
    if (buf) free(buf);
    return success;
}

// 离线片段拼接播放：逐段从内嵌 flash 语音包解码；语音包在生成时已裁掉每段首尾静音，
// 段间只补 2ms 静音，让“7”和“分/秒”等单位紧贴自然（不再有明显的分段停顿）
static bool play_clips(const uint16_t *ids, int n)
{
    static const int16_t gap[32] = {0};  // 2ms @16k
    int64_t t0 = esp_timer_get_time();
    int okn = 0;
    for (int i = 0; i < n; i++) {
        const uint8_t *mp3 = NULL;
        uint32_t len = 0;
        if (!voice_get_clip(ids[i], &mp3, &len)) {
            ESP_LOGW(TAG, "clip %u missing", (unsigned)ids[i]);
            continue;
        }
        bool played = false;
        if (!play_core(mp3, len, false, &played, 0, NULL) || !played) {
            ESP_LOGW(TAG, "clip %u decode fail", (unsigned)ids[i]);
            continue;
        }
        okn++;
        if (i + 1 < n) bsp_codec_write((int16_t *)gap, sizeof(gap));
    }
    ESP_LOGI(TAG, "offline ok clips=%d/%d ms=%d", okn, n,
             (int)((esp_timer_get_time() - t0) / 1000));
    return okn > 0;
}

// 在线链路是否可信：保活刚成功且响应够快、当前没有保活任务占用连接。
// 弱网（保活慢/失败）或保活进行中直接走离线片段，避免点按等待网络。
static bool online_ready(void)
{
    if (!s_warm_fast || s_warm_running || s_warm_ok_tick == 0) return false;
    return (xTaskGetTickCount() - s_warm_ok_tick) < pdMS_TO_TICKS(TTS_WARM_INTERVAL_MS * 2 + 3000);
}

// 执行一次播报任务：在线链路可信时优先在线整句（带缓存；连接失效在下载任务内立即重连一次）；
// 否则（弱网/未预热/在线失败）立即离线片段，保证点按即播
static void run_job(const tts_job_t *job)
{
    net_status_t n = net_get_status();
    if (job->text[0] && n.state == NET_CONNECTED && online_ready()) {
        if (play_text(job->text)) return;
        s_warm_fast = false;
        if (job->nclips) ESP_LOGW(TAG, "online fail, fallback offline clips=%d", job->nclips);
    }
    if (job->nclips) {
        if (play_clips(job->clips, job->nclips)) return;
    }
    if (!job->text[0] && !job->nclips) return;
    ESP_LOGW(TAG, "tts job failed");
}

static void tts_worker(void *arg)
{
    tts_job_t job;
    memcpy(&job, arg, sizeof(job));
    free(arg);
    for (;;) {
        run_job(&job);
        taskENTER_CRITICAL(&s_mux);
        if (s_has_pending) {
            memcpy(&job, &s_pending, sizeof(job));
            s_has_pending = false;
            taskEXIT_CRITICAL(&s_mux);
            continue;
        }
        s_busy = false;
        taskEXIT_CRITICAL(&s_mux);
        break;
    }
    vTaskDelete(NULL);
}

void tts_init(void)
{
    if (!s_http_mux) s_http_mux = xSemaphoreCreateMutex();
    bsp_codec_init();
    bsp_codec_set_volume(AUDIO_VOLUME);
}

// 播报（在线整句 text 可为空串；离线片段 clips/nclips 可为空/0）：
//   - 两者都给出：有网走在线，失败或断网自动回退离线；
//   - 只给 clips：直接离线播报（不依赖网络）；
//   - 只给 text：仅在线播报。
bool tts_speak_plan(const char *text, const uint16_t *clips, int nclips)
{
    if (!text) text = "";
    size_t tlen = strlen(text);
    if (tlen > TTS_TEXT_MAX || nclips < 0 || nclips > TTS_MAX_CLIPS) {
        ESP_LOGW(TAG, "plan too big text=%u clips=%d", (unsigned)tlen, nclips);
        return false;
    }
    if (!text[0] && nclips == 0) return false;

    bool start = false;
    taskENTER_CRITICAL(&s_mux);
    if (!s_busy) {
        s_busy = true;
        start = true;
    } else {
        memcpy(s_pending.text, text, tlen + 1);          // 忙时排队，只保留最后一句
        if (nclips > 0) memcpy(s_pending.clips, clips, (size_t)nclips * sizeof(uint16_t));
        s_pending.nclips = (uint8_t)nclips;
        s_has_pending = true;
    }
    taskEXIT_CRITICAL(&s_mux);

    if (start) {
        tts_job_t *job = malloc(sizeof(tts_job_t));
        if (!job) { taskENTER_CRITICAL(&s_mux); s_busy = false; taskEXIT_CRITICAL(&s_mux); return false; }
        memcpy(job->text, text, tlen + 1);
        if (nclips > 0) memcpy(job->clips, clips, (size_t)nclips * sizeof(uint16_t));
        job->nclips = (uint8_t)nclips;
        if (xTaskCreate(tts_worker, "tts", TTS_WORK_STACK, job, 4, NULL) != pdPASS) {
            free(job);
            taskENTER_CRITICAL(&s_mux);
            s_busy = false;
            taskEXIT_CRITICAL(&s_mux);
            return false;
        }
    }
    return true;
}

bool tts_busy(void) { return s_busy; }

// 整点提示音：880Hz 正弦「嘟」150ms，带柔和的起落包络（幅度约 -11dBFS）
bool tts_beep(void) { return tts_beep_f(880, 150); }

// 通用提示音：任意频率/时长，包络同上（长按档位到点的即时反馈用它）
bool tts_beep_f(int freq_hz, int ms)
{
    if (s_busy) return false;
    if (freq_hz < 100) freq_hz = 100;
    if (freq_hz > 4000) freq_hz = 4000;
    if (ms < 30) ms = 30;
    if (ms > 150) ms = 150;                 // tone[] 按 150ms@16kHz 开，不让它越界
    if (!bsp_codec_set_rate(AUDIO_RATE)) return false;
    static int16_t tone[2400];
    const int sr = AUDIO_RATE;
    const int n = sr * ms / 1000;
    const int att = sr * 10 / 1000;
    const float w = 6.2831853f * (float)freq_hz / (float)sr;
    for (int i = 0; i < n; i++) {
        float env = (i < att) ? (float)i / (float)att
                              : 1.0f - (float)(i - att) / (float)(n - att);
        if (env < 0) env = 0;
        env = env * env;
        tone[i] = (int16_t)(sinf(w * (float)i) * env * 0.28f * 32767.0f);
    }
    size_t off = 0;
    while (off < (size_t)n) {
        size_t c = (size_t)n - off;
        if (c > 1024) c = 1024;
        if (!bsp_codec_write(tone + off, c * sizeof(int16_t))) return false;
        off += c;
    }
    return true;
}