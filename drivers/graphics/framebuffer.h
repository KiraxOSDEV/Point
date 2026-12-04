#ifndef POINT_FRAMEBUFFER_H
#define POINT_FRAMEBUFFER_H

#include <stdint.h>

void framebuffer_init(void);
void fb_putpixel(uint32_t x, uint32_t y, uint32_t color);
void fb_fill(uint32_t color);
void fb_fill_rect(uint32_t x, uint32_t y, uint32_t width,
                  uint32_t height, uint32_t color);
void fb_scroll_up(uint32_t pixels, uint32_t background_color);
uint16_t fb_get_width(void);
uint16_t fb_get_height(void);

#endif
