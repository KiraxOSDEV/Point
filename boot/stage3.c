#include <stdint.h>

#include "../drivers/graphics/framebuffer.h"
#include "../drivers/graphics/text.h"
#include "../drivers/graphics/vbe.h"

#define BOOT_INFO_ADDR 0x0500u
#define BOOT_MAGIC     0x4E494F50u
#define E820_COUNT_ADDR 0x051Cu
#define E820_MAP_ADDR   0x1000u

typedef struct __attribute__((packed)) {
    uint64_t base;
    uint64_t length;
    uint32_t type;
    uint32_t attributes;
} e820_entry_t;

typedef struct __attribute__((packed)) {
    uint16_t offset_low;
    uint16_t selector;
    uint8_t ist;
    uint8_t attributes;
    uint16_t offset_middle;
    uint32_t offset_high;
    uint32_t reserved;
} idt_gate_t;

typedef struct __attribute__((packed)) {
    uint16_t limit;
    uint64_t base;
} idt_register_t;

static idt_gate_t idt[32];
extern uintptr_t isr_stub_table[32];
extern const uint8_t stage3_logo_start[];
extern const uint8_t stage3_logo_end[];

static uint32_t read_physical_u32(uintptr_t address) {
    uint32_t value;
    __asm__ volatile ("movl (%1), %0"
                      : "=r"(value)
                      : "r"(address)
                      : "memory");
    return value;
}

static void halt_forever(void) {
    __asm__ volatile ("cli");
    for (;;) {
        __asm__ volatile ("hlt");
    }
}

static void idt_init(void) {
    for (uint32_t i = 0; i < 32; ++i) {
        const uintptr_t address = isr_stub_table[i];
        idt[i].offset_low = (uint16_t)address;
        idt[i].selector = 0x08;
        idt[i].ist = 0;
        idt[i].attributes = 0x8E;
        idt[i].offset_middle = (uint16_t)(address >> 16);
        idt[i].offset_high = (uint32_t)(address >> 32);
        idt[i].reserved = 0;
    }

    const idt_register_t idtr = {
        .limit = (uint16_t)(sizeof(idt) - 1),
        .base = (uint64_t)(uintptr_t)idt
    };
    __asm__ volatile ("lidt %0" : : "m"(idtr));
}

static const char *e820_type_name(uint32_t type) {
    switch (type) {
        case 1: return "USABLE  ";
        case 2: return "RESERVED";
        case 3: return "ACPI RCL";
        case 4: return "ACPI NVS";
        case 5: return "BAD     ";
        default: return "UNKNOWN ";
    }
}

static void print_framebuffer_info(void) {
    if (!vbe_is_available()) {
        text_write("FB: NONE, TEXT MODE 80X24\n");
        return;
    }

    text_write("FB: ADDR 0X");
    text_write_hex(vbe_get_framebuffer_address(), 8);
    text_write(" ");
    text_write_dec(vbe_get_width());
    text_putc('X');
    text_write_dec(vbe_get_height());
    text_putc('X');
    text_write_dec(vbe_get_bpp());
    text_write(" PITCH ");
    text_write_dec(vbe_get_pitch());
    text_putc('\n');
}

static void print_memory_map(void) {
    const uint32_t count = read_physical_u32(E820_COUNT_ADDR);
    const e820_entry_t *entries =
        (const e820_entry_t *)(uintptr_t)E820_MAP_ADDR;
    uint64_t usable_bytes = 0;
    uint32_t safe_count = count > 128 ? 128 : count;

    text_write("E820 BASE LEN TYPE\n");
    for (uint32_t i = 0; i < safe_count; ++i) {
        const e820_entry_t *entry = &entries[i];
        text_write_hex(entry->base, 16);
        text_putc(' ');
        text_write_hex(entry->length, 16);
        text_putc(' ');
        text_write(e820_type_name(entry->type));
        text_putc('\n');

        if (entry->type == 1) {
            usable_bytes += entry->length;
        }
    }

    text_write("USABLE MEM: ");
    text_write_dec(usable_bytes >> 20);
    text_write(" MB\n");
}

static void draw_logo(void) {
    const uintptr_t logo_size =
        (uintptr_t)stage3_logo_end - (uintptr_t)stage3_logo_start;
    if (logo_size < 4) {
        return;
    }

    const uint16_t width =
        (uint16_t)stage3_logo_start[0] |
        ((uint16_t)stage3_logo_start[1] << 8);
    const uint16_t height =
        (uint16_t)stage3_logo_start[2] |
        ((uint16_t)stage3_logo_start[3] << 8);
    const uint64_t required_size =
        4 + (uint64_t)width * height * sizeof(uint16_t);
    if (width == 0 || height == 0 || required_size > logo_size) {
        return;
    }

    fb_draw_rgb565_centered(stage3_logo_start + 4, width, height);
}

void exception_handler(uint64_t vector, uint64_t error, uint64_t rip) {
    text_set_color(0x0C);
    text_write("EXC VEC 0X");
    text_write_hex(vector, 2);
    text_write(" ERR 0X");
    text_write_hex(error, 16);
    text_write(" RIP 0X");
    text_write_hex(rip, 16);
    text_putc('\n');
    halt_forever();
}

void stage3_main(uint32_t boot_info_address) {
    idt_init();
    framebuffer_init();
    text_init();
    text_clear();
    draw_logo();

    for (uint32_t phase = 0; phase < 5; ++phase) {
        text_debug_block(phase, 0x0000FF00u);
    }

    if (boot_info_address != BOOT_INFO_ADDR ||
        read_physical_u32(BOOT_INFO_ADDR) != BOOT_MAGIC) {
        text_debug_block(5, 0x00FF0000u);
        halt_forever();
    }

    text_set_color(0x0F);
    text_write("PO STAGE3 KERNEL, LONG MODE\n");

    text_set_color(0x0A);
    text_write("GDT LOADED\n");
    text_write("IDT LOADED, 32 EXCEPTIONS\n");

    text_set_color(0x0B);
    print_framebuffer_info();

    text_set_color(0x07);
    print_memory_map();

    text_set_color(0x0A);
    text_write("STAGE3 OK\n");
    text_debug_block(5, 0x0000FF00u);

    halt_forever();
}
