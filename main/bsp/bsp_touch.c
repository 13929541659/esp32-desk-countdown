// bsp_touch.c —— FT6336G 触摸采样 + 点按判定（生产者），事件入队供主循环消费。
// 硬件要点：RST 长复位（低≥200ms，松开再等≥300ms）才醒；芯片 ID 0x64。
#include "bsp_touch.h"
#include "bsp_i2c.h"
#include "config.h"

#include "driver/i2c_master.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

static const char *TAG = "touch";

#define REG_TD_STATUS  0x02
#define REG_P1_XH      0x03
#define REG_CHIP_ID    0xA3

#define TAP_SLOP       16     // 点按允许的最大位移
#define EVQ_LEN        12

static i2c_master_dev_handle_t s_dev = NULL;
static QueueHandle_t s_evq = NULL;
static volatile bool s_land = false;

// 调试：最近一次点按记录，便于在 PC 侧校正横版触摸映射
static volatile uint32_t s_tap_seq = 0;
static volatile int16_t  s_tap_rx, s_tap_ry, s_tap_ux, s_tap_uy;

uint32_t bsp_touch_tap_seq(void) { return s_tap_seq; }

void bsp_touch_last_tap(int16_t *rx, int16_t *ry, int16_t *ux, int16_t *uy)
{
    if (rx) *rx = s_tap_rx;
    if (ry) *ry = s_tap_ry;
    if (ux) *ux = s_tap_ux;
    if (uy) *uy = s_tap_uy;
}

void bsp_touch_set_land(bool land) { s_land = land; }

// 原始坐标是面板物理坐标系（240 宽 x 320 高）；横版时换行换列
static void to_ui(int *x, int *y)
{
    if (!s_land) return;
    int rx = *x, ry = *y;
    int ux = ry;
    int uy = rx;
#if TOUCH_LAND_FLIP_X
    ux = LCD_V_RES - 1 - ux;
#endif
#if TOUCH_LAND_FLIP_Y
    uy = LCD_H_RES - 1 - uy;
#endif
    *x = ux; *y = uy;
}

// ---- 采样滤波：3 点中值，压掉电容屏的跳点 ----
static int s_hx[3], s_hy[3];
static int s_hidx;

static int med3(int a, int b, int c)
{
    if (a > b) { int t = a; a = b; b = t; }
    if (b > c) { int t = b; b = c; c = t; }
    if (a > b) { int t = a; a = b; b = t; }
    return b;
}

static void filter_reset(int x, int y)
{
    s_hx[0] = s_hx[1] = s_hx[2] = x;
    s_hy[0] = s_hy[1] = s_hy[2] = y;
    s_hidx = 0;
}

static void filter_push(int x, int y, int *ox, int *oy)
{
    s_hx[s_hidx] = x; s_hy[s_hidx] = y;
    s_hidx = (s_hidx + 1) % 3;
    *ox = med3(s_hx[0], s_hx[1], s_hx[2]);
    *oy = med3(s_hy[0], s_hy[1], s_hy[2]);
}

static esp_err_t ft_read(uint8_t reg, uint8_t *buf, size_t len)
{
    esp_err_t e = i2c_master_transmit(s_dev, &reg, 1, 100);
    if (e != ESP_OK) return e;
    return i2c_master_receive(s_dev, buf, len, 100);
}

static esp_err_t ft_write(uint8_t reg, uint8_t val)
{
    uint8_t b[2] = {reg, val};
    return i2c_master_transmit(s_dev, b, 2, 100);
}

static void ft_reset_long(void)
{
    gpio_set_level(TOUCH_RST, 0);
    vTaskDelay(pdMS_TO_TICKS(200));
    gpio_set_level(TOUCH_RST, 1);
    vTaskDelay(pdMS_TO_TICKS(300));
}

static void push_ev(int x, int y)
{
    if (!s_evq) return;
    to_ui(&x, &y);
    touch_event_t e = { .x = (int16_t)x, .y = (int16_t)y };
    if (xQueueSend(s_evq, &e, 0) != pdTRUE) {
        touch_event_t old;
        xQueueReceive(s_evq, &old, 0);
        xQueueSend(s_evq, &e, 0);
    }
}

bool bsp_touch_next_event(touch_event_t *ev)
{
    if (!s_evq || !ev) return false;
    return xQueueReceive(s_evq, ev, 0) == pdTRUE;
}

