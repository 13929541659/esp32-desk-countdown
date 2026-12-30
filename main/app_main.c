// app_main.c —— 倒计时固件入口
//   主循环 10ms：触摸（10ms 轮询）→ 先重绘点亮高亮 → 推屏 → 再起播（缩短"点了到出声"的空窗）
//   tick 快路径 20ms 只刷主倒计时数字带；秒变/状态变/切屏才整屏重绘
//   BOOT 单击循环 4 种外观：霓虹竖 / 霓虹横 / 拟态竖 / 拟态横（存 NVS，重启保持）
#include "ui.h"
#include "net.h"
#include "webcfg.h"
#include "cfg.h"
#include "weather.h"
#include "holiday.h"
#include "clock.h"
#include "tts.h"
#include "voice.h"
#include "gen/voice_defs.h"
#include "timekeep.h"
#include "bsp/bsp_disp.h"
#include "bsp/bsp_touch.h"
#include "config.h"

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "driver/gpio.h"
#include "nvs.h"
#include "nvs_flash.h"
#include <time.h>
#include <sys/time.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>

static const char *TAG = "main";

static weather_t s_weather;
static SemaphoreHandle_t s_wt_mutex;

// ---- 外观持久化：mode = theme | (land<<2)，theme 顺序 DUSK → DAWN → NEON → NEUMO ----
#define UI_NS      "uicfg"
#define UI_KEY_MODE "look"          // 换了键名：旧的 "mode"(2 主题时代) 自动失效，首启回落 DUSK

static int  s_theme = UI_THEME_DUSK;    // 默认：暮色湖面（深色）
static bool s_land  = false;

static void nvs_load_look(int *theme, bool *land)
{
    nvs_handle_t h;
    uint8_t v = 0xFF;
    *theme = UI_THEME_DUSK;
    *land = false;
    if (nvs_open(UI_NS, NVS_READONLY, &h) == ESP_OK) {
        if (nvs_get_u8(h, UI_KEY_MODE, &v) == ESP_OK && v < 8) {
            *theme = v & 3;
            *land = (v & 4) != 0;
        }
        nvs_close(h);
    }
}
static void nvs_save_look(int theme, bool land)
{
    nvs_handle_t h;
    if (nvs_open(UI_NS, NVS_READWRITE, &h) != ESP_OK) return;
    nvs_set_u8(h, UI_KEY_MODE, (uint8_t)((theme & 3) | (land ? 4 : 0)));
    nvs_commit(h);
    nvs_close(h);
}

// ---- 调试：最近 4 次点按原始坐标（只存内存，点按路径不写 flash，避免拖慢响应）----
#define TAP_N 4
static int16_t s_tap_log[TAP_N * 2];
static int     s_tap_cnt;

static void tap_log_push(int16_t rx, int16_t ry)
{
    int i = s_tap_cnt % TAP_N;
    s_tap_log[i * 2] = rx;
    s_tap_log[i * 2 + 1] = ry;
    s_tap_cnt++;
}
static void tap_log_print(void)
{
    for (int i = 0; i < TAP_N; i++)
        ESP_LOGI(TAG, "TAPLOG %d %d %d", i, s_tap_log[i * 2], s_tap_log[i * 2 + 1]);
}

