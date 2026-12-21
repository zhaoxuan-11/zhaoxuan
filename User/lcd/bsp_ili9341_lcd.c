/**
  * @file    bsp_ili9341_lcd.c
  * @brief   野火"指南者" STM32F103VET6 —— ILI9341/ST7789V 液晶底层驱动(FSMC)
  *
  * 只负责: GPIO/FSMC 初始化 -> 读 ID -> 写初始化序列 -> 开背光。
  * 上层 STemWin 的 LCDConf_FlexColor.c 通过 macFSMC_ILI9341_REG/RAM 宏直接
  * 读写寄存器/GRAM,并调用 ILI9341_Init() 完成控制器初始化。
  */
#include "bsp_ili9341_lcd.h"
#include "lcd_font.h"

/* 简单毫秒延时(调度器启动前调用,不依赖 RTOS) */
static void LCD_Delay_ms(volatile uint32_t ms)
{
    volatile uint32_t i;
    while (ms-- > 0u)
    {
        for (i = 0u; i < 8000u; i++)
        {
            __NOP();
        }
    }
}

/* 读 ID: ILI9341 读 0xD3 的第 4 个字节为 0x41;ST7789V 读 0x04 得 0x85/0x52 */
uint16_t ILI9341_ReadID(void)
{
    uint16_t id = 0u;

    macFSMC_ILI9341_REG = 0xD3u;
    (void)macFSMC_ILI9341_RAM;          /* dummy read */
    (void)macFSMC_ILI9341_RAM;
    id = (uint16_t)((macFSMC_ILI9341_RAM & 0x00FFu) << 8);

    macFSMC_ILI9341_REG = 0xD3u;
    (void)macFSMC_ILI9341_RAM;
    (void)macFSMC_ILI9341_RAM;
    (void)macFSMC_ILI9341_RAM;
    id |= (uint16_t)(macFSMC_ILI9341_RAM & 0x00FFu);

    if (id == 0x9341u)
    {
        return id;
    }

    /* 兼容 ST7789V */
    macFSMC_ILI9341_REG = 0x04u;
    (void)macFSMC_ILI9341_RAM;
    (void)macFSMC_ILI9341_RAM;
    id = (uint16_t)(macFSMC_ILI9341_RAM & 0x00FFu);
    macFSMC_ILI9341_REG = 0x04u;
    (void)macFSMC_ILI9341_RAM;
    (void)macFSMC_ILI9341_RAM;
    (void)macFSMC_ILI9341_RAM;
    id |= (uint16_t)((macFSMC_ILI9341_RAM & 0x00FFu) << 8);
    return id;
}

/* ---------------- GPIO: RST / BLK ---------------- */
void ILI9341_GPIO_Config(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    RCC_APB2PeriphClockCmd(macILI9341_RST_CLK | macILI9341_BL_CLK, ENABLE);

    GPIO_InitStructure.GPIO_Pin   = macILI9341_RST_PIN;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_Out_PP;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(macILI9341_RST_PORT, &GPIO_InitStructure);

    GPIO_InitStructure.GPIO_Pin   = macILI9341_BL_PIN;
    GPIO_Init(macILI9341_BL_PORT, &GPIO_InitStructure);

    ILI9341_BL_OFF();
}

