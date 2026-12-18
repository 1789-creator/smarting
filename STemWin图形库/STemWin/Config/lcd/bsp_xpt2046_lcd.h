/**
 * @file    bsp_xpt2046_lcd.h
 * @brief   XPT2046 触摸驱动占位头文件
 *
 * 当前显示工程未使用触摸功能，这里仅提供 GUI_X_Touch_Analog.c 编译所需的
 * 宏与函数，返回值固定为 0（表示无触摸）。
 */
#ifndef __BSP_XPT2046_LCD_H
#define __BSP_XPT2046_LCD_H

#define macXPT2046_CHANNEL_X   0
#define macXPT2046_CHANNEL_Y   1

static inline int XPT2046_ReadAdc_Fliter(unsigned char ch)
{
    (void)ch;
    return 0;
}

#endif /* __BSP_XPT2046_LCD_H */