// ---- BOOT 键（GPIO0，按下为低）：单击切主题 / 双击切横竖 / 长按也切横竖（兜底）----
static void boot_btn_init(void)
{
    gpio_config_t cfg = {
        .pin_bit_mask = 1ULL << BTN_BOOT,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&cfg);
}
// 返回：0=无 1=单击（切主题，抬起即生效） 3=长按≥700ms（切音色） 4=长按≥1800ms（切横竖）
//       5/6=按住期间刚到 700ms / 1800ms 档（只用来打一声短提示音，动作仍在抬手时做）
static int boot_btn_scan(void)
{
    static bool raw = false, stable = false;
    static int deb = 0;
    static TickType_t t_press = 0;
    static int beeped = 0;                     // 0 未提示 / 1 已提示 700ms / 2 已提示 1800ms
    int ev = 0;
    bool now_down = (gpio_get_level((gpio_num_t)BTN_BOOT) == 0);
    if (now_down != raw) { raw = now_down; deb = 0; }
    else if (deb < 2) deb++;
    if (deb >= 2 && raw != stable) {
        stable = raw;
        if (stable) {
            t_press = xTaskGetTickCount();
            beeped = 0;
        } else {
            int dur = (int)(xTaskGetTickCount() - t_press) * portTICK_PERIOD_MS;
            if (dur >= 1800) { ev = 4; ESP_LOGI(TAG, "BOOT hold %d ms -> land/port", dur); }
            else if (dur >= 700) { ev = 3; ESP_LOGI(TAG, "BOOT long %d ms -> voice", dur); }
            else if (dur >= BTN_TAP_MIN_MS) { ev = 1; ESP_LOGI(TAG, "BOOT tap %d ms -> theme", dur); }
            beeped = 0;
        }
    }
    // 按住不放时，每越过一个档位就给一声短提示音，松手前就知道"按够了"
    if (stable && beeped < 2) {
        int dur = (int)(xTaskGetTickCount() - t_press) * portTICK_PERIOD_MS;
        if (beeped < 1 && dur >= 700) { beeped = 1; ev = 5; }
        if (beeped < 2 && dur >= 1800) { beeped = 2; ev = 6; }
    }
    return ev;
}

#if UI_FB_DUMP_ON_UART
static volatile bool s_dump_req = false;
static volatile uint8_t s_cmd = 0;

// 串口调试：d=回读当前屏  w=WiFi 屏  m=主屏  l=切横竖  e=切主题  t=打印最近 4 次点按
static void dump_cmd_task(void *arg)
{
    (void)arg;
    for (;;) {
        int c = fgetc(stdin);
        if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
        if (c == 'd' || c == 'w' || c == 'm' || c == 'l' || c == 't' || c == 'e' || c == 'p' || c == 'q' || c == 'v') s_cmd = (uint8_t)c;
        else if (c == EOF) vTaskDelay(pdMS_TO_TICKS(100));
    }
}
#endif

static void weather_task(void *arg)
{
    vTaskDelay(pdMS_TO_TICKS(2000));
    for (;;) {
        // 未联网/拉取失败时快速重试，成功后才进入 10 分钟周期
        // （旧逻辑首轮在 WiFi 未连上时跳过就等满 10 分钟，开机很久都无天气）
        int wait_ms = 5000;
        net_status_t n = net_get_status();
        if (n.state == NET_CONNECTED) {
            weather_t w;
            memset(&w, 0, sizeof(w));
            weather_fetch(&w);
            if (w.valid) {
                xSemaphoreTake(s_wt_mutex, portMAX_DELAY);
                s_weather = w;
                xSemaphoreGive(s_wt_mutex);
                wait_ms = WEATHER_REFRESH_MS;
            } else {
                wait_ms = 30000;
            }
        }
        vTaskDelay(pdMS_TO_TICKS(wait_ms));
    }
}

static void holiday_task(void *arg)
{
    vTaskDelay(pdMS_TO_TICKS(2000));
    for (;;) {
        net_status_t n = net_get_status();
        if (n.state == NET_CONNECTED && n.time_synced) {
            time_t now = time(NULL);
            struct tm tm_now;
            localtime_r(&now, &tm_now);
            bool ok = holiday_refresh(&tm_now);
            vTaskDelay(pdMS_TO_TICKS(ok ? HOLIDAY_REFRESH_MS : HOLIDAY_RETRY_MS));
        } else {
            vTaskDelay(pdMS_TO_TICKS(10000));
        }
    }
}

// 外观应用：主题顺序 DUSK（默认）→ DAWN → NEON → NEUMO
static void apply_look(int theme, bool land, bool save)
{
    s_theme = ((theme % UI_THEME_COUNT) + UI_THEME_COUNT) % UI_THEME_COUNT;
    s_land = land;
    ui_set_land(s_land);
    ui_set_theme((ui_theme_t)s_theme);
    if (save) nvs_save_look(s_theme, s_land);
    ESP_LOGI(TAG, "look -> theme=%d land=%d", s_theme, (int)s_land);
}

