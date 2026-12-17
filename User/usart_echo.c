/*
 * 模块：usart_echo.c —— USART1 串口命令控制（七色灯 + 蜂鸣器）
 * 目标：STM32F103VET6（野火"指南者"）
 *
 * 串口：USART1（APB2），TX=PA9，RX=PA10，115200 8N1
 *
 * 功能（在野火多功能调试助手里输入命令）：
 *   输入 1 -> 七色灯亮（循环显示七色，每色精准 500ms）
 *   输入 2 -> 灯灭
 *   输入 3 -> 蜂鸣器响（持续响，直到收到 0）
 *   输入 0 -> 灯灭 + 蜂鸣器不响
 *
 * ★ 末命令判定（本次改动）：发一串数字只执行最后一个数字。
 *   例：发 321 -> 只执行 1（灯亮），不会执行 3（蜂鸣器响）。
 *   实现：中断只记录最后一个有效字符并打时间戳；静默 CMD_SILENT_MS
 *   （默认 50ms）内没有新字符，主循环才把它当作命令执行并回显。
 *   串口助手自动追加的 \r \n 会被忽略，不会抢掉最后的数字。
 *   发单个数字（如 8）时，静默超时后同样只执行这一个。
 *
 * 硬件（原理图）：
 *   RGB: R=PB5 G=PB0 B=PB1，共阳，低电平点亮
 *   BEEP: PA8，高电平响
 *
 * 定时方式：
 *   用 SysTick 产生 1ms 时基（SysTick_Config + SysTick_Handler），
 *   累计毫秒数；七色灯用时间戳比较实现每色精准 500ms，主循环不阻塞。
 *
 * 说明：沿用 DEMO_SEL==4，函数名保持 USART_ECHO_* 不变，
 *       工程无需改动；本工程未加入 stm32f10x_it.c，故 SysTick_Handler
 *       在本模块内定义不会冲突。
 */

#include "usart_echo.h"

/* ---------------- 参数 ---------------- */
#define ECHO_BAUDRATE           115200u   /* 波特率：与串口助手保持一致 */
#define COLOR_PERIOD_MS         500u      /* 每种颜色精准保持 500ms */
#define CMD_SILENT_MS           50u       /* 静默判定：50ms 无新字符才执行命令 */

/* ---------------- 内部函数声明 ---------------- */
static void USART_ECHO_SendByte(uint16_t ch);
static void USART_ECHO_SendString(const char *str);
static void USART_ECHO_ExecuteCmd(uint8_t cmd);
static void LED_SetColor(uint8_t color);
static void BEEP_On(void);
static void BEEP_Off(void);

/* ---------------- 串口引脚 ---------------- */
#define ECHO_USART              USART1
#define ECHO_TX_PORT            GPIOA
#define ECHO_TX_PIN             GPIO_Pin_9    /* PA9  = USART1_TX */
#define ECHO_RX_PORT            GPIOA
#define ECHO_RX_PIN             GPIO_Pin_10   /* PA10 = USART1_RX */
#define ECHO_GPIO_CLK           RCC_APB2Periph_GPIOA
#define ECHO_USART_CLK          RCC_APB2Periph_USART1
#define ECHO_AFIO_CLK           RCC_APB2Periph_AFIO

/* ---------------- 灯 / 蜂鸣器引脚（按原理图） ---------------- */
#define LED_PORT                GPIOB
#define LED_R_PIN               GPIO_Pin_5    /* PB5 红 */
#define LED_G_PIN               GPIO_Pin_0    /* PB0 绿 */
#define LED_B_PIN               GPIO_Pin_1    /* PB1 蓝 */
#define LED_ALL_PIN             (LED_R_PIN | LED_G_PIN | LED_B_PIN)
#define LED_CLK                 RCC_APB2Periph_GPIOB

#define BEEP_PORT               GPIOA
#define BEEP_PIN                GPIO_Pin_8    /* PA8，高电平响 */

/* 共阳：某通道"点亮"= 输出低电平；bit=1 表示该通道点亮 */
#define C_RED                   (0x01u)
#define C_GREEN                 (0x02u)
#define C_BLUE                  (0x04u)
#define C_ALL                   (C_RED | C_GREEN | C_BLUE)

/* 七色顺序：红→绿→蓝→黄→青→品红→白 */
static const uint8_t seven_colors[7] =
{
    C_RED,
    C_GREEN,
    C_BLUE,
    C_RED  | C_GREEN,
    C_GREEN | C_BLUE,
    C_RED  | C_BLUE,
    C_ALL
};

/* ---------------- 状态变量（中断与主循环共享） ---------------- */
static volatile uint32_t s_tick_ms     = 0u;   /* SysTick 累加的毫秒数 */
static volatile uint8_t  s_led_on      = 0u;   /* 1=七色灯循环亮, 0=灭 */
static volatile uint8_t  s_beep_on     = 0u;   /* 1=蜂鸣器响, 0=不响 */
static volatile uint32_t s_color_start = 0u;   /* 当前颜色开始的时间戳(ms) */
static uint8_t           s_color_index = 0u;   /* 当前颜色序号 */

