#ifndef __KEY_RGB_BEEP_H
#define __KEY_RGB_BEEP_H

#include "stm32f10x.h"

/*
 * KEY1: PA0, press = high  -> toggle RGB 7-color LED on/off
 * KEY2: PC13, press = high -> buzzer beeps once
 *
 * RGB LED is common-anode to 3V3:
 *   LED_R = PB5, LED_G = PB0, LED_B = PB1, low level lights the color.
 * Buzzer:
 *   BEEP  = PA8, high level turns the buzzer on.
 */

void KEY_RGB_BEEP_Init(void);
void KEY_RGB_BEEP_Task(void);

#endif /* __KEY_RGB_BEEP_H */
