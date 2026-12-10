/*
 * Module: key_rgb_beep
 * Target: STM32F103VET6 (Fire "Zhizhe" board)
 * Library: STM32F10x Standard Peripheral Library
 *
 * This module contains the KEY1/KEY2 + RGB LED + buzzer logic.
 * It does NOT define main(), so the original User/main.c can stay unchanged.
 *
 * Call KEY_RGB_BEEP_Init() once, then call KEY_RGB_BEEP_Task()
 * repeatedly from the main loop.
 */

#include "key_rgb_beep.h"

/* ---------------- Pin mapping ---------------- */
#define KEY1_PORT                   GPIOA
#define KEY1_PIN                    GPIO_Pin_0      /* PA0, pressed = high */

#define KEY2_PORT                   GPIOC
#define KEY2_PIN                    GPIO_Pin_13     /* PC13, pressed = high */

#define LED_R_PORT                  GPIOB
#define LED_R_PIN                   GPIO_Pin_5      /* PB5, low = red on   */
#define LED_G_PORT                  GPIOB
#define LED_G_PIN                   GPIO_Pin_0      /* PB0, low = green on */
#define LED_B_PORT                  GPIOB
#define LED_B_PIN                   GPIO_Pin_1      /* PB1, low = blue on  */

#define BEEP_PORT                   GPIOA
#define BEEP_PIN                    GPIO_Pin_8      /* PA8, high = buzzer on */

#define BEEP_ON()                   GPIO_SetBits(BEEP_PORT, BEEP_PIN)
#define BEEP_OFF()                  GPIO_ResetBits(BEEP_PORT, BEEP_PIN)

/* ---------------- Color bits ---------------- */
#define COLOR_BIT_R                 (0x01u)
#define COLOR_BIT_G                 (0x02u)
#define COLOR_BIT_B                 (0x04u)
#define COLOR_OFF                   (0x00u)
#define COLOR_HOLD_MS               (500u)
#define BEEP_ON_MS                  (120u)

static const uint8_t seven_colors[7] =
{
    COLOR_BIT_R,                                    /* red    */
    COLOR_BIT_G,                                    /* green  */
    COLOR_BIT_B,                                    /* blue   */
    COLOR_BIT_R | COLOR_BIT_G,                      /* yellow */
    COLOR_BIT_G | COLOR_BIT_B,                      /* cyan   */
    COLOR_BIT_R | COLOR_BIT_B,                      /* magenta*/
    COLOR_BIT_R | COLOR_BIT_G | COLOR_BIT_B         /* white  */
};

static uint8_t s_led_on = 1u;
static uint8_t s_color_index = 0u;
static uint8_t s_key1_active = Bit_SET;   /* active level of PA0, detected at init */
static uint8_t s_key2_active = Bit_SET;   /* active level of PC13, detected at init */

/* ---------------- Millisecond delay using SysTick polling ---------------- */
static void Delay_ms(uint32_t ms)
{
    uint32_t reload = SystemCoreClock / 1000u;

    if (reload == 0u)
    {
        reload = 1u;
    }
    reload -= 1u;

    while (ms-- > 0u)
    {
        SysTick->LOAD = reload;
        SysTick->VAL = 0u;
        SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_ENABLE_Msk;

        while ((SysTick->CTRL & SysTick_CTRL_COUNTFLAG_Msk) == 0u)
        {
            /* wait for 1 ms */
        }

        SysTick->CTRL = 0u;
    }
}

/* ---------------- Key reading with simple debounce ---------------- */
static uint8_t KEY1_Pressed(void)
{
    if (GPIO_ReadInputDataBit(KEY1_PORT, KEY1_PIN) == s_key1_active)
    {
        Delay_ms(20u);
        if (GPIO_ReadInputDataBit(KEY1_PORT, KEY1_PIN) == s_key1_active)
        {
            return 1u;
        }
    }
    return 0u;
}

static uint8_t KEY2_Pressed(void)
{
    if (GPIO_ReadInputDataBit(KEY2_PORT, KEY2_PIN) == s_key2_active)
    {
        Delay_ms(20u);
        if (GPIO_ReadInputDataBit(KEY2_PORT, KEY2_PIN) == s_key2_active)
        {
            return 1u;
        }
    }
    return 0u;
}

