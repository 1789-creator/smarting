/**
 * @file    bsp_lcd_text.c
 * @brief   基于 ILI9341 驱动的点阵文字绘制实现
 *
 * 支持：
 *   - ASCII 16x16 必要字符子集（字宽 10px）
 *   - GB2312 必要汉字子集 16x16 点阵（UTF-8 / GB2312 字符串均可）
 * 只保存固件实际显示的字符，字形由 gen_font.py 从 Windows 宋体 16px 生成。
 */
#include "bsp_lcd_text.h"
#include "bsp_ili9341_lcd.h"
#include "font_ascii_16x16.h"
#include "font_gb2312_16x16.h"

/* 设置 LCD 显示窗口并进入写 GRAM 状态 */
static void LCD_SetWindow(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1)
{
    ILI9341_WriteCmd(0x2A);
    ILI9341_WriteData((uint16_t)((x0 >> 8) & 0xFF));
    ILI9341_WriteData((uint16_t)(x0 & 0xFF));
    ILI9341_WriteData((uint16_t)((x1 >> 8) & 0xFF));
    ILI9341_WriteData((uint16_t)(x1 & 0xFF));

    ILI9341_WriteCmd(0x2B);
    ILI9341_WriteData((uint16_t)((y0 >> 8) & 0xFF));
    ILI9341_WriteData((uint16_t)(y0 & 0xFF));
    ILI9341_WriteData((uint16_t)((y1 >> 8) & 0xFF));
    ILI9341_WriteData((uint16_t)(y1 & 0xFF));

    ILI9341_WriteCmd(0x2C);
}

/* 在 GB2312 字库中按 Unicode 码点二分查找字形 */
static const uint8_t *LCD_FindGlyph(uint16_t cp)
{
    uint32_t lo = 0;
    uint32_t hi = FONT_GB2312_COUNT;

    while (lo < hi)
    {
        uint32_t mid = (lo + hi) >> 1;
        uint16_t v = g_gb2312_cp[mid];
        if (v < cp)
        {
            lo = mid + 1;
        }
        else if (v > cp)
        {
            hi = mid;
        }
        else
        {
            return &g_gb2312_bmp[mid * 32U];
        }
    }
    return 0;
}

/* 在稀疏 ASCII 字符表中查找字形 */
static const uint8_t *LCD_FindAsciiGlyph(uint8_t ch)
{
    uint8_t i;

    for (i = 0U; i < FONT_ASCII_COUNT; i++)
    {
        if (g_ascii_chars[i] == ch)
        {
            return &g_ascii_16x16[(uint32_t)i * 32U];
        }
    }
    return 0;
}

/* 画一个 ASCII 字符（16x16 单元，有效宽 10px）；字库没有的字符画 '?' */
static void LCD_DrawAscii(uint16_t x, uint16_t y, uint8_t ch, uint16_t fg, uint16_t bg)
{
    const uint8_t *glyph;
    uint16_t row;
    uint8_t b0, b1;
    int bit;

    glyph = LCD_FindAsciiGlyph(ch);
    if (glyph == 0)
    {
        glyph = LCD_FindAsciiGlyph((uint8_t)'?');
    }
    if (glyph == 0)
    {
        return;
    }

    LCD_SetWindow(x, y, (uint16_t)(x + 15U), (uint16_t)(y + 15U));

    for (row = 0; row < 16U; row++)
    {
        b0 = glyph[row * 2U];
        b1 = glyph[row * 2U + 1U];
        for (bit = 7; bit >= 0; bit--)
        {
            ILI9341_WriteData((b0 & (1U << bit)) ? fg : bg);
        }
        for (bit = 7; bit >= 0; bit--)
        {
            ILI9341_WriteData((b1 & (1U << bit)) ? fg : bg);
        }
    }
}

/* 画一个 16x16 中文字符 */
static void LCD_DrawChinese(uint16_t x, uint16_t y, uint16_t cp, uint16_t fg, uint16_t bg)
{
    const uint8_t *glyph = LCD_FindGlyph(cp);
    uint16_t row;
    uint8_t b0, b1;
    int bit;

    if (glyph == 0)
    {
        /* 字库中找不到该字符：用 '?' 占位 */
        LCD_DrawAscii(x, y, '?', fg, bg);
        return;
    }

    LCD_SetWindow(x, y, (uint16_t)(x + 15U), (uint16_t)(y + 15U));

    for (row = 0; row < 16U; row++)
    {
        b0 = glyph[row * 2U];
        b1 = glyph[row * 2U + 1U];
        for (bit = 7; bit >= 0; bit--)
        {
            ILI9341_WriteData((b0 & (1U << bit)) ? fg : bg);
        }
        for (bit = 7; bit >= 0; bit--)
        {
            ILI9341_WriteData((b1 & (1U << bit)) ? fg : bg);
        }
    }
}

