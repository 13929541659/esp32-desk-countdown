cmake_minimum_required(VERSION 3.16)

# 下班 / 退休倒计时固件 —— LCDWiki ES3C28P (ESP32-S3, 16MB Flash, 8MB Octal PSRAM)
# 240x320 ILI9341V SPI, FT6336 电容触摸。源码全部在 main/ 下。

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
set(PROJECT_VER "1.0.0")
project(countdown_esp32)
