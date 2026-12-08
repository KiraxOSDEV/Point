#include <stdint.h>

#include "../include/graphics/framebuffer.h"
#include "../include/memory/pmm.h"
#include "../include/memory/slub.h"
#include "../include/kernel/kprintf.h"
#include "../include/graphics/text.h"
#include "../include/graphics/vbe.h"
#include "../include/serial/serial.h"

#define BOOT_INFO_ADDR 0x0500u
#define BOOT_MAGIC     0x4E494F50u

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
    const memory_map_t map = get_mmap();
    uint64_t usable_bytes = 0;

    text_write("E820 BASE LEN TYPE\n");
    for (uint32_t i = 0; i < map.count; ++i) {
        const mmap_entry_t *entry = &map.entries[i];
        text_write_hex(entry->base_addr, 16);
        text_putc(' ');
        text_write_hex(entry->length, 16);
        text_putc(' ');
        text_write(e820_type_name(entry->type));
        text_putc('\n');

        if (entry->type == MMAP_TYPE_USABLE) {
            usable_bytes += entry->length;
        }
    }

    text_write("USABLE MEM: ");
    text_write_dec(usable_bytes >> 20);
    text_write(" MB\n");
}

static void test_pmm(void) {
    const uint64_t free_before = pmm_get_free_memory();
    uint8_t *probe = (uint8_t *)pmm_calloc(PAGE_SIZE);
    if (probe == 0) {
        text_set_color(0x0C);
        text_write("PMM TEST FAILED: ALLOCATION\n");
        text_set_color(0x07);
        return;
    }

    const uint64_t physical_address = pmm_get_phys_addr(probe);
    uint8_t zeroed = 1;
    for (uint64_t i = 0; i < PAGE_SIZE; ++i) {
        if (probe[i] != 0) {
            zeroed = 0;
            break;
        }
    }

    pmm_free(probe);
    if (!zeroed || pmm_get_free_memory() != free_before) {
        text_set_color(0x0C);
        text_write("PMM TEST FAILED: FREE/ZERO\n");
        text_set_color(0x07);
        return;
    }

    text_set_color(0x0A);
    text_write("PMM TEST OK, PAGE AT 0X");
    text_write_hex(physical_address, 16);
    text_putc('\n');
    text_set_color(0x07);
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

static void test_slub(void) {
    const uint64_t pages_before = pmm_get_used_memory();
    void *objects[96];
    uint32_t ok = 1;

    for (uint32_t i = 0; i < 96; ++i) {
        const uint64_t size = 16u + (uint64_t)(i % 12u) * 80u;
        uint8_t *object = (uint8_t *)kzalloc(size);
        if (object == 0) {
            ok = 0;
            objects[i] = 0;
            continue;
        }
        for (uint64_t j = 0; j < size; ++j) {
            if (object[j] != 0) {
                ok = 0;
            }
            object[j] = (uint8_t)(i + 1);
        }
        objects[i] = object;
    }

    void *large = kmalloc(8192);
    if (large == 0) {
        ok = 0;
    }

    for (uint32_t i = 0; i < 96; ++i) {
        const uint64_t size = 16u + (uint64_t)(i % 12u) * 80u;
        const uint8_t *object = (const uint8_t *)objects[i];
        if (object == 0) {
            continue;
        }
        for (uint64_t j = 0; j < size; ++j) {
            if (object[j] != (uint8_t)(i + 1)) {
                ok = 0;
            }
        }
    }

    for (uint32_t i = 0; i < 96; ++i) {
        kfree(objects[i]);
    }
    kfree(large);

    if (!ok || slub_get_active_objects() != 0 ||
        pmm_get_used_memory() > pages_before + PAGE_SIZE * 12u) {
        text_set_color(0x0C);
        text_write("SLUB TEST FAILED\n");
        text_set_color(0x07);
        return;
    }

    text_set_color(0x0A);
    text_write("SLUB TEST OK\n");
    text_set_color(0x07);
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

    kprintf_init();
    kinfo("serial %s, kprintf ready", serial_is_available() ? "COM1 ok" : "absent");

    init_pmm();
    pmm_map_high_memory();
    pmm_print_stats();
    test_pmm();

    slub_init();
    test_slub();
    slub_print_stats();
    kinfo("slub active objects %lu, pages %lu", slub_get_active_objects(), slub_get_slab_pages());
    kinfo("pmm free %lu MB of %lu MB", pmm_get_free_memory() >> 20, pmm_get_total_memory() >> 20);

    text_set_color(0x0A);
    text_write("STAGE3 OK\n");
    text_debug_block(5, 0x0000FF00u);

    halt_forever();
}