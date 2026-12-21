/*
 * 任务文件：beep_task.c —— 蜂鸣器任务
 * 目标：STM32F103VET6（野火"指南者"）
 *
 * 等待 KEY 任务置位 g_beep_req,响 120ms 后自动关闭。
 * 响铃延时用 vTaskDelay 让出 CPU,期间 KEY/LED/采集任务照常运行。
 */
#include "stm32f10x.h"
#include "FreeRTOS.h"
#include "task.h"
#include "dht11.h"
#include "app_config.h"

/* ============================================================
 *  任务入口：BEEP 蜂鸣器
 * ============================================================ */
void BEEP_TaskEntry(void *pvParameters)
{
    (void)pvParameters;

    for (;;)
    {
        if (g_beep_req != 0u)
        {
            g_beep_req = 0u;      /* 取走请求,避免重复响 */
            BEEP_ON();
            vTaskDelay(pdMS_TO_TICKS(BEEP_ON_MS));
            BEEP_OFF();
        }
        vTaskDelay(pdMS_TO_TICKS(10u));
    }
}
