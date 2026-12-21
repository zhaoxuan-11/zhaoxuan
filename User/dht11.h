#ifndef __DHT11_H
#define __DHT11_H

#include "stm32f10x.h"

/*
 * 野火"指南者" STM32F103VET6 —— 底层硬件驱动头(纯驱动,不含任务逻辑)
 *
 * 这是"硬件底层层":只放引脚定义、DHT11 读取、串口发送、LED/按键/蜂鸣器底层操作。
 * 具体业务被拆成 4 个独立任务文件(见 app_config.h):
 *   dht11_task.c / key_task.c / led_task.c / beep_task.c
 *
 * 原理图连接：
 *   DHT11 DATA -> PE6(板载上拉)   USART1 TX/RX -> PA9/PA10(115200 8N1)
 *   KEY1 -> PA0(按下=高)  KEY2 -> PC13(按下=高)
 *   RGB  -> PB5/PB0/PB1 共阳(低电平点亮)   BEEP -> PA8(高电平响)
 *
 * 时基用 DWT(DYCCNT),不占 SysTick、不定义中断函数,与 FreeRTOS 时基无冲突。
 */

/* ---------------- 数据类型 ---------------- */
typedef struct
{
    uint8_t humidity_int;      /* 湿度整数部分，单位 %RH */
    uint8_t humidity_dec;      /* 湿度小数部分 */
    uint8_t temperature_int;   /* 温度整数部分，单位 ℃ */
    uint8_t temperature_dec;   /* 温度小数部分（已去掉符号位） */
    uint8_t temperature_neg;   /* 1=负温度，0=正温度 */
} DHT11_Data_TypeDef;

/* ---------------- 引脚定义(供各任务文件使用) ---------------- */
#define KEY1_PORT               GPIOA
#define KEY1_PIN                GPIO_Pin_0      /* PA0，按下=高 */
#define KEY2_PORT               GPIOC
#define KEY2_PIN                GPIO_Pin_13     /* PC13，按下=高 */

#define LED_PORT                GPIOB
#define LED_R_PIN               GPIO_Pin_5
#define LED_G_PIN               GPIO_Pin_0
#define LED_B_PIN               GPIO_Pin_1
#define LED_ALL_PIN             (LED_R_PIN | LED_G_PIN | LED_B_PIN)

#define BEEP_PORT               GPIOA
#define BEEP_PIN                GPIO_Pin_8      /* 高电平响 */
#define BEEP_ON()               GPIO_SetBits(BEEP_PORT, BEEP_PIN)
#define BEEP_OFF()              GPIO_ResetBits(BEEP_PORT, BEEP_PIN)

/* 共阳：通道 bit=1 表示点亮(输出低) */
#define C_RED                   (0x01u)
#define C_GREEN                 (0x02u)
#define C_BLUE                  (0x04u)
extern const uint8_t seven_colors[7];

/* ---------------- 底层 API(实现在 dht11.c) ---------------- */
void    DHT11_Init(void);
uint8_t DHT11_Read(DHT11_Data_TypeDef *data);

/* 串口发送(任务需加锁后调用) */
void DHT11_SendByte(uint16_t ch);
void DHT11_SendString(const char *str);
void DHT11_SendDec(uint8_t val);

/* 七色灯底层 */
void LED_SetColor(uint8_t color);

/* 按键检测：返回 1 表示一次新的按下(上升沿 + 20ms 消抖) */
uint8_t KEY_Check(GPIO_TypeDef *port, uint16_t pin,
                  uint8_t *last_level, uint32_t *edge_ms);

#endif /* __DHT11_H */
