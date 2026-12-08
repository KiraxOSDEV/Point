#include "../include/graphics/text.h"

#include "../include/graphics/font8x8.h"
#include "../include/graphics/framebuffer.h"
#include "../include/graphics/vbe.h"

static const uint32_t palette[16] = {
    0x00000000, 0x000000AA, 0x0000AA00, 0x0000AAAA,
    0x00AA0000, 0x00AA00AA, 0x00AA5500, 0x00AAAAAA,
    0x00555555, 0x005555FF, 0x0055FF55, 0x0055FFFF,
    0x00FF5555, 0x00FF55FF, 0x00FFFF55, 0x00FFFFFF
};

static uint32_t cursor_column;
static uint32_t cursor_row;
static uint32_t columns = 80;
static uint32_t rows = 24;
static uint32_t first_row;
static uint8_t current_color = 0x07;

static void draw_glyph(char character) {
    const uint32_t x = cursor_column * 8;
    const uint32_t y = cursor_row * 16;
    const unsigned char *glyph = font8x8_basic[(unsigned char)character - 32];
    const uint32_t foreground = palette[current_color & 0x0F];

    for (uint32_t row = 0; row < 8; ++row) {
        for (uint32_t column = 0; column < 8; ++column) {
            const uint32_t color =
                (glyph[row] & (1u << column)) ? foreground : 0;
            fb_putpixel(x + column, y + row * 2, color);
            fb_putpixel(x + column, y + row * 2 + 1, color);
        }
    }
}

void text_init(void) {
    current_color = 0x07;
    cursor_column = 0;
    if (vbe_is_available()) {
        columns = fb_get_width() / 8;
        rows = fb_get_height() / 16;
        first_row = 2;
        if (columns == 0) {
            columns = 1;
        }
        if (rows <= first_row) {
            first_row = 0;
        }
    } else {
        columns = 80;
        rows = 24;
        first_row = 0;
    }
    cursor_row = first_row;
}

void text_clear(void) {
    if (vbe_is_available()) {
        fb_fill(0);
    } else {
        volatile uint16_t *video = (volatile uint16_t *)(uintptr_t)0xB8000;
        for (uint32_t i = 0; i < 2000; ++i) {
            video[i] = 0x0720;
        }
    }
    cursor_column = 0;
    cursor_row = first_row;
}

void text_set_color(uint8_t color) {
    current_color = color;
}

static void text_scroll(void) {
    if (vbe_is_available()) {
        const uint32_t pitch = vbe_get_pitch();
        volatile uint8_t *fb = vbe_get_framebuffer();
        const uint32_t top = first_row * 16 * pitch;
        const uint32_t n = (rows - first_row - 1) * 16 * pitch;
        const uint32_t s = 16 * pitch;
        for (uint32_t i = 0; i < n; ++i) {
            fb[top + i] = fb[top + s + i];
        }
        fb_fill_rect(0, (rows - 1) * 16, fb_get_width(), 16, 0);
    } else {
        volatile uint16_t *v = (volatile uint16_t *)(uintptr_t)0xB8000;
        const uint32_t n = (rows - first_row - 1) * columns;
        for (uint32_t i = 0; i < n; ++i) {
            v[first_row * columns + i] = v[(first_row + 1) * columns + i];
        }
        for (uint32_t i = 0; i < columns; ++i) {
            v[(rows - 1) * columns + i] = 0x0720;
        }
    }
    cursor_row = rows - 1;
}

void text_putc(char character) {
    if (character == '\n') {
        cursor_column = 0;
        ++cursor_row;
        if (cursor_row >= rows) {
            text_scroll();
        }
        return;
    }
    if (character == '\r') {
        cursor_column = 0;
        return;
    }

    unsigned char value = (unsigned char)character;
    if (value >= 'a' && value <= 'z') {
        value = (unsigned char)(value - 'a' + 'A');
    }
    if (value < 32 || value > 95) {
        value = '?';
    }
    if (cursor_column >= columns) {
        text_putc('\n');
    }

    if (vbe_is_available()) {
        draw_glyph((char)value);
    } else {
        volatile uint16_t *video = (volatile uint16_t *)(uintptr_t)0xB8000;
        video[cursor_row * columns + cursor_column] =
            (uint16_t)value | ((uint16_t)current_color << 8);
    }
    ++cursor_column;
}

void text_write(const char *string) {
    while (*string != '\0') {
        text_putc(*string++);
    }
}

void text_write_hex(uint64_t value, uint8_t digits) {
    static const char hex[] = "0123456789ABCDEF";
    if (digits > 16) {
        digits = 16;
    }
    while (digits != 0) {
        const uint8_t shift = (uint8_t)((digits - 1) * 4);
        text_putc(hex[(value >> shift) & 0x0F]);
        --digits;
    }
}

void text_write_dec(uint64_t value) {
    char buffer[20];
    uint32_t length = 0;

    do {
        buffer[length++] = (char)('0' + (value % 10));
        value /= 10;
    } while (value != 0);

    while (length != 0) {
        text_putc(buffer[--length]);
    }
}

void text_debug_block(uint32_t phase, uint32_t color) {
    if (phase >= 6) {
        return;
    }

    if (vbe_is_available()) {
        fb_fill_rect(8 + phase * 24, 8, 16, 16, color);
        return;
    }

    volatile uint16_t *debug_memory =
        (volatile uint16_t *)(uintptr_t)0xB8F00;
    const uint8_t attribute = color == 0x00FF0000 ? 0x0C : 0x0A;
    debug_memory[phase] = (uint16_t)0xDB | ((uint16_t)attribute << 8);
}