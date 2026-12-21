/*
 * mpu6050.c —— MPU6050 六轴 IMU 软件 I2C 驱动 + 计步算法
 * 目标: STM32F103VET6(野火"指南者")
 *
 * 引脚: 用户把 MPU6050 接在 PB6/PB7, 用普通 GPIO 软件模拟 I2C。
 *   SCL/SDA 顺序由 Init 自动探测(先 PB6=SCL/PB7=SDA, 失败则交换), 接反也能用。
 *
 * 计步算法(晃一下 = 一步):
 *   用三轴加速度的"合成模值"相对重力(1g)的偏离量作为运动强度。
 *   状态机保证一次晃动(加速->减速->回到静止)只计一步:
 *     ARMED(待触发): 运动强度超过高阈值 -> 计一步, 进入 LATCHED
 *     LATCHED(已计数,等待回中): 必须等强度回落到低阈值以下(表示这次晃动结束)
 *                               才回到 ARMED; 期间再怎么抖动都不重复计数
 *   再加最小间隔时间, 杜绝快速连续误触。
 */
#include "stm32f10x.h"
#include "FreeRTOS.h"
#include "task.h"
#include "mpu6050.h"
#include "dht11.h"
#include "app_config.h"

/* ============================================================
 *  软件 I2C 底层(开漏 + 上拉, 标准 100kHz)
 * PB6/PB7 两根线的 SCL/SDA 顺序由 MPU6050_Init 自动探测,
 * 探测结果存下面两个变量(用户不必关心接反)。
 * ============================================================ */
volatile uint16_t g_mpu_scl_pin = GPIO_Pin_6;
volatile uint16_t g_mpu_sda_pin = GPIO_Pin_7;

static void I2C_Delay(void)
{
    /* 72MHz 下约 5us 半周期(每次循环约 9 条指令) */
    volatile uint8_t i = 12u;
    while (i-- > 0u) { __NOP(); }
}

static void SoftI2C_Init(void)
{
    GPIO_InitTypeDef g;
    RCC_APB2PeriphClockCmd(MPU_I2C_CLK, ENABLE);
    /* 开漏输出, 外部模块已带上拉电阻 */
    g.GPIO_Pin   = MPU_I2C_PIN_MASK;
    g.GPIO_Mode  = GPIO_Mode_Out_OD;
    g.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(MPU_I2C_PORT, &g);
    MPU_I2C_SCL_H();
    MPU_I2C_SDA_H();
}

static void I2C_Start(void)
{
    MPU_I2C_SDA_H(); I2C_Delay();
    MPU_I2C_SCL_H(); I2C_Delay();
    MPU_I2C_SDA_L(); I2C_Delay();   /* SCL 高时 SDA 下降沿 = START */
    MPU_I2C_SCL_L(); I2C_Delay();
}

static void I2C_Stop(void)
{
    MPU_I2C_SCL_L(); I2C_Delay();
    MPU_I2C_SDA_L(); I2C_Delay();
    MPU_I2C_SCL_H(); I2C_Delay();
    MPU_I2C_SDA_H(); I2C_Delay();   /* SCL 高时 SDA 上升沿 = STOP */
}

/* 写 1 字节, 返回 0=ACK, 1=NACK */
static uint8_t I2C_WriteByte(uint8_t byte)
{
    uint8_t i, ack;
    for (i = 0u; i < 8u; i++) {
        if (byte & 0x80u) MPU_I2C_SDA_H();
        else              MPU_I2C_SDA_L();
        I2C_Delay();
        MPU_I2C_SCL_H(); I2C_Delay();
        MPU_I2C_SCL_L(); I2C_Delay();
        byte <<= 1;
    }
    /* 第 9 个时钟读 ACK */
    MPU_I2C_SDA_H(); I2C_Delay();   /* 释放 SDA, 由从机拉低 */
    MPU_I2C_SCL_H(); I2C_Delay();
    ack = MPU_I2C_SDA_READ();
    MPU_I2C_SCL_L(); I2C_Delay();
    return ack;
}