/* ---------------- FSMC Bank1 NOR/SRAM1, 16bit, A16 作 RS ---------------- */
void ILI9341_FSMC_Config(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;
    FSMC_NORSRAMInitTypeDef  FSMC_NORSRAMInitStructure;
    FSMC_NORSRAMTimingInitTypeDef  FSMC_NORSRAMTimingInitStructure;

    /* 时钟: FSMC 在 AHB, GPIO 在 APB2, 需开 AFIO */
    RCC_AHBPeriphClockCmd(RCC_AHBPeriph_FSMC, ENABLE);
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOD | RCC_APB2Periph_GPIOE |
                           RCC_APB2Periph_GPIOG | RCC_APB2Periph_AFIO, ENABLE);

    /* 数据线 D0~D3: PD14/PD15/PD0/PD1
     * 换 MCU 后为改善 FSMC 信号完整性(过冲/振铃), 降低 GPIO 驱动速度到 10MHz */
    GPIO_InitStructure.GPIO_Pin = GPIO_Pin_0 | GPIO_Pin_1 | GPIO_Pin_14 | GPIO_Pin_15;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_AF_PP;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOD, &GPIO_InitStructure);

    /* 数据线 D4~D12: PE7~PE15 */
    GPIO_InitStructure.GPIO_Pin = GPIO_Pin_7  | GPIO_Pin_8  | GPIO_Pin_9  | GPIO_Pin_10 |
                                  GPIO_Pin_11 | GPIO_Pin_12 | GPIO_Pin_13 | GPIO_Pin_14 |
                                  GPIO_Pin_15;
    GPIO_Init(GPIOE, &GPIO_InitStructure);

    /* 数据线 D13~D15: PD8/PD9/PD10 */
    GPIO_InitStructure.GPIO_Pin = GPIO_Pin_8 | GPIO_Pin_9 | GPIO_Pin_10;
    GPIO_Init(GPIOD, &GPIO_InitStructure);

    /* 控制线: NOE=PD4, NWE=PD5, NE1=PD7, A16=PD11 */
    GPIO_InitStructure.GPIO_Pin = GPIO_Pin_4 | GPIO_Pin_5 | GPIO_Pin_7 | GPIO_Pin_11;
    GPIO_Init(GPIOD, &GPIO_InitStructure);

    /* 读写时序: 严格对齐野火官方指南者 ILI9341 例程
     * 关键: AccessMode 必须是 Mode B (异步 NOR 模式, 与 ILI9341 8080 时序匹配)。
     * 之前误用 Mode A 导致读写时序错乱: 读 ID 乱、花屏、方向/反显命令写入失败。 */
    FSMC_NORSRAMTimingInitStructure.FSMC_AddressSetupTime      = 0x01u;
    FSMC_NORSRAMTimingInitStructure.FSMC_AddressHoldTime       = 0x00u;
    FSMC_NORSRAMTimingInitStructure.FSMC_DataSetupTime         = 0x04u;
    FSMC_NORSRAMTimingInitStructure.FSMC_BusTurnAroundDuration = 0x00u;
    FSMC_NORSRAMTimingInitStructure.FSMC_CLKDivision           = 0x00u;
    FSMC_NORSRAMTimingInitStructure.FSMC_DataLatency           = 0x00u;
    FSMC_NORSRAMTimingInitStructure.FSMC_AccessMode            = FSMC_AccessMode_B;

    FSMC_NORSRAMInitStructure.FSMC_Bank                  = FSMC_Bank1_NORSRAM1;
    FSMC_NORSRAMInitStructure.FSMC_DataAddressMux        = FSMC_DataAddressMux_Disable;
    FSMC_NORSRAMInitStructure.FSMC_MemoryType            = FSMC_MemoryType_SRAM;
    FSMC_NORSRAMInitStructure.FSMC_MemoryDataWidth       = FSMC_MemoryDataWidth_16b;
    FSMC_NORSRAMInitStructure.FSMC_BurstAccessMode       = FSMC_BurstAccessMode_Disable;
    FSMC_NORSRAMInitStructure.FSMC_AsynchronousWait      = FSMC_AsynchronousWait_Disable;
    FSMC_NORSRAMInitStructure.FSMC_WaitSignalPolarity    = FSMC_WaitSignalPolarity_Low;
    FSMC_NORSRAMInitStructure.FSMC_WrapMode              = FSMC_WrapMode_Disable;
    FSMC_NORSRAMInitStructure.FSMC_WaitSignalActive      = FSMC_WaitSignalActive_BeforeWaitState;
    FSMC_NORSRAMInitStructure.FSMC_WriteOperation        = FSMC_WriteOperation_Enable;
    FSMC_NORSRAMInitStructure.FSMC_WaitSignal            = FSMC_WaitSignal_Disable;
    FSMC_NORSRAMInitStructure.FSMC_ExtendedMode          = FSMC_ExtendedMode_Disable;
    FSMC_NORSRAMInitStructure.FSMC_WriteBurst            = FSMC_WriteBurst_Disable;
    FSMC_NORSRAMInitStructure.FSMC_ReadWriteTimingStruct = &FSMC_NORSRAMTimingInitStructure;
    FSMC_NORSRAMInitStructure.FSMC_WriteTimingStruct     = &FSMC_NORSRAMTimingInitStructure;

    FSMC_NORSRAMInit(&FSMC_NORSRAMInitStructure);
    FSMC_NORSRAMCmd(FSMC_Bank1_NORSRAM1, ENABLE);
}

