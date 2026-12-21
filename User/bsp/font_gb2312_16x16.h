/* GB2312 汉字必要字符子集（28 个字符，由 gen_font.py 从宋体 16px 生成）
 * g_gb2312_cp[]  : Unicode 码点（升序）
 * g_gb2312_gb[]  : 对应的 GB2312 双字节码（与 cp 同下标）
 * g_gb2312_bmp[] : 每个字符 32 字节（16 行 × 2 字节，行优先，MSB 在左）
 */
#ifndef __FONT_GB2312_16X16_H
#define __FONT_GB2312_16X16_H

#include <stdint.h>

#define FONT_GB2312_W    16
#define FONT_GB2312_H    16
#define FONT_GB2312_COUNT 28

extern const uint16_t g_gb2312_cp[FONT_GB2312_COUNT];
extern const uint16_t g_gb2312_gb[FONT_GB2312_COUNT];
extern const uint8_t  g_gb2312_bmp[FONT_GB2312_COUNT * 32];

#endif