/* 读 1 字节, ack=1 发送 ACK(继续读), ack=0 发送 NACK(结束读) */
static uint8_t I2C_ReadByte(uint8_t ack)
{
    uint8_t i, byte = 0u;
    MPU_I2C_SDA_H();                /* 释放总线 */
    for (i = 0u; i < 8u; i++) {
        byte <<= 1;
        MPU_I2C_SCL_H(); I2C_Delay();
        if (MPU_I2C_SDA_READ()) byte |= 1u;
        MPU_I2C_SCL_L(); I2C_Delay();
    }
    if (ack != 0u) MPU_I2C_SDA_L(); else MPU_I2C_SDA_H();
    I2C_Delay();
    MPU_I2C_SCL_H(); I2C_Delay();
    MPU_I2C_SCL_L(); I2C_Delay();
    MPU_I2C_SDA_H(); I2C_Delay();
    return byte;
}

/* 写寄存器 */
static void MPU_WriteReg(uint8_t reg, uint8_t val)
{
    I2C_Start();
    (void)I2C_WriteByte((uint8_t)(MPU6050_ADDR << 1));      /* 设备地址 + 写 */
    (void)I2C_WriteByte(reg);
    (void)I2C_WriteByte(val);
    I2C_Stop();
}

/* 读 WHO_AM_I */
uint8_t MPU6050_WhoAmI(void)
{
    uint8_t id;
    I2C_Start();
    (void)I2C_WriteByte((uint8_t)(MPU6050_ADDR << 1));
    (void)I2C_WriteByte(0x75u);                             /* WHO_AM_I */
    I2C_Start();                                            /* 重复起始 */
    (void)I2C_WriteByte((uint8_t)((MPU6050_ADDR << 1) | 1u)); /* 读 */
    id = I2C_ReadByte(0u);                                  /* NACK 结束 */
    I2C_Stop();
    return id;
}

/* 连续读 len 字节 */
static void MPU_ReadBytes(uint8_t reg, uint8_t len, uint8_t *buf)
{
    uint8_t i;
    I2C_Start();
    (void)I2C_WriteByte((uint8_t)(MPU6050_ADDR << 1));
    (void)I2C_WriteByte(reg);
    I2C_Start();
    (void)I2C_WriteByte((uint8_t)((MPU6050_ADDR << 1) | 1u));
    for (i = 0u; i < len; i++) {
        buf[i] = I2C_ReadByte((uint8_t)(i < (uint8_t)(len - 1u)));
    }
    I2C_Stop();
}

/* 读三轴加速度(±2g) */
void MPU6050_ReadAccel(int16_t *ax, int16_t *ay, int16_t *az)
{
    uint8_t buf[6];
    MPU_ReadBytes(0x3Bu, 6u, buf);                          /* ACCEL_XOUT_H 开始 */
    *ax = (int16_t)(((uint16_t)buf[0] << 8) | buf[1]);
    *ay = (int16_t)(((uint16_t)buf[2] << 8) | buf[3]);
    *az = (int16_t)(((uint16_t)buf[4] << 8) | buf[5]);
}

/* 初始化 MPU6050 */
/* 探测 SCL/SDA 接法: 试 0x68, 返回 1=通信成功 */
static uint8_t MPU_Probe(void)
{
    return (MPU6050_WhoAmI() == MPU6050_ADDR) ? 1u : 0u;
}

void MPU6050_Init(void)
{
    SoftI2C_Init();
    vTaskDelay(pdMS_TO_TICKS(50u));                         /* 上电稳定 */

    /* ---- 自动探测 PB6/PB7 的 SCL/SDA 顺序 ----
     * 先试 SCL=PB6,SDA=PB7; 读不到 0x68 就交换再试。
     * 这样用户无论怎么接都能通信。 */
    g_mpu_scl_pin = GPIO_Pin_6;
    g_mpu_sda_pin = GPIO_Pin_7;
    if (MPU_Probe() == 0u)
    {
        g_mpu_scl_pin = GPIO_Pin_7;
        g_mpu_sda_pin = GPIO_Pin_6;
        (void)MPU_Probe();                                  /* 交换后再探测一次 */
    }

    MPU_WriteReg(0x6Bu, 0x00u);  /* PWR_MGMT_1: 唤醒, 使用内部 8MHz 振荡器 */
    vTaskDelay(pdMS_TO_TICKS(10u));
    MPU_WriteReg(0x1Cu, 0x00u);  /* ACCEL_CONFIG: ±2g (16384 LSB/g) */
    MPU_WriteReg(0x1Bu, 0x00u);  /* GYRO_CONFIG: ±250dps (不用, 但清零) */
    MPU_WriteReg(0x19u, 0x09u);  /* SMPLRT_DIV: 采样率 1kHz/(1+9)=100Hz */
    MPU_WriteReg(0x1Au, 0x06u);  /* CONFIG: DLPF 5Hz, 抗抖动滤波 */
    MPU_WriteReg(0x38u, 0x00u);  /* INT_ENABLE: 禁中断(轮询方式) */
}

