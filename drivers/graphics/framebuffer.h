#ifndef POINT_FRAMEBUFFER_H
#define POINT_FRAMEBUFFER_H

#include <stdint.h>

void framebuffer_init(void);
void fb_putpixel(uint32_t x, uint32_t y, uint32_t color);
void fb_fill(uint32_t color);
void fb_fill_rect(uint32_t x, uint32_t y, uint32_t width,
                  uint32_t height, uint32_t color);
void fb_draw_rgb565_centered(const uint8_t *pixels,
                             uint16_t image_width,
                             uint16_t image_height);
void fb_scroll_up(uint32_t pixels, uint32_t background_color);
uint16_t fb_get_width(void);
uint16_t fb_get_height(void);

#endif
