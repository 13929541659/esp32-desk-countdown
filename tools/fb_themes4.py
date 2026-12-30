# -*- coding: utf-8 -*-
"""抓四主题主屏：DUSK竖/横、DAWN竖/横（+ 一次 WiFi 屏）。

用法: python tools/fb_themes4.py <COM4> <输出目录> [启动等待秒]
主题顺序：DUSK(默认) -> e -> DAWN -> e -> NEON -> e -> NEUMO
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


def main():
    port = sys.argv[1] if len(sys.argv) > 1 else "COM4"
    outdir = sys.argv[2] if len(sys.argv) > 2 else "tools/design_preview/themes4"
    boot_wait = float(sys.argv[3]) if len(sys.argv) > 3 else 18.0
    os.makedirs(outdir, exist_ok=True)

    ser = None
    for _ in range(30):
        try:
            ser = serial.Serial(port, 115200, timeout=0.2)
            break
        except Exception:
            time.sleep(0.5)
    if ser is None:
        raise SystemExit("串口打开失败: %s" % port)
    try:
        ser.dtr = False
        ser.rts = False
    except Exception:
        pass
    time.sleep(boot_wait)
    ser.reset_input_buffer()

    steps = [
        (None, 0.0, "t1_dusk_port"),     # 默认 DUSK 竖
        ("l", 1.4, "t2_dusk_land"),
        ("e", 1.4, "t3_dawn_land"),
        ("l", 1.4, "t4_dawn_port"),
        ("e", 1.4, "t5_neon_port"),
        ("e", 1.4, "t6_neumo_port"),
        ("w", 1.6, "t7_wifi"),
    ]
    for pre, wait, tag in steps:
        if pre:
            ser.reset_input_buffer()
            ser.write(pre.encode())
            ser.flush()
            time.sleep(wait)
        ser.reset_input_buffer()
        try:
            img, w, h = grab(ser)
        except Exception as e:
            print("%s 失败: %s" % (tag, e))
            continue
        out = os.path.join(outdir, "%s.png" % tag)
        img.save(out)
        img.resize((w * 2, h * 2), 0).save(out.replace(".png", "_2x.png"))
        print("%s -> %dx%d" % (tag, w, h))
        time.sleep(0.4)
    # 回到默认主题竖版
    ser.write(b"e")
    ser.flush()
    time.sleep(0.6)
    ser.close()


if __name__ == "__main__":
    main()
