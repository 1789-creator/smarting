/**
 ******************************************************************************
 * @file    bsp_ili9341_lcd.c
 * @brief   野火 指南者/V3 板 ILI9341 LCD 驱动（FSMC 模拟 8080 接口）
 *
 * 引脚以《野火_指南者原理图_2020-05-06.pdf》为准：
 *   FSMC_D0~D15 : PD14,PD15,PD0,PD1,PE7~PE15,PD8,PD9,PD10
 *   LCD_CS  = PD7 (FSMC_NE1)     LCD_RS/DC = PD11 (FSMC_A16)
 *   LCD_RD  = PD4 (FSMC_NOE)     LCD_WR    = PD5 (FSMC_NWE)
 *   LCD_RST = PE1                LCD_BL    = PD12（低电平点亮）
 ******************************************************************************
 */
#include "bsp_ili9341_lcd.h"

/* 当前 LCD 控制器 ID */
uint16_t lcdid = LCDID_ILI9341;

/* 简单软件延时 */
static void ILI9341_Delay(volatile uint32_t n)
{
    while (n--)
    {
        __NOP();
    }
}

void ILI9341_WriteCmd(uint16_t usCmd)
{
    macFSMC_ILI9341_REG = usCmd;
}

void ILI9341_WriteData(uint16_t usData)
{
    macFSMC_ILI9341_RAM = usData;
}

uint16_t ILI9341_ReadData(void)
{
    return macFSMC_ILI9341_RAM;
}

/* 读取 LCD 控制器 ID：先按 ST7789V 的 0x04 读，再按 ILI9341 的 0xD3 读 */
uint16_t ILI9341_ReadID(void)
{
    uint16_t id = 0;

    /* ST7789V：0x04 读 ID */
    ILI9341_WriteCmd(0x04);
    (void)ILI9341_ReadData();
    (void)ILI9341_ReadData();
    id = ILI9341_ReadData();
    id <<= 8;
    id |= ILI9341_ReadData();
    if (id == LCDID_ST7789V)
    {
        return id;
    }

    /* ILI9341：0xD3 读 ID */
    ILI9341_WriteCmd(0xD3);
    (void)ILI9341_ReadData();
    (void)ILI9341_ReadData();
    id = ILI9341_ReadData();
    id <<= 8;
    id |= ILI9341_ReadData();
    if (id == LCDID_ILI9341)
    {
        return id;
    }

    return LCDID_UNKNOWN;
}

/* 初始化 FSMC 相关的 GPIO（按原理图） */
static void ILI9341_GPIO_Config(void)
{
    GPIO_InitTypeDef gpio;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOD | RCC_APB2Periph_GPIOE, ENABLE);

    gpio.GPIO_Speed = GPIO_Speed_50MHz;
    gpio.GPIO_Mode = GPIO_Mode_AF_PP;

    /* FSMC 数据线 D0~D3、D13~D15，NOE(PD4)/NWE(PD5)/NE1(PD7)/A16(PD11) */
    gpio.GPIO_Pin = GPIO_Pin_0 | GPIO_Pin_1 | GPIO_Pin_4 | GPIO_Pin_5 | GPIO_Pin_7 |
                    GPIO_Pin_8 | GPIO_Pin_9 | GPIO_Pin_10 | GPIO_Pin_11 |
                    GPIO_Pin_14 | GPIO_Pin_15;
    GPIO_Init(GPIOD, &gpio);

    /* FSMC 数据线 D4~D12 (PE7~PE15) */
    gpio.GPIO_Pin = GPIO_Pin_7 | GPIO_Pin_8 | GPIO_Pin_9 | GPIO_Pin_10 |
                    GPIO_Pin_11 | GPIO_Pin_12 | GPIO_Pin_13 | GPIO_Pin_14 | GPIO_Pin_15;
    GPIO_Init(GPIOE, &gpio);

    /* 复位 PE1、背光 PD12 用普通推挽输出 */
    gpio.GPIO_Mode = GPIO_Mode_Out_PP;
    gpio.GPIO_Pin = GPIO_Pin_1;
    GPIO_Init(GPIOE, &gpio);
    gpio.GPIO_Pin = GPIO_Pin_12;
    GPIO_Init(GPIOD, &gpio);

    GPIO_SetBits(GPIOE, GPIO_Pin_1);      /* RST 默认释放 */
    GPIO_ResetBits(GPIOD, GPIO_Pin_12);   /* BK 低电平点亮背光 */
}

