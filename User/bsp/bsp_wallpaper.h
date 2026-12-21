/**
 * @file    bsp_wallpaper.h
 * @brief   240x320 的 256 色壁纸背景绘制（第一页 / 第二页各一张）
 */
#ifndef __BSP_WALLPAPER_H
#define __BSP_WALLPAPER_H

#include "stm32f10x.h"

void BSP_Wallpaper_Show(uint8_t page);

#endif /* __BSP_WALLPAPER_H */
