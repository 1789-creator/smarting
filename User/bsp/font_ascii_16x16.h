/* ASCII 16x16 点阵字体（由脚本从宋体 16px 生成，每字 32 字节，行优先，每行 2 字节 MSB 在左） */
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
