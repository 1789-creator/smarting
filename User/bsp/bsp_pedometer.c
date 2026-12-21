/**
 * @file    bsp_pedometer.c
 * @brief   MPU6050 晃动计步：晃动一次记一步，静止后才允许下一次
 *
 * 算法（50Hz 采样，MPU6050 ±4g，8192 LSB/g）：
 *   1. 三轴分别用一阶低通（alpha=1/64）估计重力分量 gx/gy/gz，
 *      线性加速度 dx=ax-gx、dy=ay-gy、dz=az-gz；
 *   2. dyn = sqrt(dx^2 + dy^2 + dz^2)，与安装方向无关，
 *      无论上下、左右还是前后晃都能检测到（不再只看合加速度大小）；
 *   3. 准备好后 dyn 超过 SHAKE 阈值就记一步，并立即锁定计数；
 *      必须连续静止 REST_MS（600ms）后才重新允许下一次晃动；
 *      因此一次晃动过程中的多个加速度峰只会计为一步；
 *   4. 步数保存在 RTC 备份寄存器 BKP_DR4/DR5 中，复位/重新上电
 *      （VBAT 有纽扣电池供电时）不会丢失；
 *   5. 自动按天统计：每次采样检查 RTC 日期，跨过零点后步数自动清零，
 *      无需按键或串口命令；同一天内复位/重新上电继续累计。
 *
 * 阈值可通过下面的宏按实际佩戴方式微调。
 */
#include "bsp_pedometer.h"

/* dyn 单位是加速度原始码值：8192 = 1g */
#define PEDOMETER_SHAKE_RAW      1000L   /* 约 0.122g：线性加速度峰值触发阈值（可按手感调整） */
#define PEDOMETER_REST_RAW       400L    /* 约 0.049g：线性加速度幅值低于此值视为静止 */
#define PEDOMETER_REST_MS        600UL   /* 连续静止 600ms 才允许下一次晃动计步 */
#define PEDOMETER_GRAVITY_SHIFT  6U      /* 重力基线低通 alpha = 1/(1<<6) = 1/64 */
#define PEDOMETER_GAP_RESET_MS   200UL   /* 采样中断超过 200ms，重置滤波器 */

/* 备份域寄存器：DR1~DR3 已被 RTC 使用 */
#define PEDOMETER_BKP_STEPS_L    BKP_DR4
#define PEDOMETER_BKP_STEPS_H    BKP_DR5
#define PEDOMETER_BKP_MAGIC      BKP_DR6
#define PEDOMETER_BKP_DAY        BKP_DR7
#define PEDOMETER_BKP_MAGIC_VAL  0x5A3DU   /* v2：增加自动日切所需的日期记录 */
#define PEDOMETER_DAY_CHECK_MS   1000UL    /* 每 1 秒检查一次是否跨天 */

static volatile uint32_t s_steps = 0UL;
static int32_t  s_gx = 0L;
static int32_t  s_gy = 0L;
static int32_t  s_gz = 0L;
static uint32_t s_last_sample_ms = 0UL;
static uint32_t s_rest_start_ms = 0UL;
static uint32_t s_last_day_check_ms = 0UL;
static uint16_t s_day_index = 0U;
static uint8_t  s_has_sample = 0U;
static uint8_t  s_armed = 0U;      /* 1=已准备好，晃动超阈值就记一步 */
static uint8_t  s_resting = 0U;    /* 1=当前加速度处于静止范围内 */

/* 整数开方（floor），避免在 Cortex-M3 上引入浮点运算 sqrtf */
static uint32_t Pedometer_Isqrt(uint32_t n)
{
    uint32_t res = 0UL;
    uint32_t bit = 1UL << 30;

    while (bit > n)
    {
        bit >>= 2;
    }
    while (bit != 0UL)
    {
        if (n >= (res + bit))
        {
            n -= (res + bit);
            res = (res >> 1) + bit;
        }
        else
        {
            res >>= 1;
        }
        bit >>= 2;
    }
    return res;
}

static void Pedometer_SaveSteps(void)
{
    BKP_WriteBackupRegister(PEDOMETER_BKP_STEPS_L, (uint16_t)(s_steps & 0xFFFFUL));
    BKP_WriteBackupRegister(PEDOMETER_BKP_STEPS_H, (uint16_t)((s_steps >> 16) & 0xFFFFUL));
    BKP_WriteBackupRegister(PEDOMETER_BKP_DAY, s_day_index);
    BKP_WriteBackupRegister(PEDOMETER_BKP_MAGIC, PEDOMETER_BKP_MAGIC_VAL);
}

/* RTC 计数器以 2026-01-01 00:00:00 为 0，每 86400 秒为一天 */
static uint16_t Pedometer_CurrentDay(void)
{
    return (uint16_t)(RTC_GetCounter() / 86400UL);
}

