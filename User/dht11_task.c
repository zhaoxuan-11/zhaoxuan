/*
 * 任务文件：dht11_task.c —— DHT11 温湿度采集上报任务
 * 目标：STM32F103VET6（野火"指南者"）
 *
 * 每 2s 采集一次温湿度并通过 USART1 上报。DHT11_Read 内部用 DWT 阻塞
 * 约 25ms,放在独立任务里,阻塞期间调度器会切到 KEY/LED/BEEP 任务,
 * 按键响应不受采集拖累 —— 这正是从裸机单循环拆成多任务的收益。
 *
 * 底层硬件操作(初始化/读取/串口发送)在 dht11.c,本文件只描述任务流程。
 */
#include "stm32f10x.h"
#include "FreeRTOS.h"
#include "task.h"
#include "dht11.h"
#include "app_config.h"

/* ============================================================
 *  任务入口：DHT11 采集上报
 * ============================================================ */
void DHT11_TaskEntry(void *pvParameters)
{
    DHT11_Data_TypeDef data;
    uint8_t ret;
    TickType_t xLastWake = xTaskGetTickCount();

    (void)pvParameters;

    for (;;)
    {
        ret = DHT11_Read(&data);

        /* 把最新读数写入共享变量,GUI 任务据此刷新屏幕 */
        if (ret == 0u)
        {
            g_gui_humi_int  = data.humidity_int;
            g_gui_humi_dec  = data.humidity_dec;
            g_gui_temp_int  = data.temperature_int;
            g_gui_temp_dec  = data.temperature_dec;
            g_gui_temp_neg  = data.temperature_neg;
            g_gui_data_ok   = 1u;
        }
        else
        {
            g_gui_data_ok   = 0u;
        }

        DHT11_Lock();   /* 串口加锁:整条消息发完才让给别的任务 */
        if (ret == 0u)
        {
            DHT11_SendString("\r\n[DHT11] Humidity: ");
            DHT11_SendDec(data.humidity_int);
            DHT11_SendByte((uint16_t)'.');
            DHT11_SendDec(data.humidity_dec);
            DHT11_SendString(" %RH | Temperature: ");
            if (data.temperature_neg != 0u)
            {
                DHT11_SendByte((uint16_t)'-');
            }
            DHT11_SendDec(data.temperature_int);
            DHT11_SendByte((uint16_t)'.');
            DHT11_SendDec(data.temperature_dec);
            DHT11_SendString(" C | Checksum OK");
        }
        else if (ret == 1u)
        {
            DHT11_SendString("\r\n[DHT11] No response. Check PE6 wiring/power.");
        }
        else
        {
            DHT11_SendString("\r\n[DHT11] Checksum error, data discarded.");
        }
        DHT11_Unlock();

        /* 相对延时:以本任务唤醒时刻为基准,2s 周期稳定,不受执行耗时影响 */
        vTaskDelayUntil(&xLastWake, pdMS_TO_TICKS(DHT11_SAMPLE_INTERVAL));
    }
}
