#ifndef __LCD_FONT_H
#define __LCD_FONT_H
#include "stm32f10x.h"

/* Dot-matrix font: ASCII(8x16) + Chinese(16x16), 1bpp MSB-first, no emWin. */
typedef struct {
    uint16_t code;
    uint8_t  width;
    uint8_t  height;
    uint8_t  bytes_per_row;
    const uint8_t *data;
} LCD_FONT_GLYPH;

const LCD_FONT_GLYPH *LCD_FontFind(uint16_t code);

#endif /* __LCD_FONT_H */
