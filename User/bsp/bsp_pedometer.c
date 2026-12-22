/**
 * @file    bsp_pedometer.c
 * @brief   MPU6050 晃动计步：晃动一次记一步，静止后才允许下一次
 *
 * 算法（50Hz 采样，MPU6050 ±4g，8192 LSB/g）：
 *   1. 三轴分别用一阶低通（alpha=1/64）估计重力分量 gx/gy/gz，
 *      线性加速度 dx=ax-gx、dy=ay-gy、dz=az-gz；
 *   2. dyn = sqrt(dx^2 + dy^2 + dz^2)，与安装方向无关，
 *      无论上下、左右还是前后晃都能检测到（不再只看合加速度大小）；
 *   3. dyn 超过 SHAKE 阈值记一步并立即锁定；短暂静止（约 180ms）
 *      或超过 1.2s 后重新允许下一次，避免手持微抖时永远无法再次触发；
 *   4. 步数写入内部 Flash 的两个保留页（追加记录+校验，双页轮换），
 *      掉电/关机重启也能恢复；BKP_DR4/DR5 仍同步保存作为备份；
 *   5. 自动按天统计：每次采样检查 RTC 日期，跨过零点后步数自动清零，
 *      无需按键或串口命令；同一天内复位/重新上电继续累计。
 *
 * 阈值可通过下面的宏按实际佩戴方式微调。
 */
#include "bsp_pedometer.h"
#include "stm32f10x_flash.h"

/* dyn 单位是加速度原始码值：8192 = 1g；按手持轻晃调试结果降低门槛 */
#define PEDOMETER_SHAKE_RAW      850L    /* 约 0.104g：线性加速度峰值触发阈值 */
#define PEDOMETER_REST_RAW       450L    /* 约 0.055g：低于此值视为短暂静止 */
#define PEDOMETER_REST_MS        180UL   /* 静止 180ms 即可重新准备计步 */
#define PEDOMETER_MIN_STEP_MS    250UL   /* 两次计步最小间隔，过滤单次晃动的多峰 */
#define PEDOMETER_FORCE_REARM_MS 1200UL  /* 手持一直微抖时的强制重新准备间隔 */
#define PEDOMETER_GRAVITY_SHIFT  6U      /* 重力基线低通 alpha = 1/(1<<6) = 1/64 */
#define PEDOMETER_GAP_RESET_MS   200UL   /* 采样中断超过 200ms，重置滤波器 */

/* 备份域寄存器：DR1~DR3 已被 RTC 使用 */
#define PEDOMETER_BKP_STEPS_L    BKP_DR4
#define PEDOMETER_BKP_STEPS_H    BKP_DR5
#define PEDOMETER_BKP_MAGIC      BKP_DR6
#define PEDOMETER_BKP_DAY        BKP_DR7
#define PEDOMETER_BKP_MAGIC_VAL  0x5A3DU   /* v2：增加自动日切所需的日期记录 */
#define PEDOMETER_DAY_CHECK_MS   1000UL    /* 每 1 秒检查一次是否跨天 */

/* Flash 持久化：链接器已把 512KB 的最后 4KB 保留（IROM Size=0x7F000）。
 * 两个 2KB 页交替追加 20 字节记录，一页写满才擦除另一页，避免每次计步都擦页；
 * 掉电写坏的最后一条记录会被校验丢掉，之前最新的有效记录仍可恢复。 */
#define PEDOMETER_FLASH_PAGE0    0x0807F000UL
#define PEDOMETER_FLASH_PAGE1    0x0807F800UL
#define PEDOMETER_FLASH_MAGIC    0x50454432UL
#define PEDOMETER_FLASH_BYTES    20UL
#define PEDOMETER_FLASH_SLOTS    (2048U / PEDOMETER_FLASH_BYTES)

typedef struct
{
    uint32_t magic;
    uint32_t seq;
    uint32_t steps;
    uint32_t steps_inv;
    uint32_t day;
} PedometerFlashRecord;

