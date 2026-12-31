# -*- coding: utf-8 -*-
"""验证左下角高亮不再擦字。用法: python tools/fb_check_fix.py COM4 <out>"""
import os, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import serial
from fb_show import save


def main():
    port = sys.argv[1] if len(sys.argv) > 1 else "COM4"
    outdir = sys.argv[2] if len(sys.argv) > 2 else "tools/design_preview/fix_bl"
    os.makedirs(outdir, exist_ok=True)
    ser = serial.Serial(port, 115200, timeout=0.2)
    try:
        ser.dtr = False
        ser.rts = False
    except Exception:
        pass
    time.sleep(26)
    # 竖版：点左下今日卡
    ser.reset_input_buffer()
    ser.write(b"q"); ser.flush()
    time.sleep(0.5)
    save(ser, outdir, "port_q1")
    time.sleep(0.5)
    save(ser, outdir, "port_q2")
    time.sleep(6.5)
    save(ser, outdir, "port_after")
    # 横版：点左下退休天
    ser.write(b"l"); ser.flush(); time.sleep(2.0)
    ser.reset_input_buffer()
    ser.write(b"q"); ser.flush()
    time.sleep(0.5)
    save(ser, outdir, "land_q1")
    time.sleep(0.5)
    save(ser, outdir, "land_q2")
    time.sleep(6.5)
    save(ser, outdir, "land_after")
    ser.close()
    print("done")


if __name__ == "__main__":
    main()
