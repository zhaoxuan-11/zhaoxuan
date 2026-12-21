/*
 * 任务文件：key_task.c —— 按键扫描任务
 * 目标：STM32F103VET6（野火"指南者"）
 *
 * 5ms 扫一次按键(优先级最高,保证跟手),消抖由 KEY_Check 内部时间戳完成。
 *   K1      -> 置位 g_page_req,GUI 任务切到下一页(原七色灯开关功能改为独立常亮循环)
 *   触摸屏  -> 同样置位 g_page_req,效果等同 K1(XPT2046 的 PENIRQ,不读坐标)
 *   K2      -> 置位 g_beep_req 共享标志(BEEP 任务消费)
 * 本任务不直接点灯/响铃/画图,只置标志,由 GUI/LED/BEEP 任务各自响应。
 */
#include "stm32f10x.h"
#include "FreeRTOS.h"
#include "task.h"
#include "dht11.h"
#include "app_config.h"
#include "gui_task.h"

/* ---- 按键状态:仅本任务访问,无需 volatile ---- */
static uint8_t  s_key1_last    = 0u;
static uint32_t s_key1_edge_ms = 0u;
static uint8_t  s_key2_last    = 0u;
static uint32_t s_key2_edge_ms = 0u;

/* ---- 触摸屏 XPT2046 PENIRQ(野火指南者标准库定义) ----
 * PE4: 未触摸=高, 触摸按下=低(低电平有效)。
 * 需求只需"触摸=切页", 与 K1 等效, 故不初始化模拟 SPI / 不读坐标 / 不校准,
 * 仅检测 PENIRQ 下降沿即可, 最可靠。 */
#define TP_PENIRQ_PORT   GPIOE
#define TP_PENIRQ_PIN    GPIO_Pin_4
#define TP_PENIRQ_CLK    RCC_APB2Periph_GPIOE

static uint8_t  s_tp_last    = 1u;    /* 上拉输入, 空闲为高 */
static uint32_t s_tp_edge_ms = 0u;

/* 触摸检测: 返回 1 表示一次新的按下(下降沿 + 20ms 消抖) */
static uint8_t TP_Check(void)
{
    uint8_t level;
    uint8_t pressed = 0u;
    uint32_t now;

    level = (GPIO_ReadInputDataBit(TP_PENIRQ_PORT, TP_PENIRQ_PIN) == Bit_SET) ? 1u : 0u;
    now   = xTaskGetTickCount();      /* configTICK_RATE_HZ=1000, 单位 ms */

    if (level != s_tp_last)
    {
        s_tp_last    = level;
        s_tp_edge_ms = now;           /* 电平变化, 重新计时消抖 */
    }

    /* PENIRQ 低电平有效: 按下并稳定 20ms 判为一次有效触摸 */
    if ((level == 0u) && (s_tp_edge_ms != 0u) &&
        (uint32_t)(now - s_tp_edge_ms) >= 20u)
    {
        pressed      = 1u;
        s_tp_edge_ms = 0u;            /* 本次已处理, 避免长按重复触发 */
    }
    if (level == 1u)
    {
        s_tp_edge_ms = 0u;            /* 松开后允许下一次 */
    }
    return pressed;
}

/* ============================================================
 *  任务入口：KEY 扫描
 * ============================================================ */
void KEY_TaskEntry(void *pvParameters)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    (void)pvParameters;

    /* 初始化触摸 PENIRQ: PE4 上拉输入(未触摸被拉高, 触摸时 XPT2046 拉低) */
    RCC_APB2PeriphClockCmd(TP_PENIRQ_CLK, ENABLE);
    GPIO_InitStructure.GPIO_Pin   = TP_PENIRQ_PIN;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_IPU;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(TP_PENIRQ_PORT, &GPIO_InitStructure);

    /* 七色灯保持独立循环,不再由 K1 开关 */
    g_led_on = 1u;

    for (;;)
    {
        /* ---- K1：切换液晶显示页面 ---- */
        if (KEY_Check(KEY1_PORT, KEY1_PIN, &s_key1_last, &s_key1_edge_ms) != 0u)
        {
            g_page_req = 1u;   /* 通知 GUI 任务切页 */

            DHT11_Lock();
            DHT11_SendString("\r\n[KEY1] Switch LCD page");
            DHT11_Unlock();
        }

        /* ---- 触摸屏：效果等同 K1,切页 ---- */
        if (TP_Check() != 0u)
        {
            g_page_req = 1u;   /* 通知 GUI 任务切页(与 K1 同一标志) */

            DHT11_Lock();
            DHT11_SendString("\r\n[TOUCH] Switch LCD page");
            DHT11_Unlock();
        }

        /* ---- K2：只置位请求,蜂鸣器交给独立的 BEEP 任务处理 ---- */
        if (KEY_Check(KEY2_PORT, KEY2_PIN, &s_key2_last, &s_key2_edge_ms) != 0u)
        {
            g_beep_req = 1u;   /* 通知 BEEP 任务响一声 */

            DHT11_Lock();
            DHT11_SendString("\r\n[KEY2] BEEP");
            DHT11_Unlock();
        }

        vTaskDelay(pdMS_TO_TICKS(5u));
    }
}
