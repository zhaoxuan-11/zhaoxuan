/**
  * @file    main.c
  * @brief   野火"指南者" STM32F103VET6 —— 工程统一入口（协调所有模块）
  *
  * 【协调运行说明】
  * User 目录及工程目录下的几个模块控制的是同一批硬件：
  *   key_exti.c          -> 中断版：KEY1 控七色灯、KEY2 控蜂鸣器（本任务要求）
  *   key_rgb_beep.c      -> 轮询版：功能与中断版完全相同
  *   fengming.c          -> SOS 蜂鸣器（同样占用 PA8）
  *   main_key_rgb_beep.c -> 旧备用入口（入口函数已改名，不参与调度）
  *
  * 若让它们同时真正运行，会互相抢占同一批 GPIO 和 SysTick，必然冲突。
  * 因此这里用 DEMO_SEL 选择"当前运行哪一套"：同一时刻只有一套接管硬件，
  * 既互不冲突，又能随时切换查看每个模块的效果。
 *   DEMO_SEL = 1  -> 中断版（默认，满足本任务"必须用中断"的要求）
 *   DEMO_SEL = 2  -> 轮询版 key_rgb_beep
 *   DEMO_SEL = 3  -> SOS 蜂鸣器 fengming
 *   DEMO_SEL = 4  -> 串口回响 usart_echo（USART1，PA9/PA10，115200）
 *   DEMO_SEL = 5  -> DHT11 温湿度 + K1七色灯 + K2蜂鸣器（当前，USART1 115200）
 *
 * 所有 .c 文件都已加入工程参与编译（无雪花）；未被选中的模块不会被调用，
  * 因此不会干扰硬件，代码也全部保留。
  *
  * 原理图连接：
  *   KEY1 -> PA0(WKUP) 按下=高电平，EXTI0 上升沿；KEY2 -> PC13 按下=高电平，EXTI13 上升沿
 *   RGB  -> R:PB5 G:PB0 B:PB1 共阳低电平点亮；BEEP -> PA8 高电平响
 *   DHT11 DATA -> PE6（板载上拉，默认不焊传感器）；USART1 TX/RX -> PA9/PA10
 *   K1 -> PA0 按下亮七色灯(PB5/PB0/PB1)  K2 -> PC13 按下蜂鸣器(PA8)响
 */
#include "stm32f10x.h"

/* ============ 运行模块选择：改这里的数字即可切换 ============ */
#ifndef DEMO_SEL
#define DEMO_SEL   5      /* 1=中断按键 2=轮询 3=SOS蜂鸣器 4=串口回响 5=DHT11(当前) */
#endif

#if   (DEMO_SEL == 1)
#include "key_exti.h"
#elif (DEMO_SEL == 2)
#include "key_rgb_beep.h"
#elif (DEMO_SEL == 3)
#include "beep_sos.h"
#elif (DEMO_SEL == 4)
#include "usart_echo.h"
#elif (DEMO_SEL == 5)
#include "dht11.h"
#endif

/* 简单毫秒延时（仅 DEMO 3 使用；SysTick 轮询，不占用中断） */
#if (DEMO_SEL == 3)
static void delay_ms(uint32_t ms)
{
    uint32_t reload = (SystemCoreClock / 1000u) - 1u;
    while (ms-- > 0u)
    {
        SysTick->LOAD = reload;
        SysTick->VAL  = 0u;
        SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_ENABLE_Msk;
        while ((SysTick->CTRL & SysTick_CTRL_COUNTFLAG_Msk) == 0u) { }
        SysTick->CTRL = 0u;
    }
}
#endif

int main(void)
{
#if (DEMO_SEL == 1)
    /* 中断版：按键由 EXTI 中断处理，主循环只跑七色灯 */
    KEY_EXTI_Init();
    while (1)
    {
        KEY_EXTI_Task();
    }

#elif (DEMO_SEL == 2)
    /* 轮询版：主循环里扫描按键 */
    KEY_RGB_BEEP_Init();
    while (1)
    {
        KEY_RGB_BEEP_Task();
    }

#elif (DEMO_SEL == 3)
    /* SOS 蜂鸣器演示 */
    BEEP_SOS_Init();
    while (1)
    {
        BEEP_SOS_Play();
        delay_ms(1000u);
    }

#elif (DEMO_SEL == 4)
    /* 串口回响：收到什么就原样发回，回响在 USART1 接收中断中完成 */
    USART_ECHO_Init();
    while (1)
    {
        USART_ECHO_Task();
    }

#elif (DEMO_SEL == 5)
    /* DHT11 温湿度 + K1 七色灯 + K2 蜂鸣器，均通过 USART1 反馈到调试助手 */
    DHT11_Init();
    while (1)
    {
        DHT11_Task();
    }
#endif
}
