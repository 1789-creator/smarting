/* ASCII 16x16 必要字符子集（由 gen_font.py 从宋体 16px 生成）
 * g_ascii_chars[] 升序存放 ASCII 码，g_ascii_16x16[] 按相同顺序每字 32 字节。
 */
#ifndef __FONT_ASCII_16X16_H
#define __FONT_ASCII_16X16_H

#include <stdint.h>

#define FONT_ASCII_COUNT   19
#define FONT_ASCII_W       16
#define FONT_ASCII_H       16
#define FONT_ASCII_ADVANCE 10

extern const uint8_t g_ascii_chars[FONT_ASCII_COUNT];
extern const uint8_t g_ascii_16x16[FONT_ASCII_COUNT * 32];

#endif
