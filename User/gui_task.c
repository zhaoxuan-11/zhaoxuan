/*
 * gui_task.c —— LCD 显示任务 (直接驱动, 不依赖 emWin)
 * 目标:STM32F103VET6(野火"指南者") + ILI9341 240x320 竖屏
 *
 * 功能:
 *   - 上电 ILI9341_Init() 点亮液晶(底层 FSMC 驱动)
 *   - 三个页面循环显示:K1 切下一页, 点屏幕底部按钮进入/退出步数页
 *       页1:温湿度实时监测(来自 DHT11 任务共享数据)
 *       页2:姓名 赵烜 / 学号 249051191012
 *       页3:MPU6050 计步(晃一下加一步)
 *   - 200ms 刷新一次
 *
 * 汉字用 U16 Unicode 码点 + 独立点阵字库(lcd_font)直接绘制到 GRAM。
 */
#include "stm32f10x.h"
#include "FreeRTOS.h"
#include "task.h"
#include "gui_task.h"
#include "app_config.h"
#include "dht11.h"
#include "bsp_ili9341_lcd.h"
#include "mpu6050.h"
#include "xpt2046.h"

/* U16 类型(原由 GUI.h 提供,现独立定义) */
typedef unsigned short U16;

/* ============ 切页/按钮共享标志 ============ */
volatile uint8_t g_page_req = 0u;   /* 下一页(K1 / 触摸非按钮区) */
volatile uint8_t g_btn_req  = 0u;   /* 屏幕底部按钮点击 */

/* ============ DHT11 任务 -> GUI 任务共享数据 ============ */
volatile uint8_t g_gui_humi_int  = 0u;
volatile uint8_t g_gui_humi_dec  = 0u;
volatile uint8_t g_gui_temp_int  = 0u;
volatile uint8_t g_gui_temp_dec  = 0u;
volatile uint8_t g_gui_temp_neg  = 0u;
volatile uint8_t g_gui_data_ok   = 0u;

/* ============ Unicode 字符串表 (U16, 0 结尾) ============ */
static const U16 s_title_dht[]  = {0x6E29,0x6E7F,0x5EA6,0x76D1,0x6D4B,0}; /* 温湿度监测 */
static const U16 s_title_me[]   = {0x4E2A,0x4EBA,0x4FE1,0x606F,0};         /* 个人信息 */

static const U16 s_name[]   = {0x59D3,0x540D,0xFF1A,0x8D75,0x70DC,0};      /* 姓名：赵烜 */
static const U16 s_stuid[]  = {0x5B66,0x53F7,0xFF1A,0};                    /* 学号： */
static const U16 s_temp[]   = {0x6E29,0x5EA6,0xFF1A,0};                    /* 温度： */
static const U16 s_humi[]   = {0x6E7F,0x5EA6,0xFF1A,0};                    /* 湿度： */
static const U16 s_state[]  = {0x72B6,0x6001,0xFF1A,0};                    /* 状态： */

static const U16 s_ok[]     = {0x91C7,0x96C6,0x6B63,0x5E38,0};             /* 采集正常 */
static const U16 s_noresp[] = {0x65E0,0x54CD,0x5E94,0};                    /* 无响应 */
static const U16 s_tip[]    = {0x6309,0x004B,0x0031,0x5207,0x6362,0x9875,0x9762,0}; /* 按K1切换页面 */

static const U16 s_title_step[] = {0x6B65,0x6570,0x76D1,0x6D4B,0};         /* 步数监测(标题) */
static const U16 s_step_head[]  = {0x6B65,0x6570,0xFF1A,0};                /* 步数： */
static const U16 s_btn_step[]   = {0x6B65,0x6570,0};                       /* 步数(按钮) */
static const U16 s_btn_back[]   = {0x8FD4,0x56DE,0};                       /* 返回(按钮) */

/* ============ 辅助函数 ============ */

