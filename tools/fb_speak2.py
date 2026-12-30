# -*- coding: utf-8 -*-
"""验证横版与老主题的播报光斑。用法: python tools/fb_speak2.py <COM4> <out> [land|neon]"""
import os, sys, time, re
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import serial
from fb_show import save


def main():
    port = sys.argv[1] if len(sys.argv) > 1 else "COM4"
    outdir = sys.argv[2] if len(sys.argv) > 2 else "tools/design_preview/speak_land"
    mode = sys.argv[3] if len(sys.argv) > 3 else "land"
    os.makedirs(outdir, exist_ok=True)
    ser = serial.Serial(port, 115200, timeout=0.2)
    try:
        ser.dtr = False
        ser.rts = False
    except Exception:
        pass
    time.sleep(30)

    if mode == "land":
        ser.write(b"l"); ser.flush(); time.sleep(2.0)      # 切横版
    elif mode == "neon":
        ser.reset_input_buffer()
        ser.write(b"\r"); ser.flush()
        log = b""
        t0 = time.time()
        while time.time() - t0 < 10:
            d = ser.read(4096)
            if d:
                log += d
        nums = re.findall(r"theme=(\d)", log.decode("utf-8", "ignore"))
        cur = int(nums[-1]) if nums else 0
        need = (2 - cur) % 4
        for _ in range(need):
            ser.write(b"e"); ser.flush(); time.sleep(0.9)
        time.sleep(1.5)

    ser.reset_input_buffer()
    ser.write(b"p"); ser.flush()
    time.sleep(0.4)
    save(ser, outdir, "s1")
    time.sleep(0.5)
    save(ser, outdir, "s2")
    time.sleep(8.0)
    save(ser, outdir, "after")

    # 还原：横版切回竖版 / 主题回到 DUSK
    if mode == "land":
        ser.write(b"l"); ser.flush(); time.sleep(1.2)
    elif mode == "neon":
        ser.write(b"ee"); ser.flush(); time.sleep(1.2)
    ser.close()
    print("done")


if __name__ == "__main__":
    main()
