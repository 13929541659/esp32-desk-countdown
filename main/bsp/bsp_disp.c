// bsp_disp.c —— ILI9341V 240x320 via SPI2 (esp_lcd)
// 移植自已在 ES3C28P 上验证的显示链路；保留字节序 + 屏幕级色彩补偿。
#include "bsp_disp.h"
#include "config.h"

#include <string.h>
#include "driver/spi_master.h"
#include "driver/gpio.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_ili9341.h"
#include "esp_lcd_panel_ops.h"
#include "esp_log.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

static const char *TAG = "disp";
static esp_lcd_panel_io_handle_t s_io = NULL;
static esp_lcd_panel_handle_t    s_panel = NULL;
static SemaphoreHandle_t          s_flush_done = NULL;
static bool s_flush_pending;
static uint16_t *s_bounce = NULL;
static bool s_land = false;

#define LCD_MAX_DIM 320      // 旋转后最长边（320），bounce 按此分配，两种方向都能容纳

static bool on_color_trans_done(esp_lcd_panel_io_handle_t io,
                                esp_lcd_panel_io_event_data_t *edata, void *user_ctx)
{
    BaseType_t woken = pdFALSE;
    xSemaphoreGiveFromISR(s_flush_done, &woken);
    return woken == pdTRUE;
}

int bsp_disp_init(void)
{
    gpio_hold_dis((gpio_num_t)LCD_BCKL);
    gpio_deep_sleep_hold_dis();

    gpio_config_t bl = {
        .pin_bit_mask = 1ULL << LCD_BCKL,
        .mode = GPIO_MODE_OUTPUT,
    };
    gpio_config(&bl);
    gpio_set_level(LCD_BCKL, 1);

    spi_bus_config_t bus = {
        .sclk_io_num = LCD_SCLK,
        .mosi_io_num = LCD_MOSI,
        .miso_io_num = LCD_MISO,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = LCD_H_RES * 80 * sizeof(uint16_t),
    };
    esp_err_t e = spi_bus_initialize(LCD_HOST, &bus, SPI_DMA_CH_AUTO);
    if (e != ESP_OK) { ESP_LOGE(TAG, "spi bus: %s", esp_err_to_name(e)); return -1; }

    esp_lcd_panel_io_spi_config_t io_cfg = {
        .dc_gpio_num = LCD_DC,
        .cs_gpio_num = LCD_CS,
        .pclk_hz = LCD_PCLK_HZ,
        .lcd_cmd_bits = LCD_CMD_BITS,
        .lcd_param_bits = LCD_PARAM_BITS,
        .spi_mode = LCD_SPI_MODE,
        .trans_queue_depth = 10,
        .on_color_trans_done = on_color_trans_done,
    };
    e = esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)LCD_HOST, &io_cfg, &s_io);
    if (e != ESP_OK) { ESP_LOGE(TAG, "panel io: %s", esp_err_to_name(e)); return -1; }

    esp_lcd_panel_dev_config_t pcfg = {
        .reset_gpio_num = LCD_RST,
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB,
        .bits_per_pixel = 16,
    };
    e = esp_lcd_new_panel_ili9341(s_io, &pcfg, &s_panel);
    if (e != ESP_OK) { ESP_LOGE(TAG, "ili9341: %s", esp_err_to_name(e)); return -1; }
    esp_lcd_panel_reset(s_panel);
    esp_lcd_panel_init(s_panel);
    esp_lcd_panel_invert_color(s_panel, LCD_INVERT);
    esp_lcd_panel_swap_xy(s_panel, LCD_SWAP_XY);
    esp_lcd_panel_mirror(s_panel, LCD_MIRROR_X, LCD_MIRROR_Y);
    esp_lcd_panel_disp_on_off(s_panel, true);

    s_flush_done = xSemaphoreCreateBinary();
    if (!s_flush_done) { ESP_LOGE(TAG, "flush sema alloc failed"); return -1; }

    s_bounce = heap_caps_malloc((size_t)LCD_MAX_DIM * LCD_BAND_ROWS * sizeof(uint16_t),
                                MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    if (!s_bounce) { ESP_LOGE(TAG, "bounce buffer alloc failed"); return -1; }

    ESP_LOGI(TAG, "ILI9341 %dx%d ready", LCD_H_RES, LCD_V_RES);
    return 0;
}

int bsp_disp_set_land(bool land)
{
    if (!s_panel) return -1;
    if (land == s_land) return 0;
    s_land = land;
    // 横版：交换行列得到 320x240；镜像参数单独给（见 config.h LAND_MIRROR_*）
    esp_err_t e1 = esp_lcd_panel_swap_xy(s_panel, land ? 1 : LCD_SWAP_XY);
    esp_err_t e2 = esp_lcd_panel_mirror(s_panel,
                                        land ? LAND_MIRROR_X : LCD_MIRROR_X,
                                        land ? LAND_MIRROR_Y : LCD_MIRROR_Y);
    if (e1 != ESP_OK || e2 != ESP_OK) {
        ESP_LOGE(TAG, "set_land %d failed: %s / %s", land, esp_err_to_name(e1), esp_err_to_name(e2));
        return -1;
    }
    ESP_LOGI(TAG, "rotation -> %s (%dx%d)", land ? "LANDSCAPE" : "PORTRAIT",
             land ? LCD_V_RES : LCD_H_RES, land ? LCD_H_RES : LCD_V_RES);
    return 0;
}

bool bsp_disp_is_land(void) { return s_land; }

int bsp_disp_flush_rows(const uint16_t *buf, int w, int y0, int y1)
{
    if (!s_panel || !s_bounce) return 0;
    if (y1 <= y0) return 0;
    const int band = LCD_BAND_ROWS;
    int pushed = 0;
    if (s_flush_pending) {
        if (xSemaphoreTake(s_flush_done, pdMS_TO_TICKS(LCD_FLUSH_TIMEOUT_MS)) != pdTRUE) return 0;
        s_flush_pending = false;
    }
    for (int y = y0; y < y1; y += band) {
        int lines = (y + band > y1) ? (y1 - y) : band;
        size_t n = (size_t)lines * (size_t)w;
        const uint16_t *src = buf + (size_t)y * w;
#if LCD_SCREEN_LEVEL_FIX
        for (size_t i = 0; i < n; i++) {
            uint16_t v = src[i];
            v = (uint16_t)(((v & 0x001F) << 11) | (v & 0x07E0) | ((v >> 11) & 0x001F));
            s_bounce[i] = __builtin_bswap16((uint16_t)~v);
        }
#else
        for (size_t i = 0; i < n; i++) s_bounce[i] = __builtin_bswap16(src[i]);
#endif
        if (esp_lcd_panel_draw_bitmap(s_panel, 0, y, w, y + lines, s_bounce) != ESP_OK) break;
        s_flush_pending = true;
        if (xSemaphoreTake(s_flush_done, pdMS_TO_TICKS(LCD_FLUSH_TIMEOUT_MS)) != pdTRUE) {
            ESP_LOGW(TAG, "flush timeout y=%d, drop rest", y);
            break;
        }
        s_flush_pending = false;
        pushed += lines;
    }
    return pushed;
}
