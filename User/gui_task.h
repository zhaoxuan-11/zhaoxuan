#ifndef __GUI_TASK_H
#define __GUI_TASK_H

#include "stm32f10x.h"

/* 任务栈/优先级(字,word) —— 统一在 app_config.h 定义,此处不再重复定义 */
/* emWin GUI_Init 调用链深,栈必须足够大(2048 words),否则栈溢出触发 HardFault 死机 */

/* 页面切换共享标志:KEY 任务置位,GUI 任务消费后清零
 *   g_page_req : 1=下一页(K1 或触摸非按钮区)
 *   g_btn_req  : 1=屏幕底部按钮被点击(GUI 据此进入/退出步数页) */
extern volatile uint8_t g_page_req;
extern volatile uint8_t g_btn_req;

/* 任务入口 */
void GUI_TaskEntry(void *pvParameters);

#endif /* __GUI_TASK_H */
