#include "framebuffer.h"
#include "vbe.h"

void framebuffer_init(void) {
    vbe_init();
}

void fb_putpixel(uint32_t x, uint32_t y, uint32_t color) {
    const vbe_info_t vbe = get_vbe_struct();
    if (!vbe_is_available() || x >= vbe.width || y >= vbe.height) {
        return;
    }

    volatile uint8_t *pixel =
        vbe_get_framebuffer() + (uint32_t)y * vbe.pitch;
    if (vbe.bpp == 32) {
        *(volatile uint32_t *)(pixel + x * 4) = color;
    } else {
        pixel += x * 3;
        pixel[0] = (uint8_t)color;
        pixel[1] = (uint8_t)(color >> 8);
        pixel[2] = (uint8_t)(color >> 16);
    }
}

void fb_fill_rect(uint32_t x, uint32_t y, uint32_t width,
                  uint32_t height, uint32_t color) {
    const vbe_info_t vbe = get_vbe_struct();
    if (!vbe_is_available() || x >= vbe.width || y >= vbe.height) {
        return;
    }

    if (width > (uint32_t)vbe.width - x) {
        width = (uint32_t)vbe.width - x;
    }
    if (height > (uint32_t)vbe.height - y) {
        height = (uint32_t)vbe.height - y;
    }

    volatile uint8_t *framebuffer = vbe_get_framebuffer();
    if (vbe.bpp == 32) {
        for (uint32_t row = 0; row < height; ++row) {
            volatile uint32_t *pixel =
                (volatile uint32_t *)(framebuffer +
                    (uint32_t)(y + row) * vbe.pitch + x * 4);
            for (uint32_t column = 0; column < width; ++column) {
                pixel[column] = color;
            }
        }
        return;
    }

    for (uint32_t row = 0; row < height; ++row) {
        volatile uint8_t *pixel =
            framebuffer + (uint32_t)(y + row) * vbe.pitch + x * 3;
        for (uint32_t column = 0; column < width; ++column) {
            pixel[0] = (uint8_t)color;
            pixel[1] = (uint8_t)(color >> 8);
            pixel[2] = (uint8_t)(color >> 16);
            pixel += 3;
        }
    }
}

void fb_fill(uint32_t color) {
    const vbe_info_t vbe = get_vbe_struct();
    if (!vbe_is_available()) {
        return;
    }
    fb_fill_rect(0, 0, vbe.width, vbe.height, color);
}

void fb_scroll_up(uint32_t pixels, uint32_t background_color) {
    const vbe_info_t vbe = get_vbe_struct();
    if (!vbe_is_available() || pixels == 0) {
        return;
    }
    if (pixels >= vbe.height) {
        fb_fill(background_color);
        return;
    }

    volatile uint8_t *framebuffer = vbe_get_framebuffer();
    const uint32_t bytes_to_move = (uint32_t)(vbe.height - pixels) * vbe.pitch;
    const uint32_t bytes_to_clear = (uint32_t)pixels * vbe.pitch;

    for (uint32_t i = 0; i < bytes_to_move; ++i) {
        framebuffer[i] = framebuffer[i + bytes_to_clear];
    }
    for (uint32_t i = 0; i < bytes_to_clear; ++i) {
        framebuffer[bytes_to_move + i] = 0;
    }

    fb_fill_rect(0, vbe.height - pixels, vbe.width, pixels, background_color);
}

uint16_t fb_get_width(void) {
    return vbe_get_width();
}

uint16_t fb_get_height(void) {
    return vbe_get_height();
}
