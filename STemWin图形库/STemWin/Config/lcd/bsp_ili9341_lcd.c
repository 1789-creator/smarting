/**
 ******************************************************************************
 * @file    bsp_ili9341_lcd.c
 * @brief   野火 STM32F103 开发板 ILI9341 LCD 驱动（FSMC 模拟 8080 接口）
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

/* 读取 LCD 控制器 ID（0xD3 命令） */
uint16_t ILI9341_ReadID(void)
{
    uint16_t id;
    uint16_t hi;

    ILI9341_WriteCmd(0xD3);
    (void)ILI9341_ReadData();       /* dummy */
    (void)ILI9341_ReadData();       /* 0x00 */
    hi = ILI9341_ReadData();        /* 0x93 或 0x85 */
    id = (uint16_t)(hi << 8);
    id |= ILI9341_ReadData();       /* 0x41 或 0x52 */

    return id;
}

/* 初始化 FSMC 相关的 GPIO */
static void ILI9341_GPIO_Config(void)
{
    GPIO_InitTypeDef gpio;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOD | RCC_APB2Periph_GPIOE |
                           RCC_APB2Periph_GPIOF | RCC_APB2Periph_GPIOG, ENABLE);

    gpio.GPIO_Speed = GPIO_Speed_50MHz;
    gpio.GPIO_Mode = GPIO_Mode_AF_PP;

    /* FSMC 数据线 D0~D3、D13~D15 以及 NOE(PD4)/NWE(PD5) */
    gpio.GPIO_Pin = GPIO_Pin_0 | GPIO_Pin_1 | GPIO_Pin_4 | GPIO_Pin_5 |
                    GPIO_Pin_8 | GPIO_Pin_9 | GPIO_Pin_10 | GPIO_Pin_14 | GPIO_Pin_15;
    GPIO_Init(GPIOD, &gpio);

    /* FSMC 地址线 A23(PE2) 以及数据线 D4~D12(PE7~PE15) */
    gpio.GPIO_Pin = GPIO_Pin_2 | GPIO_Pin_7 | GPIO_Pin_8 | GPIO_Pin_9 | GPIO_Pin_10 |
                    GPIO_Pin_11 | GPIO_Pin_12 | GPIO_Pin_13 | GPIO_Pin_14 | GPIO_Pin_15;
    GPIO_Init(GPIOE, &gpio);

    /* FSMC_NE4(PG12) 作为 LCD 片选 */
    gpio.GPIO_Pin = GPIO_Pin_12;
    GPIO_Init(GPIOG, &gpio);

    /* 复位 PG11、背光 PG6 用普通推挽输出 */
    gpio.GPIO_Mode = GPIO_Mode_Out_PP;
    gpio.GPIO_Pin = GPIO_Pin_11 | GPIO_Pin_6;
    GPIO_Init(GPIOG, &gpio);

    GPIO_SetBits(GPIOG, GPIO_Pin_11);     /* RST 默认释放 */
    GPIO_ResetBits(GPIOG, GPIO_Pin_6);    /* BK 低电平点亮背光 */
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

    FSMC_NORSRAMInitStructure.FSMC_Bank                  = FSMC_Bank1_NORSRAM4;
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
    FSMC_NORSRAMCmd(FSMC_Bank1_NORSRAM4, ENABLE);
}