/* 配置 FSMC 为异步 NOR 模式 B（8080 时序） */
static void ILI9341_FSMC_Config(void)
{
    FSMC_NORSRAMInitTypeDef FSMC_NORSRAMInitStructure;
    FSMC_NORSRAMTimingInitTypeDef readWriteTiming;

    RCC_AHBPeriphClockCmd(RCC_AHBPeriph_FSMC, ENABLE);

    readWriteTiming.FSMC_AddressSetupTime      = 0x01;
    readWriteTiming.FSMC_AddressHoldTime       = 0x00;
    readWriteTiming.FSMC_DataSetupTime         = 0x04;
    readWriteTiming.FSMC_BusTurnAroundDuration = 0x00;
    readWriteTiming.FSMC_CLKDivision           = 0x00;
    readWriteTiming.FSMC_DataLatency           = 0x00;
    readWriteTiming.FSMC_AccessMode            = FSMC_AccessMode_B;

    FSMC_NORSRAMInitStructure.FSMC_Bank                  = FSMC_Bank1_NORSRAM1;
    FSMC_NORSRAMInitStructure.FSMC_DataAddressMux        = FSMC_DataAddressMux_Disable;
    FSMC_NORSRAMInitStructure.FSMC_MemoryType            = FSMC_MemoryType_NOR;
    FSMC_NORSRAMInitStructure.FSMC_MemoryDataWidth       = FSMC_MemoryDataWidth_16b;
    FSMC_NORSRAMInitStructure.FSMC_BurstAccessMode       = FSMC_BurstAccessMode_Disable;
    FSMC_NORSRAMInitStructure.FSMC_AsynchronousWait      = FSMC_AsynchronousWait_Disable;
    FSMC_NORSRAMInitStructure.FSMC_WaitSignalPolarity    = FSMC_WaitSignalPolarity_Low;
    FSMC_NORSRAMInitStructure.FSMC_WrapMode              = FSMC_WrapMode_Disable;
    FSMC_NORSRAMInitStructure.FSMC_WaitSignalActive      = FSMC_WaitSignalActive_BeforeWaitState;
    FSMC_NORSRAMInitStructure.FSMC_WriteOperation        = FSMC_WriteOperation_Enable;
    FSMC_NORSRAMInitStructure.FSMC_WaitSignal            = FSMC_WaitSignal_Disable;
    FSMC_NORSRAMInitStructure.FSMC_ExtendedMode          = FSMC_ExtendedMode_Disable;
    FSMC_NORSRAMInitStructure.FSMC_WriteBurst            = FSMC_WriteBurst_Disable;
    FSMC_NORSRAMInitStructure.FSMC_ReadWriteTimingStruct = &readWriteTiming;
    FSMC_NORSRAMInitStructure.FSMC_WriteTimingStruct     = &readWriteTiming;

    FSMC_NORSRAMInit(&FSMC_NORSRAMInitStructure);
    FSMC_NORSRAMCmd(FSMC_Bank1_NORSRAM1, ENABLE);
}

/*
 * 向 ILI9341 写入初始化寄存器配置。
 * 寄存器值与原工程 User\lcd\bsp_ili9341_lcd.c 中指南者/V3 板的配置完全一致，
 * 这些参数与该板配套的 3.2 寸 ILI9341 屏是匹配的。
 */
