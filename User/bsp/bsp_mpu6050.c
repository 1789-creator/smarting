/**
 * @file    bsp_mpu6050.c
 * @brief   MPU6050 六轴传感器加速度计驱动（软件 I2C，不使用 STM32 硬件 I2C 外设）
 *
 * 默认接线（与工程约定的 I2C1 引脚一致）：
 *   VCC -> 3.3V
 *   GND -> GND
 *   SCL -> PB6
 *   SDA -> PB7
 * 备选接线：SCL -> PB12、SDA -> PB13（JP3/I2S/SPI2 排针，需空出这些引脚）。
 * 初始化会依次尝试 PB6/PB7、PB12/PB13，并自动交换每组内的 SCL/SDA。
 * 模块 AD0=0 时 7 位地址为 0x68；驱动也会自动探测 AD0=1 的 0x69。
 * PB6/PB7 上已有 AT24C02 的 4.7k 上拉电阻，MPU6050 与 EEPROM 共用总线。
 *
 * 配置：加速度计 ±4g（8192 LSB/g）、DLPF 约 44Hz、内部采样率 100Hz；
 * 任务每 20ms 读取一次三轴加速度原始值。
 */
#include "bsp_mpu6050.h"

#define MPU6050_I2C_PORT    GPIOB
#define MPU6050_SCL_PIN     GPIO_Pin_6   /* 默认 SCL=PB6 */
#define MPU6050_SDA_PIN     GPIO_Pin_7   /* 默认 SDA=PB7 */
#define MPU6050_ALT_SCL_PIN GPIO_Pin_12  /* 备选 SCL=PB12 */
#define MPU6050_ALT_SDA_PIN GPIO_Pin_13  /* 备选 SDA=PB13 */
#define MPU6050_GPIO_RCC    RCC_APB2Periph_GPIOB

#define MPU6050_SCL_HIGH()  GPIO_SetBits(MPU6050_I2C_PORT, s_mpu6050_scl_pin)
#define MPU6050_SCL_LOW()   GPIO_ResetBits(MPU6050_I2C_PORT, s_mpu6050_scl_pin)
#define MPU6050_SDA_HIGH()  GPIO_SetBits(MPU6050_I2C_PORT, s_mpu6050_sda_pin)
#define MPU6050_SDA_LOW()   GPIO_ResetBits(MPU6050_I2C_PORT, s_mpu6050_sda_pin)
#define MPU6050_SCL_READ()  GPIO_ReadInputDataBit(MPU6050_I2C_PORT, s_mpu6050_scl_pin)
#define MPU6050_SDA_READ()  GPIO_ReadInputDataBit(MPU6050_I2C_PORT, s_mpu6050_sda_pin)

/* MPU6050 寄存器 */
#define MPU6050_REG_SMPLRT_DIV      0x19U
#define MPU6050_REG_CONFIG          0x1AU
#define MPU6050_REG_GYRO_CONFIG     0x1BU
#define MPU6050_REG_ACCEL_CONFIG    0x1CU
#define MPU6050_REG_ACCEL_XOUT_H    0x3BU
#define MPU6050_REG_INT_ENABLE      0x38U
#define MPU6050_REG_PWR_MGMT_1      0x6BU
#define MPU6050_REG_WHO_AM_I        0x75U

/* 7 位 I2C 地址：AD0 接地 0x68，AD0 接高 0x69 */
#define MPU6050_ADDR_LOW    0x68U
#define MPU6050_ADDR_HIGH   0x69U

static uint8_t s_mpu6050_addr = 0U;
static uint8_t s_mpu6050_id = 0U;
static uint16_t s_mpu6050_scl_pin = MPU6050_SCL_PIN;
static uint16_t s_mpu6050_sda_pin = MPU6050_SDA_PIN;

static const uint16_t s_mpu6050_scl_pairs[2] = {MPU6050_SCL_PIN, MPU6050_ALT_SCL_PIN};
static const uint16_t s_mpu6050_sda_pairs[2] = {MPU6050_SDA_PIN, MPU6050_ALT_SDA_PIN};

