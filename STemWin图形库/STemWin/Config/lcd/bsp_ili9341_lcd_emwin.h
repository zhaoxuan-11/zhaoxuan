/**
  * @file    bsp_ili9341_lcd_emwin.h
  * @brief   STemWin LCDConf_FlexColor.c 使用的显示适配器头文件
  *
  * 本文件把野火指南者的 ILI9341/ST7789V 底层驱动
  * (User/lcd/bsp_ili9341_lcd.h) 重新暴露给 emWin 配置文件。
  * LCDConf_FlexColor.c 通过 #include "./lcd/bsp_ili9341_lcd_emwin.h" 引入,
  * 其中包含如下宏/函数声明:
  *   macILI9341_Default_Max_Width / macILI9341_Default_Max_Heigth
  *   macFSMC_ILI9341_REG / macFSMC_ILI9341_RAM
  *   lcdid / LCDID_ILI9341 / LCDID_ST7789V / ILI9341_Init()
  */
#ifndef __BSP_ILI9341_LCD_EMWIN_H
#define __BSP_ILI9341_LCD_EMWIN_H

#include "bsp_ili9341_lcd.h"

#endif /* __BSP_ILI9341_LCD_EMWIN_H */
