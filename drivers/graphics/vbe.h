#ifndef POINT_VBE_H
#define POINT_VBE_H

#include <stdint.h>

typedef struct {
    uint16_t width;
    uint16_t height;
    uint16_t pitch;
    uint8_t bpp;
    uint32_t framebuffer_address;
} vbe_info_t;

void vbe_init(void);
int vbe_is_available(void);
uint16_t vbe_get_width(void);
uint16_t vbe_get_height(void);
uint16_t vbe_get_pitch(void);
uint8_t vbe_get_bpp(void);
uint32_t vbe_get_framebuffer_address(void);
volatile uint8_t *vbe_get_framebuffer(void);
vbe_info_t get_vbe_struct(void);

#endif
