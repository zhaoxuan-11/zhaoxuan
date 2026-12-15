#ifndef __USART_ECHO_H
#define __USART_ECHO_H

#include "stm32f10x.h"

/*
 * 野火"指南者" STM32F103VET6 —— 串口命令控制模块（七色灯 + 蜂鸣器）
 *
 * 功能（在野火多功能调试助手里输入数字命令）：
 *   输入 1 -> 七色灯亮（红绿蓝黄青品红白循环，每色精准 500ms）
 *   输入 2 -> 灯灭
 *   输入 3 -> 蜂鸣器响（持续响，直到收到 0）
 *   输入 0 -> 灯灭 + 蜂鸣器不响
 *   ★ 末命令判定：发一串数字只执行最后一个。例：321 → 只执行 1（灯亮），
 *     不会执行 3（蜂鸣器响）；发单个数字则执行这一个。
 *     中断只记录末字符，静默 50ms 无新字符后主循环才执行并回显该字符；
 *     助手自动追加的 \r \n 会被忽略。
 *
 * 原理图连接：
 *   USART1_TX -> PA9，USART1_RX -> PA10（板载 CH340，APB2）
 *   RGB 七色灯 -> R:PB5 G:PB0 B:PB1，共阳低电平点亮
 *   蜂鸣器 -> PA8，高电平响
 *
 * 通信参数：115200 bps，8N1。
 * 定时：SysTick 1ms 中断累加时基，七色灯按时间戳精准每 500ms 换色。
 *
 * 用法：main() 中先 USART_ECHO_Init()，while(1) 中循环调用 USART_ECHO_Task()。
 */
void USART_ECHO_Init(void);
void USART_ECHO_Task(void);

#endif /* __USART_ECHO_H */
