/*
 * 任务文件：key_task.c —— 按键扫描任务
 * 目标：STM32F103VET6（野火"指南者"）
 *
 * 5ms 扫一次按键(优先级最高,保证跟手),消抖由 KEY_Check 内部时间戳完成。
 *   K1 -> 翻转 g_led_on 共享标志(LED 任务消费),顺带点亮第一色
 *   K2 -> 置位 g_beep_req 共享标志(BEEP 任务消费)
 * 本任务不直接点灯/响铃,只置标志,由 LED/BEEP 任务各自响应 —— 任务解耦。
 */
#include "stm32f10x.h"
#include "FreeRTOS.h"
#include "task.h"
#include "dht11.h"
#include "app_config.h"

/* ---- 按键状态:仅本任务访问,无需 volatile ---- */
static uint8_t  s_key1_last    = 0u;
static uint32_t s_key1_edge_ms = 0u;
static uint8_t  s_key2_last    = 0u;
static uint32_t s_key2_edge_ms = 0u;

/* ============================================================
 *  任务入口：KEY 扫描
 * ============================================================ */
void KEY_TaskEntry(void *pvParameters)
{
    (void)pvParameters;

    for (;;)
    {
        /* ---- K1：七色灯亮/灭切换 ---- */
        if (KEY_Check(KEY1_PORT, KEY1_PIN, &s_key1_last, &s_key1_edge_ms) != 0u)
        {
            g_led_on = (uint8_t)(g_led_on == 0u ? 1u : 0u);

            DHT11_Lock();
            if (g_led_on != 0u)
            {
                LED_SetColor(C_RED);   /* 开灯:先亮第一色,之后 LED 任务接管换色 */
                DHT11_SendString("\r\n[KEY1] 7-color LED ON");
            }
            else
            {
                LED_SetColor(0u);
                DHT11_SendString("\r\n[KEY1] 7-color LED OFF");
            }
            DHT11_Unlock();
        }

        /* ---- K2：只置位请求,蜂鸣器交给独立的 BEEP 任务处理 ---- */
        if (KEY_Check(KEY2_PORT, KEY2_PIN, &s_key2_last, &s_key2_edge_ms) != 0u)
        {
            g_beep_req = 1u;   /* 通知 BEEP 任务响一声 */
        }

        vTaskDelay(pdMS_TO_TICKS(5u));
    }
}