/* 软件 I2C 半周期延时：约 7~8us，SCL 约 60kHz，杜邦线较长时也更稳定 */
static void MPU6050_I2C_Delay(void)
{
    volatile uint8_t i;
    for (i = 0U; i < 90U; i++)
    {
        __NOP();
    }
}

static void MPU6050_I2C_Start(void)
{
    MPU6050_SDA_HIGH();
    MPU6050_SCL_HIGH();
    MPU6050_I2C_Delay();

    MPU6050_SDA_LOW();       /* SCL 高时 SDA 下降沿：起始信号 */
    MPU6050_I2C_Delay();
    MPU6050_SCL_LOW();
    MPU6050_I2C_Delay();
}

static void MPU6050_I2C_Stop(void)
{
    MPU6050_SDA_LOW();
    MPU6050_I2C_Delay();
    MPU6050_SCL_HIGH();
    MPU6050_I2C_Delay();
    MPU6050_SDA_HIGH();      /* SCL 高时 SDA 上升沿：停止信号 */
    MPU6050_I2C_Delay();
}

/* 发送一个字节，返回 1 表示收到从机 ACK，0 表示 NACK */
static uint8_t MPU6050_I2C_WriteByte(uint8_t data)
{
    uint8_t i;
    uint8_t ack;

    for (i = 0U; i < 8U; i++)
    {
        if ((data & 0x80U) != 0U)
        {
            MPU6050_SDA_HIGH();
        }
        else
        {
            MPU6050_SDA_LOW();
        }
        data = (uint8_t)(data << 1);
        MPU6050_I2C_Delay();
        MPU6050_SCL_HIGH();
        MPU6050_I2C_Delay();
        MPU6050_SCL_LOW();
        MPU6050_I2C_Delay();
    }

    /* 第 9 个时钟：释放 SDA，读取从机的 ACK（低电平有效） */
    MPU6050_SDA_HIGH();
    MPU6050_I2C_Delay();
    MPU6050_SCL_HIGH();
    MPU6050_I2C_Delay();
    ack = (MPU6050_SDA_READ() == Bit_RESET) ? 1U : 0U;
    MPU6050_SCL_LOW();
    MPU6050_I2C_Delay();

    return ack;
}

/* 读取一个字节；send_ack=1 时读完后给从机 ACK，最后一个字节传 0 发 NACK */
static uint8_t MPU6050_I2C_ReadByte(uint8_t send_ack)
{
    uint8_t i;
    uint8_t data = 0U;

    MPU6050_SDA_HIGH();      /* 释放 SDA，由从机驱动 */
    for (i = 0U; i < 8U; i++)
    {
        MPU6050_I2C_Delay();
        MPU6050_SCL_HIGH();
        MPU6050_I2C_Delay();
        data = (uint8_t)(data << 1);
        if (MPU6050_SDA_READ() == Bit_SET)
        {
            data |= 1U;
        }
        MPU6050_SCL_LOW();
        MPU6050_I2C_Delay();
    }

    if (send_ack != 0U)
    {
        MPU6050_SDA_LOW();
    }
    else
    {
        MPU6050_SDA_HIGH();
    }
    MPU6050_I2C_Delay();
    MPU6050_SCL_HIGH();
    MPU6050_I2C_Delay();
    MPU6050_SCL_LOW();
    MPU6050_I2C_Delay();
    MPU6050_SDA_HIGH();

    return data;
}

static uint8_t MPU6050_WriteReg(uint8_t reg, uint8_t value)
{
    uint8_t ok;

    if (s_mpu6050_addr == 0U)
    {
        return 0U;
    }

    MPU6050_I2C_Start();
    ok = MPU6050_I2C_WriteByte((uint8_t)(s_mpu6050_addr << 1));
    if (ok != 0U)
    {
        ok = MPU6050_I2C_WriteByte(reg);
    }
    if (ok != 0U)
    {
        ok = MPU6050_I2C_WriteByte(value);
    }
    MPU6050_I2C_Stop();

    return ok;
}

