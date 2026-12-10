/**
  ******************************************************************************
  * @file    beep_sos.c
  * @brief   ???????STM32F103 ??? SOS ??(? main,??????)
  *
  * ?????:BEEP ??? PA8 -> R19(1K) -> Q4 ??;
  *            Q4 ???? GND,PA8 ??? -> ????(?????)?
  * ????:PA8 ?????????????
  ******************************************************************************
  */
#include "beep_sos.h"
#include "stm32f10x.h"

/*-------------------- ???? --------------------*/
#define BEEP_PORT       GPIOA
#define BEEP_CLK        RCC_APB2Periph_GPIOA
#define BEEP_PIN        GPIO_Pin_8

#define BEEP_ON()       GPIO_SetBits(BEEP_PORT, BEEP_PIN)
#define BEEP_OFF()      GPIO_ResetBits(BEEP_PORT, BEEP_PIN)

/* ????(ms) */
#define DOT_MS          100U
#define DASH_MS         300U
#define SYMBOL_GAP_MS   100U
#define GROUP_GAP_MS    300U

/**
  * @brief  ????:SysTick ??,??? SystemCoreClock,????
  */
static void BEEP_Delay_ms(uint32_t ms)
{
    SysTick->LOAD = 72000UL - 1UL;                 /* 72MHz -> 1ms */
    SysTick->VAL  = 0UL;
    SysTick->CTRL = (1UL << 2) | (1UL << 0);

    while (ms--)
    {
        while ((SysTick->CTRL & (1UL << 16)) == 0UL)
        {
        }
    }
    SysTick->CTRL = 0UL;
}

/**
  * @brief  PA8 ???????,????
  */
void BEEP_SOS_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    RCC_APB2PeriphClockCmd(BEEP_CLK, ENABLE);

    GPIO_InitStructure.GPIO_Pin   = BEEP_PIN;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_Out_PP;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(BEEP_PORT, &GPIO_InitStructure);

    BEEP_OFF();
}

/**
  * @brief  ? times ?
  */
static void BEEP_BeepTimes(uint16_t times, uint16_t on_ms, uint16_t gap_ms)
{
    uint16_t i;

    for (i = 0; i < times; i++)
    {
        BEEP_ON();
        BEEP_Delay_ms(on_ms);
        BEEP_OFF();

        if (i < (uint16_t)(times - 1U))
        {
            BEEP_Delay_ms(gap_ms);
        }
    }
}

/**
  * @brief  ?? SOS:?? — ?? — ??
  */
void BEEP_SOS_Play(void)
{
    BEEP_BeepTimes(3, DOT_MS,  SYMBOL_GAP_MS);
    BEEP_Delay_ms(GROUP_GAP_MS);

    BEEP_BeepTimes(3, DASH_MS, SYMBOL_GAP_MS);
    BEEP_Delay_ms(GROUP_GAP_MS);

    BEEP_BeepTimes(3, DOT_MS,  SYMBOL_GAP_MS);

    BEEP_OFF();
}
