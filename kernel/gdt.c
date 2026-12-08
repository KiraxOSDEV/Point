#include "../include/kernel/gdt.h"

#include <stdint.h>

typedef struct __attribute__((packed)) {
    uint32_t reserved0;
    uint64_t rsp[3];
    uint64_t reserved1;
    uint64_t ist[7];
    uint64_t reserved2;
    uint16_t reserved3;
    uint16_t iopb_offset;
} tss_t;

typedef struct __attribute__((packed)) {
    uint16_t limit;
    uint64_t base;
} gdt_register_t;

#define GDT_ENTRIES 7u

static uint64_t gdt[GDT_ENTRIES] __attribute__((aligned(16)));
static tss_t tss __attribute__((aligned(16)));

static uint8_t kernel_stack[KERNEL_STACK_SIZE] __attribute__((aligned(16)));
static uint8_t ist_double_fault[IST_STACK_SIZE] __attribute__((aligned(16)));
static uint8_t ist_nmi[IST_STACK_SIZE] __attribute__((aligned(16)));
static uint8_t ist_machine_check[IST_STACK_SIZE] __attribute__((aligned(16)));

static void gdt_set_tss(uint32_t index, uint64_t base, uint32_t limit) {
    gdt[index] = (uint64_t)(limit & 0xFFFFu) |
                 ((base & 0xFFFFFFu) << 16) |
                 (0x89ull << 40) |
                 ((uint64_t)((limit >> 16) & 0xFu) << 48) |
                 (((base >> 24) & 0xFFu) << 56);
    gdt[index + 1] = base >> 32;
}

void gdt_init(void) {
    for (uint32_t i = 0; i < GDT_ENTRIES; ++i) {
        gdt[i] = 0;
    }
    gdt[1] = 0x00209A0000000000ull;
    gdt[2] = 0x00CF92000000FFFFull;
    gdt[3] = 0x00CFF2000000FFFFull;
    gdt[4] = 0x0020FA0000000000ull;

    uint8_t *byte = (uint8_t *)&tss;
    for (uint32_t i = 0; i < sizeof(tss); ++i) {
        byte[i] = 0;
    }
    tss.rsp[0] = (uint64_t)(uintptr_t)(kernel_stack + KERNEL_STACK_SIZE);
    tss.ist[IST_DOUBLE_FAULT - 1] = (uint64_t)(uintptr_t)(ist_double_fault + IST_STACK_SIZE);
    tss.ist[IST_NMI - 1] = (uint64_t)(uintptr_t)(ist_nmi + IST_STACK_SIZE);
    tss.ist[IST_MACHINE_CHECK - 1] = (uint64_t)(uintptr_t)(ist_machine_check + IST_STACK_SIZE);
    tss.iopb_offset = (uint16_t)sizeof(tss);

    gdt_set_tss(5, (uint64_t)(uintptr_t)&tss, (uint32_t)sizeof(tss) - 1u);

    const gdt_register_t gdtr = {
        .limit = (uint16_t)(sizeof(gdt) - 1),
        .base = (uint64_t)(uintptr_t)gdt
    };

    __asm__ volatile (
        "lgdt %0\n\t"
        "pushq %1\n\t"
        "leaq 1f(%%rip), %%rax\n\t"
        "pushq %%rax\n\t"
        "lretq\n"
        "1:\n\t"
        "movw %2, %%ax\n\t"
        "movw %%ax, %%ds\n\t"
        "movw %%ax, %%es\n\t"
        "movw %%ax, %%ss\n\t"
        "xorl %%eax, %%eax\n\t"
        "movw %%ax, %%fs\n\t"
        "movw %%ax, %%gs\n\t"
        "movw %3, %%ax\n\t"
        "ltr %%ax"
        :
        : "m"(gdtr), "i"((uint64_t)GDT_SEL_KCODE), "i"((uint16_t)GDT_SEL_KDATA),
          "i"((uint16_t)GDT_SEL_TSS)
        : "rax", "memory");
}

void tss_set_rsp0(uint64_t rsp0) {
    tss.rsp[0] = rsp0;
}

uint64_t tss_get_rsp0(void) {
    return tss.rsp[0];
}

uint64_t gdt_kernel_stack_top(void) {
    return (uint64_t)(uintptr_t)(kernel_stack + KERNEL_STACK_SIZE);
}
