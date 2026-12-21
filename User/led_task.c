/*
 * 任务文件：led_task.c —— 七色灯任务
 * 目标：STM32F103VET6（野火"指南者"）
 *
 * 只读 g_led_on 共享标志:关灯时休眠,开灯时每 600ms 换一色。
 * 换色用 vTaskDelay 而非忙等,DHT11 采集阻塞时灯照常循环。
 *
 * 注意:原单任务版里 KEY 按 K1 会把 s_color_index 清零;拆分后 LED 任务
 * 无法感知这个动作,因此改为 LED 任务自己在"关->开"边沿把索引复位,
 * 效果一致且职责更清晰(显示状态归 LED 任务自己管)。
 */
#include "stm32f10x.h"
#include "FreeRTOS.h"
#include "task.h"
#include "dht11.h"
#include "app_config.h"

/* ---- 本任务私有状态 ---- */
static uint8_t s_color_index  = 0u;
static uint8_t s_led_on_prev  = 0u;   /* 上一次的开关状态,用于检测关->开边沿 */

/* ============================================================
 *  任务入口：LED 七色灯
 * ============================================================ */
void LED_TaskEntry(void *pvParameters)
{
    (void)pvParameters;

    for (;;)
    {
        if (g_led_on == 0u)
        {
            LED_SetColor(0u);
            s_led_on_prev = 0u;
            vTaskDelay(pdMS_TO_TICKS(20u));   /* 关灯时低频轮询标志 */
            continue;
        }

        /* 关->开边沿:从第一色重新开始 */
        if (s_led_on_prev == 0u)
        {
            s_color_index = 0u;
            s_led_on_prev = 1u;
        }

        LED_SetColor(seven_colors[s_color_index]);
        s_color_index = (uint8_t)((s_color_index + 1u) % 7u);
        vTaskDelay(pdMS_TO_TICKS(LED_COLOR_HOLD_MS));
    }
}