static void ILI9341_REG_Config_ILI9341(void)
{
    /* Power control B (CFh) */
    ILI9341_WriteCmd(0xCF);
    ILI9341_WriteData(0x00);
    ILI9341_WriteData(0x81);
    ILI9341_WriteData(0x30);

    /* Power on sequence control (EDh) */
    ILI9341_WriteCmd(0xED);
    ILI9341_WriteData(0x64);
    ILI9341_WriteData(0x03);
    ILI9341_WriteData(0x12);
    ILI9341_WriteData(0x81);

    /* Driver timing control A (E8h) */
    ILI9341_WriteCmd(0xE8);
    ILI9341_WriteData(0x85);
    ILI9341_WriteData(0x10);
    ILI9341_WriteData(0x78);

    /* Power control A (CBh) */
    ILI9341_WriteCmd(0xCB);
    ILI9341_WriteData(0x39);
    ILI9341_WriteData(0x2C);
    ILI9341_WriteData(0x00);
    ILI9341_WriteData(0x34);
    ILI9341_WriteData(0x02);

    /* Pump ratio control (F7h) */
    ILI9341_WriteCmd(0xF7);
    ILI9341_WriteData(0x20);

    /* Driver timing control B (EAh) */
    ILI9341_WriteCmd(0xEA);
    ILI9341_WriteData(0x00);
    ILI9341_WriteData(0x00);

    /* Frame rate control (B1h) */
    ILI9341_WriteCmd(0xB1);
    ILI9341_WriteData(0x00);
    ILI9341_WriteData(0x1B);

    /* Display function control (B6h) */
    ILI9341_WriteCmd(0xB6);
    ILI9341_WriteData(0x0A);
    ILI9341_WriteData(0xA2);

    /* Power control 1 (C0h) */
    ILI9341_WriteCmd(0xC0);
    ILI9341_WriteData(0x35);

    /* Power control 2 (C1h) */
    ILI9341_WriteCmd(0xC1);
    ILI9341_WriteData(0x11);

    /* VCOM control 1 (C5h) */
    ILI9341_WriteCmd(0xC5);
    ILI9341_WriteData(0x45);
    ILI9341_WriteData(0x45);

    /* VCOM control 2 (C7h) */
    ILI9341_WriteCmd(0xC7);
    ILI9341_WriteData(0xA2);

    /* 3Gamma function disable (F2h) */
    ILI9341_WriteCmd(0xF2);
    ILI9341_WriteData(0x00);

    /* Gamma curve selected (26h) */
    ILI9341_WriteCmd(0x26);
    ILI9341_WriteData(0x01);

    /* Positive gamma correction (E0h) */
    ILI9341_WriteCmd(0xE0);
    ILI9341_WriteData(0x0F);
    ILI9341_WriteData(0x26);
    ILI9341_WriteData(0x24);
    ILI9341_WriteData(0x0B);
    ILI9341_WriteData(0x0E);
    ILI9341_WriteData(0x09);
    ILI9341_WriteData(0x54);
    ILI9341_WriteData(0xA8);
    ILI9341_WriteData(0x46);
    ILI9341_WriteData(0x0C);
    ILI9341_WriteData(0x17);
    ILI9341_WriteData(0x09);
    ILI9341_WriteData(0x0F);
    ILI9341_WriteData(0x07);
    ILI9341_WriteData(0x00);

    /* Negative gamma correction (E1h) */
    ILI9341_WriteCmd(0xE1);
    ILI9341_WriteData(0x00);
    ILI9341_WriteData(0x19);
    ILI9341_WriteData(0x1B);
    ILI9341_WriteData(0x04);
    ILI9341_WriteData(0x10);
    ILI9341_WriteData(0x07);
    ILI9341_WriteData(0x2A);
    ILI9341_WriteData(0x47);
    ILI9341_WriteData(0x39);
    ILI9341_WriteData(0x03);
    ILI9341_WriteData(0x06);
    ILI9341_WriteData(0x06);
    ILI9341_WriteData(0x30);
    ILI9341_WriteData(0x38);
    ILI9341_WriteData(0x0F);

    /* Memory access control (36h)：竖屏扫描模式 6 (0xC8) */
    ILI9341_WriteCmd(0x36);
    ILI9341_WriteData(0xC8);

    /* Column address set (2Ah) */
    ILI9341_WriteCmd(0x2A);
    ILI9341_WriteData(0x00);
    ILI9341_WriteData(0x00);
    ILI9341_WriteData(0x00);
    ILI9341_WriteData(0xEF);

    /* Page address set (2Bh) */
    ILI9341_WriteCmd(0x2B);
    ILI9341_WriteData(0x00);
    ILI9341_WriteData(0x00);
    ILI9341_WriteData(0x01);
    ILI9341_WriteData(0x3F);

    /* Pixel format set: 16 bit RGB565 (3Ah) */
    ILI9341_WriteCmd(0x3A);
    ILI9341_WriteData(0x55);

    /* Sleep out (11h) */
    ILI9341_WriteCmd(0x11);
    ILI9341_Delay(2000000);

    /* Display on (29h) */
    ILI9341_WriteCmd(0x29);
}

