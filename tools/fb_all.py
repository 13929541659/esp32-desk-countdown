# -*- coding: utf-8 -*-
"""一次连接抓全部外观：4 主屏（双主题 x 双版式）+ 4 WiFi 屏。

用法: python tools/fb_all.py <COM4> <输出目录> [启动等待秒]
"""
import os, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import serial
from fb_dump_decode import decode


def read_dump(ser, wait_s=40.0):
    # 一次性大块读取，不能加 sleep：115200 下 12KB/s，读慢了 UART 缓冲溢出会丢字节
    buf = bytearray()
    t0 = time.time()
    while time.time() - t0 < wait_s:
        d = ser.read(8192)
        if d:
            buf += d
        if buf.find(b"FBDUMP_END") > 0:
            break
    return buf.decode("ascii", "ignore")


def grab(ser, tries=2):
    """发 d 抓一帧，长度不足则重试（115200 长帧偶发丢字节）"""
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
    outdir = sys.argv[2] if len(sys.argv) > 2 else "tools/design_preview/final"
    boot_wait = float(sys.argv[3]) if len(sys.argv) > 3 else 25.0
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

    # (切换命令 None=不切, 等待, 文件名)
    steps = [
        (None, 0.0, "a1_main"),
        ("l", 1.2, "a2_main"),
        ("e", 1.2, "a3_main"),
        ("l", 1.2, "a4_main"),
        ("w", 1.5, "a5_wifi"),
        ("e", 1.5, "a6_wifi"),
        ("l", 1.5, "a7_wifi"),
        ("e", 1.5, "a8_wifi"),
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
        time.sleep(0.5)
    ser.close()


if __name__ == "__main__":
    main()
