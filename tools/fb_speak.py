# -*- coding: utf-8 -*-
"""验证播报高亮：发 'p' 模拟点按倒计时块，连抓播报中两帧 + 播报结束后一帧。
用法: python tools/fb_speak.py <COM4> <输出目录>
"""
import os, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import serial
from fb_show import save


def main():
    port = sys.argv[1] if len(sys.argv) > 1 else "COM4"
    outdir = sys.argv[2] if len(sys.argv) > 2 else "tools/design_preview/speak"
    os.makedirs(outdir, exist_ok=True)
    ser = serial.Serial(port, 115200, timeout=0.2)
    try:
        ser.dtr = False
        ser.rts = False
    except Exception:
        pass
    time.sleep(35)                      # 等 WiFi + 天气

    ser.reset_input_buffer()
    ser.write(b"p"); ser.flush()
    time.sleep(0.35)
    save(ser, outdir, "speak1")
    time.sleep(0.35)
    save(ser, outdir, "speak2")
    time.sleep(0.35)
    save(ser, outdir, "speak3")
    time.sleep(9.0)                     # 等语音播完
    save(ser, outdir, "speak_after")
    ser.close()
    print("done")


if __name__ == "__main__":
    main()
