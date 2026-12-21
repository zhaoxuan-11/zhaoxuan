/*
 * 模块：dht11.c —— FreeRTOS 多任务版(对标老师 Task09 结构)
 * 目标：STM32F103VET6（野火"指南者"）
 *
 * 本文件把原来"一个 DHT11_Task 包办全部功能"的裸机思路,拆成 3 个独立任务：
 *   1) DHT11_TaskEntry —— 每 2s 采集温湿度 + 串口上报(阻塞读取,单独任务不影响按键)
 *   2) KEY_TaskEntry   —— 高频扫描 K1/K2,置位共享标志,按键响应不再受采集/换色拖累
 *   3) LED_TaskEntry   —— 七色灯每 600ms 换色,只读共享标志
 *   蜂鸣器由 KEY 任务检测到 K2 后直接驱动(响 120ms 用 vTaskDelay,不阻塞别的任务)。
 *
 * 硬件连接（依据野火指南者原理图 2020-05-06）：
 *   DHT11 DATA -> PE6，板载 2.7k 上拉；USART1 TX/RX -> PA9/PA10（115200 8N1）
 *   KEY1 -> PA0(按下=高)   KEY2 -> PC13(按下=高)
 *   RGB  -> PB5/PB0/PB1 共阳(低电平点亮)   BEEP -> PA8(高电平响)
 *
 * 时基：DHT11 单总线时序仍用 DWT 周期计数器(CYCCNT)做 us 级延时,
 *       不占用 SysTick、不定义任何中断服务函数,与 FreeRTOS 时基完全不冲突。
 *       任务自身的周期延时一律用 vTaskDelay / vTaskDelayUntil。
 * 串口：多个任务都要 printf,用互斥量 g_uart_mux 保护,避免输出字符交错。
 */

#include "dht11.h"
#include "app_config.h"
#include "FreeRTOS.h"
#include "task.h"
#include "semphr.h"

/* ---------------- DWT 周期计数器（Cortex-M3 标配，直接寄存器访问） ---------------- */
#define DWT_CTRL_REG    (*(volatile uint32_t *)0xE0001000u)
#define DWT_CYCCNT_REG  (*(volatile uint32_t *)0xE0001004u)
#define DEMCR_REG       (*(volatile uint32_t *)0xE000EDFCu)
#define DEMCR_TRCENA    (1u << 24)
#define DWT_CYCCNTENA   (1u << 0)

#define TICKS_PER_US    (SystemCoreClock / 1000000u)     /* 72MHz -> 72 */
#define NOW_MS()        (DWT_CYCCNT_REG / (SystemCoreClock / 1000u))

/* ---------------- 参数 ---------------- */
#define DHT11_BAUDRATE          115200u
#define DHT11_START_LOW_US      20000u
#define DHT11_RELEASE_US        30u
#define DHT11_BIT_SAMPLE_US     40u
#define DHT11_WAIT_TIMEOUT_US   100u
#define DHT11_SAMPLE_INTERVAL   2000u    /* 温湿度上报间隔 2s */

#define LED_COLOR_HOLD_MS       600u     /* 七色灯每色保持 600ms */
#define BEEP_ON_MS              120u     /* 蜂鸣器单次响 120ms */
#define KEY_DEBOUNCE_MS         20u      /* 按键消抖 20ms */

/* ---------------- 引脚：DHT11 ---------------- */
#define DHT11_PORT              GPIOE
#define DHT11_PIN               GPIO_Pin_6
#define DHT11_PORT_CLK          RCC_APB2Periph_GPIOE

/* ---------------- 引脚：USART1 ---------------- */
#define DHT11_USART             USART1
#define DHT11_TX_PORT           GPIOA
#define DHT11_TX_PIN            GPIO_Pin_9
#define DHT11_RX_PORT           GPIOA
#define DHT11_RX_PIN            GPIO_Pin_10
#define DHT11_USART_CLK         RCC_APB2Periph_USART1
#define DHT11_TX_PORT_CLK       RCC_APB2Periph_GPIOA

/* ---------------- 引脚：按键 / 七色灯 / 蜂鸣器 ---------------- */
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

#define DHT11_OUT_LOW()         GPIO_ResetBits(DHT11_PORT, DHT11_PIN)
#define DHT11_OUT_HIGH()        GPIO_SetBits(DHT11_PORT, DHT11_PIN)
#define DHT11_READ_PIN()        GPIO_ReadInputDataBit(DHT11_PORT, DHT11_PIN)

