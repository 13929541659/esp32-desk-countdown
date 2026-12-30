# -*- coding: utf-8 -*-
"""抓霓虹主题竖/横两版静态帧，用来核对分段进度条与卡片底边的间距。
用法: python tools/fb_neon2.py COM4 <outdir>"""
import os, sys, time, re
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import serial
from fb_show import save


def main():
    port = sys.argv[1] if len(sys.argv) > 1 else "COM4"
    outdir = sys.argv[2] if len(sys.argv) > 2 else "tools/design_preview/neon_fix"
    os.makedirs(outdir, exist_ok=True)

    ser = serial.Serial(port, 115200, timeout=0.2)
    try:
        ser.dtr = False
        ser.rts = False
    except Exception:
        pass
    time.sleep(30)

    # 读日志里的 theme=，切到霓虹（2）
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
    time.sleep(1.2)
    save(ser, outdir, "neon_port")          # 竖版

    ser.write(b"l"); ser.flush(); time.sleep(2.0)
    save(ser, outdir, "neon_land")          # 横版

    # 还原：切回竖版、主题回 DUSK
    ser.write(b"l"); ser.flush(); time.sleep(1.2)
    ser.write(b"ee"); ser.flush(); time.sleep(1.2)
    ser.close()
    print("done")


if __name__ == "__main__":
    main()
