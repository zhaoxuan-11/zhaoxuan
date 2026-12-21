#ifndef __MPU6050_H
#define __MPU6050_H

#include "stm32f10x.h"

/* ============================================================
 * MPU6050 六轴 IMU 驱动(软件模拟 I2C, 不占用硬件 I2C1)
 *
 * 引脚(用户接线): PB6 = SCL, PB7 = SDA, AD0 接地(地址 0x68)
 * 说明: 按用户实际接线, MPU6050 的 SCL/SDA 接在 PB6/PB7。
 *       指南者 FSMC 用 PD/PE/PG, USART1 默认 PA9/PA10, 均不占用 PB6/PB7,
 *       故用普通 GPIO 软件模拟 I2C 即可。
 *
 * 用途: 三轴加速度计 -> 计步(晃一下只加一步)
 * ============================================================ */

/* ---- 软件 I2C 引脚 ----
 * PB6 / PB7 两根线, SCL/SDA 顺序由 MPU6050_Init 自动探测:
 * 先试 SCL=PB6,SDA=PB7, 读 WHO_AM_I 失败则自动交换, 用户不必关心接反。 */
#define MPU_I2C_PORT          GPIOB
#define MPU_I2C_CLK           RCC_APB2Periph_GPIOB
#define MPU_I2C_PIN_MASK      (GPIO_Pin_6 | GPIO_Pin_7)

/* 实际 SCL/SDA 引脚号, 自动探测后确定(mpu6050.c 定义) */
extern volatile uint16_t g_mpu_scl_pin;
extern volatile uint16_t g_mpu_sda_pin;

#define MPU_I2C_SCL_H()       GPIO_SetBits(MPU_I2C_PORT, g_mpu_scl_pin)
#define MPU_I2C_SCL_L()       GPIO_ResetBits(MPU_I2C_PORT, g_mpu_scl_pin)
#define MPU_I2C_SDA_H()       GPIO_SetBits(MPU_I2C_PORT, g_mpu_sda_pin)
#define MPU_I2C_SDA_L()       GPIO_ResetBits(MPU_I2C_PORT, g_mpu_sda_pin)
#define MPU_I2C_SDA_READ()    (GPIO_ReadInputDataBit(MPU_I2C_PORT, g_mpu_sda_pin) == Bit_SET ? 1u : 0u)

/* MPU6050 7 位地址(AD0 接地) */
#define MPU6050_ADDR          0x68u

/* ---- 加速度量程 ±2g: 灵敏度 16384 LSB/g ---- */
#define MPU_ACC_1G_LSB        16384

void     MPU6050_Init(void);
uint8_t  MPU6050_WhoAmI(void);                       /* 返回 0x68 表示通信正常 */
void     MPU6050_ReadAccel(int16_t *ax, int16_t *ay, int16_t *az);

/* 计步: 每次采样调用一次, 内部状态机保证"晃动一次只计一步" */
void     MPU6050_StepProcess(int16_t ax, int16_t ay, int16_t az);

/* 步数(mpu6050.c 定义, GUI 任务读显示) */
extern volatile uint32_t g_step_count;

/* 任务入口 */
void MPU6050_TaskEntry(void *pvParameters);

#endif /* __MPU6050_H */