void app_main(void)
{
    ESP_LOGI(TAG, "countdown firmware booting");

    setenv("TZ", "CST-8", 1);
    tzset();

    esp_err_t nvsr = nvs_flash_init();
    if (nvsr == ESP_ERR_NVS_NO_FREE_PAGES || nvsr == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        nvs_flash_init();
    }
    cfg_init();                 // 称谓 / 生日 / 作息 / WiFi（网页可配）

    bsp_disp_init();
    ui_init();
    bsp_touch_init();
    boot_btn_init();

    int ltheme = UI_THEME_DUSK; bool lland = false;
    nvs_load_look(&ltheme, &lland);
    apply_look(ltheme, lland, false);
    net_init();
    webcfg_start();             // 内置网页配置（http://设备IP 或 192.168.4.1）
    timekeep_init();
    tts_init();

    s_wt_mutex = xSemaphoreCreateMutex();
    xTaskCreate(weather_task, "weather", 10240, NULL, 4, NULL);
    xTaskCreate(holiday_task, "holiday", 8192, NULL, 3, NULL);
#if UI_FB_DUMP_ON_UART
    xTaskCreate(dump_cmd_task, "fbdump", 3072, NULL, 1, NULL);
#endif

    app_clock_t clk;
    memset(&clk, 0, sizeof(clk));
    memset(&s_weather, 0, sizeof(s_weather));

    TickType_t last_check = 0, last_draw = 0, last_diag = 0, beep_t0 = 0, last_tick = 0;
    int last_hour = -1;
    int r_sec = -1, r_state = -1, r_net = -1, r_screen = -1, r_busy = -1, r_synced = -1, r_centi = -1;
    bool beep_pending = false;

    for (;;) {
        bool dirty = false;

        // 触摸：有事件立即登记（点亮高亮），重绘在下一段统一做
        touch_event_t ev;
        while (bsp_touch_next_event(&ev)) {
            int16_t rx = 0, ry = 0, ux = 0, uy = 0;
            bsp_touch_last_tap(&rx, &ry, &ux, &uy);
            tap_log_push(rx, ry);
            ui_handle_tap(ev.x, ev.y);
            dirty = true;
        }

        // BOOT：单击切主题；长按 ≥700ms 切音色；长按 ≥1800ms 切横竖
        int bev = boot_btn_scan();
        if (bev == 1) {
            apply_look(s_theme + 1, s_land, true);
            dirty = true;
        } else if (bev == 5) {
            tts_beep_f(1240, 80);                 // 已按到 0.7s：音色档就绪
        } else if (bev == 6) {
            tts_beep_f(1240, 70);                 // 已按到 1.8s：横竖档就绪（一高一低两声）
            tts_beep_f(830, 90);
        } else if (bev == 3) {
            // 长按切音色：换包后只播一句"音色切换好了"，用新音色念，短且能听出区别
            int np = (voice_pack() + 1) % voice_pack_count();
            voice_set_pack(np);
            ESP_LOGI(TAG, "voice pack -> %d %s", np, voice_pack_name(np));
            static const uint16_t vok[1] = { V_S_VOICE_OK };
            tts_speak_plan(NULL, vok, 1);
            dirty = true;
        } else if (bev == 4) {
            apply_look(s_theme, !s_land, true);
            dirty = true;
        }

#if UI_FB_DUMP_ON_UART
        if (s_cmd) {
            uint8_t c = s_cmd;
            s_cmd = 0;
            if (c == 't') {
                tap_log_print();
            } else {
                if (c == 'w') ui_set_screen(UI_WIFI);
                else if (c == 'm') ui_set_screen(UI_MAIN);
                else if (c == 'l') apply_look(s_theme, !s_land, false);
                else if (c == 'e') apply_look(s_theme + 1, s_land, false);
                else if (c == 'p') ui_handle_tap(s_land ? 78 : 120, s_land ? 90 : 150);  // 调试：模拟点按倒计时块
        else if (c == 'q') ui_handle_tap(s_land ? 66 : 72, s_land ? 210 : 266);   // 调试：模拟点按左下角退休天块
                else if (c == 'v') { int np = (voice_pack() + 1) % voice_pack_count(); voice_set_pack(np); ESP_LOGI(TAG, "voice pack -> %d %s", np, voice_pack_name(np)); static const uint16_t vok[1] = { V_S_VOICE_OK }; tts_speak_plan(NULL, vok, 1); }  // 调试：切音色并试听
                s_dump_req = true;
                dirty = true;
            }
        }
#endif

        TickType_t now_t = xTaskGetTickCount();

        if (beep_pending) {
            if (tts_beep()) { beep_pending = false; ESP_LOGI(TAG, "beep done"); }
            else if (now_t - beep_t0 > pdMS_TO_TICKS(3000)) { beep_pending = false; ESP_LOGW(TAG, "beep skip"); }
        }

        if (dirty || (now_t - last_check) >= pdMS_TO_TICKS(10)) {
            last_check = now_t;

            clock_update(&clk);
            ui_set_clock(&clk);
            struct timeval tv;
            gettimeofday(&tv, NULL);
            int centi = (1000000 - (int)tv.tv_usec) / 10000;
            if (centi > 99) centi = 99;
            if (centi < 0) centi = 0;
            ui_set_centi(centi);
            timekeep_tick();
            net_status_t net = net_get_status();
            tts_warm();
            int busy = tts_busy() ? 1 : 0;
            int screen = (int)ui_current();

            if (net.time_synced) {
                int hr = clk.now.tm_hour;
                if (last_hour < 0) last_hour = hr;
                else if (hr != last_hour) {
                    last_hour = hr;
                    beep_pending = true;
                    beep_t0 = now_t;
                    ESP_LOGI(TAG, "hour mark %02d:00 beep", hr);
                }
            }

            if (now_t - last_diag >= pdMS_TO_TICKS(10000)) {
                last_diag = now_t;
                ESP_LOGI(TAG, "net=%d synced=%d time=%04d-%02d-%02d %02d:%02d:%02d state=%d tts=%d theme=%d land=%d",
                         net.state, net.time_synced,
                         clk.now.tm_year + 1900, clk.now.tm_mon + 1, clk.now.tm_mday,
                         clk.now.tm_hour, clk.now.tm_min, clk.now.tm_sec, clk.state, busy,
                         s_theme, (int)s_land);
            }

            bool need_full = dirty || clk.now.tm_sec != r_sec || (int)clk.state != r_state ||
                             (int)net.state != r_net || screen != r_screen || busy != r_busy ||
                             (int)net.time_synced != r_synced || s_dump_req;
            bool need_tick = (centi != r_centi) && (now_t - last_tick) >= pdMS_TO_TICKS(20) && !need_full;
            bool anim = busy && (now_t - last_draw) >= pdMS_TO_TICKS(100);

            if (need_full || anim) {
                last_draw = now_t;
                last_tick = now_t;
                r_sec = clk.now.tm_sec;
                r_state = (int)clk.state;
                r_net = (int)net.state;
                r_screen = screen;
                r_busy = busy;
                r_synced = (int)net.time_synced;
                r_centi = centi;

                weather_t wcopy;
                xSemaphoreTake(s_wt_mutex, portMAX_DELAY);
                wcopy = s_weather;
                xSemaphoreGive(s_wt_mutex);

                if (ui_current() == UI_MAIN) ui_draw_main(&clk, &wcopy, &net);
                else                         ui_draw_wifi(&net);
                ui_flush();

                // 画面已经点亮高亮并推屏，这时再起播，避免"点了先等声音、画面不动"
                ui_service_tap();
            } else if (need_tick) {
                last_tick = now_t;
                r_centi = centi;
                ui_draw_tick(&clk);
                ui_flush();
            }
        }

#if UI_FB_DUMP_ON_UART
        if (s_dump_req) {
            s_dump_req = false;
            ui_dump_frame();
        }
#endif
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}





