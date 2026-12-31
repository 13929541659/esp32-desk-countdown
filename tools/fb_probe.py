# -*- coding: utf-8 -*-
"""多主题播报抓帧，查左下角白框。用法: python tools/fb_probe.py COM4 <out>"""
import os, sys, time, re
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import serial
from fb_show import save


def theme_now(ser):
    ser.reset_input_buffer()
    ser.write(b"\r"); ser.flush()
    log = b""
    t0 = time.time()
    while time.time() - t0 < 8:
        d = ser.read(4096)
        if d:
            log += d
    nums = re.findall(r"theme=(\d)", log.decode("utf-8", "ignore"))
    return int(nums[-1]) if nums else 0


def goto_theme(ser, want):
    for _ in range(6):
        cur = theme_now(ser)
        if cur == want:
            return True
        ser.write(b"e"); ser.flush(); time.sleep(1.0)
    return False


def main():
    port = sys.argv[1] if len(sys.argv) > 1 else "COM4"
    outdir = sys.argv[2] if len(sys.argv) > 2 else "tools/design_preview/probe"
    os.makedirs(outdir, exist_ok=True)
    ser = serial.Serial(port, 115200, timeout=0.2)
    try:
        ser.dtr = False
        ser.rts = False
    except Exception:
        pass
    time.sleep(26)

    for name, idx in (("dusk", 0), ("dawn", 1)):
        goto_theme(ser, idx)
        time.sleep(1.5)
        for cmd, tag in ((b"p", "p"), (b"q", "q")):
            ser.reset_input_buffer()
            ser.write(cmd); ser.flush()
            time.sleep(0.45)
            save(ser, outdir, f"{name}_{tag}1")
            time.sleep(0.55)
            save(ser, outdir, f"{name}_{tag}2")
            time.sleep(7.5)
            save(ser, outdir, f"{name}_{tag}after")
    goto_theme(ser, 0)
    ser.close()
    print("done")


if __name__ == "__main__":
    main()
