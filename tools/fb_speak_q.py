# -*- coding: utf-8 -*-
"""抓"点左下角块"播报时的帧，查左侧下方白框。用法: python tools/fb_speak_q.py COM4 <out> [land]"""
import os, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import serial
from fb_show import save


def main():
    port = sys.argv[1] if len(sys.argv) > 1 else "COM4"
    outdir = sys.argv[2] if len(sys.argv) > 2 else "tools/design_preview/speak_q"
    land = len(sys.argv) > 3 and sys.argv[3] == "land"
    os.makedirs(outdir, exist_ok=True)
    ser = serial.Serial(port, 115200, timeout=0.2)
    try:
        ser.dtr = False
        ser.rts = False
    except Exception:
        pass
    time.sleep(28)
    if land:
        ser.write(b"l"); ser.flush(); time.sleep(2.0)
    ser.reset_input_buffer()
    ser.write(b"q"); ser.flush()          # 模拟点左下角块
    time.sleep(0.5)
    save(ser, outdir, "q1")
    time.sleep(0.6)
    save(ser, outdir, "q2")
    time.sleep(8.0)
    save(ser, outdir, "after")
    if land:
        ser.write(b"l"); ser.flush(); time.sleep(1.2)
    ser.close()
    print("done")


if __name__ == "__main__":
    main()