static void touch_task(void *arg)
{
    (void)arg;
    bool down = false;
    int x0 = 0, y0 = 0;       // 按下点
    int last_x = 0, last_y = 0; // 最后一次按住的坐标（抬手时用它判定点按）

    for (;;) {
        uint8_t st = 0;
        esp_err_t err = ft_read(REG_TD_STATUS, &st, 1);
        int x = 0, y = 0;
        bool touching = false;

        if (err == ESP_OK && (st & 0x0F) >= 1 && (st & 0x0F) <= 5) {
            uint8_t d[6] = {0};
            if (ft_read(REG_P1_XH, d, 6) == ESP_OK) {
                int rx = (((int)d[0] & 0x0F) << 8) | d[1];
                int ry = (((int)d[2] & 0x0F) << 8) | d[3];
                x = rx <= LCD_H_RES - 1 ? rx : rx * LCD_H_RES / 4096;
                y = ry <= LCD_V_RES - 1 ? ry : ry * LCD_V_RES / 4096;
                touching = true;
            }
        }

        if (touching) {
            if (!down) {
                // 新的一次按下：重置滤波，避免上一次触摸的残留值把起点带偏
                filter_reset(x, y);
                down = true;
                x0 = x; y0 = y;
                ESP_LOGI(TAG, "down (%d,%d)", x, y);
            } else {
                int fx, fy;
                filter_push(x, y, &fx, &fy);
                x = fx; y = fy;
            }
            last_x = x; last_y = y;
        } else if (down) {
            // 抬手：用最后一次按住的坐标判定点按（不能读当次，当次坐标恒为 0）
            down = false;
            int adx = last_x - x0, ady = last_y - y0;
            if (adx < 0) adx = -adx;
            if (ady < 0) ady = -ady;
            if (adx < TAP_SLOP && ady < TAP_SLOP) {
                int ux = last_x, uy = last_y;
                to_ui(&ux, &uy);
                s_tap_rx = (int16_t)last_x; s_tap_ry = (int16_t)last_y;
                s_tap_ux = (int16_t)ux;     s_tap_uy = (int16_t)uy;
                s_tap_seq++;
                ESP_LOGI(TAG, "tap raw(%d,%d) ui(%d,%d)", last_x, last_y, ux, uy);
                push_ev(last_x, last_y);
            }
        }

        vTaskDelay(pdMS_TO_TICKS(TOUCH_POLL_MS));
    }
}

int bsp_touch_init(void)
{
    if (s_dev) return 0;
    i2c_master_bus_handle_t bus = bsp_i2c_bus();
    if (!bus) { ESP_LOGE(TAG, "no i2c bus"); return -1; }

    gpio_config_t rst = {
        .pin_bit_mask = 1ULL << TOUCH_RST,
        .mode = GPIO_MODE_OUTPUT,
    };
    gpio_config(&rst);
    ft_reset_long();

    i2c_device_config_t dc = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = FT_ADDR,
        .scl_speed_hz = 100 * 1000,
    };
    esp_err_t err = i2c_master_bus_add_device(bus, &dc, &s_dev);
    if (err != ESP_OK) { ESP_LOGE(TAG, "add device: %s", esp_err_to_name(err)); s_dev = NULL; return -2; }
    if (i2c_master_probe(bus, FT_ADDR, 100) != ESP_OK) { ESP_LOGE(TAG, "no ack 0x%02x", FT_ADDR); return -3; }

    uint8_t chip = 0;
    ft_read(REG_CHIP_ID, &chip, 1);
    for (int attempt = 1; attempt <= 3 && chip != FT_CHIP_ID; attempt++) {
        ESP_LOGW(TAG, "chip id=0x%02x, retry %d", chip, attempt);
        ft_reset_long();
        ft_read(REG_CHIP_ID, &chip, 1);
    }
    if (chip == FT_CHIP_ID) {
        ft_write(0x00, 0x00);   // G_MODE active
        ft_write(0x80, 0x10);   // 触摸阈值 16（轻触也能识别）
        vTaskDelay(pdMS_TO_TICKS(20));
    } else {
        ESP_LOGE(TAG, "FT6336 id=0x%02x not recognized; touch disabled", chip);
    }

    s_evq = xQueueCreate(EVQ_LEN, sizeof(touch_event_t));
    if (!s_evq) return -4;
    if (xTaskCreatePinnedToCore(touch_task, "touch", 3584, NULL, 5, NULL, 1) != pdPASS)
        return -5;

    ESP_LOGI(TAG, "FT6336 ready, poll %dms", TOUCH_POLL_MS);
    return 0;
}