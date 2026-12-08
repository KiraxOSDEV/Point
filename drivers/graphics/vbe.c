#include "../include/graphics/vbe.h"

static vbe_info_t vbe;

static uint32_t read_physical_u32(uintptr_t address) {
    uint32_t value;
    __asm__ volatile ("movl (%1), %0"
                      : "=r"(value)
                      : "r"(address)
                      : "memory");
    return value;
}

void vbe_init(void) {
    vbe.framebuffer_address = read_physical_u32(0x0508);
    vbe.pitch = (uint16_t)read_physical_u32(0x050C);
    vbe.width = (uint16_t)read_physical_u32(0x0510);
    vbe.height = (uint16_t)read_physical_u32(0x0514);
    vbe.bpp = (uint8_t)read_physical_u32(0x0518);

    if (vbe.bpp != 24 && vbe.bpp != 32) {
        vbe.framebuffer_address = 0;
    }
}

int vbe_is_available(void) {
    return vbe.framebuffer_address != 0 &&
           vbe.width != 0 &&
           vbe.height != 0 &&
           vbe.pitch != 0;
}

uint16_t vbe_get_width(void) {
    return vbe.width;
}

uint16_t vbe_get_height(void) {
    return vbe.height;
}

uint16_t vbe_get_pitch(void) {
    return vbe.pitch;
}

uint8_t vbe_get_bpp(void) {
    return vbe.bpp;
}

uint32_t vbe_get_framebuffer_address(void) {
    return vbe.framebuffer_address;
}

volatile uint8_t *vbe_get_framebuffer(void) {
    return (volatile uint8_t *)(uintptr_t)vbe.framebuffer_address;
}

vbe_info_t get_vbe_struct(void) {
    return vbe;
}