# -*- coding: utf-8 -*-
"""离线语音包生成器（工具）：把播报所需的全部词组用百度 gettts（spd=7，MPEG2 64kbps / 16kHz 单声道）
预合成并打包进固件，运行时按片段 id 拼接播放，实现完全离线语音。

产物：
- main/gen/voice.bin  ："VOC1" + count + reserved + [offset,len]*count + MP3 数据（小端）
- main/gen/voice_defs.h / voice_defs.c ：片段枚举/分组常量 + 文案表 g_voice_text[]

用法: python tools/voice_gen.py   （需联网；已存在且完整的片段会复用缓存 tools/voice_cache/）
"""
import os, sys, struct, time, urllib.parse, http.client, ssl, hashlib, subprocess, shutil
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GEN  = os.path.join(ROOT, "main", "gen")
CACHE = os.path.join(ROOT, "tools", "voice_cache")
TRIM  = os.path.join(CACHE, "trim")
os.makedirs(GEN, exist_ok=True)
os.makedirs(CACHE, exist_ok=True)
os.makedirs(TRIM, exist_ok=True)

SPD = 7
UA = "Mozilla/5.0 (Windows NT 10.0; Win64; x64)"

# 每段 TTS 原始 MP3 首尾自带约 0.1–0.2s 静音，直接拼接会有明显停顿；
# 生成时用 ffmpeg 裁掉首尾静音（保留 6ms 起音 / 14ms 收尾），运行时段间只补 2ms，
# 这样“7 + 分 + 30 + 秒”连读更自然。
FFMPEG = shutil.which("ffmpeg") or r"C:\Users\Admin\AppData\Local\Microsoft\WinGet\Packages\Gyan.FFmpeg_Microsoft.Winget.Source_8wekyb3d8bbwe\ffmpeg-9.0.2-full_build\bin\ffmpeg.exe"
TRIM_AF = ("silenceremove=start_periods=1:start_threshold=-45dB:start_silence=0.006,"
           "areverse,silenceremove=start_periods=1:start_threshold=-45dB:start_silence=0.014,areverse")
TRIM_VER = "trim1"

# ---------------- 文案清单（与固件 ui.c 语义一一对应） ----------------
def cn_num(n):
    if n < 10:
        return "零一二三四五六七八九"[n]
    if n < 20:
        return "十" + ("" if n == 10 else "零一二三四五六七八九"[n - 10])
    if n < 100:
        t = n // 10; o = n % 10
        return "零一二三四五六七八九"[t] + "十" + ("" if o == 0 else "零一二三四五六七八九"[o])
    return str(n)

STRUCT = [
    ("V_S_TODAY_PRE",      "广州南沙现在温度"),
    ("V_S_DEG_COND",       "度，天气"),
    ("V_S_TOMORROW_PRE",   "广州南沙明天预计"),
    ("V_S_TO",             "至"),
    ("V_S_MINUS",          "零下"),
    ("V_S_WX_NA",          "天气暂不可用"),
    ("V_S_WX_TMR_NA",      "明日天气暂不可用"),
    ("V_S_DIST_AM_IN",     "距离上午上班还有"),
    ("V_S_DIST_NOON_OUT",  "距离中午下班还有"),
    ("V_S_DIST_PM_IN",     "距离下午上班还有"),
    ("V_S_DIST_PM_OUT",    "距离下午下班还有"),
    ("V_S_OFF_DONE",       "已下班"),
    ("V_S_DIST_NEXT_WORK", "距离下次上班还有"),
    ("V_S_RETIRE_PRE",     "距离退休还有"),
    ("V_S_DAYS",           "天"),
    ("V_U_HOUR",           "小时"),
    ("V_U_MIN",            "分"),
    ("V_U_SEC",            "秒"),
    ("V_U_HUNDRED",        "百"),
    ("V_U_THOUSAND",       "千"),
    ("V_U_TEN_THOUSAND",   "万"),
    ("V_U_YEAR",           "年"),
    ("V_U_MONTH",          "个月"),
    ("V_S_NOW",            "现在是"),
    ("V_U_CLOCK",          "点"),
    ("V_S_VOICE_OK",       "音色切换好了"),
]

CONDS = ["晴", "多云", "阴", "雾", "毛毛雨", "冻雨", "小雨", "中雨", "大雨", "雪", "阵雨", "雷暴", "未知"]