/* 显示 N 位十进制整数 (ASCII 数字来自字库) */
static uint16_t DrawDec(uint16_t val, uint8_t digits, uint16_t x, uint16_t y,
                        uint16_t fg, uint16_t bg)
{
    uint8_t  buf[6];
    uint8_t  i;
    uint16_t cx = x;
    for (i = 0; i < digits; i++) {
        buf[digits - 1u - i] = (uint8_t)('0' + (val % 10u));
        val /= 10u;
    }
    for (i = 0; i < digits; i++) {
        LCD_DrawChar((uint16_t)buf[i], cx, y, fg, bg, 0u);
        cx = (uint16_t)(cx + 8u);
    }
    return cx;
}

/* 画标题栏 */
static void DrawHeader(const U16 *title)
{
    LCD_FillRect(0u, 0u, 239u, 39u, LCD_COLOR_BLUE);
    LCD_DrawStr(title, 12u, 10u, LCD_COLOR_WHITE, LCD_COLOR_BLUE);
    LCD_FillRect(0u, 40u, 239u, 42u, LCD_COLOR_YELLOW);
}

/* 画屏幕底部按钮(边界与 xpt2046.h 的 BTN_X0/X1/Y0/Y1 一致) */
static void DrawButton(const U16 *text)
{
    uint16_t tw;
    LCD_FillRect(BTN_X0, BTN_Y0, BTN_X1, BTN_Y1, LCD_COLOR_BLUE);       /* 填充 */
    /* 边框 */
    LCD_FillRect(BTN_X0, BTN_Y0, BTN_X1, (uint16_t)(BTN_Y0 + 1u), LCD_COLOR_WHITE);
    LCD_FillRect(BTN_X0, (uint16_t)(BTN_Y1 - 1u), BTN_X1, BTN_Y1, LCD_COLOR_WHITE);
    LCD_FillRect(BTN_X0, BTN_Y0, (uint16_t)(BTN_X0 + 1u), BTN_Y1, LCD_COLOR_WHITE);
    LCD_FillRect((uint16_t)(BTN_X1 - 1u), BTN_Y0, BTN_X1, BTN_Y1, LCD_COLOR_WHITE);
    /* 文字居中: 每个 16px 字 */
    tw = 0u;
    while (text[tw] != 0u) { tw++; }
    LCD_DrawStr(text,
                (uint16_t)(BTN_X0 + (BTN_X1 - BTN_X0 + 1u - tw * 16u) / 2u),
                (uint16_t)(BTN_Y0 + (BTN_Y1 - BTN_Y0 - 16u) / 2u),
                LCD_COLOR_WHITE, LCD_COLOR_BLUE);
}

/* 页1:温湿度 */
static void DrawPageDHT(void)
{
    DrawHeader(s_title_dht);

    LCD_DrawStr(s_temp, 12u, 60u, LCD_COLOR_WHITE, LCD_COLOR_BLACK);
    LCD_DrawStr(s_humi, 12u, 100u, LCD_COLOR_WHITE, LCD_COLOR_BLACK);
    LCD_DrawStr(s_state, 12u, 140u, LCD_COLOR_WHITE, LCD_COLOR_BLACK);

    if (g_gui_data_ok != 0u) {
        uint16_t cx = 84u;
        if (g_gui_temp_neg != 0u) {
            LCD_DrawChar('-', cx, 60u, LCD_COLOR_YELLOW, LCD_COLOR_BLACK, 0u);
            cx = (uint16_t)(cx + 8u);
        }
        cx = DrawDec(g_gui_temp_int, 2u, cx, 60u, LCD_COLOR_YELLOW, LCD_COLOR_BLACK);
        LCD_DrawChar('.', cx, 60u, LCD_COLOR_YELLOW, LCD_COLOR_BLACK, 0u);
        cx = (uint16_t)(cx + 8u);
        cx = DrawDec(g_gui_temp_dec, 1u, cx, 60u, LCD_COLOR_YELLOW, LCD_COLOR_BLACK);
        LCD_DrawChar('C', cx, 60u, LCD_COLOR_YELLOW, LCD_COLOR_BLACK, 0u);

        cx = 84u;
        cx = DrawDec(g_gui_humi_int, 2u, cx, 100u, LCD_COLOR_YELLOW, LCD_COLOR_BLACK);
        LCD_DrawChar('.', cx, 100u, LCD_COLOR_YELLOW, LCD_COLOR_BLACK, 0u);
        cx = (uint16_t)(cx + 8u);
        cx = DrawDec(g_gui_humi_dec, 1u, cx, 100u, LCD_COLOR_YELLOW, LCD_COLOR_BLACK);
        LCD_DrawChar('%', cx, 100u, LCD_COLOR_YELLOW, LCD_COLOR_BLACK, 0u);

        LCD_DrawStr(s_ok, 84u, 140u, LCD_COLOR_GREEN, LCD_COLOR_BLACK);
    } else {
        LCD_DrawStr(s_noresp, 84u, 140u, LCD_COLOR_RED, LCD_COLOR_BLACK);
    }

    DrawButton(s_btn_step);   /* 底部按钮:进入步数页 */
}