static volatile uint32_t s_steps = 0UL;
static int32_t  s_gx = 0L;
static int32_t  s_gy = 0L;
static int32_t  s_gz = 0L;
static uint32_t s_last_sample_ms = 0UL;
static uint32_t s_rest_start_ms = 0UL;
static uint32_t s_last_step_ms = 0UL;
static uint32_t s_last_day_check_ms = 0UL;
static int16_t  s_last_ax = 0;
static int16_t  s_last_ay = 0;
static int16_t  s_last_az = 0;
static uint32_t s_last_dyn = 0UL;
static uint16_t s_day_index = 0U;
static uint8_t  s_has_sample = 0U;
static uint8_t  s_armed = 0U;      /* 1=已准备好，晃动超阈值就记一步 */
static uint8_t  s_resting = 0U;    /* 1=当前加速度处于静止范围内 */
static uint32_t s_flash_page = PEDOMETER_FLASH_PAGE0;
static uint16_t s_flash_slot = 0U;
static uint32_t s_flash_seq = 0UL;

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

/* 读取并校验一条 Flash 步数记录。单条 20 字节：
 * magic、序号、步数、步数取反、day(低16位) + ~day(高16位)。 */
static uint8_t Pedometer_FlashRead(uint32_t addr, PedometerFlashRecord *rec)
{
    const volatile uint32_t *p = (const volatile uint32_t *)addr;
    uint16_t day;

    rec->magic = p[0];
    rec->seq = p[1];
    rec->steps = p[2];
    rec->steps_inv = p[3];
    rec->day = p[4];
    if (rec->magic != PEDOMETER_FLASH_MAGIC)
    {
        return 0U;
    }
    if ((rec->steps_inv != (rec->steps ^ 0xFFFFFFFFUL)) ||
        (rec->steps > 100000000UL))
    {
        return 0U;
    }
    day = (uint16_t)(rec->day & 0xFFFFUL);
    if ((uint16_t)(rec->day >> 16) != (uint16_t)(~day))
    {
        return 0U;
    }
    return 1U;
}

static uint16_t Pedometer_FlashFirstFree(uint32_t page)
{
    uint16_t slot;

    for (slot = 0U; slot < PEDOMETER_FLASH_SLOTS; slot++)
    {
        if (*(const volatile uint32_t *)(page + (uint32_t)slot * PEDOMETER_FLASH_BYTES) ==
            0xFFFFFFFFUL)
        {
            return slot;
        }
    }
    return (uint16_t)PEDOMETER_FLASH_SLOTS;
}

/* 扫描两个保留页，返回序号最大的有效记录并定位下一页空槽 */
static uint8_t Pedometer_FlashRestore(uint32_t *steps, uint16_t *day)
{
    PedometerFlashRecord rec;
    uint32_t best_seq = 0UL;
    uint32_t best_steps = 0UL;
    uint32_t best_page = PEDOMETER_FLASH_PAGE0;
    uint16_t best_day = 0U;
    uint8_t found = 0U;
    uint8_t page_no;
    uint16_t slot;
    uint32_t page;

    for (page_no = 0U; page_no < 2U; page_no++)
    {
        page = (page_no == 0U) ? PEDOMETER_FLASH_PAGE0 : PEDOMETER_FLASH_PAGE1;
        for (slot = 0U; slot < PEDOMETER_FLASH_SLOTS; slot++)
        {
            if (*(const volatile uint32_t *)(page + (uint32_t)slot * PEDOMETER_FLASH_BYTES) ==
                0xFFFFFFFFUL)
            {
                continue;
            }
            if (Pedometer_FlashRead(page + (uint32_t)slot * PEDOMETER_FLASH_BYTES, &rec) != 0U)
            {
                if ((found == 0U) || (rec.seq > best_seq))
                {
                    found = 1U;
                    best_seq = rec.seq;
                    best_steps = rec.steps;
                    best_day = (uint16_t)(rec.day & 0xFFFFUL);
                    best_page = page;
                }
            }
        }
    }
    if (found == 0U)
    {
        s_flash_page = PEDOMETER_FLASH_PAGE0;
        s_flash_slot = 0U;
        s_flash_seq = 0UL;
        return 0U;
    }
    s_flash_page = best_page;
    s_flash_seq = best_seq;
    s_flash_slot = Pedometer_FlashFirstFree(best_page);
    *steps = best_steps;
    *day = best_day;
    return 1U;
}

