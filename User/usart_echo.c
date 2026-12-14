/*
 * 模块：usart_echo.c —— USART1 串口"末字符回送"
 * 目标：STM32F103VET6（野火"指南者"）
 *
 * 串口：USART1（APB2），TX=PA9，RX=PA10，115200 8N1
 *
 * 功能（按最新要求）：
 *   发送一串数字 -> 只回最后一个数字。  例：发 12345677654321  回 1
 *   发送单个数字 -> 回这一个数字。      例：发 5               回 5
 *
 * 原理：
 *   1) 接收中断里只记录"最后一个有效字符"，并忽略串口助手自动追加的
 *      \r \n 和空格（否则末字符会变成换行符而不是数字）；
 *   2) 主循环 Task() 做静默判定：距离最后一个字符超过 ECHO_SILENT_MS
 *      仍无新字符，就认为一串已发完，把保存的末字符发回去。
 *
 * 注意：SysTick 用轮询方式做毫秒延时（与 key_exti.c 的 Delay_ms 同风格），
 *       DEMO_SEL=4 时 SysTick 未被其它模块占用，不会冲突。
 *
 * 依赖：标准库需 stm32f10x_usart.c / gpio.c / rcc.c / misc.c 加入工程。
 */

#include "usart_echo.h"

/* ---------------- 参数 ---------------- */
#define ECHO_BAUDRATE           115200u   /* 波特率：与串口助手保持一致 */
#define ECHO_SILENT_MS          50u       /* 静默判定时间(ms)：超过此值无新字符即认为一串结束 */

/* ---------------- 内部函数声明 ---------------- */
static void USART_ECHO_SendByte(uint16_t ch);
static void USART_ECHO_SendString(const char *str);
static void ECHO_Delay_ms(uint32_t ms);

/* ---------------- 引脚定义（按原理图） ---------------- */
#define ECHO_USART              USART1
#define ECHO_TX_PORT            GPIOA
#define ECHO_TX_PIN             GPIO_Pin_9    /* PA9  = USART1_TX */
#define ECHO_RX_PORT            GPIOA
#define ECHO_RX_PIN             GPIO_Pin_10   /* PA10 = USART1_RX */
#define ECHO_GPIO_CLK           RCC_APB2Periph_GPIOA
#define ECHO_USART_CLK          RCC_APB2Periph_USART1
#define ECHO_AFIO_CLK           RCC_APB2Periph_AFIO

/* ---------------- 状态变量（中断与主循环共享） ---------------- */
static volatile uint16_t s_rxCount  = 0u;   /* 已收到的有效字符个数（用于检测是否有新字符） */
static volatile uint8_t  s_lastChar = 0u;   /* 最近收到的一个有效字符 */
static volatile uint8_t  s_pending  = 0u;   /* 1=有字符待回送 */

/* ============================================================
 *  函数：USART_ECHO_Init
 *  说明：初始化 GPIO、USART1 与接收中断，并发出上电提示
 * ============================================================ */
