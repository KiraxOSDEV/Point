#ifndef POINT_KERNEL_GDT_H
#define POINT_KERNEL_GDT_H

#include <stdint.h>

#define GDT_SEL_NULL        0x00u
#define GDT_SEL_KCODE       0x08u
#define GDT_SEL_KDATA       0x10u
#define GDT_SEL_UDATA       (0x18u | 3u)
#define GDT_SEL_UCODE       (0x20u | 3u)
#define GDT_SEL_TSS         0x28u

#define IST_NONE            0u
#define IST_DOUBLE_FAULT    1u
#define IST_NMI             2u
#define IST_MACHINE_CHECK   3u

#define KERNEL_STACK_SIZE   16384u
#define IST_STACK_SIZE      16384u

void gdt_init(void);
void tss_set_rsp0(uint64_t rsp0);
uint64_t tss_get_rsp0(void);
uint64_t gdt_kernel_stack_top(void);

#endif
