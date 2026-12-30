idf_component_register(
    SRCS
        "app_main.c"
        "ui.c"
        "font.c"
        "net.c"
        "cfg.c"
        "webcfg.c"
        "weather.c"
        "holiday.c"
        "clock.c"
        "http_get.c"
        "tts.c"
        "voice.c"
        "timekeep.c"
        "bsp/bsp_disp.c"
        "bsp/bsp_i2c.c"
        "bsp/bsp_touch.c"
        "bsp/bsp_codec.c"
        "gen/font_data.c"
        "gen/voice_defs.c"
    INCLUDE_DIRS "." "bsp" "gen"
    EMBED_FILES "gen/voice0.bin" "gen/voice1.bin" "gen/voice2.bin" "gen/voice3.bin"
    REQUIRES
        driver esp_lcd esp_timer esp_wifi esp_netif esp_event lwip
        esp_http_server
        esp_http_client esp-tls mbedtls nvs_flash esp_common heap
        json esp_lcd_ili9341
        esp_codec_dev esp_audio_codec
)
