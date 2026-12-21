#ifndef __KEY_EXTI_H
#define __KEY_EXTI_H

#include "stm32f10x.h"

/*
 * 野火"指南者" STM32F103VET6 —— 外部中断按键模块
 *
 * 原理图连接（《野火_指南者原理图_2020-05-06.pdf》核对结果）：
 *   KEY1 -> PA0 (WKUP)  按下 = 高电平，EXTI0 上升沿触发
 *   KEY2 -> PC13        按下 = 高电平，EXTI13 上升沿触发
 *   RGB  -> R:PB5  G:PB0  B:PB1  共阳(接3V3)，低电平点亮
 *   BEEP -> PA8         S8050 驱动，高电平响
 *
 * 功能：
 *   KEY1：按一下七色灯亮并循环(红/黄/绿/青/蓝/品红/白)，再按一下灭
 *   KEY2：按一下蜂鸣器响一声
 *
 * 用法：main() 中先调用 KEY_EXTI_Init()，之后 while(1) 调用 KEY_EXTI_Task()。
 *       按键响应完全在 EXTI 中断中完成，主循环只负责灯的循环显示。
 */

void KEY_EXTI_Init(void);
void KEY_EXTI_Task(void);

#endif /* __KEY_EXTI_H */
