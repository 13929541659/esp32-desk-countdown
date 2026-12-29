// ============================================================================
// config.h —— 倒计时固件全局配置（引脚 / 作息 / 目标 / 网络预置）
// 板子: LCDWiki ES3C28P  ESP32-S3, 16MB Flash, 8MB Octal PSRAM
//       2.8" 240x320 ILI9341V (SPI), FT6336G 电容触摸 (I2C)
// ============================================================================
#pragma once

// ---------------------------------------------------------------------------
// 1. LCD 引脚（SPI2，只写；与硬件验证一致）
// ---------------------------------------------------------------------------
#define LCD_HOST            1            // SPI2_HOST
#define LCD_SCLK            12
#define LCD_MOSI            11
#define LCD_MISO            13
#define LCD_CS              10
#define LCD_DC              46
#define LCD_RST             (-1)         // 板上未引出
#define LCD_BCKL            45           // 背光，高电平点亮
#define LCD_H_RES           240
#define LCD_V_RES           320
#define LCD_PCLK_HZ         (40 * 1000 * 1000)
#define LCD_SPI_MODE        0
#define LCD_CMD_BITS        8
#define LCD_PARAM_BITS      8
#define LCD_MIRROR_X        1
#define LCD_MIRROR_Y        0
#define LCD_SWAP_XY         0
#define LCD_INVERT          0
#define LCD_BAND_ROWS       16
#define LCD_FLUSH_TIMEOUT_MS 50
// 实测屏上颜色 = 取反 + R/B 互换；刷屏时先做一次同样变换抵消
#define LCD_SCREEN_LEVEL_FIX 1

// 横版（320x240）屏幕方向：换行换列后重新给镜像，得到"正立不镜像"
#define LAND_MIRROR_X       0
#define LAND_MIRROR_Y       0

// 横版触摸映射：物理 (rx,ry) 与逻辑 (x,y) 的对应关系
//   x = ry, y = rx 为基础；若实际点按镜像，翻转对应轴即可
#define TOUCH_LAND_FLIP_X   0
#define TOUCH_LAND_FLIP_Y   1   // 横版：uy = 239 - raw_x（面板列地址与触摸 X 反向，竖版镜像方向推导而来）

// BOOT 键（GPIO0，按下为低）：单击切换横版/竖版
#define BTN_BOOT            0
#define BTN_TAP_MIN_MS      30
#define BTN_TAP_MAX_MS      900

// ---------------------------------------------------------------------------
// 2. 触摸 FT6336G（I2C，与音频 codec 共用 SCL15/SDA16）
// ---------------------------------------------------------------------------
#define TOUCH_SCL           15
#define TOUCH_SDA           16
#define TOUCH_RST           18
#define TOUCH_I2C_PORT      0
#define TOUCH_POLL_MS       10
#define FT_ADDR             0x38
#define FT_CHIP_ID          0x64

// ---------------------------------------------------------------------------
// 3. 作息 / 退休目标：改为网页可配（存 NVS，见 cfg.c）
//    出厂默认值在 cfg.c 的 set_defaults()：8:30-12:30 / 13:30-17:30，退休按生日自动算
//    这里只保留"配置热点"的名称与密码
// ---------------------------------------------------------------------------
#define AP_SSID             "Countdown-Setup"
#define AP_PASS             ""            // 空 = 开放热点（无密码，连上直接开 192.168.4.1）
                                          // 想加密就填 ≥8 位，自动切成 WPA2

// ---------------------------------------------------------------------------
// 4. 位置：广州南沙（中国天气网城市码 101280112，见 weather.c）
// ---------------------------------------------------------------------------

// ---------------------------------------------------------------------------
// 5. WiFi：单组配置，来自 NVS（网页设置）；不再有多组预置
// ---------------------------------------------------------------------------
#define SNTP_SERVER         "pool.ntp.org"

// ---------------------------------------------------------------------------
// 6. 音频 ES8311（I2S0 duplex，收发共用；本固件只做播放）
// ---------------------------------------------------------------------------
#define AUDIO_I2S_PORT      0
#define AUDIO_MCLK         4
#define AUDIO_BCK          5
#define AUDIO_WS           7
#define AUDIO_DOUT         8
#define AUDIO_DIN          6
#define AUDIO_PA_GPIO      1
#define AUDIO_PA_INV       1
#define AUDIO_RATE         16000
#define AUDIO_VOLUME       70

// TTS 语速（百度 gettts 的 spd 参数：1 最慢 … 7 最快；3≈常速，7≈1.5 倍速）
#define TTS_SPEED          7

// 天气刷新周期（ms）：10 分钟
#define WEATHER_REFRESH_MS  (10 * 60 * 1000)
// 节假日刷新周期（ms）：1 天；接口失败时的重试间隔：10 分钟
#define HOLIDAY_REFRESH_MS  (24 * 60 * 60 * 1000)
#define HOLIDAY_RETRY_MS    (10 * 60 * 1000)

// ---------------------------------------------------------------------------
// 7. 调试：串口发字符回读帧缓冲——d=当前屏、w=切 WiFi 屏、m=回主屏，
//    固件以 base64 回读一帧，PC 端 tools/fb_dump_decode.py 解码成截图。
// ---------------------------------------------------------------------------
#define UI_FB_DUMP_ON_UART  1