/* 追加一条步数记录；页满时先擦另一个保留页，上一页的有效记录仍在 */
static uint8_t Pedometer_FlashAppend(void)
{
    uint32_t words[5];
    uint32_t addr;
    uint32_t next_page;
    uint32_t primask;
    uint16_t slot;
    uint16_t day_copy;
    uint8_t i;
    uint8_t ok = 1U;
    PedometerFlashRecord verify;

    if (s_flash_slot >= PEDOMETER_FLASH_SLOTS)
    {
        next_page = (s_flash_page == PEDOMETER_FLASH_PAGE0) ?
                    PEDOMETER_FLASH_PAGE1 : PEDOMETER_FLASH_PAGE0;
        primask = __get_PRIMASK();
        __disable_irq();
        FLASH_Unlock();
        FLASH_ClearFlag(FLASH_FLAG_EOP | FLASH_FLAG_PGERR | FLASH_FLAG_WRPRTERR);
        ok = (FLASH_ErasePage(next_page) == FLASH_COMPLETE) ? 1U : 0U;
        FLASH_Lock();
        __set_PRIMASK(primask);
        if (ok == 0U)
        {
            return 0U;
        }
        s_flash_page = next_page;
        s_flash_slot = 0U;
    }

    slot = s_flash_slot;
    addr = s_flash_page + (uint32_t)slot * PEDOMETER_FLASH_BYTES;
    s_flash_seq++;
    if (s_flash_seq == 0UL)
    {
        s_flash_seq = 1UL;
    }
    day_copy = s_day_index;
    words[0] = PEDOMETER_FLASH_MAGIC;
    words[1] = s_flash_seq;
    words[2] = s_steps;
    words[3] = s_steps ^ 0xFFFFFFFFUL;
    words[4] = (uint32_t)day_copy | ((uint32_t)(uint16_t)(~day_copy) << 16);

    primask = __get_PRIMASK();
    __disable_irq();
    FLASH_Unlock();
    FLASH_ClearFlag(FLASH_FLAG_EOP | FLASH_FLAG_PGERR | FLASH_FLAG_WRPRTERR);
    for (i = 0U; i < 5U; i++)
    {
        if (FLASH_ProgramWord(addr + (uint32_t)i * 4UL, words[i]) != FLASH_COMPLETE)
        {
            ok = 0U;
            break;
        }
    }
    FLASH_Lock();
    __set_PRIMASK(primask);
    s_flash_slot = (uint16_t)(slot + 1U);
    if (ok == 0U)
    {
        return 0U;
    }
    if ((Pedometer_FlashRead(addr, &verify) == 0U) ||
        (verify.seq != words[1]) || (verify.steps != s_steps))
    {
        return 0U;
    }
    return 1U;
}

static void Pedometer_SaveSteps(void)
{
    BKP_WriteBackupRegister(PEDOMETER_BKP_STEPS_L, (uint16_t)(s_steps & 0xFFFFUL));
    BKP_WriteBackupRegister(PEDOMETER_BKP_STEPS_H, (uint16_t)((s_steps >> 16) & 0xFFFFUL));
    BKP_WriteBackupRegister(PEDOMETER_BKP_DAY, s_day_index);
    BKP_WriteBackupRegister(PEDOMETER_BKP_MAGIC, PEDOMETER_BKP_MAGIC_VAL);
    (void)Pedometer_FlashAppend();
}

/* RTC 计数器以 2026-01-01 00:00:00 为 0，每 86400 秒为一天 */
static uint16_t Pedometer_CurrentDay(void)
{
    return (uint16_t)(RTC_GetCounter() / 86400UL);
}