/* 向 ILI9341 写入初始化寄存器配置 */
static void ILI9341_REG_Config(void)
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
    ILI9341_WriteData(0x01);
    ILI9341_WriteData(0x79);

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
    ILI9341_WriteData(0x23);

    /* Power control 2 (C1h) */
    ILI9341_WriteCmd(0xC1);
    ILI9341_WriteData(0x10);

    /* VCOM control 1 (C5h) */
    ILI9341_WriteCmd(0xC5);
    ILI9341_WriteData(0x3E);
    ILI9341_WriteData(0x28);

    /* VCOM control 2 (C7h) */
    ILI9341_WriteCmd(0xC7);
    ILI9341_WriteData(0x86);

    /* Memory access control (36h) */
    ILI9341_WriteCmd(0x36);
    ILI9341_WriteData(0x48);

    /* Pixel format set: 16 bit RGB565 (3Ah) */
    ILI9341_WriteCmd(0x3A);
    ILI9341_WriteData(0x55);

    /* Frame rate control (B1h) */
    ILI9341_WriteCmd(0xB1);
    ILI9341_WriteData(0x00);
    ILI9341_WriteData(0x18);

    /* Display function control (B6h) */
    ILI9341_WriteCmd(0xB6);
    ILI9341_WriteData(0x08);
    ILI9341_WriteData(0x82);
    ILI9341_WriteData(0x27);

    /* 3Gamma function disable (F2h) */
    ILI9341_WriteCmd(0xF2);
    ILI9341_WriteData(0x00);

    /* Gamma curve selected (26h) */
    ILI9341_WriteCmd(0x26);
    ILI9341_WriteData(0x01);

    /* Positive gamma correction (E0h) */
    ILI9341_WriteCmd(0xE0);
    ILI9341_WriteData(0x0F);
    ILI9341_WriteData(0x31);
    ILI9341_WriteData(0x2B);
    ILI9341_WriteData(0x0C);
    ILI9341_WriteData(0x0E);
    ILI9341_WriteData(0x08);
    ILI9341_WriteData(0x4E);
    ILI9341_WriteData(0xF1);
    ILI9341_WriteData(0x37);
    ILI9341_WriteData(0x07);
    ILI9341_WriteData(0x10);
    ILI9341_WriteData(0x03);
    ILI9341_WriteData(0x0E);
    ILI9341_WriteData(0x09);
    ILI9341_WriteData(0x00);

    /* Negative gamma correction (E1h) */
    ILI9341_WriteCmd(0xE1);
    ILI9341_WriteData(0x00);
    ILI9341_WriteData(0x0E);
    ILI9341_WriteData(0x14);
    ILI9341_WriteData(0x03);
    ILI9341_WriteData(0x11);
    ILI9341_WriteData(0x07);
    ILI9341_WriteData(0x31);
    ILI9341_WriteData(0xC1);
    ILI9341_WriteData(0x48);
    ILI9341_WriteData(0x08);
    ILI9341_WriteData(0x0F);
    ILI9341_WriteData(0x0C);
    ILI9341_WriteData(0x31);
    ILI9341_WriteData(0x36);
    ILI9341_WriteData(0x0F);

    /* Sleep out (11h) */
    ILI9341_WriteCmd(0x11);
    ILI9341_Delay(2000000);

    /* Display on (29h) */
    ILI9341_WriteCmd(0x29);
}

/* 设置扫描方向（0~7），默认 6 为竖屏 240x320 */
void ILI9341_GramScan(uint8_t ucOption)
{
    if (ucOption > 7)
    {
        return;
    }

    ILI9341_WriteCmd(0x36);
    ILI9341_WriteData((uint16_t)(0x08 | (ucOption << 5)));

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
}

/* 初始化 LCD（GPIO、FSMC、复位、寄存器配置、扫描方向） */
void ILI9341_Init(void)
{
    ILI9341_GPIO_Config();
    ILI9341_FSMC_Config();

    /* 硬件复位 */
    GPIO_ResetBits(GPIOG, GPIO_Pin_11);
    ILI9341_Delay(0x5FFFF);
    GPIO_SetBits(GPIOG, GPIO_Pin_11);
    ILI9341_Delay(0x5FFFF);

    /* 点亮背光（低电平有效） */
    GPIO_ResetBits(GPIOG, GPIO_Pin_6);

    /* 读取控制器 ID（读不到时默认按 ILI9341 处理） */
    uint16_t id = ILI9341_ReadID();
    if (id == LCDID_ILI9341)
    {
        lcdid = LCDID_ILI9341;
    }
    else if (id == LCDID_ST7789V)
    {
        lcdid = LCDID_ST7789V;
    }
    else
    {
        lcdid = LCDID_ILI9341;
    }

    ILI9341_REG_Config();

    /* 默认扫描方向：6（竖屏 240x320） */
    ILI9341_GramScan(6);
}