# 关心语池（分组名, 文案列表）—— ui.c 按这些 base/cnt 随机抽取
CARE_POOLS = [
    ("TODAY_RAIN", ["出门记得带伞，路上慢一点", "有雨，别淋湿了，注意安全", "雨伞别忘啦", "路滑慢点走"]),
    ("TODAY_SNOW", ["天冷路滑，注意保暖", "下雪了，多穿一点，走路当心", "手套戴好哦", "慢慢走别滑"]),
    ("TODAY_COLD", ["天有点冷，多穿点，注意保暖", "降温了，记得加件衣服，别着凉", "秋裤别嫌多", "保暖要紧呀"]),
    ("TODAY_HOT",  ["天气炎热，记得防晒多喝水", "高温天，注意防暑，别在太阳下晒太久", "冰饮少喝点", "别晒化了哦"]),
    ("TODAY_MILD", ["体感还挺舒服，记得多喝水", "天气不错，心情也要不错", "再忙也抬头看看天，放松一下", "开心最重要", "别摸鱼太狠", "伸个懒腰吧"]),
    ("TMR_RAIN",   ["明天记得带伞，提前做好准备", "明天有雨，出门别忘带伞", "雨伞提前放包里", "出门记得看天"]),
    ("TMR_SNOW",   ["明天有雪，注意保暖防滑", "明天要降温下雪，记得多穿点", "围巾翻出来吧", "明天穿厚点"]),
    ("TMR_DIFF",   ["早晚温差有点大，注意添衣", "温差明显，早出晚归记得带件外套", "外套随手带", "别冻着啦"]),
    ("TMR_HOT",    ["明天挺热的，注意防暑补水", "明天温度高，记得多喝水", "明天少穿点", "记得带水杯"]),
    ("TMR_OK",     ["适合安排点户外活动", "可以先规划一下明天的行程", "希望明天也是顺顺利利的一天", "冲就完事了", "明天也要开心"]),
    ("PREWORK",    ["早安，先吃个热乎的早饭", "新的一天，慢慢来，别着急", "今天也要元气满满", "起床气消一消", "早饭别省哦"]),
    ("MORNING",    ["上午好，记得多喝水", "工作再忙，也要歇一歇眼睛", "有事慢慢做，别太赶", "坐直了喝水", "眼睛歇一会儿", "别摸鱼太久"]),
    ("LUNCH",      ["午休啦，记得好好吃饭", "吃完饭眯一会儿，下午更有精神", "放松一下，给自己充充电", "少吃点外卖", "午睡别过头", "细嚼慢咽哦"]),
    ("AFTERNOON",  ["再坚持一下，胜利在望", "下午容易犯困，起来活动活动", "喝口热水，别太累了", "别偷偷打盹", "摸鱼要有度", "起来走两步"]),
    ("AFTERWORK",  ["辛苦啦，下班记得好好放松", "路上注意安全，回家吃饭", "今天也很棒，奖励自己一下吧", "下班别加班", "干饭要积极", "今晚早点睡"]),
    ("REST",       ["今天休息，好好放松", "休息日，睡到自然醒就是正义", "今天不上班，陪陪家人，做点喜欢的事", "休息日愉快，给自己充充电", "多睡十分钟", "出门溜达溜达", "别想工作啦"]),
    ("RETIRE",     ["胜利就在前方，继续加油", "每一秒，都在靠近诗和远方", "再坚持一下，钓鱼看海的日子不远了", "今天的你也很棒，继续加油", "自由正在加载中，请保持好心情", "加油打工人，退休生活等着你", "退休在招手", "时间在飞呀", "再摸会儿鱼"]),
]

def build_clip_list():
    clips = []          # (name_or_None, text)
    defs = []           # header #define lines
    # 1) 自然数 0..99
    for n in range(100):
        clips.append((f"V_N{n:02d}", cn_num(n)))
    # 1b) 带前导“一”的 10..19（用于“一百一十五 / 八千零一十五”这类高位之后的读法）
    for n in range(10, 20):
        clips.append((f"V_T{n:02d}", "一" + cn_num(n)))
    # 2) 结构短语/单位
    for name, txt in STRUCT:
        clips.append((name, txt))
    # 3) 天气现象
    cond_base = len(clips)
    for c in CONDS:
        clips.append((None, c))
    # 4) 关心语池
    ranges = []
    for pname, lst in CARE_POOLS:
        base = len(clips)
        for s in lst:
            clips.append((None, s))
        ranges.append((pname, base, len(lst)))
    extra = [f"#define V_COND_BASE {cond_base}",
             f"#define V_COND_CNT {len(CONDS)}"]
    for pname, base, cnt in ranges:
        extra.append(f"#define V_CARE_{pname}_BASE {base}")
        extra.append(f"#define V_CARE_{pname}_CNT {cnt}")
    return clips, extra

