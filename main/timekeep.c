// timekeep.c —— 时间掉电持久化（NVS）
// 策略：
//   ① 上电：NVS 里有 ≥2025-01-01 的 epoch 就立即恢复到系统时间，屏幕马上显示“上次的时间”；
//   ② 联网后 SNTP 自动把系统时间校正为准确值（net.c 原有的 sntp 流程不变）；
//   ③ 运行中每 ~20s 把当前 time() 写回 NVS；若检测到时间被外部校准（与“上次保存+流逝”偏差 >3s，
//      典型就是 SNTP 校时），立刻写一次，尽量缩小掉电丢失窗口（最多丢 ~20s）。
#include "timekeep.h"

#include "esp_log.h"
#include "esp_timer.h"
#include "nvs.h"
#include <time.h>
#include <sys/time.h>
#include <stdlib.h>

static const char *TAG = "timekeep";
#define TK_NS "timekeep"
#define TK_KEY "epoch"
#define TK_EPOCH_MIN 1735689600LL           // 2025-01-01 00:00:00 UTC
#define TK_SAVE_INTERVAL_US (20LL * 1000000)
#define TK_JUMP_SEC 3

static bool    s_have_last = false;
static time_t  s_last_saved = 0;
static int64_t s_last_save_us = 0;

static void save_now(time_t now)
{
    nvs_handle_t h;
    if (nvs_open(TK_NS, NVS_READWRITE, &h) != ESP_OK) return;
    nvs_set_i64(h, TK_KEY, (int64_t)now);
    nvs_commit(h);
    nvs_close(h);
    s_last_saved = now;
    s_last_save_us = esp_timer_get_time();
    s_have_last = true;
}

void timekeep_init(void)
{
    nvs_handle_t h;
    if (nvs_open(TK_NS, NVS_READONLY, &h) != ESP_OK) {
        ESP_LOGI(TAG, "no saved time yet");
        return;
    }
    int64_t ep = 0;
    esp_err_t e = nvs_get_i64(h, TK_KEY, &ep);
    nvs_close(h);
    if (e != ESP_OK || ep < TK_EPOCH_MIN) {
        ESP_LOGI(TAG, "no valid saved time");
        return;
    }
    struct timeval tv = { .tv_sec = (time_t)ep, .tv_usec = 0 };
    settimeofday(&tv, NULL);
    s_last_saved = (time_t)ep;
    s_last_save_us = esp_timer_get_time();
    s_have_last = true;
    ESP_LOGI(TAG, "restored saved time epoch=%lld", (long long)ep);
}

void timekeep_tick(void)
{
    time_t now = time(NULL);
    if ((int64_t)now < TK_EPOCH_MIN) return;      // 尚未对过时，不写垃圾值
    int64_t us = esp_timer_get_time();
    if (!s_have_last) { save_now(now); return; }
    int64_t elapsed = (us - s_last_save_us) / 1000000;
    long long expect = (long long)s_last_saved + (long long)(elapsed > 0 ? elapsed : 0);
    bool jumped = llabs(expect - (long long)now) > TK_JUMP_SEC;
    if (!jumped && (us - s_last_save_us) < TK_SAVE_INTERVAL_US) return;
    save_now(now);
}