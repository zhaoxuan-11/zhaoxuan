#ifndef __DHT11_H
#define __DHT11_H

#include "stm32f10x.h"

/*
 * 野火"指南者" STM32F103VET6 —— DHT11 温湿度 + 按键控制综合 DEMO
 *
 * 原理图连接（野火指南者 2020-05-06 原理图第 3 页）：
 *   DHT11 DATA -> PE6（板载上拉，默认不焊传感器，需外接 DHT11 模块）
 *   USART1 TX  -> PA9（板载 CH340，接电脑 USB，115200 8N1）
 *   KEY1       -> PA0(WKUP)，按下=高电平
 *   KEY2       -> PC13，按下=高电平
 *   RGB 七色灯 -> R:PB5 G:PB0 B:PB1，共阳低电平点亮
 *   蜂鸣器     -> PA8，高电平响
 *
 * FreeRTOS 多任务版:功能拆成 4 个独立任务,任务入口在 app_config.h 声明：
 *   DHT11_TaskEntry —— 每 2s 采集温湿度并上报
 *   KEY_TaskEntry   —— 扫描 K1(七色灯开关) / K2(蜂鸣器请求)
 *   LED_TaskEntry   —— 七色灯每 600ms 换色
 *   BEEP_TaskEntry  —— 蜂鸣器响 120ms 后自动关闭
 * 用法：main() 中先 DHT11_Init(),再 xTaskCreate 创建上述任务,最后启动调度器。
 * 底层延时用 DWT、不占 SysTick,不定义中断函数,与 FreeRTOS 时基无冲突。
 */
typedef struct
{
    uint8_t humidity_int;      /* 湿度整数部分，单位 %RH */
    uint8_t humidity_dec;      /* 湿度小数部分 */
    uint8_t temperature_int;   /* 温度整数部分，单位 ℃ */
    uint8_t temperature_dec;   /* 温度小数部分（已去掉符号位） */
    uint8_t temperature_neg;   /* 1=负温度，0=正温度 */
} DHT11_Data_TypeDef;

/* 初始化：PE6 单总线、USART1、按键/七色灯/蜂鸣器 GPIO、DWT 时基 */
void DHT11_Init(void);

/* 单次读取 DHT11：0=成功，1=无应答/超时，2=校验错误 */
uint8_t DHT11_Read(DHT11_Data_TypeDef *data);

/* 任务入口声明：见 app_config.h(由 main.c 创建任务时引用) */

#endif /* __DHT11_H */
