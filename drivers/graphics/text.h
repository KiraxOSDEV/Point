#ifndef POINT_TEXT_H
#define POINT_TEXT_H

#include <stdint.h>

void text_init(void);
void text_clear(void);
void text_set_color(uint8_t color);
void text_putc(char character);
void text_write(const char *string);
void text_write_hex(uint64_t value, uint8_t digits);
void text_write_dec(uint64_t value);
void text_debug_block(uint32_t phase, uint32_t color);

#endif