/* 上电调用一次：优先从 Flash 恢复，BKP 作为旧固件/备用来源 */
void BSP_Pedometer_Init(void)
{
    uint32_t saved = 0UL;
    uint16_t saved_day = 0U;
    uint16_t today;
    uint8_t restored;

    RCC_APB1PeriphClockCmd(RCC_APB1Periph_PWR | RCC_APB1Periph_BKP, ENABLE);
    PWR_BackupAccessCmd(ENABLE);
    today = Pedometer_CurrentDay();

    restored = Pedometer_FlashRestore(&saved, &saved_day);
    if (restored == 0U)
    {
        if (BKP_ReadBackupRegister(PEDOMETER_BKP_MAGIC) == PEDOMETER_BKP_MAGIC_VAL)
        {
            saved = ((uint32_t)BKP_ReadBackupRegister(PEDOMETER_BKP_STEPS_H) << 16) |
                    (uint32_t)BKP_ReadBackupRegister(PEDOMETER_BKP_STEPS_L);
            saved_day = BKP_ReadBackupRegister(PEDOMETER_BKP_DAY);
            restored = 1U;
        }
    }

    /* 只恢复同一天的步数；当 RTC 因后备电池掉电回到更早日期时，
     * saved_day > today，也保留 Flash 中的当天会话步数，等 RTC 走回该天。 */
    if ((restored != 0U) && (saved <= 100000000UL) &&
        ((saved_day == today) || (saved_day > today)))
    {
        s_steps = saved;
        s_day_index = saved_day;
    }
    else
    {
        s_steps = 0UL;
        s_day_index = today;
    }

    Pedometer_SaveSteps();   /* 写入 BKP 并追加 Flash 记录，固化当前会话状态 */

    s_gx = 0L;
    s_gy = 0L;
    s_gz = 0L;
    s_last_sample_ms = 0UL;
    s_rest_start_ms = 0UL;
    s_last_step_ms = 0UL;
    s_last_day_check_ms = 0UL;
    s_last_ax = 0;
    s_last_ay = 0;
    s_last_az = 0;
    s_last_dyn = 0UL;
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
        if (today > s_day_index)
        {
            s_day_index = today;
            s_steps = 0UL;
            s_armed = 1U;
            s_resting = 1U;
            s_rest_start_ms = now_ms;
            s_last_step_ms = now_ms;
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
        s_last_ax = ax;
        s_last_ay = ay;
        s_last_az = az;
        s_last_dyn = 0UL;
        s_last_sample_ms = now_ms;
        s_rest_start_ms = now_ms;
        s_last_step_ms = now_ms;
        s_has_sample = 1U;
        /* 上电/断点恢复后不再强制等待 600ms 静止：首帧不计数，但下一帧即可响应晃动 */
        s_armed = 1U;
        s_resting = 1U;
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
    s_last_ax = ax;
    s_last_ay = ay;
    s_last_az = az;
    s_last_dyn = dyn;

    if (dyn < PEDOMETER_REST_RAW)
    {
        if (s_resting == 0U)
        {
            s_resting = 1U;
            s_rest_start_ms = now_ms;
        }
        else if ((s_armed == 0U) &&
                 ((now_ms - s_rest_start_ms) >= PEDOMETER_REST_MS) &&
                 ((now_ms - s_last_step_ms) >= PEDOMETER_MIN_STEP_MS))
        {
            s_armed = 1U;   /* 短暂静止后允许下一次晃动计一步 */
        }
    }
    else
    {
        s_resting = 0U;   /* 还在晃动（或刚受到冲击），重新开始计静止时间 */
    }

    /* 手持时可能一直有轻微抖动，始终达不到 REST_RAW；超时后也允许再次计步，
     * 防止一次计步后永久锁死。 */
    if ((s_armed == 0U) &&
        ((now_ms - s_last_step_ms) >= PEDOMETER_FORCE_REARM_MS))
    {
        s_armed = 1U;
    }

    if ((s_armed != 0U) && (dyn > PEDOMETER_SHAKE_RAW))
    {
        s_steps++;
        s_armed = 0U;     /* 锁定，等待短暂静止或超时后再允许下一次 */
        s_resting = 0U;
        s_last_step_ms = now_ms;
        Pedometer_SaveSteps();
    }

    s_last_sample_ms = now_ms;
    return s_steps;
}

uint32_t BSP_Pedometer_GetSteps(void)
{
    return s_steps;
}

void BSP_Pedometer_GetDebug(BSP_Pedometer_Debug_t *out)
{
    if (out == 0)
    {
        return;
    }
    out->ax = s_last_ax;
    out->ay = s_last_ay;
    out->az = s_last_az;
    out->dyn = s_last_dyn;
    out->steps = s_steps;
    out->armed = s_armed;
    out->resting = s_resting;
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
    s_armed = 1U;
    s_resting = 1U;
    s_rest_start_ms = s_last_sample_ms;
    s_last_step_ms = s_last_sample_ms;
    Pedometer_SaveSteps();
    __set_PRIMASK(primask);
}
