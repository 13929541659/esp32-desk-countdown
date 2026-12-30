# ⏳ Desk Countdown · 下班倒计时

> 把「还有多久下班」和「还有多久退休」，同时摆在你桌面上。

一块 2.8 寸的小屏，跑在 ESP32-S3 上。它不刷短视频、不弹通知，只做一件事：**把时间变得可见**。

![Desk Countdown](docs/images/hero-night.jpg)

<p align="center">
  <img alt="ESP-IDF" src="https://img.shields.io/badge/ESP--IDF-5.5.3-1f6feb?style=flat-square">
  <img alt="ESP32-S3" src="https://img.shields.io/badge/MCU-ESP32--S3-e11d48?style=flat-square">
  <img alt="Themes" src="https://img.shields.io/badge/themes-2%20x%202-8b5cf6?style=flat-square">
  <img alt="License" src="https://img.shields.io/badge/license-MIT-22c55e?style=flat-square">
  <img alt="Made with" src="https://img.shields.io/badge/made%20with-C-a8b9cc?style=flat-square">
</p>

---

## 它解决什么

- **下班前反复看手机**：现在眼角一瞥就知道还剩 1 小时 12 分 03 秒 47。
- **"还有多少年退休"是个抽象概念**：现在拆成 `年 / 天 / 小时` 三格，一格一格往下掉。
- **每天都要重新算一次今天几点下班**：作息、午休、退休日全部可在网页里配，改完重启即生效。

它不是时钟 App 的复刻，而是**一个只属于你的时间仪表盘**。

---

## 亮点

| | |
|---|---|
| 🎨 **四套主题 × 两种版式** | 新·暮色湖面（默认）与 新·日出云海 —— 上午 / 午休 / 下午**三段分色的环形进度条**；另有 NEON PULSE（赛博霓虹，CRT 扫描线）与 NEUMO（暗色拟态，柔和内凹）；竖 240×320 / 横 320×240，**短按 BOOT 切主题、长按切横竖，掉电记忆** |
| ⏱️ **百分秒级读数** | 当前时间与下班倒计时都走到小数点后两位，你能真的"看见时间在流" |
| 🌤️ **今日 + 明日天气** | 今日大字号温度 + 天气图标，明日最高/最低，10 分钟自动刷新 |
| 🏃 **三段作息环** | 上午 / 午休 / 下午按你设的四个时刻等比切分，环形进度一圈走完一天 9 小时；三段三色，走到哪段亮哪段，环心还留着当前段的百分比 |
| 🎂 **法定退休日自动计算** | 填出生日期和性别，按中国渐进式延迟退休规则算出你的退休日，`年 / 天 / 小时` 分开倒数 |
| 🔊 **点哪播哪** | 点时间、点天气、点退休读数，本地离线语音包直接播报，不依赖云端 |
| 📱 **网页配置，连上就能改** | 板子开热点，手机连上**自动弹出**配置页，姓名、称谓、生日、作息、WiFi 全在这里改 |
| 🔤 **中文姓名随便输** | 字库收了全 GB2312（6861 字形），中文、英文、复姓都能上屏，生僻字显示 □ 而不是空白 |

---

## 界面

四套主题 **各带竖版（240×320）与横版（320×240）**，同一套配色两套版式，随时长按 BOOT 切换：

| 主题 | 竖版 | 横版 |
|---|---|---|
| **暮色湖面**（默认，深色） | <img src="docs/images/ui-dusk-portrait.png" width="200"> | <img src="docs/images/ui-dusk-landscape.png" width="266"> |
| **日出云海**（浅色） | <img src="docs/images/ui-dawn-portrait.png" width="200"> | <img src="docs/images/ui-dawn-landscape.png" width="266"> |
| **霓虹** NEON PULSE | <img src="docs/images/ui-neon-portrait.png" width="200"> | <img src="docs/images/ui-neon-landscape.png" width="266"> |
| **拟态** NEUMO | <img src="docs/images/ui-neumo-portrait.png" width="200"> | <img src="docs/images/ui-neumo-landscape.png" width="266"> |

> 暮色湖面 / 日出云海是按固件实际像素寸法 1:1 排版的**设计稿渲染**；霓虹 / 拟态是真机帧缓冲回读，未做任何美化（就是你眼睛看到的那一帧）。
> 板上显示的名字、城市、退休日期、WiFi 均为示例或已脱敏值。

网页配置页（手机打开就是这个样子）:

<img src="docs/images/web-config.png" width="320">

---

## 场景（概念渲染图）

> 下面几张是按真机 UI 做的**产品渲染示意**，用来表达它摆在桌上是什么感觉，不是实拍。

| 夜里 | 白天 |
|---|---|
| ![night](docs/images/hero-night.jpg) | ![day](docs/images/desk-day.jpg) |
| **台灯下（拟态主题）** | **双机对照** |
| ![lamp](docs/images/neumo-lamp.jpg) | ![duo](docs/images/duo-array.jpg) |

---

## 硬件

| 部件 | 型号 | 说明 |
|---|---|---|
| 主控 + 屏 | LCDWiki **ES3C28P**（ESP32-S3，16MB Flash / 8MB Octal PSRAM） | 2.8" 240×320 IPS，ILI9341V（SPI，40MHz） |
| 触摸 | **FT6336G**（I2C 电容触摸） | 抬手判定点按 |
| 音频 | **ES8311** + PA（I2S0） | 语音播报；只做播放，不做录音 |
| 供电 | USB 5V | AP 常开会多一路射频功耗，插电使用无碍 |