void LCD_Text_FillRect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color)
{
    uint32_t count;

    if ((w == 0U) || (h == 0U))
    {
        return;
    }
    if ((x >= 240U) || (y >= 320U))
    {
        return;
    }
    if ((uint32_t)x + w > 240U)
    {
        w = (uint16_t)(240U - x);
    }
    if ((uint32_t)y + h > 320U)
    {
        h = (uint16_t)(320U - y);
    }

    LCD_SetWindow(x, y, (uint16_t)(x + w - 1U), (uint16_t)(y + h - 1U));
    count = (uint32_t)w * (uint32_t)h;
    while (count-- != 0U)
    {
        ILI9341_WriteData(color);
    }
}

/* 简单校验整个字符串是否为合法 UTF-8 */
static uint8_t LCD_IsUTF8(const uint8_t *p)
{
    while (*p != 0U)
    {
        if (*p < 0x80U)
        {
            p++;
        }
        else if ((*p & 0xE0U) == 0xC0U)
        {
            if ((p[1] & 0xC0U) != 0x80U) return 0;
            p += 2;
        }
        else if ((*p & 0xF0U) == 0xE0U)
        {
            if (((p[1] & 0xC0U) != 0x80U) || ((p[2] & 0xC0U) != 0x80U)) return 0;
            p += 3;
        }
        else if ((*p & 0xF8U) == 0xF0U)
        {
            if (((p[1] & 0xC0U) != 0x80U) || ((p[2] & 0xC0U) != 0x80U) ||
                ((p[3] & 0xC0U) != 0x80U)) return 0;
            p += 4;
        }
        else
        {
            return 0;
        }
    }
    return 1;
}

/* 小规模 GB2312 双字节码 -> Unicode 查表（只包含字库中保留的汉字） */
static uint16_t LCD_Gb2312ToUcs(uint8_t hi, uint8_t lo)
{
    uint16_t gb = (uint16_t)(((uint16_t)hi << 8) | lo);
    uint8_t i;

    for (i = 0U; i < FONT_GB2312_COUNT; i++)
    {
        if (g_gb2312_gb[i] == gb)
        {
            return g_gb2312_cp[i];
        }
    }
    return 0xFFFFU;
}

/*
 * 绘制字符串（含中文），自动识别 UTF-8 或 GB2312 编码。
 * 返回结束处的 x 坐标。
 */
uint16_t LCD_Text_DispString(uint16_t x, uint16_t y, const char *str, uint16_t fg, uint16_t bg)
{
    const uint8_t *p = (const uint8_t *)str;
    uint8_t is_utf8 = LCD_IsUTF8(p);

    while (*p != 0U)
    {
        if (*p < 0x80U)
        {
            if (*p >= 0x20U)
            {
                LCD_DrawAscii(x, y, *p, fg, bg);
            }
            x = (uint16_t)(x + FONT_ASCII_ADVANCE);
            p++;
        }
        else if (is_utf8)
        {
            uint16_t cp = 0;
            uint8_t n = 0;

            if ((*p & 0xE0U) == 0xC0U)
            {
                cp = (uint16_t)(((*p & 0x1FU) << 6) | (p[1] & 0x3FU));
                n = 2;
            }
            else if ((*p & 0xF0U) == 0xE0U)
            {
                cp = (uint16_t)(((*p & 0x0FU) << 12) | ((uint16_t)(p[1] & 0x3FU) << 6) | (p[2] & 0x3FU));
                n = 3;
            }
            else if ((*p & 0xF8U) == 0xF0U)
            {
                cp = '?';
                n = 4;
            }
            else
            {
                p++;
                continue;
            }

            LCD_DrawChinese(x, y, cp, fg, bg);
            x = (uint16_t)(x + FONT_GB2312_W);
            p += n;
        }
        else
        {
            /* GB2312 双字节编码（Keil 编辑器保存为 ANSI/GBK 时也能正常显示） */
            uint16_t cp = 0xFFFF;
            if ((p[0] >= 0xA1U) && (p[0] <= 0xF7U) && (p[1] >= 0xA1U) && (p[1] <= 0xFEU))
            {
                cp = LCD_Gb2312ToUcs(p[0], p[1]);
                p += 2;
            }
            else
            {
                p++;
                continue;
            }
            LCD_DrawChinese(x, y, cp, fg, bg);
            x = (uint16_t)(x + FONT_GB2312_W);
        }
    }
    return x;
}
