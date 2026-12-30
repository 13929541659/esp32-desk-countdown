# -*- coding: utf-8 -*-
"""抓全部 8 个视图：4 套主题 × 竖版/横版。
用法: python tools/fb_all8.py <COM4> <输出目录>
结束状态回到 DUSK 竖版。
"""
import os, sys, time, re
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import serial
from fb_show import read_dump, grab, save


def main():
    port = sys.argv[1] if len(sys.argv) > 1 else "COM4"
    outdir = sys.argv[2] if len(sys.argv) > 2 else "tools/design_preview/all8"
    os.makedirs(outdir, exist_ok=True)
    ser = serial.Serial(port, 115200, timeout=0.2)
    try:
        ser.dtr = False
        ser.rts = False
    except Exception:
        pass
    time.sleep(40)                      # 等 WiFi + 天气

    ser.reset_input_buffer()
    ser.write(b"\r"); ser.flush()
    log = b""
    t0 = time.time()
    while time.time() - t0 < 12:
        d = ser.read(4096)
        if d:
            log += d
    txt = log.decode("utf-8", "ignore")
    nums = re.findall(r"theme=(\d)", txt)
    cur = int(nums[-1]) if nums else 0
    need = (0 - cur) % 4
    print("当前 theme=%d，切 %d 次到 DUSK" % (cur, need))
    for _ in range(need):
        ser.write(b"e"); ser.flush(); time.sleep(0.9)

    # 先确认方向：抓一帧看 w/h
    img, w, h = grab(ser)
    land = w > h
    print("当前方向: %s" % ("横" if land else "竖"))
    if land:
        ser.write(b"l"); ser.flush(); time.sleep(1.6)

    names = ["dusk", "dawn", "neon", "neumo"]
    for i, nm in enumerate(names):
        save(ser, outdir, "%d_%s_port" % (i + 1, nm))
        ser.write(b"l"); ser.flush(); time.sleep(1.6)
        save(ser, outdir, "%d_%s_land" % (i + 1, nm))
        ser.write(b"l"); ser.flush(); time.sleep(1.6)
        if i < 3:
            ser.write(b"e"); ser.flush(); time.sleep(1.6)
    # 收尾：回到 DUSK 竖版
    ser.write(b"eee"); ser.flush(); time.sleep(1.2)
    ser.write(b"l"); ser.flush(); time.sleep(1.0); ser.write(b"l"); ser.flush()
    ser.close()
    print("done")


if __name__ == "__main__":
    main()