/* 写寄存器 */
static void LCD_WR_REG(uint16_t regval)
{
    macFSMC_ILI9341_REG = regval;
}

/* 写数据 */
static void LCD_WR_DATA(uint16_t data)
{
    macFSMC_ILI9341_RAM = data;
}

/* ---------------- ILI9341/ST7789V 完整初始化 ---------------- */
void ILI9341_Init(void)
{
    uint16_t id;

    ILI9341_GPIO_Config();
    ILI9341_FSMC_Config();

    /* 硬件复位 */
    ILI9341_RST_SET();  LCD_Delay_ms(20u);
    ILI9341_RST_CLR();  LCD_Delay_ms(50u);
    ILI9341_RST_SET();  LCD_Delay_ms(120u);

    id = ILI9341_ReadID();
    lcdid = id;

    /* ---------------- 公共初始化 ---------------- */
    LCD_WR_REG(0xCFu);
    LCD_WR_DATA(0x00u); LCD_WR_DATA(0xD9u); LCD_WR_DATA(0x1Bu);

    LCD_WR_REG(0xEDu);
    LCD_WR_DATA(0x64u); LCD_WR_DATA(0x03u); LCD_WR_DATA(0x12u); LCD_WR_DATA(0x81u);

    LCD_WR_REG(0xE8u);
    LCD_WR_DATA(0x85u); LCD_WR_DATA(0x10u); LCD_WR_DATA(0x7Au);

    LCD_WR_REG(0xCBu);
    LCD_WR_DATA(0x39u); LCD_WR_DATA(0x2Cu); LCD_WR_DATA(0x00u);
    LCD_WR_DATA(0x34u); LCD_WR_DATA(0x02u);

    LCD_WR_REG(0xF7u);
    LCD_WR_DATA(0x20u);

    LCD_WR_REG(0xEAu);
    LCD_WR_DATA(0x00u); LCD_WR_DATA(0x00u);

    LCD_WR_REG(0xC0u); LCD_WR_DATA(0x1Bu);
    LCD_WR_REG(0xC1u); LCD_WR_DATA(0x12u);
    LCD_WR_REG(0xC5u); LCD_WR_DATA(0x30u); LCD_WR_DATA(0x2Cu);
    LCD_WR_REG(0xC7u); LCD_WR_DATA(0x9Bu);

    LCD_WR_REG(0x36u); LCD_WR_DATA(0x68u);   /* MADCTL: 模式3 (MY=0,MX=1,MV=1,BGR=1), 横装屏旋转90°后完全正立 */

    LCD_WR_REG(0x3Au); LCD_WR_DATA(0x55u);   /* 16bit / 65K 色 */

    if (id == LCDID_ST7789V)
    {
        LCD_WR_REG(0xB1u); LCD_WR_DATA(0x00u); LCD_WR_DATA(0x14u); LCD_WR_DATA(0x07u);
        LCD_WR_REG(0xB2u); LCD_WR_DATA(0x0Cu); LCD_WR_DATA(0x0Cu); LCD_WR_DATA(0x00u);
        LCD_WR_REG(0xB3u); LCD_WR_DATA(0x00u); LCD_WR_DATA(0x81u); LCD_WR_DATA(0x15u); LCD_WR_DATA(0x00u);
        LCD_WR_REG(0xB4u); LCD_WR_DATA(0x00u);
        LCD_WR_REG(0xB6u); LCD_WR_DATA(0x0Au); LCD_WR_DATA(0x82u);
    }
    else
    {
        LCD_WR_REG(0xB1u); LCD_WR_DATA(0x00u); LCD_WR_DATA(0x1Bu); LCD_WR_DATA(0x1Fu);
        LCD_WR_REG(0xB4u); LCD_WR_DATA(0x02u);
        LCD_WR_REG(0xB6u); LCD_WR_DATA(0x0Au); LCD_WR_DATA(0x82u); LCD_WR_DATA(0x27u); LCD_WR_DATA(0x00u);
    }

    LCD_WR_REG(0xE0u);
    LCD_WR_DATA(0x0Fu); LCD_WR_DATA(0x1Fu); LCD_WR_DATA(0x1Cu); LCD_WR_DATA(0x0Cu);
    LCD_WR_DATA(0x0Fu); LCD_WR_DATA(0x08u); LCD_WR_DATA(0x48u); LCD_WR_DATA(0x98u);
    LCD_WR_DATA(0x37u); LCD_WR_DATA(0x0Au); LCD_WR_DATA(0x13u); LCD_WR_DATA(0x04u);
    LCD_WR_DATA(0x11u); LCD_WR_DATA(0x0Du); LCD_WR_DATA(0x00u);

    LCD_WR_REG(0xE1u);
    LCD_WR_DATA(0x00u); LCD_WR_DATA(0x14u); LCD_WR_DATA(0x18u); LCD_WR_DATA(0x14u);
    LCD_WR_DATA(0x01u); LCD_WR_DATA(0x0Cu); LCD_WR_DATA(0x07u); LCD_WR_DATA(0x38u);
    LCD_WR_DATA(0x42u); LCD_WR_DATA(0x4Du); LCD_WR_DATA(0x0Au); LCD_WR_DATA(0x0Fu);
    LCD_WR_DATA(0x0Au); LCD_WR_DATA(0x0Eu); LCD_WR_DATA(0x0Fu);

    LCD_WR_REG(0x11u);              /* Sleep out */
    LCD_Delay_ms(120u);

    LCD_WR_REG(0x29u);              /* Display on */
    LCD_Delay_ms(20u);

    /* ===== 关键: 严格仿野火官方 ILI9341_GramScan(6) =====
     * 官方流程: ILI9341_Init() -> REG_Config() -> GramScan(6)
     * 其中 MADCTL(0x36) 与全屏窗口是在 Sleep-out/Display-on 之后由 GramScan 发出。
     * 之前把 0x36 放在 Sleep-out 之前, 部分屏幕在 sleep-out 时会把 MADCTL 复位
     * 成出厂默认, 导致画面横躺90度 / 左右镜像 / 整体反色。
     * 这里在 Display-on 之后重发方向、像素格式、关闭反显, 并打开全屏窗口。 */
    LCD_WR_REG(0x36u); LCD_WR_DATA(0x68u);   /* MADCTL mode3: MX|MV|BGR, 横装屏旋转90°后完全正立 */
    LCD_WR_REG(0x3Au); LCD_WR_DATA(0x55u);   /* 16bit / 65K 色 */
    LCD_WR_REG(0x20u);                        /* INVOFF: 关闭反显, 保证黑底白字 */

    /* 打开全屏显示窗口 (竖屏 240x320) */
    LCD_WR_REG(0x2Au);
    LCD_WR_DATA(0x00u); LCD_WR_DATA(0x00u);
    LCD_WR_DATA(0x00u); LCD_WR_DATA(0xEFu);  /* X: 0~239 */
    LCD_WR_REG(0x2Bu);
    LCD_WR_DATA(0x00u); LCD_WR_DATA(0x00u);
    LCD_WR_DATA(0x01u); LCD_WR_DATA(0x3Fu);  /* Y: 0~319 */
    LCD_WR_REG(0x2Cu);                       /* RAMWR: 开始写 GRAM */

    ILI9341_BL_ON();                /* 点亮背光 */
}

