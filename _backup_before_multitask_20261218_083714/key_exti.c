/*
 * 模块：key_exti.c —— KEY1/KEY2 外部中断 + 七色灯 + 蜂鸣器
 * 目标：STM32F103VET6（野火"指南者"）
 *
 * 按键检测使用 EXTI 外部中断（非轮询），符合任务"必须用中断机制"的要求。
 * GPIO 用标准库配置；AFIO/EXTI/NVIC 用寄存器直接配置，无需把
 * stm32f10x_exti.c 加入工程。
 */

#include "key_exti.h"

/* ---------------- 引脚定义（按原理图） ---------------- */
#define KEY1_PORT               GPIOA
#define KEY1_PIN                GPIO_Pin_0      /* PA0，按下 = 高电平 */
#define KEY1_CLK                RCC_APB2Periph_GPIOA
#define KEY2_PORT               GPIOC
#define KEY2_PIN                GPIO_Pin_13     /* PC13，按下 = 高电平 */
#define KEY2_CLK                RCC_APB2Periph_GPIOC

#define LED_PORT                GPIOB
#define LED_R_PIN               GPIO_Pin_5      /* PB5 红 */
#define LED_G_PIN               GPIO_Pin_0      /* PB0 绿 */
#define LED_B_PIN               GPIO_Pin_1      /* PB1 蓝 */
#define LED_ALL_PIN             (LED_R_PIN | LED_G_PIN | LED_B_PIN)
#define LED_CLK                 RCC_APB2Periph_GPIOB

#define BEEP_PORT               GPIOA
#define BEEP_PIN                GPIO_Pin_8      /* PA8，高电平响 */
#define BEEP_CLK                RCC_APB2Periph_GPIOA

#define BEEP_ON()               GPIO_SetBits(BEEP_PORT, BEEP_PIN)
#define BEEP_OFF()              GPIO_ResetBits(BEEP_PORT, BEEP_PIN)

/* ---------------- 参数 ---------------- */
#define COLOR_HOLD_MS           600u    /* 每种颜色持续时间 */
#define DEBOUNCE_MS             20u     /* 消抖延时 */
#define BEEP_ON_MS              120u    /* 蜂鸣器响一声时长 */

/* 共阳：某通道"点亮"= 输出低电平；bit=1 表示该通道点亮 */
#define C_RED                   (0x01u)
#define C_GREEN                 (0x02u)
#define C_BLUE                  (0x04u)

/* 七色顺序：红→黄→绿→青→蓝→品红→白 */
static const uint8_t seven_colors[7] =
{
    C_RED,
    C_RED  | C_GREEN,
    C_GREEN,
    C_GREEN | C_BLUE,
    C_BLUE,
    C_RED  | C_BLUE,
    C_RED  | C_GREEN | C_BLUE
};

/* ---------------- 状态变量（中断与主循环共享） ---------------- */
static volatile uint8_t s_led_on      = 0u;   /* 0=灭, 1=亮 */
static volatile uint8_t s_color_index = 0u;

/* ---------------- 毫秒延时（SysTick 轮询，不占用 SysTick 中断） ---------------- */
static void Delay_ms(uint32_t ms)
{
    uint32_t reload;

    if (SystemCoreClock > 1000u)
    {
        reload = SystemCoreClock / 1000u - 1u;
    }
    else
    {
        reload = 71999u;   /* 兜底：72MHz */
    }

    while (ms-- > 0u)
    {
        SysTick->LOAD = reload;
        SysTick->VAL  = 0u;
        SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_ENABLE_Msk;
        while ((SysTick->CTRL & SysTick_CTRL_COUNTFLAG_Msk) == 0u)
        {
        }
        SysTick->CTRL = 0u;
    }
}

/* ---------------- 设置 RGB 颜色 ---------------- */
/* color bits 中为 1 的通道输出低电平(点亮)，其余输出高电平(熄灭) */
static void LED_SetColor(uint8_t color)
{
    /* 先全部熄灭（输出高） */
    GPIO_SetBits(LED_PORT, LED_ALL_PIN);

    /* 需要点亮的通道输出低 */
    if (color & C_RED)   { GPIO_ResetBits(LED_PORT, LED_R_PIN); }
    if (color & C_GREEN) { GPIO_ResetBits(LED_PORT, LED_G_PIN); }
    if (color & C_BLUE)  { GPIO_ResetBits(LED_PORT, LED_B_PIN); }
}

static void BEEP_BeepOnce(void)
{
    BEEP_ON();
    Delay_ms(BEEP_ON_MS);
    BEEP_OFF();
}

/* ============================================================
 *  KEY_EXTI_Init：初始化 GPIO + EXTI + NVIC
 * ============================================================ */
