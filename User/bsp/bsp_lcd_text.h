/**
 * @file    bsp_lcd_text.h
 * @brief   基于 ILI9341 驱动的点阵文字绘制接口（支持 GB2312 中文）
 */
#ifndef __BSP_LCD_TEXT_H
#define __BSP_LCD_TEXT_H

#include "stm32f10x.h"

/* RGB565 颜色 */
#define LCD_COL_BLACK   0x0000
#define LCD_COL_WHITE   0xFFFF
#define LCD_COL_RED     0xF800
#define LCD_COL_GREEN   0x07E0
#define LCD_COL_BLUE    0x001F
#define LCD_COL_YELLOW  0xFFE0
#define LCD_COL_CYAN    0x07FF
#define LCD_COL_MAGENTA 0xF81F
#define LCD_COL_ORANGE  0xFD20
#define LCD_COL_GRAY    0x8410

void     LCD_Text_FillRect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color);
uint16_t LCD_Text_DispString(uint16_t x, uint16_t y, const char *str, uint16_t fg, uint16_t bg);

#endif /* __BSP_LCD_TEXT_H */