uint16_t lcdid = 0u;

/* ============================================================
 * 绘图原语 (基于 FSMC GRAM 直写, 不依赖 emWin)
 * 坐标系: 竖屏 240(x) x 320(y), MADCTL=0x08
 * ============================================================ */

/* RGB565 常用颜色 */
#define LCD_COLOR_BLACK   0x0000u
#define LCD_COLOR_WHITE   0xFFFFu
#define LCD_COLOR_BLUE    0x001Fu
#define LCD_COLOR_RED     0xF800u
#define LCD_COLOR_GREEN   0x07E0u
#define LCD_COLOR_YELLOW  0xFFE0u
#define LCD_COLOR_CYAN    0x07FFu

/* 设置 GRAM 地址窗口
 * 野火官方参考实现: CASET/RASET 各跟 4 个 8 位参数
 *   (起始高8位, 起始低8位, 结束高8位, 结束低8位)。
 * 16 位 FSMC 总线写时 ILI9341 取每次写入的低 8 位作为参数字节,
 * 因此必须分 4 次写, 每次只送 1 个字节。写成 2 次 16 位会导致结束坐标
 * 停留在默认值(整屏), 字符点阵被横向拉伸成竖条纹(花屏)。 */
static void LCD_SetWindow(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1)
{
    LCD_WR_REG(0x2Au);  /* CASET: 列地址 */
    LCD_WR_DATA((uint16_t)((x0 >> 8) & 0xFFu));  /* XSTART 高8位 */
    LCD_WR_DATA((uint16_t)(x0 & 0xFFu));         /* XSTART 低8位 */
    LCD_WR_DATA((uint16_t)((x1 >> 8) & 0xFFu));  /* XEND   高8位 */
    LCD_WR_DATA((uint16_t)(x1 & 0xFFu));         /* XEND   低8位 */

    LCD_WR_REG(0x2Bu);  /* RASET: 页地址 */
    LCD_WR_DATA((uint16_t)((y0 >> 8) & 0xFFu));  /* YSTART 高8位 */
    LCD_WR_DATA((uint16_t)(y0 & 0xFFu));         /* YSTART 低8位 */
    LCD_WR_DATA((uint16_t)((y1 >> 8) & 0xFFu));  /* YEND   高8位 */
    LCD_WR_DATA((uint16_t)(y1 & 0xFFu));         /* YEND   低8位 */

    LCD_WR_REG(0x2Cu);  /* RAMWR: 开始写 GRAM */
}