/* 共阳：通道 bit=1 表示点亮(输出低) */
#define C_RED                   (0x01u)
#define C_GREEN                 (0x02u)
#define C_BLUE                  (0x04u)
static const uint8_t seven_colors[7] =
{
    C_RED,
    C_GREEN,
    C_BLUE,
    C_RED  | C_GREEN,           /* 黄 */
    C_GREEN | C_BLUE,           /* 青 */
    C_RED  | C_BLUE,            /* 品红 */
    C_RED  | C_GREEN | C_BLUE   /* 白 */
};

/* ---------------- 运行状态 ---------------- */
static uint8_t           s_color_index   = 0u;   /* 仅 LED 任务访问,无需 volatile */
static uint8_t           s_key1_last     = 0u;   /* 仅 KEY 任务访问 */
static uint32_t          s_key1_edge_ms  = 0u;
static uint8_t           s_key2_last     = 0u;
static uint32_t          s_key2_edge_ms  = 0u;

/* ---- 任务间共享状态:跨任务读写,必须加 volatile ---- */
volatile uint8_t g_led_on   = 0u;   /* KEY 写,LED 读:七色灯开关 */
volatile uint8_t g_beep_req = 0u;   /* KEY 写,KEY 任务自己消费:蜂鸣器响一声请求 */

/* ---- 串口互斥量:保护多个任务对 USART1 的发送 ---- */
static SemaphoreHandle_t g_uart_mux = NULL;

/* ============================================================
 *  时基与延时
 * ============================================================ */
static void DWT_Init(void)
{
    DEMCR_REG |= DEMCR_TRCENA;          /* 使能调试跟踪 */
    DWT_CYCCNT_REG = 0u;                /* 清零计数器 */
    DWT_CTRL_REG |= DWT_CYCCNTENA;      /* 启动循环计数 */
}

static void Delay_us(uint32_t us)
{
    uint32_t ticks = us * TICKS_PER_US;
    uint32_t start = DWT_CYCCNT_REG;
    while ((uint32_t)(DWT_CYCCNT_REG - start) < ticks)
    {
    }
}

static void Delay_ms(uint32_t ms)
{
    while (ms-- > 0u)
    {
        Delay_us(1000u);
    }
}

/* 等待总线变为 target 电平，超时返回 1 */
static uint8_t DHT11_WaitForLevel(uint8_t target, uint32_t timeout_us)
{
    uint32_t ticks = timeout_us * TICKS_PER_US;
    uint32_t start = DWT_CYCCNT_REG;
    while (DHT11_READ_PIN() != target)
    {
        if ((uint32_t)(DWT_CYCCNT_REG - start) >= ticks)
        {
            return 1u;
        }
    }
    return 0u;
}

/* ============================================================
 *  串口发送（轮询）
 * ============================================================ */
static void DHT11_SendByte(uint16_t ch)
{
    while (USART_GetFlagStatus(DHT11_USART, USART_FLAG_TXE) == RESET)
    {
    }
    USART_SendData(DHT11_USART, ch);
}

static void DHT11_SendString(const char *str)
{
    while (*str != '\0')
    {
        DHT11_SendByte((uint16_t)*str);
        str++;
    }
}

static void DHT11_SendDec(uint8_t val)
{
    if (val >= 100u)
    {
        DHT11_SendByte((uint16_t)('0' + (val / 100u)));
        DHT11_SendByte((uint16_t)('0' + ((val / 10u) % 10u)));
        DHT11_SendByte((uint16_t)('0' + (val % 10u)));
    }
    else if (val >= 10u)
    {
        DHT11_SendByte((uint16_t)('0' + (val / 10u)));
        DHT11_SendByte((uint16_t)('0' + (val % 10u)));
    }
    else
    {
        DHT11_SendByte((uint16_t)('0' + val));
    }
}

/* ============================================================
 *  七色灯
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
 *  按键检测：返回 1 表示检测到一次新的按下（上升沿 + 20ms 消抖）
 * ============================================================ */
static uint8_t KEY_Check(GPIO_TypeDef *port, uint16_t pin,
                         uint8_t *last_level, uint32_t *edge_ms)
{
    uint8_t level;
    uint8_t pressed = 0u;
    uint32_t now;

    level = (GPIO_ReadInputDataBit(port, pin) == Bit_SET) ? 1u : 0u;
    now   = NOW_MS();

    if (level != *last_level)
    {
        *last_level = level;
        *edge_ms    = now;              /* 电平变化，重新计时消抖 */
    }

    if ((level != 0u) && (*edge_ms != 0u) &&
        (uint32_t)(now - *edge_ms) >= KEY_DEBOUNCE_MS)
    {
        pressed = 1u;
        *edge_ms = 0u;                  /* 本次按下已处理，避免长按重复触发 */
    }

    if (level == 0u)
    {
        *edge_ms = 0u;                  /* 松开后允许下一次按下 */
    }

    return pressed;
}