static uint8_t MPU6050_ReadRegs(uint8_t reg, uint8_t *buf, uint8_t len)
{
    uint8_t i;
    uint8_t ok;

    if (s_mpu6050_addr == 0U)
    {
        return 0U;
    }

    MPU6050_I2C_Start();
    ok = MPU6050_I2C_WriteByte((uint8_t)(s_mpu6050_addr << 1));
    if (ok != 0U)
    {
        ok = MPU6050_I2C_WriteByte(reg);
    }
    if (ok == 0U)
    {
        MPU6050_I2C_Stop();
        return 0U;
    }

    MPU6050_I2C_Start();     /* 重复起始，切换为读方向 */
    ok = MPU6050_I2C_WriteByte((uint8_t)((s_mpu6050_addr << 1) | 0x01U));
    if (ok == 0U)
    {
        MPU6050_I2C_Stop();
        return 0U;
    }

    for (i = 0U; i < len; i++)
    {
        buf[i] = MPU6050_I2C_ReadByte((i + 1U < len) ? 1U : 0U);
    }
    MPU6050_I2C_Stop();

    return 1U;
}

static uint8_t MPU6050_Probe(uint8_t addr)
{
    uint8_t id = 0U;

    s_mpu6050_addr = addr;
    if (MPU6050_ReadRegs(MPU6050_REG_WHO_AM_I, &id, 1U) == 0U)
    {
        s_mpu6050_addr = 0U;
        return 0U;
    }

    /* 必须读到有效的 WHO_AM_I，不能只凭 ACK 判断：
     * 没有上拉的悬空总线可能被读成低电平，看起来像“所有地址都 ACK、ID=0x00”。 */
    if ((id == 0x00U) || (id == 0xFFU))
    {
        s_mpu6050_addr = 0U;
        return 0U;
    }
    s_mpu6050_id = id;
    return 1U;
}

/* 先探测 AD0=0 的 0x68，再探测 AD0=1 的 0x69 */
static uint8_t MPU6050_ProbeAddresses(void)
{
    if (MPU6050_Probe(MPU6050_ADDR_LOW) != 0U)
    {
        return 1U;
    }
    if (MPU6050_Probe(MPU6050_ADDR_HIGH) != 0U)
    {
        return 1U;
    }
    return 0U;
}

/* 若 MCU 在 I2C 传输中途复位，从机可能拉低 SDA；发最多 9 个 SCL 时钟释放总线 */
static void MPU6050_I2C_BusRecover(void)
{
    uint8_t i;

    MPU6050_SDA_HIGH();
    MPU6050_SCL_HIGH();
    MPU6050_I2C_Delay();

    for (i = 0U; (i < 9U) && (MPU6050_SDA_READ() == Bit_RESET); i++)
    {
        MPU6050_SCL_LOW();
        MPU6050_I2C_Delay();
        MPU6050_SCL_HIGH();
        MPU6050_I2C_Delay();
    }
    MPU6050_SCL_LOW();       /* I2C_Stop 要求从 SCL 低电平开始，避免误发起始信号 */
    MPU6050_I2C_Delay();
    MPU6050_I2C_Stop();
}

/* 上电后等待模块内部时钟稳定（约 20ms） */
static void MPU6050_StartupDelay(void)
{
    volatile uint32_t i;
    for (i = 0UL; i < 180000UL; i++)
    {
        __NOP();
    }
}