void USART_ECHO_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;
    USART_InitTypeDef USART_InitStructure;
    NVIC_InitTypeDef NVIC_InitStructure;

    /* 1) 开时钟：GPIOA、USART1、AFIO */
    RCC_APB2PeriphClockCmd(ECHO_GPIO_CLK | ECHO_USART_CLK | ECHO_AFIO_CLK, ENABLE);

    /* 2) PA9(TX) —— 复用推挽输出 */
    GPIO_InitStructure.GPIO_Pin   = ECHO_TX_PIN;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_AF_PP;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(ECHO_TX_PORT, &GPIO_InitStructure);

    /* 3) PA10(RX) —— 浮空输入 */
    GPIO_InitStructure.GPIO_Pin   = ECHO_RX_PIN;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_IN_FLOATING;
    GPIO_Init(ECHO_RX_PORT, &GPIO_InitStructure);

    /* 4) USART1 参数：115200 / 8N1 / 收发都使能 */
    USART_InitStructure.USART_BaudRate            = ECHO_BAUDRATE;
    USART_InitStructure.USART_WordLength          = USART_WordLength_8b;
    USART_InitStructure.USART_StopBits            = USART_StopBits_1;
    USART_InitStructure.USART_Parity              = USART_Parity_No;
    USART_InitStructure.USART_HardwareFlowControl = USART_HardwareFlowControl_None;
    USART_InitStructure.USART_Mode                = USART_Mode_Rx | USART_Mode_Tx;
    USART_Init(ECHO_USART, &USART_InitStructure);

    /* 5) 使能接收中断：每收到 1 字节触发一次 */
    USART_ITConfig(ECHO_USART, USART_IT_RXNE, ENABLE);

    /* 6) 配置 NVIC：USART1 中断通道 */
    NVIC_InitStructure.NVIC_IRQChannel                   = USART1_IRQn;
    NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority = 1;
    NVIC_InitStructure.NVIC_IRQChannelSubPriority        = 1;
    NVIC_InitStructure.NVIC_IRQChannelCmd                = ENABLE;
    NVIC_Init(&NVIC_InitStructure);

    /* 7) 使能 USART1 */
    USART_Cmd(ECHO_USART, ENABLE);

    /* 8) 上电自检提示：上电后自动发一行，确认程序已运行、串口收发正常 */
    USART_ECHO_SendString("\r\nUSART1 Ready - Last Digit Echo\r\n");
}

/* ============================================================
 *  内部函数：USART_ECHO_SendByte —— 发送单字节
 * ============================================================ */
static void USART_ECHO_SendByte(uint16_t ch)
{
    while (USART_GetFlagStatus(ECHO_USART, USART_FLAG_TXE) == RESET)
    {
    }
    USART_SendData(ECHO_USART, ch);
}

/* ============================================================
 *  内部函数：USART_ECHO_SendString —— 发送字符串
 * ============================================================ */
static void USART_ECHO_SendString(const char *str)
{
    while (*str != '\0')
    {
        USART_ECHO_SendByte((uint16_t)*str);
        str++;
    }
}

/* ============================================================
 *  内部函数：ECHO_Delay_ms —— 毫秒延时（轮询 SysTick，不占用中断）
 * ============================================================ */
static void ECHO_Delay_ms(uint32_t ms)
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

/* ============================================================
 *  函数：USART_ECHO_Task —— 静默判定，回送最后一个有效字符
 *  说明：主循环反复调用。有字符待回时先等 ECHO_SILENT_MS，
 *        若期间没有新字符进来，就把保存的末字符发回去。
 * ============================================================ */
void USART_ECHO_Task(void)
{
    uint16_t countSnapshot;

    if (s_pending == 0u)
    {
        return;   /* 没有待回送的字符 */
    }

    countSnapshot = s_rxCount;              /* 记录当前已收字符数 */
    ECHO_Delay_ms(ECHO_SILENT_MS);          /* 等待静默期（期间中断仍能接收） */

    if (s_rxCount == countSnapshot)         /* 静默期内没有新字符 -> 一串结束 */
    {
        s_pending = 0u;                     /* 清除待回标志 */
        USART_ECHO_SendByte(s_lastChar);    /* 只回最后一个有效字符 */
    }
    /* 若 s_rxCount 变化，说明又收到了新字符：保持 pending，下一轮重新等待 */
}

/* ============================================================
 *  中断服务函数：USART1_IRQHandler —— 只记录最后一个有效字符
 * ============================================================ */
void USART1_IRQHandler(void)
{
    uint16_t recvData;

    if (USART_GetITStatus(ECHO_USART, USART_IT_RXNE) != RESET)
    {
        /* 读 DR 会同时清除 RXNE 标志 */
        recvData = USART_ReceiveData(ECHO_USART) & 0x00FFu;

        /* 忽略串口助手自动追加的回车/换行/空格，只认可见字符 */
        if ((recvData != (uint16_t)'\r') &&
            (recvData != (uint16_t)'\n') &&
            (recvData != (uint16_t)' '))
        {
            s_lastChar = (uint8_t)recvData;  /* 保存为"最后一个字符" */
            s_rxCount++;                     /* 计数值变化 = 有新字符 */
            s_pending  = 1u;                 /* 置位待回送标志 */
        }
    }
}
