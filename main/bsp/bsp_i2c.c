// bsp_i2c.c —— I2C 总线初始化（含上电总线恢复，防止从机拖住 SDA）
#include "bsp_i2c.h"
#include "config.h"

#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "freertos/FreeRTOS.h"

static const char *TAG = "i2c";
static i2c_master_bus_handle_t s_bus = NULL;

static void i2c_bus_recover(void)
{
    gpio_config_t io = {
        .pin_bit_mask = (1ULL << TOUCH_SCL) | (1ULL << TOUCH_SDA),
        .mode = GPIO_MODE_INPUT_OUTPUT_OD,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&io);
    gpio_set_level(TOUCH_SDA, 1);
    gpio_set_level(TOUCH_SCL, 1);
    esp_rom_delay_us(10);

    for (int i = 0; i < 9; i++) {
        gpio_set_level(TOUCH_SCL, 0);
        esp_rom_delay_us(5);
        gpio_set_level(TOUCH_SCL, 1);
        esp_rom_delay_us(5);
    }
    gpio_set_level(TOUCH_SCL, 0);
    esp_rom_delay_us(5);
    gpio_set_level(TOUCH_SDA, 0);
    esp_rom_delay_us(5);
    gpio_set_level(TOUCH_SCL, 1);
    esp_rom_delay_us(5);
    gpio_set_level(TOUCH_SDA, 1);
    esp_rom_delay_us(10);

    ESP_LOGI(TAG, "bus recover done, sda=%d", gpio_get_level(TOUCH_SDA));
}

i2c_master_bus_handle_t bsp_i2c_bus(void)
{
    if (s_bus) return s_bus;
    i2c_bus_recover();
    i2c_master_bus_config_t cfg = {
        .i2c_port = (i2c_port_num_t)TOUCH_I2C_PORT,
        .sda_io_num = TOUCH_SDA,
        .scl_io_num = TOUCH_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .intr_priority = 0,
        .trans_queue_depth = 0,
        .flags = { .enable_internal_pullup = 1 },
    };
    esp_err_t err = i2c_new_master_bus(&cfg, &s_bus);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "i2c bus init failed: %s", esp_err_to_name(err));
        s_bus = NULL;
    }
    return s_bus;
}
