# ⏳ Desk Countdown

> A 2.8" desk screen that counts down to **clocking out** — and to **retirement**.

![Desk Countdown](docs/images/hero-night.jpg)

<p align="center">
  <img alt="ESP-IDF" src="https://img.shields.io/badge/ESP--IDF-5.5.3-1f6feb?style=flat-square">
  <img alt="ESP32-S3" src="https://img.shields.io/badge/MCU-ESP32--S3-e11d48?style=flat-square">
  <img alt="License" src="https://img.shields.io/badge/license-MIT-22c55e?style=flat-square">
</p>

An ESP32-S3 firmware for a 240×320 IPS panel. No feeds, no notifications — just time, made visible.

## What it shows

- **Clock** with hundredths of a second, plus `MM-DD` and the weekday.
- **Today / tomorrow weather** — big temperature for today, hi/lo for tomorrow, refreshed every 10 min.
- **Work-day progress**: an 18-cell energy bar carved out of *your* morning / lunch / afternoon hours.
- **Countdown to clock-out** — this is the hero. Big digits, hundredths ticking.
- **Countdown to retirement** — split into **years / days / hours**, each tappable and spoken aloud.

## Two themes × two orientations

Short-press **BOOT** to cycle `NEON → NEON landscape → NEUMO → NEUMO landscape`; the choice persists in NVS.

| Neon portrait | Neon landscape |
|---|---|
| ![p](docs/images/ui-neon-portrait.png) | ![l](docs/images/ui-neon-landscape.png) |
| **Neumo portrait** | **Neumo landscape** |
| ![p](docs/images/ui-neumo-portrait.png) | ![l](docs/images/ui-neumo-landscape.png) |

## Config over Wi-Fi, no app

The board opens an open AP named **`Countdown-Setup`**. Connect your phone and the configuration page **pops up automatically** (DNS hijack on UDP 53 + 302 on any 404 — covers Android `/generate_204`, iOS `/hotspot-detect.html`, Windows `/connecttest.txt`). Or hit `http://192.168.4.1/`.

You can set: name (Chinese or English, free text), title (先生 / 女士 / 大爷 / 阿婆 / 小姐 / 小哥), birth date → **statutory retirement date computed from the Chinese gradual-delay rules**, four daily schedule times, and your Wi-Fi. There's also a **Scan** button that lists nearby APs.

<img src="docs/images/web-config.png" width="320">

## Hardware

| Part | Model |
|---|---|
| MCU + panel | LCDWiki **ES3C28P** (ESP32-S3, 16MB flash / 8MB octal PSRAM), 2.8" 240×320 IPS, ILI9341V over SPI @40MHz |
| Touch | **FT6336G** capacitive, I2C |
| Audio | **ES8311** + PA over I2S0 (playback only) |

All pins live in [`main/config.h`](main/config.h).

## Build

```bash
. $HOME/esp/esp-idf/export.sh
python tools/font_gen.py          # generates main/gen/font_data.{c,h} (not committed)
idf.py set-target esp32s3
idf.py -p COM4 flash monitor
```

On Windows: `.\idf-build.ps1 build` then `.\idf-build.ps1 -p COM4 -b 921600 flash`.

> The bitmap font is **generated**, not committed: 17 faces, full GB2312 Chinese, 4bpp grayscale, glyphs cropped to their ink box. Requires Microsoft YaHei + Bahnschrift on the build machine (paths at the top of `font_gen.py`).

## Interaction

| Tap | Says |
|---|---|
| Clock | current time |
| Weather card | today's weather |
| Retirement `YRS / DAYS / HRS` | that one number |

## Notes

- Scenario images above are **conceptual renders** of the real UI, not photos.
- Font coverage is GB2312; anything outside renders as `□` instead of blank.
- Active Wi-Fi scanning drops the AP for ~2 s (single radio).

## License

MIT. See [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md) for the full iteration log (in Chinese).
