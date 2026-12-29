# -*- coding: utf-8 -*-
"""一次连接内抓：主屏 + 四种外观组合的 WiFi 配置屏（两主题 x 两版式）。

用法: python tools/fb_wifi.py <COM4> <输出目录> [启动等待秒]
"""
import os, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import serial
from fb_dump_decode import decode


def read_dump(ser, wait_s=40.0):
    buf = bytearray()
    t0 = time.time()
    while time.time() - t0 < wait_s:
        d = ser.read(4096)
        if d:
            buf += d
        if buf.find(b"FBDUMP_END") > 0:
            break
    return buf.decode("ascii", "ignore")


def main():
    port = sys.argv[1] if len(sys.argv) > 1 else "COM4"
    outdir = sys.argv[2] if len(sys.argv) > 2 else "tools/design_preview/final"
    boot_wait = float(sys.argv[3]) if len(sys.argv) > 3 else 16.0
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

    # (命令, 等待秒, 文件名)；d 触发回读，前置命令负责切状态
    steps = [
        ("d", 0.0, "k0_main"),
        ("w", 1.5, "k1_wifi"),
        ("e", 1.5, "k2_wifi_othertheme"),
        ("l", 1.5, "k3_wifi_otherland"),
        ("e", 1.5, "k4_wifi_both"),
    ]
    for cmd, wait, tag in steps:
        ser.reset_input_buffer()
        ser.write(cmd.encode())
        ser.flush()
        time.sleep(wait)
        if cmd != "d":
            ser.reset_input_buffer()
            ser.write(b"d")
            ser.flush()
        raw = read_dump(ser)
        try:
            img, w, h = decode(raw)
        except Exception as e:
            print("%s 失败: %s" % (tag, e))
            continue
        out = os.path.join(outdir, "%s.png" % tag)
        img.save(out)
        img.resize((w * 2, h * 2)).save(out.replace(".png", "_2x.png"))
        print("%s -> %s %dx%d" % (tag, out, w, h))
        time.sleep(0.6)
    ser.close()


if __name__ == "__main__":
    main()
