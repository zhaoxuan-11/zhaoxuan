/**
  * @file    bsp_xpt2046_lcd.h
  * @brief   XPT2046 触摸驱动占位实现
  *
  * 本项目使用按键 K1/K2 控制屏幕，不使用触摸屏。
  * STemWin 的 GUI_X_Touch_Analog.c 需要引用 XPT2046_ReadAdc_Fliter(),
  * 这里提供一个返回固定值的空实现,保证链接通过;触摸功能不可用但不影响显示。
  * 若将来要启用触摸,把本文件换成野火官方 bsp_xpt2046_lcd.c/.h 即可。
  */
#ifndef __BSP_XPT2046_LCD_H
#define __BSP_XPT2046_LCD_H

#include "stm32f10x.h"

#define macXPT2046_CHANNEL_X   0u
#define macXPT2046_CHANNEL_Y   1u

static uint16_t XPT2046_ReadAdc_Fliter(uint8_t channel)
{
    (void)channel;
    return 0u;   /* 无触摸:始终返回 0 */
}

#endif /* __BSP_XPT2046_LCD_H */
