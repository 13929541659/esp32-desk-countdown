# -*- coding: utf-8 -*-
"""一次性验证：四主题 × 横竖，点左下块（今日卡 / 退休天格）的播报高亮。
用法: python tools/fb_verify_bl.py COM4 <out>"""
import os, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import serial
from fb_show import save
from fb_probe import goto_theme


def shot(ser, outdir, name):
    ser.reset_input_buffer()
    ser.write(b"q"); ser.flush()
    time.sleep(0.5)
    save(ser, outdir, name + "1")
    time.sleep(0.55)
    save(ser, outdir, name + "2")
    time.sleep(6.0)
    save(ser, outdir, name + "after")


def main():
    port = sys.argv[1] if len(sys.argv) > 1 else "COM4"
    outdir = sys.argv[2] if len(sys.argv) > 2 else "tools/design_preview/verify_bl"
    os.makedirs(outdir, exist_ok=True)
    ser = serial.Serial(port, 115200, timeout=0.2)
    try:
        ser.dtr = False
        ser.rts = False
    except Exception:
        pass
    time.sleep(26)
    for th, tname in ((0, "dusk"), (3, "neumo")):
        goto_theme(ser, th)
        time.sleep(1.2)
        shot(ser, outdir, f"{tname}_port")
        ser.write(b"l"); ser.flush(); time.sleep(1.8)
        shot(ser, outdir, f"{tname}_land")
        ser.write(b"l"); ser.flush(); time.sleep(1.5)
    goto_theme(ser, 0)
    ser.close()
    print("done")


if __name__ == "__main__":
    main()
