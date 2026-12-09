/**
 * ???????STM32F103VET6 —— RGB ???
 * Keil MDK / µVision 5 ?????(??? CMSIS,????????)
 *
 * ?????:??_??????_2020-05-06.pdf ? 2 ?
 *   LED_R -> PB5 (TIM3_CH2),?????
 *   LED_G -> PB0 (TIM3_CH3),?????
 *   LED_B -> PB1 (TIM3_CH4),?????
 *   RGB LED ???? 3V3(??),???? 0 ???? 1 ??
 *
 * ??:? -> ? -> ? -> ? -> ? -> ?(??) -> ? -> ??
 * ?????? 1 ?,? COLOR_HOLD_MS ???????
 *
 * Keil ????:Device ? STM32F103VE,???????;
 * system_stm32f10x.c ??????,SystemCoreClock ??????? 72MHz?
 */
#include "stm32f10x.h"

/* ---------- ???? ---------- */
#define LED_R_PIN    ((uint16_t)(1u << 5))   /* PB5:? */
#define LED_G_PIN    ((uint16_t)(1u << 0))   /* PB0:? */
#define LED_B_PIN    ((uint16_t)(1u << 1))   /* PB1:? */
#define LED_ALL_PIN  ((uint16_t)(LED_R_PIN | LED_G_PIN | LED_B_PIN))

#define COLOR_HOLD_MS  1000u

/* ---------- ???:on_bits ?? 1 ???????? ---------- */
typedef enum {
    COLOR_RED = 0,
    COLOR_YELLOW,
    COLOR_GREEN,
    COLOR_CYAN,
    COLOR_BLUE,
    COLOR_MAGENTA,
    COLOR_WHITE,
    COLOR_COUNT
} color_index_t;

static const uint16_t color_mask[COLOR_COUNT] = {
    LED_R_PIN,                                /* ?   R     */
    LED_R_PIN | LED_G_PIN,                    /* ?   R+G   */
    LED_G_PIN,                                /* ?   G     */
    LED_G_PIN | LED_B_PIN,                    /* ?   G+B   */
    LED_B_PIN,                                /* ?   B     */
    LED_R_PIN | LED_B_PIN,                    /* ?   R+B   */
    LED_R_PIN | LED_G_PIN | LED_B_PIN          /* ?   R+G+B */
};

/* ---------- ????:?? SysTick,??????? ---------- */
static void delay_ms(uint32_t ms)
{
    uint32_t reload = SystemCoreClock / 1000u;   /* 1ms ?????? */

    if (reload == 0u) {
        reload = 1u;
    }
    reload -= 1u;

    while (ms-- > 0u) {
        SysTick->LOAD = reload;
        SysTick->VAL  = 0u;
        /* ??????,?????,???? SysTick ?? */
        SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_ENABLE_Msk;
        while ((SysTick->CTRL & SysTick_CTRL_COUNTFLAG_Msk) == 0u) {
            /* ????? 0 */
        }
        SysTick->CTRL = 0u;
    }
}

/* ---------- GPIO ??? ---------- */
static void RGB_LED_Init(void)
{
    extern void SystemInit(void);

    SystemInit();                              /* ???????,???????? */
    RCC->APB2ENR |= RCC_APB2ENR_IOPBEN;        /* ?? GPIOB ?? */

    /* PB0 / PB1 / PB5 ??????? */
    GPIOB->CRL &= ~((0xFuL << (4u * 0)) |
                    (0xFuL << (4u * 1)) |
                    (0xFuL << (4u * 5)));
    /* CNF=00 ????,MODE=01 ?? 10MHz */
    GPIOB->CRL |= ((0x1uL << (4u * 0)) |
                   (0x1uL << (4u * 1)) |
                   (0x1uL << (4u * 5)));

    /* ?? LED:????????,?????? */
    GPIOB->BSRR = (uint32_t)LED_ALL_PIN;
}

/* ---------- ????(?????) ---------- */
static void RGB_LED_SetColor(uint16_t on_bits)
{
    GPIOB->BSRR = (uint32_t)LED_ALL_PIN;       /* ??????? */
    GPIOB->BRR  = (uint32_t)on_bits;           /* ????????? */
}

int main(void)
{
    uint8_t i = 0u;

    RGB_LED_Init();

    while (1) {
        RGB_LED_SetColor(color_mask[i]);
        delay_ms(COLOR_HOLD_MS);

        i++;
        if (i >= (uint8_t)COLOR_COUNT) {
            i = 0u;
        }
    }
}
