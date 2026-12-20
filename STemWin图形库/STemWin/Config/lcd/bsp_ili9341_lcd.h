/**
 ******************************************************************************
 * @file    bsp_ili9341_lcd.h
 * @brief   野火 STM32F103 开发板（指南者/V3 接口）ILI9341 LCD 驱动接口
 *
 * 硬件连接（FSMC，16 位数据宽度）：
 *   FSMC_NE1  = PD7  -> LCD CS
 *   FSMC_A16  = PD11 -> LCD DC/RS
 *   FSMC_NWE  = PD5  -> LCD WR
 *   FSMC_NOE  = PD4  -> LCD RD
 *   FSMC_D0~D15：PD14/PD15/PD0/PD1/PE7~PE15/PD8/PD9/PD10
 *   LCD_RST   = PE1
 *   LCD_BK    = PD12（低电平点亮）
 *
 * 地址计算：Bank1 NORSRAM1 基址 0x60000000，A16 作为命令/数据选择，
 *          由于 16 位总线 HADDR 与 FSMC_A 左移一位，数据地址为 0x60020000。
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
#define FSMC_Addr_ILI9341_CMD    ((uint32_t)0x60000000)
#define FSMC_Addr_ILI9341_DATA   ((uint32_t)0x60020000)

/* 命令寄存器 / 数据寄存器访问宏（供 LCDConf_FlexColor.c 使用） */
#define macFSMC_ILI9341_REG      (*(volatile uint16_t *)FSMC_Addr_ILI9341_CMD)
#define macFSMC_ILI9341_RAM      (*(volatile uint16_t *)FSMC_Addr_ILI9341_DATA)

/* 当前 LCD 控制器 ID */
extern uint16_t lcdid;

void     ILI9341_Init(void);
void     ILI9341_FillScreen(uint16_t color);
void     ILI9341_GramScan(uint8_t ucOption);
uint16_t ILI9341_ReadID(void);
void     ILI9341_WriteCmd(uint16_t usCmd);
void     ILI9341_WriteData(uint16_t usData);
uint16_t ILI9341_ReadData(void);

#endif /* __BSP_ILI9341_LCD_H */
