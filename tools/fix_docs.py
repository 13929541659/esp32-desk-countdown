# -*- coding: utf-8 -*-
import io, os
B = r"C:\Users\Admin\WorkBuddy\countdown-esp32\esp32"
files = [os.path.join(B, "docs", "MARKETING.md"), os.path.join(B, "docs", "DEVELOPMENT.md"),
         os.path.join(B, "README.md"), os.path.join(B, "README.en.md")]
rep = [
    ("谢 / 欧阳 / Xie / 冼", "某 / 欧阳 / Ming / 冼"),
    ("谢 / 欧阳 / Xie", "某 / 欧阳 / Ming"),
    ("改回“谢”", "改回“某”"),
    ('改回"谢"', '改回"某"'),
    ("尊贵的谢先生", "尊贵的某先生"),
    ("谢先生", "某先生"),
    ("2049·01·02", "2053·08·20"),
    ("2049-01-02", "2053-08-20"),
    ("1986-01-02", "1994-03-15"),
    ("192966.01", "233544.28"),
    ("8040.25", "9731.01"),
    ("8039", "9731"),
    ("22.01", "26.64"),
    ("南沙", "江南"),
    ("101280112", "101010100"),
    ("206 / opacity", "Home-5G / Office-5G"),
]
for p in files:
    if not os.path.exists(p):
        print("skip", p); continue
    s = io.open(p, encoding="utf-8").read()
    o = s
    for a, b in rep:
        s = s.replace(a, b)
    if s != o:
        io.open(p, "w", encoding="utf-8", newline="").write(s)
        print("patched", os.path.basename(p))
    else:
        print("unchanged", os.path.basename(p))
