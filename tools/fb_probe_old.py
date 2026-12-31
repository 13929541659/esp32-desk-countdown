# -*- coding: utf-8 -*-
"""老主题（霓虹/拟态）播报抓帧。用法: python tools/fb_probe_old.py COM4 <out> [port|land]"""
import os, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import serial
from fb_show import save
from fb_probe import goto_theme


def main():
    port = sys.argv[1] if len(sys.argv) > 1 else "COM4"
    outdir = sys.argv[2] if len(sys.argv) > 2 else "tools/design_preview/probe_old"
    land = len(sys.argv) > 3 and sys.argv[3] == "land"
    os.makedirs(outdir, exist_ok=True)
    ser = serial.Serial(port, 115200, timeout=0.2)
    try:
        ser.dtr = False
        ser.rts = False
    except Exception:
        pass
    time.sleep(26)
    if land:
        ser.write(b"l"); ser.flush(); time.sleep(2.0)
    for name, idx in (("neon", 2), ("neumo", 3)):
        goto_theme(ser, idx)
        time.sleep(1.5)
        for cmd, tag in ((b"p", "p"), (b"q", "q")):
            ser.reset_input_buffer()
            ser.write(cmd); ser.flush()
            time.sleep(0.45)
            save(ser, outdir, f"{name}_{tag}1")
            time.sleep(0.55)
            save(ser, outdir, f"{name}_{tag}2")
            time.sleep(7.0)
            save(ser, outdir, f"{name}_{tag}after")
    goto_theme(ser, 0)
    if land:
        ser.write(b"l"); ser.flush(); time.sleep(1.2)
    ser.close()
    print("done")


if __name__ == "__main__":
    main()
