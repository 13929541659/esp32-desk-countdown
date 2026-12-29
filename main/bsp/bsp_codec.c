// bsp_codec.c —— ES8311 全双工 codec（播放 + 小智语音上行录音）
// 板子: LCDWiki ES3C28P (ESP32-S3)
//   MCLK=4 BCLK=5 WS=7 DOUT=8(→codec) DIN=6(codec→S3)
//   I2C: SCL=15 SDA=16 与触摸共用总线；PA EN=GPIO1，低有效
#include "bsp_codec.h"
#include "bsp/bsp_i2c.h"
#include "config.h"

#include "driver/i2s_std.h"
#include "esp_codec_dev.h"
#include "esp_codec_dev_defaults.h"
#include "es8311_codec.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

static const char *TAG = "bsp_codec";

static esp_codec_dev_handle_t s_dev = NULL;
static SemaphoreHandle_t      s_lock = NULL;
static i2s_chan_handle_t      s_tx = NULL;
static i2s_chan_handle_t      s_rx = NULL;
static uint32_t               s_rate = 0;
static int                    s_vol = AUDIO_VOLUME;

static bool open_at(uint32_t rate)
{
    if (!s_dev) return false;
    if (s_rate == rate) return true;
    if (!s_lock) s_lock = xSemaphoreCreateMutex();
    if (s_lock) xSemaphoreTake(s_lock, portMAX_DELAY);
    if (s_rate) esp_codec_dev_close(s_dev);
    esp_codec_dev_sample_info_t fs = {
        .bits_per_sample = 16,
        .channel = 1,
        .channel_mask = 0,
        .sample_rate = rate,
        .mclk_multiple = 256,
    };
    int ret = esp_codec_dev_open(s_dev, &fs);
    if (ret != ESP_CODEC_DEV_OK) {
        ESP_LOGE(TAG, "codec open @%lu failed: %d", (unsigned long)rate, ret);
        s_rate = 0;
        if (s_lock) xSemaphoreGive(s_lock);
        return false;
    }
    s_rate = rate;
    esp_codec_dev_set_out_vol(s_dev, s_vol);
    if (s_lock) xSemaphoreGive(s_lock);
    return true;
}

