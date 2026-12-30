# -*- coding: utf-8 -*-
"""试听用：用 edge-tts 生成几种候选音色的同一句话，转成 16kHz/24kbps 单声道看体积。
用法: python tools/tts_voice_test.py <outdir>"""
import asyncio, os, sys, subprocess, shutil
import edge_tts

FFMPEG = shutil.which("ffmpeg") or r"C:\Users\Admin\AppData\Local\Microsoft\WinGet\Packages\Gyan.FFmpeg_Microsoft.Winget.Source_8wekyb3d8bbwe\ffmpeg-9.0.2-full_build\bin\ffmpeg.exe"

TXT = "距离下午下班还有两小时十三分十二秒，记得多喝水"
CAND = [
    ("tw_chen", "zh-TW-HsiaoChenNeural", "+0Hz", "+0%"),
    ("tw_yu",   "zh-TW-HsiaoYuNeural",   "+0Hz", "+0%"),
    ("tw_yu_sa", "zh-TW-HsiaoYuNeural",  "+18Hz", "+6%"),
    ("cn_xiaoyi", "zh-CN-XiaoyiNeural",  "+0Hz", "+0%"),
    ("cn_xiaoxiao", "zh-CN-XiaoxiaoNeural", "+0Hz", "+0%"),
    ("cn_yunxi", "zh-CN-YunxiNeural",    "+0Hz", "+0%"),
    ("cn_yunjian", "zh-CN-YunjianNeural", "+0Hz", "+0%"),
]


async def one(out, name, voice, pitch, rate):
    mp3 = os.path.join(out, name + ".mp3")
    c = edge_tts.Communicate(TXT, voice, pitch=pitch, rate=rate)
    await c.save(mp3)
    low = os.path.join(out, name + "_16k.mp3")
    subprocess.run([FFMPEG, "-y", "-hide_banner", "-loglevel", "error", "-i", mp3,
                    "-ac", "1", "-ar", "16000", "-b:a", "24k", low], check=False)
    print(f"{name:12s} {os.path.getsize(mp3)//1024:4d}KB -> {os.path.getsize(low)//1024:3d}KB")


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else r"C:\Users\Admin\WorkBuddy\countdown-esp32\esp32\tools\voice_test"
    os.makedirs(out, exist_ok=True)
    for name, voice, pitch, rate in CAND:
        try:
            asyncio.run(one(out, name, voice, pitch, rate))
        except Exception as e:
            print(name, "FAIL", repr(e)[:120])


if __name__ == "__main__":
    main()