引脚全部集中在 [`main/config.h`](main/config.h)，换板子只改这一个文件。

---

## 快速开始

```bash
# 1. ESP-IDF 5.5.3
. $HOME/esp/esp-idf/export.sh

# 2. 生成字库（生成物不入库）
python tools/font_gen.py        # Windows，需要 微软雅黑 + Bahnschrift

# 3. 编译烧录
idf.py set-target esp32s3
idf.py -p COM4 flash monitor
```

Windows 上一键脚本：

```powershell
.\idf-build.ps1 build
.\idf-build.ps1 -p COM4 -b 921600 flash
```

> **字库是生成出来的，仓库里没有 `main/gen/font_data.c`。**
> `font_gen.py` 用 4bpp 灰阶把每个字形按实际墨迹裁切后打包，17 个字号面、全 GB2312 中文，
> 不跑这一步编译会报缺头文件。改字体只改脚本顶部的 `BAHN` / `MSYH` 路径。

---

## 首次配置

1. 上电，屏幕直接进主界面（还没配 WiFi 也能看时间倒计时，只是没有天气和准确对时）。
2. 手机 WiFi 列表里连 **`Countdown-Setup`**（开放网络，无密码）。
3. 系统会提示"此网络需要登录"，点一下**自动打开配置页**；没弹就手动开 `http://192.168.4.1/`。
4. 填姓名、称谓、生日、作息、家里 WiFi → **保存并重启**。

配置存在 NVS 里（namespace `user`，单 blob + magic 校验），掉电不丢；`POST /reset` 恢复出厂。

---

## 交互

| 操作 | 效果 |
|---|---|
| 短按 **BOOT**（< 0.7s） | 切主题：暮色湖面 → 日出云海 → 霓虹 → 拟态，记在 NVS |
| 长按 **BOOT**（≥ 0.7s） | 切音色：嗲妹 → 甜妹 → 温柔 → 磁性，抬手后用新音色播一句"音色切换好了"，记在 NVS |
| 长按 **BOOT**（≥ 1.8s） | 竖版 ↔ 横版，记在 NVS |

长按**按到档位的那一刻**会先响一声短提示音（0.7s 档一高音"嘀"，1.8s 档"高+低"两声），松手前就知道按够了，不用盯着屏幕猜。
| 点 **当前时间** | 报时 |
| 点 **今日/明日天气** | 播报天气 |
| 点 **退休 · 年 / 天 / 小时** | 分别播报对应读数 |
| 点右下 **WIFI** | 进 WiFi 信息屏；点"返回"回主屏 |
| 整点 | 一声 880Hz 短提示音 |

---

## 技术笔记

- **4bpp 灰阶点阵字库**：17 个字号面，每个字形按墨迹包围盒裁切并记录 `lx/ty/adv`，RGB565 上做 alpha 混合，小屏中文不糊边、不碎角。
- **局部刷新**：只擦脏区（倒计时数字、秒位、能量条），主循环 100ms，没变化不重绘；时钟走 20ms 快路径。整屏只在切主题/切版式时重画。
- **强制门户**：UDP 53 上跑一个最小 DNS 应答器（只回 192.168.4.x 的查询），再把任意 Host 的 404 一律 302 回配置页，Android / iOS / Windows 的联网探测都会被触发 → 自动弹窗。
- **法定退休日**：男 60 岁起、1965-01 为基准，每 4 个月出生延 1 个月，封顶 36 个月；女干部 55 / 1970-01 / 4；女工人 50 / 1975-01 / 2，封顶 60。
- **离线语音**：预渲染语音包驻留 PSRAM，段间只留 2ms 静音，播报从点按到出声 ~100ms。
- **播报高亮**：正在播报的那块卡片边框亮起（新主题/拟态为三层柔光，霓虹为荧光描边），一枚光斑沿圆角边框匀速游走并带两点拖尾，约 10fps；播报结束只擦描边所在的 4px 边带，边框即时熄灭、不留残影，卡内动态数字也不被回刷。

---

## 目录

```
main/
  app_main.c      启动、主循环、按键
  ui.c            四态界面绘制、脏区刷新、触摸命中
  font.c          4bpp 字形渲染（二分查找 + 缺字回退 □）
  cfg.c/h         NVS 配置：姓名/称谓/生日/作息/WiFi
  webcfg.c        内置 HTTP 配置页 + 强制门户 + /scan 扫 WiFi
  weather.c       今日/明日天气
  clock.c         时间状态机、退休日推算
  tts.c voice.c   语音播报
  bsp/            LCD(SPI) / 触摸(I2C) / 音频(ES8311)
tools/
  font_gen.py     字库生成器
  fb_all.py       串口回读帧缓冲，抓真机截图
docs/
  DEVELOPMENT.md  逐次迭代的开发记录（踩坑都在这）
```

---

## 已知限制

- 字库只生成到 GB2312；GB2312 之外的字（如「禤」）会显示成 □。
- 天气与对时依赖网络；断网时天气停在最后一次结果，时间靠 RTC 走。
- 主动扫描 WiFi 时射频切信道，板子热点会断 2 秒左右。

---

## License

MIT。拿去改，改成你自己的下班倒计时。

> 上班是倒计时，退休是长跑。 —— 至少现在，你能看见它跑。

