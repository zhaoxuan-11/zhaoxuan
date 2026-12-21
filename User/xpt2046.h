#ifndef __XPT2046_H
#define __XPT2046_H

#include "stm32f10x.h"

/* ============================================================
 * XPT2046 电阻触摸屏驱动(软件 SPI)
 *
 * 野火指南者标准库引脚:
 *   PENIRQ = PE4  (低电平=按下)  —— 在 key_task.c 初始化
 *   T_CS   = PD13
 *   T_CLK  = PE0
 *   T_DIN  = PE2  (MOSI, STM32 -> XPT2046)
 *   T_DOUT = PE3  (MISO, XPT2046 -> STM32)
 *
 * 这些引脚与 LCD(D0~D15 在 PD/PE7~15, 控制线 PD4/5/7/11) 不冲突:
 *   PD13、PE0、PE2、PE3 均空闲。
 *
 * 用途: 读取触摸点坐标, 判断屏幕上的按钮区域是否被点击。
 * ============================================================ */

#define TP_CS_PORT   GPIOD
#define TP_CS_PIN    GPIO_Pin_13
#define TP_CS_CLK    RCC_APB2Periph_GPIOD

#define TP_CLK_PORT  GPIOE
#define TP_CLK_PIN   GPIO_Pin_0
#define TP_DIN_PORT  GPIOE
#define TP_DIN_PIN   GPIO_Pin_2
#define TP_DOUT_PORT GPIOE
#define TP_DOUT_PIN  GPIO_Pin_3
#define TP_SPI_CLK   RCC_APB2Periph_GPIOE

#define TP_CS_H()    GPIO_SetBits(TP_CS_PORT, TP_CS_PIN)
#define TP_CS_L()    GPIO_ResetBits(TP_CS_PORT, TP_CS_PIN)
#define TP_CLK_H()   GPIO_SetBits(TP_CLK_PORT, TP_CLK_PIN)
#define TP_CLK_L()   GPIO_ResetBits(TP_CLK_PORT, TP_CLK_PIN)
#define TP_DIN_H()   GPIO_SetBits(TP_DIN_PORT, TP_DIN_PIN)
#define TP_DIN_L()   GPIO_ResetBits(TP_DIN_PORT, TP_DIN_PIN)
#define TP_DOUT()    (GPIO_ReadInputDataBit(TP_DOUT_PORT, TP_DOUT_PIN) == Bit_SET ? 1u : 0u)

/* 初始化 SPI 四线(PENIRQ 由 key_task 初始化) */
void XPT2046_Init(void);

/* 读取一次触摸点(已转换到屏幕像素坐标)。返回 1=有效, 0=无效 */
uint8_t XPT2046_ReadXY(uint16_t *px, uint16_t *py);

/* 屏幕按钮区域(240x320 竖屏坐标): 底部横条 */
#define BTN_X0   20u
#define BTN_X1   220u
#define BTN_Y0   268u
#define BTN_Y1   312u

/* 判断坐标是否落在底部按钮区域 */
uint8_t XPT2046_InButton(uint16_t x, uint16_t y);

#endif /* __XPT2046_H */
