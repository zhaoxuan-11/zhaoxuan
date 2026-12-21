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
 * 功能（DEMO_SEL = 5）：
 *   1) 每 2s 采集一次 DHT11 温湿度，通过串口打印到野火多功能调试助手；
 *   2) 按 K1：七色灯亮并红→绿→蓝→黄→青→品红→白循环（每色 600ms），再按熄灭；
 *   3) 按 K2：蜂鸣器响 120ms；
 *   按键在主循环轮询并用时间戳消抖，不占用 EXTI/SysTick 中断，
 *   因此不会与工程里的 key_exti.c / usart_echo.c 产生中断函数冲突。
 *
 * 用法：
 *   main() 中 DHT11_Init()，while(1) 中循环调用 DHT11_Task()。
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

/* 周期任务：温湿度上报 + K1 七色灯 + K2 蜂鸣器（非阻塞） */
void DHT11_Task(void);

#endif /* __DHT11_H */
