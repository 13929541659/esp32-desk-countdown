# -*- coding: utf-8 -*-
"""界面回读工具：向开发板串口发一个字符 d，固件把当前帧缓冲以 base64 回读（FBDUMP_BEGIN…FBDUMP_END），
本脚本接收、解码成 PNG 截图。用于不发截图也能核对真机画面（数值、字库、图标、布局）。

前置：固件 config.h 的 UI_FB_DUMP_ON_UART = 1（默认开启，只多一个阻塞等输入的 1 号优先级任务）。

用法:
    python tools/fb_dump_decode.py [COM4] [输出png] [命令]
        COM4     ：串口（USB Serial/JTAG）
        输出png  ：默认 tools/design_preview/fb_shot.png
        命令     ：d=当前屏（默认） w=切 WiFi 屏 m=回主屏
"""
import os, sys, time, base64

import serial
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
B64CHARS = set("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/=")
W, H = 240, 320


def grab(port, cmd=b"d", wait_s=45.0):
    ser = None
    for _ in range(30):
        try:
            ser = serial.Serial(port, 115200, timeout=0.2)
            break
        except Exception:
            time.sleep(0.5)
    if ser is None:
        raise RuntimeError("串口打开失败: %s" % port)
    # 关键：不要让 DTR/RTS 触发 ESP32-S3 的 USB-Serial-JTAG 复位，否则每次抓图都会重启板子
    try:
        ser.dtr = False
        ser.rts = False
    except Exception:
        pass
    time.sleep(0.6)
    # 若本次打开端口仍触发了板子复位，等它启动完（WiFi+NTP+天气约 8s）再抓图，避免抓到“天气暂不可用”
    import os
    if os.environ.get("FBDUMP_BOOT_WAIT"):
        time.sleep(float(os.environ["FBDUMP_BOOT_WAIT"]))
    ser.reset_input_buffer()
    ser.write(cmd)
    ser.flush()
    buf = bytearray()
    t0 = time.time()
    while time.time() - t0 < wait_s:
        d = ser.read(4096)
        if d:
            buf += d
        if buf.find(b"FBDUMP_END") > 0:
            break
    ser.close()
    return buf.decode("ascii", "ignore")


def decode(raw):
    i = raw.find("FBDUMP_BEGIN")
    j = raw.find("FBDUMP_END")
    if i < 0 or j < 0:
        raise RuntimeError("没收到 FBDUMP 标记（固件是否开启了 UI_FB_DUMP_ON_UART？）")
    # 头部带画布尺寸：FBDUMP_BEGIN <W> <H>（竖版 240x320 / 横版 320x240）
    head = raw[i:].split("\n", 1)[0].split()
    w, h = (int(head[1]), int(head[2])) if len(head) >= 3 else (W, H)
    lines = [l.strip() for l in raw[i:j].split("\n")
             if l.strip() and all(c in B64CHARS for c in l.strip())]
    b64 = "".join(lines)
    data = base64.b64decode(b64 + "=" * ((4 - len(b64) % 4) % 4))
    need = w * h * 2
    # 串口高吞吐偶发丢 1~3 个字符，容忍尾部少量缺失（补 0）
    if len(data) < need - 8 or len(data) > need + 8:
        raise RuntimeError("数据长度异常: %d/%d" % (len(data), need))
    if len(data) < need:
        data = data + b"\x00" * (need - len(data))
    img = Image.new("RGB", (w, h))
    px = img.load()
    for y in range(h):
        for x in range(w):
            o = (y * w + x) * 2
            v = data[o] | (data[o + 1] << 8)
            px[x, y] = (((v >> 11) & 0x1F) * 255 // 31,
                        ((v >> 5) & 0x3F) * 255 // 63,
                        (v & 0x1F) * 255 // 31)
    return img, w, h


def main():
    port = sys.argv[1] if len(sys.argv) > 1 else "COM4"
    out = sys.argv[2] if len(sys.argv) > 2 else os.path.join(ROOT, "tools", "design_preview", "fb_shot.png")
    cmd = (sys.argv[3] if len(sys.argv) > 3 else "d").strip().lower()
    os.makedirs(os.path.dirname(out), exist_ok=True)
    img, w, h = decode(grab(port, cmd.encode()))
    img.save(out)
    img.resize((w * 2, h * 2), Image.NEAREST).save(out.replace(".png", "_2x.png"))
    print("saved", out, "%dx%d" % (w, h))


if __name__ == "__main__":
    main()