/* 填充矩形区域 */
void LCD_FillRect(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1, uint16_t color)
{
    uint32_t n, i;
    if (x1 < x0 || y1 < y0) return;
    n = (uint32_t)(x1 - x0 + 1u) * (uint32_t)(y1 - y0 + 1u);
    LCD_SetWindow(x0, y0, x1, y1);
    for (i = 0; i < n; i++) {
        macFSMC_ILI9341_RAM = color;
    }
}

/* 全屏填充 */
void LCD_Clear(uint16_t color)
{
    LCD_FillRect(0u, 0u, macILI9341_Default_Max_Width - 1u,
                 macILI9341_Default_Max_Heigth - 1u, color);
}

/* 绘制单个点阵字符 (code=Unicode 码点) */
void LCD_DrawChar(uint16_t code, uint16_t x, uint16_t y,
                  uint16_t fg, uint16_t bg, uint8_t transparent)
{
    const LCD_FONT_GLYPH *g;
    uint16_t row, col;
    uint8_t bits;

    g = LCD_FontFind(code);
    if (g == (const LCD_FONT_GLYPH *)0) return;   /* 字库无此字,跳过 */
    if ((uint16_t)(x + g->width)  > macILI9341_Default_Max_Width)  return;
    if ((uint16_t)(y + g->height) > macILI9341_Default_Max_Heigth) return;

    LCD_SetWindow(x, y, (uint16_t)(x + g->width - 1u), (uint16_t)(y + g->height - 1u));
    for (row = 0; row < g->height; row++) {
        for (col = 0; col < g->width; col++) {
            bits = g->data[(uint16_t)(row * g->bytes_per_row) + (uint16_t)(col >> 3)];
            if (bits & (uint8_t)(0x80u >> (col & 7u))) {
                macFSMC_ILI9341_RAM = fg;
            } else {
                macFSMC_ILI9341_RAM = bg;   /* 背景色填充 */
            }
        }
    }
}

/* 绘制 U16 Unicode 字符串, 返回结束 X 坐标 */
uint16_t LCD_DrawStr(const uint16_t *s, uint16_t x, uint16_t y,
                     uint16_t fg, uint16_t bg)
{
    uint16_t cx = x;
    const LCD_FONT_GLYPH *g;
    while (*s != 0u) {
        g = LCD_FontFind(*s);
        if (g != (const LCD_FONT_GLYPH *)0) {
            LCD_DrawChar(*s, cx, y, fg, bg, 0u);
            cx = (uint16_t)(cx + g->width);
        } else {
            cx = (uint16_t)(cx + 8u);   /* 未知字符留空位 */
        }
        s++;
    }
    return cx;
}
