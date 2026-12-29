# -*- coding: utf-8 -*-
"""一次串口连接内连续回读多张屏：避免反复开关串口触发开发板复位，
保证“切主题/切版式”这类依赖会话状态的命令不会因为重启而丢失。

用法:
    python tools/fb_multi.py <COM4> <输出目录> [等待启动秒数]
序列固定为：d(当前) → l(切横竖) → e(切主题) → l(切横竖)，覆盖 4 种外观组合。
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
    outdir = sys.argv[2] if len(sys.argv) > 2 else "tools/design_preview/v7"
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
    time.sleep(boot_wait)          # 端口打开会复位板子，等它启动 + WiFi/NTP/天气
    ser.reset_input_buffer()

    steps = [("d", "s1"), ("l", "s2"), ("e", "s3"), ("l", "s4")]
    for cmd, tag in steps:
        ser.reset_input_buffer()
        ser.write(cmd.encode())
        ser.flush()
        raw = read_dump(ser)
        try:
            img, w, h = decode(raw)
        except Exception as e:
            print("%s(%s) 失败: %s" % (tag, cmd, e))
            continue
        out = os.path.join(outdir, "%s.png" % tag)
        img.save(out)
        img.resize((w * 2, h * 2)).save(out.replace(".png", "_2x.png"))
        print("%s cmd=%s -> %s %dx%d" % (tag, cmd, out, w, h))
        time.sleep(0.8)
    ser.close()


if __name__ == "__main__":
    main()