/* 页2:个人信息 */
static void DrawPageInfo(void)
{
    DrawHeader(s_title_me);

    LCD_DrawStr(s_name, 16u, 80u, LCD_COLOR_WHITE, LCD_COLOR_BLACK);

    /* 学号标签与数字并排同一行: "学号："占 3 个 16px 字(16..63), 数字从 x=68 接排 */
    LCD_DrawStr(s_stuid, 16u, 140u, LCD_COLOR_WHITE, LCD_COLOR_BLACK);
    {
        static const uint16_t uid[] = {'2','4','9','0','5','1','1','9','1','0','1','2',0};
        uint16_t i;
        uint16_t cx = 68u;
        for (i = 0; uid[i] != 0u; i++) {
            LCD_DrawChar(uid[i], cx, 140u, LCD_COLOR_YELLOW, LCD_COLOR_BLACK, 0u);
            cx = (uint16_t)(cx + 9u);
        }
    }

    DrawButton(s_btn_step);   /* 底部按钮:进入步数页 */
}

/* 页3:MPU6050 计步 */
static void DrawPageStep(void)
{
    DrawHeader(s_title_step);

    LCD_DrawStr(s_step_head, 20u, 90u, LCD_COLOR_WHITE, LCD_COLOR_BLACK);
    /* 步数大字显示(最多 5 位, 黄色) */
    DrawDec(g_step_count, 5u, 100u, 130u, LCD_COLOR_YELLOW, LCD_COLOR_BLACK);

    LCD_DrawStr(s_tip, 8u, 250u, LCD_COLOR_CYAN, LCD_COLOR_BLACK);
    DrawButton(s_btn_back);   /* 底部按钮:返回 */
}

/* ============ 任务入口 ============ */
void GUI_TaskEntry(void *pvParameters)
{
    uint8_t page = 0u;
    uint8_t last_page = 0xFFu;

    (void)pvParameters;

    DHT11_SendByte('1');              /* DBG: 进入 GUI 任务 */
    ILI9341_Init();                   /* 直接初始化液晶并点亮背光 */
    DHT11_SendByte('2');              /* DBG: LCD 初始化完成 */

    LCD_Clear(LCD_COLOR_BLACK);
    DHT11_SendByte('3');              /* DBG: 首屏清屏完成 */

    /* ===== 正式显示: 三页循环, K1 切下一页, 底部按钮进入/退出步数页 ===== */
    for (;;)
    {
        /* 底部按钮: 进入/退出步数页(步数页=2) */
        if (g_btn_req != 0u)
        {
            g_btn_req = 0u;
            page = (page == 2u) ? 0u : 2u;   /* 在步数页->回页0, 其它页->进步数页 */
        }
        /* 普通切页(K1 / 触摸非按钮区) */
        if (g_page_req != 0u)
        {
            g_page_req = 0u;
            page = (uint8_t)((page + 1u) % 3u);
        }

        if (last_page != page)
        {
            last_page = page;
            LCD_Clear(LCD_COLOR_BLACK);
            if      (page == 0u) { DrawPageDHT(); }
            else if (page == 1u) { DrawPageInfo(); }
            else                 { DrawPageStep(); }
        }
        else if (page == 0u)
        {
            DrawPageDHT();            /* 温湿度页周期刷新 */
        }
        else if (page == 2u)
        {
            DrawPageStep();           /* 步数页周期刷新(步数变化) */
        }

        vTaskDelay(pdMS_TO_TICKS(200u));
    }
}
