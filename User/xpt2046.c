/*
 * xpt2046.c —— XPT2046 电阻触摸屏软件 SPI 驱动 + 坐标转换
 * 目标: STM32F103VET6(野火"指南者")
 *
 * 坐标转换采用野火官方 8 种扫描模式的默认校准系数。
 * 当前屏幕 MADCTL=0x68 = 0x08|(3<<5) => 扫描模式 3。
 * 若触摸位置与画面不符, 换用其它模式的系数即可(见 tp_para[8][6])。
 */
#include "stm32f10x.h"
#include "xpt2046.h"

/* 命令字 */
#define XPT_CMD_X   0x90u   /* 读 X 通道 */
#define XPT_CMD_Y   0xD0u   /* 读 Y 通道 */

/* 微秒延时(72MHz, 空循环) */
static void TP_DelayUS(uint8_t n)
{
    while (n-- > 0u) { __NOP(); __NOP(); __NOP(); __NOP(); }
}

void XPT2046_Init(void)
{
    GPIO_InitTypeDef g;
    RCC_APB2PeriphClockCmd(TP_CS_CLK | TP_SPI_CLK, ENABLE);

    /* CS: 推挽输出 */
    g.GPIO_Pin   = TP_CS_PIN;
    g.GPIO_Mode  = GPIO_Mode_Out_PP;
    g.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(TP_CS_PORT, &g);

    /* CLK / DIN: 推挽输出 */
    g.GPIO_Pin   = TP_CLK_PIN | TP_DIN_PIN;
    g.GPIO_Mode  = GPIO_Mode_Out_PP;
    g.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(TP_CLK_PORT, &g);

    /* DOUT: 上拉输入 */
    g.GPIO_Pin   = TP_DOUT_PIN;
    g.GPIO_Mode  = GPIO_Mode_IPU;
    g.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(TP_DOUT_PORT, &g);

    TP_CS_H();
    TP_CLK_L();
}

/* 发送 8 位命令 */
static void TP_WriteCmd(uint8_t cmd)
{
    uint8_t i;
    TP_DIN_L();
    TP_CLK_H();
    for (i = 0u; i < 8u; i++) {
        TP_CLK_L();
        if (cmd & 0x80u) TP_DIN_H(); else TP_DIN_L();
        TP_CLK_H();
        cmd <<= 1;
    }
}

/* 读取 12 位 ADC */
static uint16_t TP_ReadADC(void)
{
    uint8_t i;
    uint16_t buf = 0u;
    TP_DIN_L();
    TP_CLK_H();
    for (i = 0u; i < 12u; i++) {
        TP_CLK_L();
        TP_DelayUS(1);
        buf |= (uint16_t)(TP_DOUT() << (11u - i));
        TP_CLK_H();
        TP_DelayUS(1);
    }
    return buf;
}

/* 读某一个通道的 ADC */
static uint16_t TP_ReadChannel(uint8_t cmd)
{
    uint16_t v;
    TP_CS_L();
    TP_WriteCmd(cmd);
    TP_DelayUS(2);
    v = TP_ReadADC();
    TP_CS_H();
    return v;
}

/* 野火官方 8 种扫描模式默认校准系数: {dX_X, dX_Y, dX, dY_X, dY_Y, dY} */
static const float tp_para[8][6] = {
    {-0.006464f, -0.073259f, 280.358032f,   0.074878f,  0.002052f,  -6.545977f},  /* 模式0 */
    { 0.086314f,  0.001891f, -12.836658f,  -0.003722f, -0.065799f, 254.715714f},  /* 模式1 */
    { 0.002782f,  0.061522f, -11.595689f,   0.083393f,  0.005159f, -15.650089f},  /* 模式2 */
    { 0.089743f, -0.000289f, -20.612209f,  -0.001374f,  0.064451f, -16.054003f},  /* 模式3 (当前屏幕) */
    { 0.000767f, -0.068258f, 250.891769f,  -0.085559f, -0.000195f, 334.747650f},  /* 模式4 */
    {-0.084744f,  0.000047f, 323.163147f,  -0.002109f, -0.066371f, 260.985809f},  /* 模式5 */
    {-0.001848f,  0.066984f, -12.807136f,  -0.084858f, -0.000805f, 333.395386f},  /* 模式6 */
    {-0.085470f, -0.000876f, 334.023163f,  -0.003390f,  0.064725f,  -6.211169f},  /* 模式7 */
};

#define TP_SCAN_MODE  3u   /* 与 MADCTL=0x68 对应 */

/* 读取触摸点并转换到屏幕坐标(多次采样取中值) */
uint8_t XPT2046_ReadXY(uint16_t *px, uint16_t *py)
{
    uint8_t i, j;
    uint16_t adx_buf[5], ady_buf[5], tmp;
    float adx, ady;
    const float *p = tp_para[TP_SCAN_MODE];

    /* 采样 5 次 */
    for (i = 0u; i < 5u; i++) {
        adx_buf[i] = TP_ReadChannel(XPT_CMD_X);
        ady_buf[i] = TP_ReadChannel(XPT_CMD_Y);
    }
    /* 冒泡排序取中值 */
    for (i = 0u; i < 5u; i++) {
        for (j = i + 1u; j < 5u; j++) {
            if (adx_buf[j] < adx_buf[i]) { tmp = adx_buf[i]; adx_buf[i] = adx_buf[j]; adx_buf[j] = tmp; }
            if (ady_buf[j] < ady_buf[i]) { tmp = ady_buf[i]; ady_buf[i] = ady_buf[j]; ady_buf[j] = tmp; }
        }
    }
    adx = (float)adx_buf[2];
    ady = (float)ady_buf[2];

    /* 无效值过滤 */
    if (adx < 100.0f || adx > 4000.0f || ady < 100.0f || ady > 4000.0f) {
        return 0u;
    }

    /* 线性校准 -> 屏幕像素坐标 */
    {
        float fx = p[0] * adx + p[1] * ady + p[2];
        float fy = p[3] * adx + p[4] * ady + p[5];
        if (fx < 0.0f) fx = 0.0f;
        if (fy < 0.0f) fy = 0.0f;
        if (fx > 239.0f) fx = 239.0f;
        if (fy > 319.0f) fy = 319.0f;
        *px = (uint16_t)fx;
        *py = (uint16_t)fy;
    }
    return 1u;
}

uint8_t XPT2046_InButton(uint16_t x, uint16_t y)
{
    return ((x >= BTN_X0) && (x <= BTN_X1) && (y >= BTN_Y0) && (y <= BTN_Y1)) ? 1u : 0u;
}
