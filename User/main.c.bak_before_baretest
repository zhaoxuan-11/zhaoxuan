/**
  * @file    main.c
  * @brief   野火"指南者" STM32F103VET6 —— FreeRTOS 多任务入口(对标老师 Task09)
  *
  * main 只做三件事:硬件初始化 -> 创建任务 -> 启动调度器,自己不再干循环里的活。
  * 每个功能一个独立 .c 文件(对标老师 Task09 的 *_task.c 结构)：
  *   - dht11_task.c :每 2s 采集温湿度并用 USART1 上报
  *   - key_task.c   :高频扫描 K1/K2,置位共享标志
  *   - led_task.c   :七色灯每 600ms 换色
 *   - beep_task.c  :蜂鸣器响 120ms 后自动关闭
 *   - gui_task.c   :STemWin 液晶显示(K1 切页),显示温湿度/姓名/学号
 * 底层硬件驱动在 dht11.c 与 User/lcd/,任务参数/共享标志在 app_config.h。
  * 空闲任务由内核自动创建。
  *
  * 外设连接:
  *   DHT11 DATA -> PE6;USART1 TX/RX -> PA9/PA10(115200 8N1)
  *   K1 -> PA0(按下七色灯亮/灭)  K2 -> PC13(按下蜂鸣器响 120ms)
  */
#include "stm32f10x.h"
#include "FreeRTOS.h"
#include "task.h"
#include "dht11.h"
#include "app_config.h"

int main(void)
{
    /* FreeRTOS 在 Cortex-M3 上要求 4 位抢占优先级、0 位子优先级。
     * configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY=5,本工程无其它中断参与调度,
     * 用 Group_4 不会破坏任何现有外设。 */
    NVIC_PriorityGroupConfig(NVIC_PriorityGroup_4);

    /* 一次性硬件初始化:DHT11、USART1、按键、七色灯、蜂鸣器、DWT 时基、
     * 以及串口互斥量,全部在这里完成(调度器启动之前)。 */
    DHT11_Init();

    /* ---- 创建子任务 ---- */
    xTaskCreate(DHT11_TaskEntry,
                "DHT11",
                DHT11_TASK_STACK,
                NULL,
                DHT11_TASK_PRIO,
                NULL);

    xTaskCreate(KEY_TaskEntry,
                "KEY",
                KEY_TASK_STACK,
                NULL,
                KEY_TASK_PRIO,
                NULL);

    xTaskCreate(LED_TaskEntry,
                "LED",
                LED_TASK_STACK,
                NULL,
                LED_TASK_PRIO,
                NULL);

    xTaskCreate(BEEP_TaskEntry,
                "BEEP",
                BEEP_TASK_STACK,
                NULL,
                BEEP_TASK_PRIO,
                NULL);

    xTaskCreate(GUI_TaskEntry,
                "GUI",
                GUI_TASK_STACK,
                NULL,
                GUI_TASK_PRIO,
                NULL);

    /* 启动调度器;正常情况不会返回 */
    vTaskStartScheduler();

    /* 若堆内存不足导致调度器启动失败,会落到这里 */
    for (;;)
    {
    }
}
