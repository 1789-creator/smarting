# -*- coding: utf-8 -*-
"""Generate 16x16 bitmap fonts (GB2312 + ASCII) for the STM32 LCD project."""
import os
from PIL import Image, ImageDraw, ImageFont

FONT_PATH = r"C:\Windows\Fonts\simsun.ttc"
OUT_DIR = r"C:\DY\acc\Demo_Code\User\bsp"
os.makedirs(OUT_DIR, exist_ok=True)

font = ImageFont.truetype(FONT_PATH, 16)


def render_cell(ch, shift_x=0):
    img = Image.new("L", (16, 16), 255)
    d = ImageDraw.Draw(img)
    d.text((shift_x, 0), ch, font=font, fill=0)
    px = img.load()
    out = []
    for y in range(16):
        b0 = 0
        b1 = 0
        for x in range(16):
            if px[x, y] < 128:
                if x < 8:
                    b0 |= (1 << (7 - x))
                else:
                    b1 |= (1 << (15 - x))
        out.append(b0)
        out.append(b1)
    return bytes(out)


# ---------------- ASCII 16x16 (advance 10) ----------------
ascii_chars = list(range(0x20, 0x7F))
ascii_bmps = []
max_right = 0
for code in ascii_chars:
    ch = chr(code)
    bb = font.getbbox(ch)
    shift = 1 - min(0, bb[0])
    max_right = max(max_right, bb[2] + shift - 1)
    ascii_bmps.append(render_cell(ch, shift))
print("ASCII max right column:", max_right)

with open(os.path.join(OUT_DIR, "font_ascii_16x16.h"), "w", encoding="utf-8") as f:
    f.write("""/* ASCII 16x16 点阵字体（由脚本从宋体 16px 生成，每字 32 字节，行优先，每行 2 字节 MSB 在左） */
#ifndef __FONT_ASCII_16X16_H
#define __FONT_ASCII_16X16_H

#include <stdint.h>

#define FONT_ASCII_FIRST   0x20
#define FONT_ASCII_COUNT   95
#define FONT_ASCII_W       16
#define FONT_ASCII_H       16
#define FONT_ASCII_ADVANCE 10

extern const uint8_t g_ascii_16x16[FONT_ASCII_COUNT * 32];

#endif
""")

with open(os.path.join(OUT_DIR, "font_ascii_16x16.c"), "w", encoding="utf-8") as f:
    f.write('#include "font_ascii_16x16.h"\n\n')
    f.write("const uint8_t g_ascii_16x16[FONT_ASCII_COUNT * 32] = {\n")
    for bmp in ascii_bmps:
        for i in range(0, 32, 16):
            f.write("    " + ", ".join("0x%02X" % b for b in bmp[i:i + 16]) + ",\n")
    f.write("};\n")

# ---------------- GB2312(全部字符) 16x16 ----------------
chars = {}
gb_map = [0xFFFF] * (87 * 94)
for hi in range(0xA1, 0xF8):
    for lo in range(0xA1, 0xFF):
        raw = bytes([hi, lo])
        try:
            s = raw.decode("gb2312")
        except Exception:
            continue
        if len(s) != 1:
            continue
        chars[ord(s)] = s
        if ord(s) <= 0xFFFF:
            gb_map[(hi - 0xA1) * 94 + (lo - 0xA1)] = ord(s)

cps = sorted(cp for cp in chars.keys() if cp <= 0xFFFF)
print("GB2312 char count:", len(cps))
bmps = [render_cell(chars[cp]) for cp in cps]

with open(os.path.join(OUT_DIR, "font_gb2312_16x16.h"), "w", encoding="utf-8") as f:
    f.write("""/* GB2312 16x16 点阵字体（7445 个字符，由脚本从宋体 16px 生成）
 * g_gb2312_cp[]  : Unicode 码点（升序）
 * g_gb2312_bmp[] : 每个字符 32 字节（16 行 × 2 字节，行优先，MSB 在左）
 */
#ifndef __FONT_GB2312_16X16_H
#define __FONT_GB2312_16X16_H

#include <stdint.h>

#define FONT_GB2312_W    16
#define FONT_GB2312_H    16
#define FONT_GB2312_COUNT %d
#define FONT_GB2312_MAP_COUNT 8178

extern const uint16_t g_gb2312_cp[FONT_GB2312_COUNT];
extern const uint8_t  g_gb2312_bmp[FONT_GB2312_COUNT * 32];
extern const uint16_t g_gb2312_to_ucs[FONT_GB2312_MAP_COUNT];

#endif
""" % len(cps))

with open(os.path.join(OUT_DIR, "font_gb2312_16x16.c"), "w", encoding="utf-8") as f:
    f.write('#include "font_gb2312_16x16.h"\n\n')
    f.write("const uint16_t g_gb2312_cp[FONT_GB2312_COUNT] = {\n")
    for i in range(0, len(cps), 16):
        f.write("    " + ", ".join("0x%04X" % cp for cp in cps[i:i + 16]) + ",\n")
    f.write("};\n\n")
    f.write("const uint8_t g_gb2312_bmp[FONT_GB2312_COUNT * 32] = {\n")
    for bmp in bmps:
        for i in range(0, 32, 16):
            f.write("    " + ", ".join("0x%02X" % b for b in bmp[i:i + 16]) + ",\n")
    f.write("};\n")
    f.write("\n/* GB2312 双字节编码 -> Unicode 码点映射表，索引 = (高字节-0xA1)*94 + (低字节-0xA1) */\n")
    f.write("const uint16_t g_gb2312_to_ucs[FONT_GB2312_MAP_COUNT] = {\n")
    for i in range(0, len(gb_map), 16):
        f.write("    " + ", ".join("0x%04X" % cp for cp in gb_map[i:i + 16]) + ",\n")
    f.write("};\n")

print("done")