void KEY_EXTI_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    /* 1) 使能时钟：GPIOA/GPIOB/GPIOC + AFIO */
    RCC_APB2PeriphClockCmd(KEY1_CLK | KEY2_CLK | LED_CLK | BEEP_CLK |
                           RCC_APB2Periph_AFIO, ENABLE);

    /* PC13 属于备份域，需开 PWR 时钟并允许访问备份寄存器 */
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_PWR, ENABLE);
    PWR_BackupAccessCmd(ENABLE);

    /* 2) KEY1(PA0)、KEY2(PC13)：浮空输入
     *    原理图：按键接 3V3，另有 4.7K 下拉到 GND，
     *    故未按下为低、按下为高，采用上升沿触发。 */
    GPIO_InitStructure.GPIO_Pin   = KEY1_PIN;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_IN_FLOATING;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(KEY1_PORT, &GPIO_InitStructure);

    GPIO_InitStructure.GPIO_Pin = KEY2_PIN;
    GPIO_Init(KEY2_PORT, &GPIO_InitStructure);

    /* 3) RGB LED：推挽输出，默认全灭（输出高） */
    GPIO_InitStructure.GPIO_Pin   = LED_ALL_PIN;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_Out_PP;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(LED_PORT, &GPIO_InitStructure);
    GPIO_SetBits(LED_PORT, LED_ALL_PIN);

    /* 4) 蜂鸣器：推挽输出，默认关 */
    GPIO_InitStructure.GPIO_Pin = BEEP_PIN;
    GPIO_Init(BEEP_PORT, &GPIO_InitStructure);
    BEEP_OFF();

    /* ---------- EXTI 配置（寄存器直接操作，不需 stm32f10x_exti.c） ---------- */
    /* PA0 -> EXTI0：AFIO_EXTICR1 的 EXTI0[3:0] = 0x0 (GPIOA) */
    AFIO->EXTICR[0] &= ~((uint32_t)0x0F << (4 * 0));

    /* PC13 -> EXTI13：AFIO_EXTICR4 的 EXTI13[7:4] = 0x2 (GPIOC) */
    AFIO->EXTICR[3] &= ~((uint32_t)0x0F << (4 * 1));
    AFIO->EXTICR[3] |=  ((uint32_t)0x02 << (4 * 1));

    /* 允许 EXTI0 与 EXTI13 中断 */
    EXTI->IMR |=  ((uint32_t)1 << 0) | ((uint32_t)1 << 13);

    /* 上升沿触发（按下=高电平），关闭下降沿 */
    EXTI->RTSR |= ((uint32_t)1 << 0) | ((uint32_t)1 << 13);
    EXTI->FTSR &= ~(((uint32_t)1 << 0) | ((uint32_t)1 << 13));

    /* 清除残留挂起标志（写 1 清零） */
    EXTI->PR = ((uint32_t)1 << 0) | ((uint32_t)1 << 13);

    /* ---------- NVIC 配置 ----------
     * EXTI0_IRQn      = 6  -> ISER[0] bit6
     * EXTI15_10_IRQn  = 40 -> ISER[1] bit8  (40-32=8)
     */
    NVIC->ISER[0] |= ((uint32_t)1 << 6);
    NVIC->ISER[1] |= ((uint32_t)1 << 8);

    /* 初始状态：灯灭 */
    s_led_on      = 0u;
    s_color_index = 0u;
    LED_SetColor(0u);
}

/* ============================================================
 *  KEY_EXTI_Task：主循环调用，负责七色循环显示
 * ============================================================ */
void KEY_EXTI_Task(void)
{
    if (!s_led_on)
    {
        LED_SetColor(0u);
        return;
    }

    LED_SetColor(seven_colors[s_color_index]);
    Delay_ms(COLOR_HOLD_MS);

    s_color_index++;
    if (s_color_index >= 7u)
    {
        s_color_index = 0u;
    }
}

/* ============================================================
 *  中断服务函数：EXTI0 —— KEY1(PA0)
 *  翻转七色灯：按一下亮，再按一下灭
 * ============================================================ */
void EXTI0_IRQHandler(void)
{
    if (EXTI->PR & ((uint32_t)1 << 0))
    {
        EXTI->PR = ((uint32_t)1 << 0);        /* 清中断标志（写1清零） */

        Delay_ms(DEBOUNCE_MS);                /* 软件消抖 */

        /* 确认按键确实处于按下状态（高电平） */
        if (GPIO_ReadInputDataBit(KEY1_PORT, KEY1_PIN) == Bit_SET)
        {
            s_led_on = (uint8_t)(!s_led_on);  /* 亮/灭切换 */

            if (s_led_on)
            {
                s_color_index = 0u;           /* 从头开始七色循环 */
                LED_SetColor(seven_colors[0]);
            }
            else
            {
                LED_SetColor(0u);             /* 灭灯 */
            }

            /* 等待按键松开，避免长按重复触发 */
            while (GPIO_ReadInputDataBit(KEY1_PORT, KEY1_PIN) == Bit_SET)
            {
            }
        }
    }
}

/* ============================================================
 *  中断服务函数：EXTI15_10 —— KEY2(PC13)
 *  蜂鸣器响一声
 * ============================================================ */
void EXTI15_10_IRQHandler(void)
{
    if (EXTI->PR & ((uint32_t)1 << 13))
    {
        EXTI->PR = ((uint32_t)1 << 13);       /* 清中断标志 */

        Delay_ms(DEBOUNCE_MS);

        if (GPIO_ReadInputDataBit(KEY2_PORT, KEY2_PIN) == Bit_SET)
        {
            BEEP_BeepOnce();                  /* 响一声 */

            while (GPIO_ReadInputDataBit(KEY2_PORT, KEY2_PIN) == Bit_SET)
            {
            }
        }
    }
}
