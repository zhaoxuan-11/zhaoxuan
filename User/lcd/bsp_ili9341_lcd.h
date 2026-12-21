/**
  * @file    bsp_ili9341_lcd.h
  * @brief   野火"指南者" STM32F103VET6 —— ILI9341/ST7789V 液晶底层驱动(FSMC)
  *
  * 硬件连接(野火指南者开发板 + 3.2寸电阻触摸液晶模块):
  *   FSMC_D[15:0] -> PD14/PD15/PD0/PD1/PE7~PE15/PD8~PD10
  *   FSMC_NE1(片选, Bank1 NOR/SRAM1)     -> LCD_CS
  *   FSMC_A16 (地址线, 16位总线时右移一位) -> LCD_RS(D/CX)
  *   FSMC_NOE / FSMC_NWE                 -> LCD_RD / LCD_WR
  *   PE1 -> LCD_RST(低电平复位)   PD12 -> LCD_BK(背光,低电平点亮)
  *   分辨率 240x320, ILI9341 用 GUICC_565, ST7789V 用 GUICC_M565。
  *
  * 注意: 16位总线访问 Bank1 NOR/SRAM1 (0x60000000) 时,
  *       FSMC_A16 对应 HADDR[17], 地址偏移 = 1 << (16+1) = 0x20000 字节。
  */
#ifndef __BSP_ILI9341_LCD_H
#define __BSP_ILI9341_LCD_H

#include "stm32f10x.h"

/* ---------------- FSMC Bank1 NOR/SRAM1 (NE1) 访问地址 ---------------- */
/* 写命令: A16=0; 写数据: A16=1 -> 字节地址偏移 0x20000 */
#define macFSMC_ILI9341_REG    (*(volatile uint16_t *)0x60000000u)
#define macFSMC_ILI9341_RAM    (*(volatile uint16_t *)0x60020000u)

/* ---------------- 控制引脚 ---------------- */
#define macILI9341_RST_PORT    GPIOE
#define macILI9341_RST_PIN     GPIO_Pin_1
#define macILI9341_RST_CLK     RCC_APB2Periph_GPIOE

#define macILI9341_BL_PORT     GPIOD
#define macILI9341_BL_PIN      GPIO_Pin_12
#define macILI9341_BL_CLK      RCC_APB2Periph_GPIOD

#define ILI9341_RST_SET()      GPIO_SetBits(macILI9341_RST_PORT, macILI9341_RST_PIN)
#define ILI9341_RST_CLR()      GPIO_ResetBits(macILI9341_RST_PORT, macILI9341_RST_PIN)
/* 野火指南者: LCD_BK(PD12) 低电平打开背光, 高电平关闭 */
#define ILI9341_BL_ON()        GPIO_ResetBits(macILI9341_BL_PORT, macILI9341_BL_PIN)
#define ILI9341_BL_OFF()       GPIO_SetBits(macILI9341_BL_PORT, macILI9341_BL_PIN)

/* ---------------- 分辨率 ---------------- */
#define macILI9341_Default_Max_Width   240u
#define macILI9341_Default_Max_Heigth  320u

/* ---------------- LCD ID ---------------- */
#define LCDID_ILI9341          0x9341u
#define LCDID_ST7789V          0x8552u   /* ST7789V 读 ID 常为 0x8552/0x7789 */

extern uint16_t lcdid;

/* ---------------- RGB565 颜色 ---------------- */
#define LCD_COLOR_BLACK   0x0000u
#define LCD_COLOR_WHITE   0xFFFFu
#define LCD_COLOR_BLUE    0x001Fu
#define LCD_COLOR_RED     0xF800u
#define LCD_COLOR_GREEN   0x07E0u
#define LCD_COLOR_YELLOW  0xFFE0u
#define LCD_COLOR_CYAN    0x07FFu

/* ---------------- API ---------------- */
void     ILI9341_Init(void);
uint16_t ILI9341_ReadID(void);
void     ILI9341_GPIO_Config(void);
void     ILI9341_FSMC_Config(void);

/* 绘图原语(不依赖 emWin) */
void     LCD_FillRect(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1, uint16_t color);
void     LCD_Clear(uint16_t color);
void     LCD_DrawChar(uint16_t code, uint16_t x, uint16_t y,
                      uint16_t fg, uint16_t bg, uint8_t transparent);
uint16_t LCD_DrawStr(const uint16_t *s, uint16_t x, uint16_t y,
                     uint16_t fg, uint16_t bg);

#endif /* __BSP_ILI9341_LCD_H */