/* ---------------- RGB LED output ---------------- */
static void LED_SetColor(uint8_t color)
{
    if (color & COLOR_BIT_R)
    {
        GPIO_ResetBits(LED_R_PORT, LED_R_PIN);
    }
    else
    {
        GPIO_SetBits(LED_R_PORT, LED_R_PIN);
    }

    if (color & COLOR_BIT_G)
    {
        GPIO_ResetBits(LED_G_PORT, LED_G_PIN);
    }
    else
    {
        GPIO_SetBits(LED_G_PORT, LED_G_PIN);
    }

    if (color & COLOR_BIT_B)
    {
        GPIO_ResetBits(LED_B_PORT, LED_B_PIN);
    }
    else
    {
        GPIO_SetBits(LED_B_PORT, LED_B_PIN);
    }
}

static void BEEP_BeepOnce(void)
{
    BEEP_ON();
    Delay_ms(BEEP_ON_MS);
    BEEP_OFF();
}

/* ---------------- Public API ---------------- */
void KEY_RGB_BEEP_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    /* GPIOA/GPIOB/GPIOC clocks */
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA |
                           RCC_APB2Periph_GPIOB |
                           RCC_APB2Periph_GPIOC, ENABLE);

    /* PC13 belongs to the backup domain, enable PWR clock and backup access */
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_PWR, ENABLE);
    PWR_BackupAccessCmd(ENABLE);

    /* KEY1: PA0 floating input, external 4.7K pull-down */
    GPIO_InitStructure.GPIO_Pin = KEY1_PIN;
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IN_FLOATING;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(KEY1_PORT, &GPIO_InitStructure);

    /* KEY2: PC13 floating input, external 4.7K pull-down */
    GPIO_InitStructure.GPIO_Pin = KEY2_PIN;
    GPIO_Init(KEY2_PORT, &GPIO_InitStructure);

    /* RGB LED: push-pull output, low level lights the LED */
    GPIO_InitStructure.GPIO_Pin = LED_R_PIN | LED_G_PIN | LED_B_PIN;
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_Out_PP;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOB, &GPIO_InitStructure);

    /* Buzzer: push-pull output, high level turns it on */
    GPIO_InitStructure.GPIO_Pin = BEEP_PIN;
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_Out_PP;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(BEEP_PORT, &GPIO_InitStructure);

    BEEP_OFF();

    /* Detect idle level: active level is the opposite of the idle level.
       This makes the module work whether the board key is active-high or active-low. */
    Delay_ms(50u);
    s_key1_active = (GPIO_ReadInputDataBit(KEY1_PORT, KEY1_PIN) == Bit_SET)
                    ? Bit_RESET : Bit_SET;
    s_key2_active = (GPIO_ReadInputDataBit(KEY2_PORT, KEY2_PIN) == Bit_SET)
                    ? Bit_RESET : Bit_SET;

    /* Start with the RGB LED on so the board shows the seven-color cycle
       immediately after power-up. KEY1 toggles it off/on. */
    s_led_on = 1u;
    s_color_index = 0u;
    LED_SetColor(seven_colors[s_color_index]);
}

void KEY_RGB_BEEP_Task(void)
{
    uint16_t i;
    uint8_t changed = 0u;

    /* KEY1: toggle the 7-color LED */
    if (KEY1_Pressed())
    {
        s_led_on = !s_led_on;
        changed = 1u;

        if (s_led_on)
        {
            s_color_index = 0u;
            LED_SetColor(seven_colors[s_color_index]);
        }
        else
        {
            LED_SetColor(COLOR_OFF);
        }

        while (KEY1_Pressed())
        {
            /* wait for release */
        }
    }

    /* KEY2: one short beep */
    if (KEY2_Pressed())
    {
        BEEP_BeepOnce();

        while (KEY2_Pressed())
        {
            /* wait for release */
        }
    }

    if (!s_led_on)
    {
        Delay_ms(5u);
        return;
    }

    /* Hold each color for about 500 ms, but still scan keys during the hold */
    LED_SetColor(seven_colors[s_color_index]);

    for (i = 0u; i < (COLOR_HOLD_MS / 10u); i++)
    {
        Delay_ms(10u);

        if (KEY1_Pressed())
        {
            s_led_on = !s_led_on;
            changed = 1u;

            if (s_led_on)
            {
                s_color_index = 0u;
                LED_SetColor(seven_colors[s_color_index]);
            }
            else
            {
                LED_SetColor(COLOR_OFF);
            }

            while (KEY1_Pressed())
            {
                /* wait for release */
            }
            break;
        }

        if (KEY2_Pressed())
        {
            BEEP_BeepOnce();

            while (KEY2_Pressed())
            {
                /* wait for release */
            }
        }
    }

    if ((s_led_on) && (!changed))
    {
        s_color_index = (uint8_t)((s_color_index + 1u) % 7u);
    }
}
