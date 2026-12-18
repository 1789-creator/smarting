/**
 ******************************************************************************
 * @file    bsp_ili9341_lcd.h
 * @brief   野火 STM32F103 开发板 ILI9341 LCD 驱动接口
 *
 * 硬件连接（野火霸道/指南者，FSMC）+ 16 位数据宽度：
 *   FSMC_NE4  = PG12 -> LCD CS
 *   FSMC_A23  = PE2  -> LCD DC/RS
 *   FSMC_NWE  = PD5  -> LCD WR
 *   FSMC_NOE  = PD4  -> LCD RD
 *   FSMC_D0~D15：PD0/1/4/5/8/9/10/14/15 + PE7~PE15
 *   LCD_RST   = PG11
 *   LCD_BK    = PG6 （低电平点亮）
 *
 * 地址计算：Bank1 NORSRAM4 基址 0x6C000000，A23 作为命令/数据选择，
 *          由于 16 位总线 HADDR 与 FSMC_A 左移一位，数据地址为 0x6D000000。
 ******************************************************************************
 */
#ifndef __BSP_ILI9341_LCD_H
#define __BSP_ILI9341_LCD_H

#include "stm32f10x.h"

/* 屏幕默认分辨率（竖屏） */
#define macILI9341_Default_Max_Width    240
#define macILI9341_Default_Max_Heigth   320

/* 控制器 ID */
#define LCDID_ILI9341   0x9341
#define LCDID_ST7789V   0x8552
#define LCDID_UNKNOWN   0x0000

/* FSMC 访问地址 */
#define FSMC_Addr_ILI9341_CMD    ((uint32_t)0x6C000000)
#define FSMC_Addr_ILI9341_DATA   ((uint32_t)0x6D000000)

/* 命令寄存器 / 数据寄存器访问宏（供 LCDConf_FlexColor.c 使用） */
#define macFSMC_ILI9341_REG      (*(volatile uint16_t *)FSMC_Addr_ILI9341_CMD)
#define macFSMC_ILI9341_RAM      (*(volatile uint16_t *)FSMC_Addr_ILI9341_DATA)

/* 当前 LCD 控制器 ID */
extern uint16_t lcdid;

void     ILI9341_Init(void);
void     ILI9341_GramScan(uint8_t ucOption);
uint16_t ILI9341_ReadID(void);
void     ILI9341_WriteCmd(uint16_t usCmd);
void     ILI9341_WriteData(uint16_t usData);
uint16_t ILI9341_ReadData(void);

#endif /* __BSP_ILI9341_LCD_H */
