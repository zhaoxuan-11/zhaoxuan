#ifndef __USART_ECHO_H
#define __USART_ECHO_H

#include "stm32f10x.h"

/*
 * 野火"指南者" STM32F103VET6 —— 串口回响（Echo）模块
 *
 * 功能（末字符回送）：
 *   发送一串数字 -> 只回最后一个数字。  例：12345677654321 → 回 1
 *   发送单个数字 -> 回这一个数字。      例：5 → 回 5
 *   串口助手自动追加的 \r \n 会被忽略，不会当成"最后一个字符"。
 *   实现：中断记录末字符，主循环做静默判定（50ms 无新字符即回送）。
 *
 * 原理图连接：
 *   USART1_TX -> PA9  （复用推挽输出，接板载 CH340 的 RXD）
 *   USART1_RX -> PA10 （浮空输入，接板载 CH340 的 TXD）
 *   USART1 挂载在 APB2 总线。
 *
 * 通信参数：
 *   115200 bps，8 位数据位，1 位停止位，无校验，无硬件流控（8N1）。
 *
 * 实现方式：
 *   中断接收（RXNE），收到 1 字节立刻在中断服务函数里写回 DR 发回，
 *   因此回响是自动的、无需主循环参与。
 *
 * 用法：
 *   main() 中先调用 USART_ECHO_Init()，之后 while(1) 可空转，
 *   或调用 USART_ECHO_Task()（预留接口，当前无需处理）。
 */
void USART_ECHO_Init(void);
void USART_ECHO_Task(void);

#endif /* __USART_ECHO_H */
