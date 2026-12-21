#ifndef __APP_CONFIG_H
#define __APP_CONFIG_H

#include "stm32f10x.h"

/* ============ 任务参数 ============
 * 栈大小单位是"字"(word),STM32 上是 4 字节。
 * 优先级数值越大越高,configMAX_PRIORITIES=5,故只能用 0~4。 */
#define DHT11_TASK_STACK     256u
#define KEY_TASK_STACK       128u
#define LED_TASK_STACK       128u
#define BEEP_TASK_STACK      128u
#define MPU6050_TASK_STACK   256u

#define DHT11_TASK_PRIO      2u      /* 温湿度:2s 一次,内部读取会阻塞,优先级居中 */
#define KEY_TASK_PRIO        4u      /* 按键:要跟手,给最高 */
#define LED_TASK_PRIO        2u      /* 七色灯:600ms 换色,不紧急 */
#define BEEP_TASK_PRIO       2u      /* 蜂鸣器:响 120ms,不紧急 */
#define MPU6050_TASK_PRIO    2u      /* MPU6050:100Hz 采样计步,不紧急 */

/* ============ 任务周期参数 ============ */
#define DHT11_SAMPLE_INTERVAL   2000u    /* 温湿度上报间隔 2s */
#define LED_COLOR_HOLD_MS       600u     /* 七色灯每色保持 600ms */
#define BEEP_ON_MS              120u     /* 蜂鸣器单次响 120ms */

/* ============ 四个任务入口(分别在 4 个独立 .c 文件中实现) ============
 * 对标老师 Task09:led_task.c / key_task.c / beep_task.c / dht11_task.c */
void DHT11_TaskEntry(void *pvParameters);   /* dht11_task.c —— 温湿度采集 + 串口上报 */
void KEY_TaskEntry(void *pvParameters);     /* key_task.c   —— 扫描 K1/K2,设置共享标志 */
void LED_TaskEntry(void *pvParameters);     /* led_task.c   —— 七色灯循环显示 */
void BEEP_TaskEntry(void *pvParameters);    /* beep_task.c  —— 蜂鸣器响 120ms */
void GUI_TaskEntry(void *pvParameters);     /* gui_task.c   —— 液晶显示 + K1/触摸切页 */
void MPU6050_TaskEntry(void *pvParameters); /* mpu6050.c    —— 六轴 IMU 计步(晃一下加一步) */

/* ============ GUI 任务参数 ============ */
#define GUI_TASK_STACK       4096u   /* emWin GUI_Init+绘图调用链深,小栈会溢出触发 HardFault */
#define GUI_TASK_PRIO        3u

/* ============ DHT11 -> GUI 共享读数(gui_task.c 定义) ============ */
extern volatile uint8_t g_gui_humi_int;
extern volatile uint8_t g_gui_humi_dec;
extern volatile uint8_t g_gui_temp_int;
extern volatile uint8_t g_gui_temp_dec;
extern volatile uint8_t g_gui_temp_neg;
extern volatile uint8_t g_gui_data_ok;

/* ============ 任务间共享状态 ============
 * 定义在 dht11.c(底层模块),加 volatile 防止编译器把读写优化掉 */
extern volatile uint8_t g_led_on;        /* 七色灯开关:KEY 写,LED 读 */
extern volatile uint8_t g_beep_req;      /* 蜂鸣器请求:KEY 置 1,BEEP 读后清零 */

/* ============ 串口互斥锁 ============
 * 多个任务都可能 printf,先 DHT11_Lock() 再发送,发完 DHT11_Unlock(),
 * 避免两条消息在串口上半截交替。锁在 DHT11_Init 里创建。 */
void DHT11_Lock(void);
void DHT11_Unlock(void);

#endif /* __APP_CONFIG_H */