/* ============================================================
 *  函数：DHT11_Init
 * ============================================================ */
void DHT11_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;
    USART_InitTypeDef USART_InitStructure;
    DHT11_Data_TypeDef dummy;

    /* 1) 时钟 */
    RCC_APB2PeriphClockCmd(DHT11_PORT_CLK | DHT11_TX_PORT_CLK | DHT11_USART_CLK |
                           RCC_APB2Periph_AFIO | RCC_APB2Periph_GPIOA |
                           RCC_APB2Periph_GPIOB | RCC_APB2Periph_GPIOC, ENABLE);
    /* PC13 属于备份域，需开 PWR 时钟并允许访问 */
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_PWR, ENABLE);
    PWR_BackupAccessCmd(ENABLE);

    /* 2) DWT us/ms 时基 */
    DWT_Init();

    /* 3) PE6：开漏输出，默认释放总线(高)，靠上拉保持空闲 */
    GPIO_InitStructure.GPIO_Pin   = DHT11_PIN;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_Out_OD;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(DHT11_PORT, &GPIO_InitStructure);
    DHT11_OUT_HIGH();

    /* 4) PA9(TX) 复用推挽 / PA10(RX) 浮空 */
    GPIO_InitStructure.GPIO_Pin   = DHT11_TX_PIN;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_AF_PP;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(DHT11_TX_PORT, &GPIO_InitStructure);

    GPIO_InitStructure.GPIO_Pin   = DHT11_RX_PIN;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_IN_FLOATING;
    GPIO_Init(DHT11_RX_PORT, &GPIO_InitStructure);

    /* 5) USART1：115200 / 8N1 / 收发使能 / 不开中断 */
    USART_InitStructure.USART_BaudRate            = DHT11_BAUDRATE;
    USART_InitStructure.USART_WordLength          = USART_WordLength_8b;
    USART_InitStructure.USART_StopBits            = USART_StopBits_1;
    USART_InitStructure.USART_Parity              = USART_Parity_No;
    USART_InitStructure.USART_HardwareFlowControl = USART_HardwareFlowControl_None;
    USART_InitStructure.USART_Mode                = USART_Mode_Rx | USART_Mode_Tx;
    USART_Init(DHT11_USART, &USART_InitStructure);
    USART_Cmd(DHT11_USART, ENABLE);

    /* 6) 按键：PA0 / PC13 浮空输入（外部 4.7k 下拉，按下=高） */
    GPIO_InitStructure.GPIO_Pin   = KEY1_PIN;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_IN_FLOATING;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(KEY1_PORT, &GPIO_InitStructure);

    GPIO_InitStructure.GPIO_Pin = KEY2_PIN;
    GPIO_Init(KEY2_PORT, &GPIO_InitStructure);

    /* 7) 七色灯：推挽输出，初始全灭(输出高) */
    GPIO_InitStructure.GPIO_Pin   = LED_ALL_PIN;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_Out_PP;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(LED_PORT, &GPIO_InitStructure);
    LED_SetColor(0u);

    /* 8) 蜂鸣器：推挽输出，初始不响 */
    GPIO_InitStructure.GPIO_Pin = BEEP_PIN;
    GPIO_Init(BEEP_PORT, &GPIO_InitStructure);
    BEEP_OFF();

    /* 9) 上电等 2s 稳定，首次读取丢弃 */
    Delay_ms(2000u);
    (void)DHT11_Read(&dummy);

    /* 10) 创建串口互斥量(在调度器启动前、由 main 调用本函数时创建) */
    g_uart_mux = xSemaphoreCreateMutex();

    DHT11_SendString("\r\nMultiTask ready: K1=7-color LED, K2=BEEP, DHT11=2s, USART1=115200\r\n");
}

/* ============ 串口互斥锁的对外接口(供其它任务安全使用串口) ============ */
void DHT11_Lock(void)
{
    if (g_uart_mux != NULL)
    {
        xSemaphoreTake(g_uart_mux, portMAX_DELAY);
    }
}

void DHT11_Unlock(void)
{
    if (g_uart_mux != NULL)
    {
        xSemaphoreGive(g_uart_mux);
    }
}

