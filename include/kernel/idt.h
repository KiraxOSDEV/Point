#ifndef POINT_KERNEL_IDT_H
#define POINT_KERNEL_IDT_H

#include <stdint.h>

#define IDT_EXCEPTION_COUNT 32u

typedef struct {
    uint64_t r15, r14, r13, r12, r11, r10, r9, r8;
    uint64_t rbp, rdi, rsi, rdx, rcx, rbx, rax;
    uint64_t vector, error;
    uint64_t rip, cs, rflags, rsp, ss;
} exception_frame_t;

void idt_init(void);
void exception_handler(exception_frame_t *frame);

#endif