/* 初始化 PB6/PB7 为开漏输出，探测并配置 MPU6050；成功返回 1 */
uint8_t MPU6050_Init(void)
{
    GPIO_InitTypeDef gpio;
    uint8_t pair;
    uint8_t swapped;

    s_mpu6050_addr = 0U;
    s_mpu6050_id = 0U;

    RCC_APB2PeriphClockCmd(MPU6050_GPIO_RCC, ENABLE);

    for (pair = 0U; pair < 2U; pair++)
    {
        for (swapped = 0U; swapped < 2U; swapped++)
        {
            if (swapped == 0U)
            {
                s_mpu6050_scl_pin = s_mpu6050_scl_pairs[pair];
                s_mpu6050_sda_pin = s_mpu6050_sda_pairs[pair];
            }
            else
            {
                s_mpu6050_scl_pin = s_mpu6050_sda_pairs[pair];
                s_mpu6050_sda_pin = s_mpu6050_scl_pairs[pair];
            }

            /* 先把引脚置高（开漏释放），再切为开漏输出 */
            GPIO_SetBits(MPU6050_I2C_PORT, s_mpu6050_scl_pin | s_mpu6050_sda_pin);
            gpio.GPIO_Pin = s_mpu6050_scl_pin | s_mpu6050_sda_pin;
            gpio.GPIO_Mode = GPIO_Mode_Out_OD;
            gpio.GPIO_Speed = GPIO_Speed_50MHz;
            GPIO_Init(MPU6050_I2C_PORT, &gpio);
            MPU6050_I2C_Delay();

            /* 总线空闲时 SCL、SDA 必须都为高电平才继续探测；
             * PB12/PB13 等备选脚没有板载上拉，悬空时会读到低电平，
             * 如果不先检查就会误判成“有 ACK、ID=0x00”。 */
            if ((MPU6050_SCL_READ() != Bit_SET) || (MPU6050_SDA_READ() != Bit_SET))
            {
                continue;
            }
            MPU6050_I2C_BusRecover();

            s_mpu6050_addr = 0U;
            s_mpu6050_id = 0U;
            if (MPU6050_ProbeAddresses() != 0U)
            {
                break;
            }
        }
        if (s_mpu6050_addr != 0U)
        {
            break;
        }
    }

    if (s_mpu6050_addr == 0U)
    {
        /* 所有候选引脚都没找到：恢复默认引脚角色，供后续诊断扫描使用 */
        s_mpu6050_scl_pin = MPU6050_SCL_PIN;
        s_mpu6050_sda_pin = MPU6050_SDA_PIN;
        MPU6050_I2C_BusRecover();
        return 0U;
    }

    /* 退出睡眠，选择 PLL(X axis gyro) 作为时钟源 */
    if (MPU6050_WriteReg(MPU6050_REG_PWR_MGMT_1, 0x01U) == 0U)
    {
        return 0U;
    }
    MPU6050_StartupDelay();

    /* 采样率 = 1kHz/(1+9) = 100Hz；DLPF_CFG=3（加速度约 44Hz 带宽） */
    if (MPU6050_WriteReg(MPU6050_REG_SMPLRT_DIV, 0x09U) == 0U)
    {
        return 0U;
    }
    if (MPU6050_WriteReg(MPU6050_REG_CONFIG, 0x03U) == 0U)
    {
        return 0U;
    }
    if (MPU6050_WriteReg(MPU6050_REG_GYRO_CONFIG, 0x00U) == 0U)
    {
        return 0U;
    }
    /* AFS_SEL=1 -> 加速度计量程 ±4g，灵敏度 8192 LSB/g */
    if (MPU6050_WriteReg(MPU6050_REG_ACCEL_CONFIG, 0x08U) == 0U)
    {
        return 0U;
    }
    (void)MPU6050_WriteReg(MPU6050_REG_INT_ENABLE, 0x00U);

    return 1U;
}

uint8_t MPU6050_GetDeviceId(void)
{
    return s_mpu6050_id;
}

/* 最近一次初始化中芯片是否应答过（用于区分“没应答”和“应答后配置失败”） */
uint8_t MPU6050_IsPresent(void)
{
    return (s_mpu6050_addr != 0U) ? 1U : 0U;
}

/* 调试用：返回 PB6/PB7 两条线的实际电平，bit1=PB6，bit0=PB7（1=高电平） */
uint8_t MPU6050_GetBusLines(void)
{
    uint8_t lines = 0U;

    if (GPIO_ReadInputDataBit(MPU6050_I2C_PORT, MPU6050_SCL_PIN) == Bit_SET)
    {
        lines |= 2U;
    }
    if (GPIO_ReadInputDataBit(MPU6050_I2C_PORT, MPU6050_SDA_PIN) == Bit_SET)
    {
        lines |= 1U;
    }
    return lines;
}