/* ============================================================
 *  计步状态机 —— "晃一下只加一步"
 * ============================================================ */
volatile uint32_t g_step_count = 0u;

/* 运动强度阈值: 用加速度模值平方与 (1g)^2 的偏离表示, 避免开方 */
/* 静止时模值≈16384, 偏离≈0; 晃动时会明显超过 1g */
#define STEP_MAG_BASE_LSB    16384L
/* 触发阈值: 合成加速度超过 1.55g 判为一次晃动开始 */
#define STEP_ON_SQ   ((int64_t)(STEP_MAG_BASE_LSB) * 155L / 100L * STEP_MAG_BASE_LSB * 155L / 100L)
/* 回中阈值: 降到 1.25g 以下才认为这次晃动结束(滞回, 防抖) */
#define STEP_OFF_SQ  ((int64_t)(STEP_MAG_BASE_LSB) * 125L / 100L * STEP_MAG_BASE_LSB * 125L / 100L)
#define STEP_MIN_GAP_MS   300u    /* 两步最小间隔, 防快速误触 */

typedef enum {
    STEP_ARMED = 0u,     /* 待触发: 强度超阈值 -> 计一步 */
    STEP_LATCHED         /* 已计一步, 等待回中才能重新触发 */
} StepState;

static StepState   s_step_state  = STEP_ARMED;
static uint32_t    s_last_step_ms = 0u;

void MPU6050_StepProcess(int16_t ax, int16_t ay, int16_t az)
{
    int32_t  m2;
    int64_t  mag_sq;
    uint32_t now;

    /* mag^2 = ax^2+ay^2+az^2, 用 int64 防溢出 */
    mag_sq = (int64_t)ax * ax + (int64_t)ay * ay + (int64_t)az * az;
    m2 = (mag_sq > (int64_t)0x7FFFFFFF) ? (int32_t)0x7FFFFFFF : (int32_t)mag_sq;
    (void)m2;

    now = xTaskGetTickCount();    /* 1kHz, 单位 ms */

    if (s_step_state == STEP_ARMED)
    {
        if ((mag_sq > STEP_ON_SQ) && ((uint32_t)(now - s_last_step_ms) >= STEP_MIN_GAP_MS))
        {
            g_step_count++;
            s_last_step_ms = now;
            s_step_state = STEP_LATCHED;   /* 锁定, 等这次晃动结束 */
        }
    }
    else  /* STEP_LATCHED */
    {
        /* 必须回落到低阈值以下(即晃动结束、恢复接近静止)才解锁 */
        if (mag_sq < STEP_OFF_SQ)
        {
            s_step_state = STEP_ARMED;
        }
    }
}

/* ============================================================
 *  任务入口: 100Hz 采样 + 计步
 * ============================================================ */
void MPU6050_TaskEntry(void *pvParameters)
{
    int16_t ax, ay, az;
    uint8_t id;

    (void)pvParameters;

    MPU6050_Init();
    id = MPU6050_WhoAmI();

    DHT11_Lock();
    DHT11_SendString("\r\n[MPU6050] WHO_AM_I=0x");
    DHT11_SendByte((uint16_t)('0' + ((id >> 4) & 0xFu)));
    DHT11_SendByte((uint16_t)('0' + (id & 0xFu)));
    if (id == MPU6050_ADDR) DHT11_SendString(" OK");
    else                    DHT11_SendString(" FAIL(check wiring)");
    DHT11_Unlock();

    for (;;)
    {
        MPU6050_ReadAccel(&ax, &ay, &az);
        MPU6050_StepProcess(ax, ay, az);
        vTaskDelay(pdMS_TO_TICKS(10u));    /* 100Hz */
    }
}
