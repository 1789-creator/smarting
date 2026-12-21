/**
 * @file    bsp_wallpaper.c
 * @brief   绘制 240x320 的 256 色壁纸背景
 *
 * 每张壁纸 = 256 色调色板（RGB565，512 字节）+ 240x320 的颜色索引（76,800 字节）。
 * 图片、渐变、圆角卡片/标题条和装饰线都已烘焙进背景，文字由 app.c 用点阵字库叠加。
 */
#include "bsp_wallpaper.h"
#include "bsp_ili9341_lcd.h"
#include "wallpaper_data.h"

static void wallpaper_start_window(void)
{
    ILI9341_WriteCmd(0x2A);
    ILI9341_WriteData(0x00);
    ILI9341_WriteData(0x00);
    ILI9341_WriteData(0x00);
    ILI9341_WriteData(0xEF);       /* x: 0 ~ 239 */

    ILI9341_WriteCmd(0x2B);
    ILI9341_WriteData(0x00);
    ILI9341_WriteData(0x00);
    ILI9341_WriteData(0x01);
    ILI9341_WriteData(0x3F);       /* y: 0 ~ 319 */

    ILI9341_WriteCmd(0x2C);        /* 进入写 GRAM */
}

static void wallpaper_blit(const uint16_t *pal, const uint8_t *idx)
{
    uint32_t i;
    wallpaper_start_window();
    for (i = 0; i < (240UL * 320UL); i++)
    {
        ILI9341_WriteData(pal[idx[i]]);
    }
}

void BSP_Wallpaper_Show(uint8_t page)
{
    if (page == 0)
    {
        wallpaper_blit(g_wallpaper1_pal, g_wallpaper1_idx);
    }
    else
    {
        wallpaper_blit(g_wallpaper2_pal, g_wallpaper2_idx);
    }
}