/* ST7789V 初始化寄存器配置（2020 年指南者配套 3.2 寸屏常用） */
static void ILI9341_REG_Config_ST7789V(void)
{
    /* Power control B (CFh) */
    ILI9341_WriteCmd(0xCF);
    ILI9341_WriteData(0x00);
    ILI9341_WriteData(0xC1);
    ILI9341_WriteData(0x30);

    /* Power on sequence control (EDh) */
    ILI9341_WriteCmd(0xED);
    ILI9341_WriteData(0x64);
    ILI9341_WriteData(0x03);
    ILI9341_WriteData(0x12);
    ILI9341_WriteData(0x81);

    /* Driver timing control A (E8h) */
    ILI9341_WriteCmd(0xE8);
    ILI9341_WriteData(0x85);
    ILI9341_WriteData(0x10);
    ILI9341_WriteData(0x78);

    /* Power control A (CBh) */
    ILI9341_WriteCmd(0xCB);
    ILI9341_WriteData(0x39);
    ILI9341_WriteData(0x2C);
    ILI9341_WriteData(0x00);
    ILI9341_WriteData(0x34);
    ILI9341_WriteData(0x02);

    /* Pump ratio control (F7h) */
    ILI9341_WriteCmd(0xF7);
    ILI9341_WriteData(0x20);

    /* Driver timing control B (EAh) */
    ILI9341_WriteCmd(0xEA);
    ILI9341_WriteData(0x00);
    ILI9341_WriteData(0x00);

    /* Power control 1 (C0h) */
    ILI9341_WriteCmd(0xC0);
    ILI9341_WriteData(0x21);

    /* Power control 2 (C1h) */
    ILI9341_WriteCmd(0xC1);
    ILI9341_WriteData(0x11);

    /* VCOM control 1 (C5h) */
    ILI9341_WriteCmd(0xC5);
    ILI9341_WriteData(0x2D);
    ILI9341_WriteData(0x33);

    /* Memory access control (36h) */
    ILI9341_WriteCmd(0x36);
    ILI9341_WriteData(0x00);

    /* Pixel format set: 16 bit RGB565 (3Ah) */
    ILI9341_WriteCmd(0x3A);
    ILI9341_WriteData(0x55);

    /* Frame rate control (B1h) */
    ILI9341_WriteCmd(0xB1);
    ILI9341_WriteData(0x00);
    ILI9341_WriteData(0x17);

    /* Display function control (B6h) */
    ILI9341_WriteCmd(0xB6);
    ILI9341_WriteData(0x0A);
    ILI9341_WriteData(0xA2);

    /* F6h */
    ILI9341_WriteCmd(0xF6);
    ILI9341_WriteData(0x01);
    ILI9341_WriteData(0x30);

    /* 3Gamma function disable (F2h) */
    ILI9341_WriteCmd(0xF2);
    ILI9341_WriteData(0x00);

    /* Gamma curve selected (26h) */
    ILI9341_WriteCmd(0x26);
    ILI9341_WriteData(0x01);

    /* Positive gamma correction (E0h) */
    ILI9341_WriteCmd(0xE0);
    ILI9341_WriteData(0xD0);
    ILI9341_WriteData(0x00);
    ILI9341_WriteData(0x02);
    ILI9341_WriteData(0x07);
    ILI9341_WriteData(0x0B);
    ILI9341_WriteData(0x1A);
    ILI9341_WriteData(0x31);
    ILI9341_WriteData(0x54);
    ILI9341_WriteData(0x40);
    ILI9341_WriteData(0x29);
    ILI9341_WriteData(0x12);
    ILI9341_WriteData(0x12);
    ILI9341_WriteData(0x12);
    ILI9341_WriteData(0x17);

    /* Negative gamma correction (E1h) */
    ILI9341_WriteCmd(0xE1);
    ILI9341_WriteData(0xD0);
    ILI9341_WriteData(0x00);
    ILI9341_WriteData(0x02);
    ILI9341_WriteData(0x07);
    ILI9341_WriteData(0x05);
    ILI9341_WriteData(0x25);
    ILI9341_WriteData(0x2D);
    ILI9341_WriteData(0x44);
    ILI9341_WriteData(0x45);
    ILI9341_WriteData(0x1C);
    ILI9341_WriteData(0x18);
    ILI9341_WriteData(0x16);
    ILI9341_WriteData(0x1C);
    ILI9341_WriteData(0x1D);

    /* Sleep out (11h) */
    ILI9341_WriteCmd(0x11);
    ILI9341_Delay(0x2BFFC);

    /* Display on (29h) */
    ILI9341_WriteCmd(0x29);

    /* Memory write (2Ch) */
    ILI9341_WriteCmd(0x2C);
}