int bsp_codec_init(void)
{
    if (s_dev) return 0;

    i2s_chan_config_t chan = I2S_CHANNEL_DEFAULT_CONFIG(AUDIO_I2S_PORT, I2S_ROLE_MASTER);
    chan.auto_clear = true;
    // 加大 TX DMA 缓冲：8 × 480 帧 = 3840 帧（16kHz 下约 240ms），网络抖动时不断音
    chan.dma_desc_num = 8;
    chan.dma_frame_num = 480;
    esp_err_t err = i2s_new_channel(&chan, &s_tx, &s_rx);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "i2s_new_channel failed: %s", esp_err_to_name(err));
        s_tx = s_rx = NULL;
        return -1;
    }

    i2s_std_config_t std = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(AUDIO_RATE),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT,
                                                       I2S_SLOT_MODE_MONO),
        .gpio_cfg = {
            .mclk = AUDIO_MCLK,
            .bclk = AUDIO_BCK,
            .ws   = AUDIO_WS,
            .dout = AUDIO_DOUT,
            .din  = AUDIO_DIN,
            .invert_flags = { false, false, false },
        },
    };
    if (i2s_channel_init_std_mode(s_tx, &std) != ESP_OK ||
        i2s_channel_init_std_mode(s_rx, &std) != ESP_OK) {
        ESP_LOGE(TAG, "i2s_channel_init_std_mode failed");
        return -2;
    }

    audio_codec_i2c_cfg_t i2c_cfg = {
        .port = (uint8_t)TOUCH_I2C_PORT,
        .addr = ES8311_CODEC_DEFAULT_ADDR,
        .bus_handle = bsp_i2c_bus(),
    };
    const audio_codec_ctrl_if_t *ctrl_if = audio_codec_new_i2c_ctrl(&i2c_cfg);
    if (!ctrl_if) { ESP_LOGE(TAG, "i2c ctrl if failed"); return -3; }
    const audio_codec_gpio_if_t *gpio_if = audio_codec_new_gpio();
    if (!gpio_if) { ESP_LOGE(TAG, "gpio if failed"); return -3; }

    es8311_codec_cfg_t es_cfg = {
        .ctrl_if = ctrl_if,
        .gpio_if = gpio_if,
        .codec_mode = ESP_CODEC_DEV_WORK_MODE_BOTH,
        .pa_pin = AUDIO_PA_GPIO,
        .pa_reverted = AUDIO_PA_INV,
        .master_mode = false,
        .use_mclk = true,
        .digital_mic = false,
        .invert_mclk = false,
        .invert_sclk = false,
        .hw_gain = { .pa_voltage = 5.0, .codec_dac_voltage = 3.3 },
        .no_dac_ref = false,
        .mclk_div = 256,
    };
    const audio_codec_if_t *codec_if = es8311_codec_new(&es_cfg);
    if (!codec_if) { ESP_LOGE(TAG, "es8311_codec_new failed"); return -4; }

    audio_codec_i2s_cfg_t i2s_cfg = {
        .port = AUDIO_I2S_PORT,
        .rx_handle = s_rx,
        .tx_handle = s_tx,
        .clk_src = 0,
    };
    const audio_codec_data_if_t *data_if = audio_codec_new_i2s_data(&i2s_cfg);
    if (!data_if) { ESP_LOGE(TAG, "i2s data if failed"); return -5; }

    esp_codec_dev_cfg_t dev_cfg = {
        .dev_type = ESP_CODEC_DEV_TYPE_IN_OUT,
        .codec_if = codec_if,
        .data_if = data_if,
    };
    s_dev = esp_codec_dev_new(&dev_cfg);
    if (!s_dev) { ESP_LOGE(TAG, "esp_codec_dev_new failed"); return -6; }

    if (!open_at(AUDIO_RATE)) return -7;
    esp_codec_dev_set_in_gain(s_dev, 30.0f);   // 板上数麦增益（与小智工程实测一致）
    ESP_LOGI(TAG, "ES8311 ready @%dHz mono16 mclk=%d bclk=%d ws=%d dout=%d",
             AUDIO_RATE, AUDIO_MCLK, AUDIO_BCK, AUDIO_WS, AUDIO_DOUT);
    return 0;
}

bool bsp_codec_write(const void *data, size_t bytes)
{
    if (!s_dev || s_rate == 0 || !data || bytes == 0) return false;
    if (s_lock) xSemaphoreTake(s_lock, portMAX_DELAY);
    int ret = esp_codec_dev_write(s_dev, (void *)data, (int)bytes);
    if (s_lock) xSemaphoreGive(s_lock);
    return ret == ESP_CODEC_DEV_OK;
}

bool bsp_codec_set_rate(uint32_t rate)
{
    if (!s_dev) return false;
    if (rate < 8000 || rate > 48000) rate = AUDIO_RATE;
    return open_at(rate);
}

void bsp_codec_set_volume(int percent)
{
    if (percent < 0) percent = 0;
    if (percent > 100) percent = 100;
    s_vol = percent;
    if (s_dev) esp_codec_dev_set_out_vol(s_dev, s_vol);
}

bool bsp_codec_ready(void)
{
    return s_dev != NULL && s_rate != 0;
}

int bsp_codec_read(int16_t *out, int max_samples)
{
    if (!s_dev || s_rate == 0 || !out || max_samples <= 0) return 0;
    int want = max_samples * (int)sizeof(int16_t);
    if (s_lock) xSemaphoreTake(s_lock, portMAX_DELAY);
    int ret = esp_codec_dev_read(s_dev, out, want);
    if (s_lock) xSemaphoreGive(s_lock);
    return ret == ESP_CODEC_DEV_OK ? max_samples : 0;
}

uint32_t bsp_codec_rate(void)
{
    return s_rate;
}
