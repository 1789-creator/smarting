# -*- coding: utf-8 -*-
"""Generate minimal 16x16 bitmap fonts containing only glyphs shown on the LCD.

The firmware displays the strings below plus numbers/punctuation produced by
sprintf at runtime.  If UI text or personal info changes, update UI_TEXT and
run this script again.  Unused glyphs are never stored, keeping the HEX small.
"""
import os
from PIL import Image, ImageDraw, ImageFont

FONT_PATH = r"C:\Windows\Fonts\simsun.ttc"
OUT_DIR = r"C:\DY\acc\Demo_Code\User\bsp"
os.makedirs(OUT_DIR, exist_ok=True)

font = ImageFont.truetype(FONT_PATH, 16)

# 第一屏标题/标签 + 第二屏标题/标签 + 当前个人信息 + 温度单位
UI_TEXT = (
    "DHT11 温湿度监测"
    "温度：" "湿度：" "时间：" "日期：" "步数："
    "学生信息" "姓名：" "班级：" "学号："
    "张冉" "24应用物理2班" "249051191072" "℃"
)
# sprintf 动态输出的字符：数字、小数点、负号、百分号、冒号、步数占位符、缺字占位符、空格
DYNAMIC_CHARS = "0123456789.-:%? "

ALL_TEXT = UI_TEXT + DYNAMIC_CHARS
ascii_chars = sorted({ord(ch) for ch in ALL_TEXT if ord(ch) < 128})
cps = sorted({ord(ch) for ch in ALL_TEXT if ord(ch) >= 128})
print("ASCII glyph count:", len(ascii_chars), "".join(chr(c) for c in ascii_chars))
print("Chinese glyph count:", len(cps), "".join(chr(c) for c in cps))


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


# ---------------- ASCII 16x16 subset (advance 10) ----------------
ascii_bmps = []
for code in ascii_chars:
    ch = chr(code)
    bb = font.getbbox(ch)
    shift = 1 - min(0, bb[0])
    ascii_bmps.append(render_cell(ch, shift))

with open(os.path.join(OUT_DIR, "font_ascii_16x16.h"), "w", encoding="utf-8") as f:
    f.write("""/* ASCII 16x16 必要字符子集（由 gen_font.py 从宋体 16px 生成）
 * g_ascii_chars[] 升序存放 ASCII 码，g_ascii_16x16[] 按相同顺序每字 32 字节。
 */
#ifndef __FONT_ASCII_16X16_H
#define __FONT_ASCII_16X16_H

#include <stdint.h>

#define FONT_ASCII_COUNT   %d
#define FONT_ASCII_W       16
#define FONT_ASCII_H       16
#define FONT_ASCII_ADVANCE 10

extern const uint8_t g_ascii_chars[FONT_ASCII_COUNT];
extern const uint8_t g_ascii_16x16[FONT_ASCII_COUNT * 32];

#endif
""" % len(ascii_chars))

with open(os.path.join(OUT_DIR, "font_ascii_16x16.c"), "w", encoding="utf-8") as f:
    f.write('#include "font_ascii_16x16.h"\n\n')
    f.write("const uint8_t g_ascii_chars[FONT_ASCII_COUNT] = {\n    ")
    f.write(", ".join("0x%02X" % c for c in ascii_chars))
    f.write("\n};\n\n")
    f.write("const uint8_t g_ascii_16x16[FONT_ASCII_COUNT * 32] = {\n")
    for bmp in ascii_bmps:
        for i in range(0, 32, 16):
            f.write("    " + ", ".join("0x%02X" % b for b in bmp[i:i + 16]) + ",\n")
    f.write("};\n")

# ---------------- GB2312 必要汉字子集 16x16 ----------------
gb_codes = []
bmps = []
for cp in cps:
    ch = chr(cp)
    gb = ch.encode("gb2312")
    assert len(gb) == 2
    gb_codes.append((gb[0] << 8) | gb[1])
    bmps.append(render_cell(ch))

with open(os.path.join(OUT_DIR, "font_gb2312_16x16.h"), "w", encoding="utf-8") as f:
    f.write("""/* GB2312 汉字必要字符子集（%d 个字符，由 gen_font.py 从宋体 16px 生成）
 * g_gb2312_cp[]  : Unicode 码点（升序）
 * g_gb2312_gb[]  : 对应的 GB2312 双字节码（与 cp 同下标）
 * g_gb2312_bmp[] : 每个字符 32 字节（16 行 × 2 字节，行优先，MSB 在左）
 */
#ifndef __FONT_GB2312_16X16_H
#define __FONT_GB2312_16X16_H

#include <stdint.h>

#define FONT_GB2312_W    16
#define FONT_GB2312_H    16
#define FONT_GB2312_COUNT %d

extern const uint16_t g_gb2312_cp[FONT_GB2312_COUNT];
extern const uint16_t g_gb2312_gb[FONT_GB2312_COUNT];
extern const uint8_t  g_gb2312_bmp[FONT_GB2312_COUNT * 32];

#endif
""" % (len(cps), len(cps)))

with open(os.path.join(OUT_DIR, "font_gb2312_16x16.c"), "w", encoding="utf-8") as f:
    f.write('#include "font_gb2312_16x16.h"\n\n')
    f.write("const uint16_t g_gb2312_cp[FONT_GB2312_COUNT] = {\n")
    for i in range(0, len(cps), 16):
        f.write("    " + ", ".join("0x%04X" % cp for cp in cps[i:i + 16]) + ",\n")
    f.write("};\n\n")
    f.write("const uint16_t g_gb2312_gb[FONT_GB2312_COUNT] = {\n")
    for i in range(0, len(gb_codes), 16):
        f.write("    " + ", ".join("0x%04X" % g for g in gb_codes[i:i + 16]) + ",\n")
    f.write("};\n\n")
    f.write("const uint8_t g_gb2312_bmp[FONT_GB2312_COUNT * 32] = {\n")
    for bmp in bmps:
        for i in range(0, 32, 16):
            f.write("    " + ", ".join("0x%02X" % b for b in bmp[i:i + 16]) + ",\n")
    f.write("};\n")

print("font data bytes: ASCII %d, Chinese %d" %
      (len(ascii_chars) * 33, len(cps) * 36))
print("done")