/* ============================================================
 *  函数：DHT11_Read
 *  返回：0=成功，1=无应答/超时，2=校验错误
 * ============================================================ */
uint8_t DHT11_Read(DHT11_Data_TypeDef *data)
{
    uint8_t bytes[5];
    uint8_t i;
    uint8_t j;
    uint8_t sum;

    if (data == (DHT11_Data_TypeDef *)0)
    {
        return 1u;
    }

    for (i = 0u; i < 5u; i++)
    {
        bytes[i] = 0u;
    }

    DHT11_OUT_LOW();
    Delay_us(DHT11_START_LOW_US);
    DHT11_OUT_HIGH();
    Delay_us(DHT11_RELEASE_US);

    if (DHT11_WaitForLevel(0u, DHT11_WAIT_TIMEOUT_US) != 0u)
    {
        return 1u;
    }
    if (DHT11_WaitForLevel(1u, DHT11_WAIT_TIMEOUT_US) != 0u)
    {
        return 1u;
    }

    for (i = 0u; i < 5u; i++)
    {
        for (j = 0u; j < 8u; j++)
        {
            if (DHT11_WaitForLevel(0u, DHT11_WAIT_TIMEOUT_US) != 0u)
            {
                return 1u;
            }
            if (DHT11_WaitForLevel(1u, DHT11_WAIT_TIMEOUT_US) != 0u)
            {
                return 1u;
            }
            Delay_us(DHT11_BIT_SAMPLE_US);
            if (DHT11_READ_PIN() != 0u)
            {
                bytes[i] |= (uint8_t)(1u << (7u - j));
            }
        }
    }

    sum = (uint8_t)(bytes[0] + bytes[1] + bytes[2] + bytes[3]);
    if (sum != bytes[4])
    {
        return 2u;
    }

    data->humidity_int    = bytes[0];
    data->humidity_dec    = bytes[1];
    data->temperature_int = bytes[2];
    data->temperature_neg = (uint8_t)((bytes[3] & 0x80u) != 0u ? 1u : 0u);
    data->temperature_dec = (uint8_t)(bytes[3] & 0x7Fu);

    return 0u;
}

/* ============================================================
 *  任务 1：DHT11 采集上报任务
 *  每 2s 采集一次温湿度并上报。DHT11_Read 内部用 DWT 阻塞约 25ms,
 *  放在独立任务里,阻塞期间调度器会切到 KEY/LED 任务,按键不受影响。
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

/* ============================================================
 *  任务 2：KEY 按键扫描任务
 *  5ms 扫一次按键,足够灵敏且消抖由 KEY_Check 内部时间戳完成。
 *  K1 -> 翻转 g_led_on;K2 -> 蜂鸣器响 120ms(用 vTaskDelay,非忙等)。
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
            s_color_index = 0u;   /* 重新从第一色开始 */

            DHT11_Lock();
            if (g_led_on != 0u)
            {
                LED_SetColor(seven_colors[0]);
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

/* ============================================================
 *  任务 4：BEEP 蜂鸣器任务
 *  等待 KEY 任务置位 g_beep_req,响 120ms 后自动关闭。
 *  用 vTaskDelay 让出 CPU,响铃期间 KEY/LED/采集任务照常运行。
 * ============================================================ */
void BEEP_TaskEntry(void *pvParameters)
{
    (void)pvParameters;

    for (;;)
    {
        if (g_beep_req != 0u)
        {
            g_beep_req = 0u;      /* 取走请求,避免重复响 */
            BEEP_ON();
            vTaskDelay(pdMS_TO_TICKS(BEEP_ON_MS));
            BEEP_OFF();
        }
        vTaskDelay(pdMS_TO_TICKS(10u));
    }
}

/* ============================================================
 *  任务 3：LED 七色灯任务
 *  只读 g_led_on 标志:关灯时休眠,开灯时每 600ms 换一色。
 *  换色用 vTaskDelay 而非忙等,DHT11 采集阻塞时灯照常循环。
 * ============================================================ */
void LED_TaskEntry(void *pvParameters)
{
    (void)pvParameters;

    for (;;)
    {
        if (g_led_on == 0u)
        {
            LED_SetColor(0u);
            vTaskDelay(pdMS_TO_TICKS(20u));   /* 关灯时低频轮询标志 */
            continue;
        }

        LED_SetColor(seven_colors[s_color_index]);
        s_color_index = (uint8_t)((s_color_index + 1u) % 7u);
        vTaskDelay(pdMS_TO_TICKS(LED_COLOR_HOLD_MS));
    }
}
