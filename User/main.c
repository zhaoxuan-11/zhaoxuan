/**
  * @file    main.c
  * @brief   野火"指南者" STM32F103VET6 —— FreeRTOS 入口
  *
  * 本版本把原裸机 DEMO_SEL=5 的 DHT11 温湿度项目移植为 FreeRTOS 任务：
  *   - DHT11 任务：温湿度采集 + K1 七色灯 + K2 蜂鸣器，USART1 115200 反馈
  *   - 空闲任务由内核自动创建
  *
  * 原裸机工程的其它模块（key_exti / key_rgb_beep / fengming / usart_echo /
  * main_key_rgb_beep）仍保留在工程中参与编译，但未被调用，避免抢占同一批 GPIO。
  * 若以后要并发运行，可仿照 DHT11_TaskEntry 用 xTaskCreate 逐个包装，
  * 但需注意这些模块共用 PB5/PB0/PB1 七色灯、PA8 蜂鸣器与 USART1。
  *
  * 原理图连接：
  *   DHT11 DATA -> PE6；USART1 TX/RX -> PA9/PA10
  *   K1 -> PA0（按下亮七色灯 PB5/PB0/PB1）  K2 -> PC13（按下蜂鸣器 PA8 响）
  */
#include "stm32f10x.h"
#include "FreeRTOS.h"
#include "task.h"
#include "dht11.h"

/* ============ DHT11 任务 ============ */
static void DHT11_TaskEntry(void *pvParameters)
{
    (void)pvParameters;

    /* 外设初始化只在任务开始时做一次 */
    DHT11_Init();

    for (;;)
    {
        DHT11_Task();
        /* DHT11_Task 内部为非阻塞轮询，5ms 让出 CPU 一次 */
        vTaskDelay(pdMS_TO_TICKS(5u));
    }
}

int main(void)
{
    /* 创建 DHT11 任务：栈 256 字，优先级 2 */
    xTaskCreate(DHT11_TaskEntry,
                "DHT11",
                256,
                NULL,
                2,
                NULL);

    /* 启动调度器；正常情况不会返回 */
    vTaskStartScheduler();

    /* 若堆内存不足导致调度器启动失败，会落到这里 */
    for (;;)
    {
    }
}