/* 调试用：返回备选 PB12/PB13 两条线的实际电平，bit1=PB12，bit0=PB13（1=高电平） */
uint8_t MPU6050_GetAltBusLines(void)
{
    uint8_t lines = 0U;

    if (GPIO_ReadInputDataBit(MPU6050_I2C_PORT, MPU6050_ALT_SCL_PIN) == Bit_SET)
    {
        lines |= 2U;
    }
    if (GPIO_ReadInputDataBit(MPU6050_I2C_PORT, MPU6050_ALT_SDA_PIN) == Bit_SET)
    {
        lines |= 1U;
    }
    return lines;
}

/* 调试用：扫描 7 位 I2C 地址 0x08~0x77，记录前 max_count 个有 ACK 的地址 */
uint8_t MPU6050_ScanBus(uint8_t *addr_list, uint8_t max_count)
{
    uint8_t addr;
    uint8_t count = 0U;
    uint8_t saved_addr = s_mpu6050_addr;

    for (addr = 0x08U; addr <= 0x77U; addr++)
    {
        s_mpu6050_addr = addr;
        MPU6050_I2C_Start();
        if (MPU6050_I2C_WriteByte((uint8_t)(addr << 1)) != 0U)
        {
            if (count < max_count)
            {
                addr_list[count] = addr;
                count++;
            }
        }
        MPU6050_I2C_Stop();
        MPU6050_I2C_Delay();
    }
    s_mpu6050_addr = saved_addr;

    return count;
}

/* 单次读取三轴加速度原始值（有符号 16 位，±4g 时 8192 LSB/g） */
static uint8_t MPU6050_ReadAccelRaw(int16_t *ax, int16_t *ay, int16_t *az)
{
    uint8_t buf[6];

    if (MPU6050_ReadRegs(MPU6050_REG_ACCEL_XOUT_H, buf, 6U) == 0U)
    {
        return 0U;
    }

    *ax = (int16_t)(((uint16_t)buf[0] << 8) | buf[1]);
    *ay = (int16_t)(((uint16_t)buf[2] << 8) | buf[3]);
    *az = (int16_t)(((uint16_t)buf[4] << 8) | buf[5]);
    return 1U;
}

/* 连续读两次并做合理性检查：晃动时杜邦线接触抖动会让 I2C 个别位读成 1，
 * 出现全 0/全 FF 或单轴 0x3FFF 之类的坏样本。坏样本直接判失败，
 * 由 vStepTask 在连续失败后重新初始化 MPU6050。 */
uint8_t MPU6050_ReadAccel(int16_t *ax, int16_t *ay, int16_t *az)
{
    int16_t ax1, ay1, az1, ax2, ay2, az2;
    int32_t dx, dy, dz;
    uint32_t mag1;

    if (MPU6050_ReadAccelRaw(&ax1, &ay1, &az1) == 0U)
    {
        return 0U;
    }
    if (((ax1 == 0) && (ay1 == 0) && (az1 == 0)) ||
        ((ax1 == -1) && (ay1 == -1) && (az1 == -1)))
    {
        return 0U;
    }
    if (MPU6050_ReadAccelRaw(&ax2, &ay2, &az2) == 0U)
    {
        return 0U;
    }
    if (((ax2 == 0) && (ay2 == 0) && (az2 == 0)) ||
        ((ax2 == -1) && (ay2 == -1) && (az2 == -1)))
    {
        return 0U;
    }
    dx = (int32_t)ax2 - (int32_t)ax1;
    dy = (int32_t)ay2 - (int32_t)ay1;
    dz = (int32_t)az2 - (int32_t)az1;
    if ((dx > 4096L) || (dx < -4096L) || (dy > 4096L) || (dy < -4096L) ||
        (dz > 4096L) || (dz < -4096L))
    {
        return 0U;
    }
    /* 静止总加速度约 1g=8192；手持晃动一般在 0.2g~5g 内，超范围当坏样本 */
    mag1 = (uint32_t)((int32_t)ax2 * (int32_t)ax2) +
           (uint32_t)((int32_t)ay2 * (int32_t)ay2) +
           (uint32_t)((int32_t)az2 * (int32_t)az2);
    if ((mag1 < 1500UL * 1500UL) || (mag1 > 56000UL * 56000UL))
    {
        return 0U;
    }

    *ax = ax2;
    *ay = ay2;
    *az = az2;
    return 1U;
}