/* 根据读到的控制器 ID 选择初始化序列 */
static void ILI9341_REG_Config(void)
{
    if (lcdid == LCDID_ST7789V)
    {
        ILI9341_REG_Config_ST7789V();
    }
    else
    {
        ILI9341_REG_Config_ILI9341();
    }
}

/* 设置扫描方向（0~7），默认 6 为竖屏 240x320 */
void ILI9341_GramScan(uint8_t ucOption)
{
    if (ucOption > 7)
    {
        return;
    }

    ILI9341_WriteCmd(0x36);
    if (lcdid == LCDID_ST7789V)
    {
        ILI9341_WriteData((uint16_t)(0x00 | (ucOption << 5)));
    }
    else
    {
        ILI9341_WriteData((uint16_t)(0x08 | (ucOption << 5)));
    }

    ILI9341_WriteCmd(0x2A);
    ILI9341_WriteData(0x00);
    ILI9341_WriteData(0x00);
    ILI9341_WriteData(0x00);
    ILI9341_WriteData((uint16_t)(macILI9341_Default_Max_Width - 1));

    ILI9341_WriteCmd(0x2B);
    ILI9341_WriteData(0x00);
    ILI9341_WriteData(0x00);
    ILI9341_WriteData((uint16_t)(((macILI9341_Default_Max_Heigth - 1) >> 8) & 0xFF));
    ILI9341_WriteData((uint16_t)((macILI9341_Default_Max_Heigth - 1) & 0xFF));

    /* 进入写 GRAM 状态 */
    ILI9341_WriteCmd(0x2C);
}

/* 全屏填充指定颜色（RGB565），用于上电自检 */
void ILI9341_FillScreen(uint16_t color)
{
    uint32_t i;

    ILI9341_WriteCmd(0x2A);
    ILI9341_WriteData(0x00);
    ILI9341_WriteData(0x00);
    ILI9341_WriteData(0x00);
    ILI9341_WriteData(0xEF);

    ILI9341_WriteCmd(0x2B);
    ILI9341_WriteData(0x00);
    ILI9341_WriteData(0x00);
    ILI9341_WriteData(0x01);
    ILI9341_WriteData(0x3F);

    ILI9341_WriteCmd(0x2C);
    for (i = 0; i < (240UL * 320UL); i++)
    {
        ILI9341_WriteData(color);
    }
}

/* 初始化 LCD（GPIO、FSMC、背光、复位、寄存器配置、扫描方向） */
void ILI9341_Init(void)
{
    ILI9341_GPIO_Config();
    ILI9341_FSMC_Config();

    /* 点亮背光（低电平有效） */
    GPIO_ResetBits(GPIOD, GPIO_Pin_12);

    /* 硬件复位：PE1 拉低再拉高 */
    GPIO_ResetBits(GPIOE, GPIO_Pin_1);
    ILI9341_Delay(0x5FFFF);
    GPIO_SetBits(GPIOE, GPIO_Pin_1);
    ILI9341_Delay(0x5FFFF);

    /* 读取控制器 ID：ST7789V 或 ILI9341，读不到时按 ILI9341 处理 */
    lcdid = ILI9341_ReadID();
    if ((lcdid != LCDID_ILI9341) && (lcdid != LCDID_ST7789V))
    {
        lcdid = LCDID_ILI9341;
    }

    ILI9341_REG_Config();

    /* 默认扫描方向：6（竖屏 240x320） */
    ILI9341_GramScan(6);
}
