# -*- coding: utf-8 -*-
"""等天气就绪后按主题顺序抓 4 张主屏：DUSK竖/DUSK横/DAWN横/DAWN竖。

用法: python tools/fb_show.py <COM4> <输出目录>
当前主题会被串口 'e' 循环到 DUSK 再开始。
"""
import os, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import serial
from fb_dump_decode import decode


def read_dump(ser, wait_s=40.0):
    buf = bytearray()
    t0 = time.time()
    while time.time() - t0 < wait_s:
        d = ser.read(8192)
        if d:
            buf += d
        if buf.find(b"FBDUMP_END") > 0:
            break
    return buf.decode("ascii", "ignore")


def grab(ser, tries=3):
    last = None
    for _ in range(tries):
        ser.reset_input_buffer()
        ser.write(b"d")
        ser.flush()
        raw = read_dump(ser)
        try:
            return decode(raw)
        except Exception as e:
            last = e
            time.sleep(0.8)
    raise last if last else RuntimeError("dump 失败")


def save(ser, outdir, tag):
    ser.reset_input_buffer()
    try:
        img, w, h = grab(ser)
    except Exception as e:
        print("%s 失败: %s" % (tag, e))
        return False
    out = os.path.join(outdir, "%s.png" % tag)
    img.save(out)
    img.resize((w * 2, h * 2), 0).save(out.replace(".png", "_2x.png"))
    print("%s -> %dx%d" % (tag, w, h))
    return True


def main():
    port = sys.argv[1] if len(sys.argv) > 1 else "COM4"
    outdir = sys.argv[2] if len(sys.argv) > 2 else "tools/design_preview/show"
    os.makedirs(outdir, exist_ok=True)
    ser = serial.Serial(port, 115200, timeout=0.2)
    try:
        ser.dtr = False
        ser.rts = False
    except Exception:
        pass
    time.sleep(40)                      # 等 WiFi + 天气

    # 读日志判断当前主题（diag 每 2s 打印 theme=N）
    ser.reset_input_buffer()
    ser.write(b"\r"); ser.flush()
    log = b""
    t0 = time.time()
    while time.time() - t0 < 12:
        d = ser.read(4096)
        if d:
            log += d
    txt = log.decode("utf-8", "ignore")
    import re
    nums = re.findall(r"theme=(\d)", txt)
    cur = int(nums[-1]) if nums else 0
    need = (0 - cur) % 4
    print("当前 theme=%d，切 %d 次到 DUSK" % (cur, need))
    for _ in range(need):
        ser.write(b"e"); ser.flush(); time.sleep(0.9)

    save(ser, outdir, "new1_dusk_port")
    ser.write(b"l"); ser.flush(); time.sleep(1.6)
    save(ser, outdir, "new2_dusk_land")
    ser.write(b"e"); ser.flush(); time.sleep(1.6)
    save(ser, outdir, "new3_dawn_land")
    ser.write(b"l"); ser.flush(); time.sleep(1.6)
    save(ser, outdir, "new4_dawn_port")
    # 收尾：DAWN→NEON→NEUMO→DUSK，再切回竖版
    ser.write(b"ee"); ser.flush(); time.sleep(1.2)
    ser.write(b"l"); ser.flush(); time.sleep(1.0)
    ser.close()


if __name__ == "__main__":
    main()