/* 末字符命令（中断写、主循环读） */
static volatile uint8_t  s_cmd_valid   = 0u;   /* 1=有末字符命令待执行 */
static volatile uint8_t  s_pending_cmd = 0u;   /* 待执行的末字符（0/1/2/3） */
static volatile uint32_t s_cmd_rx_ms   = 0u;   /* 收到末字符的时间戳(ms) */

/* ============================================================
 *  中断服务函数：SysTick_Handler —— 1ms 时基
 *  每次中断给毫秒计数加 1，供主循环做精准定时与静默判定。
 * ============================================================ */
#ifndef FREERTOS_BUILD   /* FreeRTOS 接管 SysTick；裸机版本保留此 1ms 时基 */
void SysTick_Handler(void)
{
    s_tick_ms++;
}
#endif

/* ============================================================
 *  内部函数：LED_SetColor —— 设置七色灯颜色
 *  共阳：bit=1 点亮(输出低)，bit=0 熄灭(输出高)
 * ============================================================ */
static void LED_SetColor(uint8_t color)
{
    if (color & C_RED)   { GPIO_ResetBits(LED_PORT, LED_R_PIN); }
    else                 { GPIO_SetBits(LED_PORT, LED_R_PIN); }

    if (color & C_GREEN) { GPIO_ResetBits(LED_PORT, LED_G_PIN); }
    else                 { GPIO_SetBits(LED_PORT, LED_G_PIN); }

    if (color & C_BLUE)  { GPIO_ResetBits(LED_PORT, LED_B_PIN); }
    else                 { GPIO_SetBits(LED_PORT, LED_B_PIN); }
}

/* ============================================================
 *  内部函数：蜂鸣器开关
 * ============================================================ */
static void BEEP_On(void)  { GPIO_SetBits(BEEP_PORT, BEEP_PIN); }
static void BEEP_Off(void) { GPIO_ResetBits(BEEP_PORT, BEEP_PIN); }

/* ============================================================
 *  内部函数：USART_ECHO_SendByte / SendString
 * ============================================================ */
static void USART_ECHO_SendByte(uint16_t ch)
{
    while (USART_GetFlagStatus(ECHO_USART, USART_FLAG_TXE) == RESET)
    {
    }
    USART_SendData(ECHO_USART, ch);
}

static void USART_ECHO_SendString(const char *str)
{
    while (*str != '\0')
    {
        USART_ECHO_SendByte((uint16_t)*str);
        str++;
    }
}

/* ============================================================
 *  内部函数：USART_ECHO_ExecuteCmd —— 执行最终命令并回显
 *  只在静默判定成立时由主循环调用一次，保证"一串数字只执行最后一个"。
 * ============================================================ */
static void USART_ECHO_ExecuteCmd(uint8_t cmd)
{
    switch (cmd)
    {
        case (uint8_t)'1':          /* 灯亮：从第一色开始，重置计时基准 */
            s_led_on = 1u;
            s_color_index = 0u;
            s_color_start = s_tick_ms;
            LED_SetColor(seven_colors[0]);
            break;

        case (uint8_t)'2':          /* 灯灭 */
            s_led_on = 0u;
            LED_SetColor(0u);
            break;

        case (uint8_t)'3':          /* 蜂鸣器响 */
            s_beep_on = 1u;
            BEEP_On();
            break;

        case (uint8_t)'0':          /* 灯灭 + 蜂鸣器不响 */
            s_led_on = 0u;
            LED_SetColor(0u);
            s_beep_on = 0u;
            BEEP_Off();
            break;

        default:                    /* 非法命令：不执行、不回显 */
            return;
    }

    /* 只回显最终执行的那一个字符，助手里看到的就是"最后一个数字" */
    USART_ECHO_SendByte((uint16_t)cmd);
}

/* ============================================================
 *  函数：USART_ECHO_Init
 *  说明：初始化串口、七色灯、蜂鸣器，配置 SysTick 1ms 时基
 * ============================================================ */