/* 上电调用一次：从备份域恢复上次步数（首次运行为 0） */
void BSP_Pedometer_Init(void)
{
    uint32_t saved;
    uint16_t saved_day;
    uint16_t today;

    RCC_APB1PeriphClockCmd(RCC_APB1Periph_PWR | RCC_APB1Periph_BKP, ENABLE);
    PWR_BackupAccessCmd(ENABLE);
    today = Pedometer_CurrentDay();

    if (BKP_ReadBackupRegister(PEDOMETER_BKP_MAGIC) == PEDOMETER_BKP_MAGIC_VAL)
    {
        saved = ((uint32_t)BKP_ReadBackupRegister(PEDOMETER_BKP_STEPS_H) << 16) |
                (uint32_t)BKP_ReadBackupRegister(PEDOMETER_BKP_STEPS_L);
        saved_day = BKP_ReadBackupRegister(PEDOMETER_BKP_DAY);
        /* 只恢复同一天的步数；简单合理性检查，避免备份域未初始化时的大数 */
        if ((saved_day == today) && (saved <= 100000000UL))
        {
            s_steps = saved;
        }
        else
        {
            s_steps = 0UL;
        }
    }
    else
    {
        s_steps = 0UL;
    }

    s_day_index = today;
    Pedometer_SaveSteps();   /* 同时写入新版本 magic 与当天日期 */

    s_gx = 0L;
    s_gy = 0L;
    s_gz = 0L;
    s_last_sample_ms = 0UL;
    s_rest_start_ms = 0UL;
    s_last_day_check_ms = 0UL;
    s_has_sample = 0U;
    s_armed = 0U;
    s_resting = 0U;
}

/* 每个采样点调用一次（now_ms 来自 FreeRTOS tick，单位 ms），返回最新步数 */
uint32_t BSP_Pedometer_Update(int16_t ax, int16_t ay, int16_t az, uint32_t now_ms)
{
    uint32_t dyn;
    uint32_t ux, uy, uz;
    int32_t  ax32 = (int32_t)ax;
    int32_t  ay32 = (int32_t)ay;
    int32_t  az32 = (int32_t)az;
    int32_t  dx, dy, dz;
    uint16_t today;

    /* 自动按天统计：每秒检查一次 RTC 日期，过了零点立即从 0 开始重新计步 */
    if ((now_ms - s_last_day_check_ms) >= PEDOMETER_DAY_CHECK_MS)
    {
        s_last_day_check_ms = now_ms;
        today = Pedometer_CurrentDay();
        if (today != s_day_index)
        {
            s_day_index = today;
            s_steps = 0UL;
            s_armed = 0U;
            s_resting = 0U;
            Pedometer_SaveSteps();
        }
    }

    if ((s_has_sample == 0U) ||
        ((now_ms - s_last_sample_ms) > PEDOMETER_GAP_RESET_MS))
    {
        /* 第一帧或采样中断过久：用当前三轴读数重新估计重力，不计数 */
        s_gx = ax32;
        s_gy = ay32;
        s_gz = az32;
        s_last_sample_ms = now_ms;
        s_rest_start_ms = now_ms;
        s_has_sample = 1U;
        s_armed = 0U;
        s_resting = 1U;   /* 从现在开始连续静止 600ms 后进入可触发状态 */
        return s_steps;
    }

    /* 逐轴跟踪重力分量，再求三轴线性加速度的合幅值 */
    s_gx += (ax32 - s_gx) >> PEDOMETER_GRAVITY_SHIFT;
    s_gy += (ay32 - s_gy) >> PEDOMETER_GRAVITY_SHIFT;
    s_gz += (az32 - s_gz) >> PEDOMETER_GRAVITY_SHIFT;

    dx = ax32 - s_gx;
    dy = ay32 - s_gy;
    dz = az32 - s_gz;

    /* 三轴差值最大约 ±65535。取绝对值并缩小 2 倍再平方，
     * 平方和最大 3*32767^2 = 3.22e9 < 2^32，不会溢出；
     * 整数开方后再乘回 2，得到线性加速度幅值（单位：原始码值）。 */
    ux = (uint32_t)(dx < 0 ? -dx : dx) >> 1;
    uy = (uint32_t)(dy < 0 ? -dy : dy) >> 1;
    uz = (uint32_t)(dz < 0 ? -dz : dz) >> 1;
    dyn = Pedometer_Isqrt((ux * ux) + (uy * uy) + (uz * uz)) * 2UL;

    if (dyn < PEDOMETER_REST_RAW)
    {
        if (s_resting == 0U)
        {
            s_resting = 1U;
            s_rest_start_ms = now_ms;
        }
        else if ((s_armed == 0U) && ((now_ms - s_rest_start_ms) >= PEDOMETER_REST_MS))
        {
            s_armed = 1U;   /* 已连续静止 600ms：允许下一次晃动计一步 */
        }
    }
    else
    {
        s_resting = 0U;   /* 还在晃动（或刚受到冲击），重新开始计静止时间 */
    }

    if ((s_armed != 0U) && (dyn > PEDOMETER_SHAKE_RAW))
    {
        s_steps++;
        s_armed = 0U;     /* 一次晃动只记一步，等待恢复静止后再允许下一次 */
        s_resting = 0U;
        Pedometer_SaveSteps();
    }

    s_last_sample_ms = now_ms;
    return s_steps;
}

uint32_t BSP_Pedometer_GetSteps(void)
{
    return s_steps;
}

/* 清零步数（串口命令 STEPS=0 会调用），同时保存到备份寄存器 */
void BSP_Pedometer_Reset(void)
{
    uint32_t primask = __get_PRIMASK();

    /* 串口命令任务调用本函数时，步数采样的高优先级任务可能被节拍唤醒；
     * 短暂关中断，保证清零、日期和备份寄存器是一次完整操作。 */
    __disable_irq();
    s_steps = 0UL;
    s_day_index = Pedometer_CurrentDay();
    s_armed = 0U;
    s_resting = 0U;
    Pedometer_SaveSteps();
    __set_PRIMASK(primask);
}
