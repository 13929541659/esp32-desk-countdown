# -*- coding: utf-8 -*-
"""多音色离线语音包生成器（edge-tts 版）

产物（每套一个 bin，CMake EMBED_FILES 全部内嵌）：
- main/gen/voice0.bin ... voice{N-1}.bin ：格式与旧版一致 "VOC1" + u32 count + u32 reserved
                                          + count×[u32 off, u32 len] + MP3 数据
- main/gen/voice_defs.h / voice_defs.c   ：片段枚举 + 文案表（与音色无关，只生成一份）

音频：edge-tts 原始 24kHz/48kbps → ffmpeg 转 16kHz 单声道 24kbps + 裁首尾静音，
      单句约 12~20KB，四套合计约 3MB，装得进 6.8MB 的 ota 分区。

用法: python tools/voice_gen2.py [pack ...]   （不传则生成全部；缺的片段会重新请求）
"""
import os, sys, struct, subprocess, shutil, hashlib, time, asyncio
from concurrent.futures import ThreadPoolExecutor

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from voice_gen import build_clip_list          # 复用同一份文案清单

import edge_tts

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GEN = os.path.join(ROOT, "main", "gen")
CACHE = os.path.join(ROOT, "tools", "voice_cache2")
os.makedirs(GEN, exist_ok=True)
os.makedirs(CACHE, exist_ok=True)

FFMPEG = shutil.which("ffmpeg") or r"C:\Users\Admin\AppData\Local\Microsoft\WinGet\Packages\Gyan.FFmpeg_Microsoft.Winget.Source_8wekyb3d8bbwe\ffmpeg-9.0.2-full_build\bin\ffmpeg.exe"
TRIM_AF = ("silenceremove=start_periods=1:start_threshold=-45dB:start_silence=0.006,"
           "areverse,silenceremove=start_periods=1:start_threshold=-45dB:start_silence=0.014,areverse")

# 音色表：name 仅用于日志/UI，voice 是 edge 音色，pitch/rate 做风格微调
PACKS = [
    ("嗲妹", "zh-TW-HsiaoYuNeural",   "+18Hz", "+6%"),    # 台湾妹嗲嗲（默认）
    ("甜妹", "zh-CN-XiaoyiNeural",    "+6Hz",  "+4%"),
    ("温柔", "zh-CN-XiaoxiaoNeural",  "+0Hz",  "+0%"),
    ("磁性", "zh-CN-YunjianNeural",   "+0Hz",  "-4%"),
]


def clip_texts():
    clips, extra = build_clip_list()
    return [t for _, t in clips], extra


def synth_one(pack, voice, pitch, rate, text, tries=6):
    key = hashlib.md5(f"{voice}|{pitch}|{rate}|{text}".encode("utf-8")).hexdigest()
    dst = os.path.join(CACHE, f"p{pack}_{key}.mp3")
    if os.path.exists(dst) and os.path.getsize(dst) > 800:
        return dst
    raw = dst + ".raw"
    for i in range(tries):
        try:
            asyncio.run(edge_tts.Communicate(text, voice, pitch=pitch, rate=rate).save(raw))
            if os.path.exists(raw) and os.path.getsize(raw) > 800:
                # 转码 + 裁静音
                r = subprocess.run([FFMPEG, "-y", "-hide_banner", "-loglevel", "error",
                                    "-i", raw, "-af", TRIM_AF, "-ac", "1", "-ar", "16000",
                                    "-b:a", "24k", dst], capture_output=True)
                if os.path.exists(dst) and os.path.getsize(dst) > 500:
                    try:
                        os.remove(raw)
                    except OSError:
                        pass
                    return dst
                # 裁静音失败（片段过短等）→ 直接转码不裁
                subprocess.run([FFMPEG, "-y", "-hide_banner", "-loglevel", "error",
                                "-i", raw, "-ac", "1", "-ar", "16000", "-b:a", "24k", dst],
                               capture_output=True)
                if os.path.exists(dst) and os.path.getsize(dst) > 500:
                    try:
                        os.remove(raw)
                    except OSError:
                        pass
                    return dst
        except Exception as e:
            time.sleep(0.6 + i * 0.5)
    return None


def build_pack(pack):
    name, voice, pitch, rate = PACKS[pack]
    texts, _ = clip_texts()
    print(f"== pack{pack} {name} {voice} {pitch} {rate} clips={len(texts)}")
    files = [None] * len(texts)
    done = [0]

    def job(i):
        p = synth_one(pack, voice, pitch, rate, texts[i])
        files[i] = p
        done[0] += 1
        if done[0] % 20 == 0:
            print(f"   {done[0]}/{len(texts)}")

    with ThreadPoolExecutor(max_workers=4) as ex:
        list(ex.map(job, range(len(texts))))

    miss = [i for i, p in enumerate(files) if not p]
    if miss:
        print(f"   !! 缺失 {len(miss)} 段: {[texts[i] for i in miss[:6]]}")
        # 用第 0 套同 id 的文件兜底，保证段数齐全
        for i in miss:
            src = os.path.join(CACHE, "fallback%d.mp3" % i)
            if os.path.exists(src):
                files[i] = src
    if any(f is None for f in files):
        print("   放弃：仍有缺失，不打包")
        return False

    blobs = [open(p, "rb").read() for p in files]
    head = len(blobs) * 8 + 12
    off = head
    table = []
    for b in blobs:
        table.append((off, len(b)))
        off += len(b)
    out = bytearray()
    out += b"VOC1" + struct.pack("<II", len(blobs), 0)
    for o, l in table:
        out += struct.pack("<II", o, l)
    for b in blobs:
        out += b
    dst = os.path.join(GEN, f"voice{pack}.bin")
    with open(dst, "wb") as f:
        f.write(out)
    print(f"   -> {dst} {len(out)/1024:.0f}KB")
    return True


def write_defs():
    clips, extra = build_clip_list()
    h = ["// 自动生成，请勿手改。tools/voice_gen2.py —— 离线语音片段表", "#pragma once", ""]
    h.append(f"#define V_CLIP_COUNT {len(clips)}")
    for i, (name, _) in enumerate(clips):
        if name:
            h.append(f"#define {name} {i}")
    h += extra
    h += ["", "extern const char *const g_voice_text[V_CLIP_COUNT];", ""]
    with open(os.path.join(GEN, "voice_defs.h"), "w", encoding="utf-8") as f:
        f.write("\n".join(h))
    c = ["// 自动生成，请勿手改。tools/voice_gen2.py", '#include "voice_defs.h"', "",
         "const char *const g_voice_text[V_CLIP_COUNT] = {"]
    for t in (x for _, x in clips):
        c.append('    "%s",' % t.replace('"', '\\"'))
    c.append("};")
    with open(os.path.join(GEN, "voice_defs.c"), "w", encoding="utf-8") as f:
        f.write("\n".join(c) + "\n")


def main():
    want = [int(x) for x in sys.argv[1:]] or list(range(len(PACKS)))
    write_defs()
    for p in want:
        ok = build_pack(p)
        if not ok:
            sys.exit(1)
    print("all done")


if __name__ == "__main__":
    main()