void USART_ECHO_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;
    USART_InitTypeDef USART_InitStructure;
    NVIC_InitTypeDef NVIC_InitStructure;

    /* 1) 开时钟：GPIOA(蜂鸣器PA8 + 串口PA9/PA10)、GPIOB(灯)、USART1、AFIO */
    RCC_APB2PeriphClockCmd(ECHO_GPIO_CLK | LED_CLK | ECHO_USART_CLK | ECHO_AFIO_CLK, ENABLE);

    /* 2) PA9(TX) —— 复用推挽输出；PA10(RX) —— 浮空输入 */
    GPIO_InitStructure.GPIO_Pin   = ECHO_TX_PIN;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_AF_PP;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(ECHO_TX_PORT, &GPIO_InitStructure);

    GPIO_InitStructure.GPIO_Pin   = ECHO_RX_PIN;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_IN_FLOATING;
    GPIO_Init(ECHO_RX_PORT, &GPIO_InitStructure);

    /* 3) PB5/PB0/PB1 —— 推挽输出，初始全灭（共阳：输出高=灭） */
    GPIO_InitStructure.GPIO_Pin   = LED_ALL_PIN;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_Out_PP;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(LED_PORT, &GPIO_InitStructure);
    LED_SetColor(0u);

    /* 4) PA8 蜂鸣器 —— 推挽输出，初始不响 */
    GPIO_InitStructure.GPIO_Pin   = BEEP_PIN;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_Out_PP;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(BEEP_PORT, &GPIO_InitStructure);
    BEEP_Off();

    /* 5) USART1 参数：115200 / 8N1 / 收发都使能 */
    USART_InitStructure.USART_BaudRate            = ECHO_BAUDRATE;
    USART_InitStructure.USART_WordLength          = USART_WordLength_8b;
    USART_InitStructure.USART_StopBits            = USART_StopBits_1;
    USART_InitStructure.USART_Parity              = USART_Parity_No;
    USART_InitStructure.USART_HardwareFlowControl = USART_HardwareFlowControl_None;
    USART_InitStructure.USART_Mode                = USART_Mode_Rx | USART_Mode_Tx;
    USART_Init(ECHO_USART, &USART_InitStructure);

    /* 6) 使能接收中断 */
    USART_ITConfig(ECHO_USART, USART_IT_RXNE, ENABLE);

    /* 7) 配置 NVIC：USART1 */
    NVIC_InitStructure.NVIC_IRQChannel                   = USART1_IRQn;
    NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority = 1;
    NVIC_InitStructure.NVIC_IRQChannelSubPriority        = 1;
    NVIC_InitStructure.NVIC_IRQChannelCmd                = ENABLE;
    NVIC_Init(&NVIC_InitStructure);

#ifndef FREERTOS_BUILD   /* FreeRTOS 已配置 SysTick，裸机版本才重复配置 */
    /* 8) 配置 SysTick：1ms 中断一次（SystemCoreClock 默认 72MHz） */
    SysTick_Config(SystemCoreClock / 1000u);
#endif

    /* 9) 使能 USART1 并给出上电提示 */
    USART_Cmd(ECHO_USART, ENABLE);
    USART_ECHO_SendString("\r\nUSART1 Ready: Last digit only - 1=LED on 2=LED off 3=BEEP on 0=all off\r\n");
}

/* ============================================================
 *  函数：USART_ECHO_Task —— 末字符命令 + 七色灯 500ms 换色
 *  说明：
 *   1) 中断记录的末字符，静默 CMD_SILENT_MS 后执行一次；
 *   2) 灯亮时，距离上次换色满 500ms 就切到下一色；
 *   全程不阻塞主循环，计时来自 SysTick 中断累加的 s_tick_ms。
 * ============================================================ */
void USART_ECHO_Task(void)
{
    uint8_t cmd;

    /* 1) 末字符命令：静默够了才执行（一串数字只执行最后一个） */
    if (s_cmd_valid != 0u)
    {
        if ((uint32_t)(s_tick_ms - s_cmd_rx_ms) >= CMD_SILENT_MS)
        {
            cmd = s_pending_cmd;      /* 先取走，避免执行期间被新字符覆盖 */
            s_cmd_valid = 0u;
            USART_ECHO_ExecuteCmd(cmd);
        }
    }

    /* 2) 七色灯：精准 500ms 换色（用无符号减法兼容溢出回绕） */
    if (s_led_on == 0u)
    {
        return;   /* 灯灭，无需处理 */
    }

    if ((uint32_t)(s_tick_ms - s_color_start) >= COLOR_PERIOD_MS)
    {
        s_color_start = s_tick_ms;                       /* 重置本色起始时间 */
        s_color_index = (uint8_t)((s_color_index + 1u) % 7u);
        LED_SetColor(seven_colors[s_color_index]);
    }
}

/* ============================================================
 *  中断服务函数：USART1_IRQHandler —— 只记录末字符，不立即执行
 *    '1' 灯亮(七色循环)  '2' 灯灭  '3' 蜂鸣器响  '0' 全关
 *    \r \n 空格及其它字符一律忽略，不参与末字符判定。
 * ============================================================ */
void USART1_IRQHandler(void)
{
    uint16_t recvData;

    if (USART_GetITStatus(ECHO_USART, USART_IT_RXNE) != RESET)
    {
        /* 读 DR 会同时清除 RXNE 标志 */
        recvData = USART_ReceiveData(ECHO_USART) & 0x00FFu;

        /* 只认 0/1/2/3：覆盖记录并刷新时间戳，前面的字符自然被丢弃 */
        if ((recvData == (uint16_t)'0') || (recvData == (uint16_t)'1') ||
            (recvData == (uint16_t)'2') || (recvData == (uint16_t)'3'))
        {
            s_pending_cmd = (uint8_t)recvData;
            s_cmd_rx_ms   = s_tick_ms;
            s_cmd_valid   = 1u;
        }
        /* 不再逐字节回显：回显统一放到最终执行命令时做 */
    }
}