def fetch(text):
    key = hashlib.md5(f"{SPD}|{text}".encode("utf-8")).hexdigest()
    fp = os.path.join(CACHE, key + ".mp3")
    if os.path.exists(fp) and os.path.getsize(fp) > 1000:
        return open(fp, "rb").read()
    url = "/gettts?lan=zh&text=" + urllib.parse.quote(text) + f"&spd={SPD}&source=web"
    last = None
    for attempt in range(10):
        try:
            ctx = ssl.create_default_context()
            c = http.client.HTTPSConnection("fanyi.baidu.com", 443, timeout=10, context=ctx)
            c.request("GET", url, headers={"User-Agent": UA})
            r = c.getresponse()
            body = r.read()
            c.close()
            if r.status == 200 and len(body) > 500 and (body[:3] == b"ID3" or (body[0] == 0xFF and (body[1] & 0xE0) == 0xE0)):
                open(fp, "wb").write(body)
                return body
            last = f"status={r.status} len={len(body)}"
        except Exception as e:
            last = repr(e)
        time.sleep(0.7 * (attempt + 1))
    raise RuntimeError(f"tts fetch failed for {text!r}: {last}")

def trim_clip(text):
    """返回裁掉首尾静音后的 MP3；裁失败/过短则回退原始片段。结果缓存到 voice_cache/trim/。"""
    key = hashlib.md5(f"{SPD}|{text}".encode("utf-8")).hexdigest()
    src = os.path.join(CACHE, key + ".mp3")
    tkey = hashlib.md5(f"{TRIM_VER}|{SPD}|{text}".encode("utf-8")).hexdigest()
    dst = os.path.join(TRIM, tkey + ".mp3")
    if os.path.exists(dst) and os.path.getsize(dst) > 300:
        return open(dst, "rb").read()
    raw = open(src, "rb").read()
    if not FFMPEG or not os.path.exists(FFMPEG):
        return raw
    cmd = [FFMPEG, "-y", "-hide_banner", "-loglevel", "error", "-i", src, "-af", TRIM_AF,
           "-ar", "16000", "-ac", "1", "-c:a", "libmp3lame", "-b:a", "64k",
           "-write_xing", "0", "-id3v2_version", "0", dst]
    try:
        subprocess.run(cmd, check=True, timeout=30)
        if os.path.getsize(dst) > 300:
            return open(dst, "rb").read()
    except Exception as e:
        print(f"  trim failed for {text!r}: {e}")
    return raw

def c_escape(s):
    return s.replace("\\", "\\\\").replace('"', '\\"')

def main():
    clips, extra = build_clip_list()
    texts = [t for _, t in clips]
    # 去重下载
    uniq = sorted(set(texts))
    print(f"clips={len(clips)} unique={len(uniq)}")
    data = {}
    with ThreadPoolExecutor(max_workers=4) as ex:
        futs = {ex.submit(fetch, t): t for t in uniq}
        done = 0
        for f in futs:
            t = futs[f]
            f.result()
            done += 1
            if done % 30 == 0:
                print(f"  fetched {done}/{len(uniq)}")
    # 裁首尾静音（并发）
    with ThreadPoolExecutor(max_workers=4) as ex:
        futs = {ex.submit(trim_clip, t): t for t in uniq}
        done = 0
        for f in futs:
            t = futs[f]
            data[t] = f.result()
            done += 1
            if done % 30 == 0:
                print(f"  trimmed {done}/{len(uniq)}")
    # 打包
    n = len(clips)
    hdr_size = 12 + 8 * n
    blob = bytearray()
    blob += b"VOC1" + struct.pack("<II", n, 0)
    off = hdr_size
    idx = []
    maxlen = 0
    for _, t in clips:
        b = data[t]
        idx.append((off, len(b)))
        off += len(b)
        maxlen = max(maxlen, len(b))
    for o, l in idx:
        blob += struct.pack("<II", o, l)
    for _, t in clips:
        blob += data[t]
    with open(os.path.join(GEN, "voice.bin"), "wb") as f:
        f.write(blob)
    # 头文件
    h = ["// 自动生成，请勿手改。tools/voice_gen.py —— 离线语音片段表",
         "#pragma once", "#include <stdint.h>", "",
         f"#define V_CLIP_COUNT {n}",
         f"#define V_MAX_CLIP_BYTES {maxlen}", "",
         "// 片段 id（枚举值即索引）"]
    for i, (name, _) in enumerate(clips):
        if name:
            h.append(f"#define {name} {i}")
    h += ["", "// 分组范围"] + extra
    h += ["", "extern const char *const g_voice_text[V_CLIP_COUNT];", ""]
    with open(os.path.join(GEN, "voice_defs.h"), "w", encoding="utf-8") as f:
        f.write("\n".join(h))
    c = ["// 自动生成，请勿手改。tools/voice_gen.py", '#include "voice_defs.h"', "",
         "const char *const g_voice_text[V_CLIP_COUNT] = {"]
    for _, t in clips:
        c.append(f'    "{c_escape(t)}",')
    c += ["};", ""]
    with open(os.path.join(GEN, "voice_defs.c"), "w", encoding="utf-8") as f:
        f.write("\n".join(c))
    print(f"voice.bin {len(blob)} bytes ({len(blob)/1024:.0f} KB), max clip {maxlen} B, clips {n}")

if __name__ == "__main__":
    main()