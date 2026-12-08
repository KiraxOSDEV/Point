#include "../include/kernel/idt.h"

#include <stdint.h>

#include "../include/graphics/text.h"
#include "../include/kernel/gdt.h"
#include "../include/kernel/kprintf.h"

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

static idt_gate_t idt[IDT_EXCEPTION_COUNT] __attribute__((aligned(16)));
extern uintptr_t isr_stub_table[IDT_EXCEPTION_COUNT];

static const char *const exception_names[IDT_EXCEPTION_COUNT] = {
    "DIVIDE ERROR",
    "DEBUG",
    "NMI",
    "BREAKPOINT",
    "OVERFLOW",
    "BOUND RANGE EXCEEDED",
    "INVALID OPCODE",
    "DEVICE NOT AVAILABLE",
    "DOUBLE FAULT",
    "COPROCESSOR SEGMENT OVERRUN",
    "INVALID TSS",
    "SEGMENT NOT PRESENT",
    "STACK SEGMENT FAULT",
    "GENERAL PROTECTION FAULT",
    "PAGE FAULT",
    "RESERVED",
    "X87 FLOATING POINT",
    "ALIGNMENT CHECK",
    "MACHINE CHECK",
    "SIMD FLOATING POINT",
    "VIRTUALIZATION",
    "CONTROL PROTECTION",
    "RESERVED",
    "RESERVED",
    "RESERVED",
    "RESERVED",
    "RESERVED",
    "RESERVED",
    "HYPERVISOR INJECTION",
    "VMM COMMUNICATION",
    "SECURITY EXCEPTION",
    "RESERVED"
};

static uint8_t vector_ist(uint32_t vector) {
    switch (vector) {
        case 2:  return IST_NMI;
        case 8:  return IST_DOUBLE_FAULT;
        case 18: return IST_MACHINE_CHECK;
        default: return IST_NONE;
    }
}

void idt_init(void) {
    for (uint32_t i = 0; i < IDT_EXCEPTION_COUNT; ++i) {
        const uintptr_t address = isr_stub_table[i];
        idt[i].offset_low = (uint16_t)address;
        idt[i].selector = GDT_SEL_KCODE;
        idt[i].ist = vector_ist(i);
        idt[i].attributes = 0x8E;
        idt[i].offset_middle = (uint16_t)(address >> 16);
        idt[i].offset_high = (uint32_t)(address >> 32);
        idt[i].reserved = 0;
    }
    idt[3].attributes = 0xEE;

    const idt_register_t idtr = {
        .limit = (uint16_t)(sizeof(idt) - 1),
        .base = (uint64_t)(uintptr_t)idt
    };
    __asm__ volatile ("lidt %0" : : "m"(idtr));
}

static uint64_t read_cr0(void) {
    uint64_t value;
    __asm__ volatile ("movq %%cr0, %0" : "=r"(value));
    return value;
}

static uint64_t read_cr2(void) {
    uint64_t value;
    __asm__ volatile ("movq %%cr2, %0" : "=r"(value));
    return value;
}

static uint64_t read_cr3(void) {
    uint64_t value;
    __asm__ volatile ("movq %%cr3, %0" : "=r"(value));
    return value;
}

static uint64_t read_cr4(void) {
    uint64_t value;
    __asm__ volatile ("movq %%cr4, %0" : "=r"(value));
    return value;
}

static int vector_has_error_code(uint64_t vector) {
    switch (vector) {
        case 8: case 10: case 11: case 12: case 13:
        case 14: case 17: case 21: case 29: case 30:
            return 1;
        default:
            return 0;
    }
}

static void print_page_fault_error(uint64_t error) {
    kprintf("  CAUSE: %s, %s, %s%s%s\n",
            (error & 0x01) ? "PROTECTION VIOLATION" : "PAGE NOT PRESENT",
            (error & 0x02) ? "WRITE" : "READ",
            (error & 0x04) ? "USER MODE" : "SUPERVISOR MODE",
            (error & 0x08) ? ", RESERVED BIT SET" : "",
            (error & 0x10) ? ", INSTRUCTION FETCH" : "");
}

static void print_selector_error(uint64_t error) {
    static const char *const tables[4] = { "GDT", "IDT", "LDT", "IDT" };
    const uint32_t table = (uint32_t)((error >> 1) & 0x3);
    kprintf("  SELECTOR: %s INDEX %lu%s\n",
            tables[table],
            (unsigned long)((error >> 3) & 0x1FFF),
            (error & 0x01) ? ", EXTERNAL EVENT" : "");
}

static void print_rflags(uint64_t rflags) {
    static const struct {
        uint8_t bit;
        char name[3];
    } flags[] = {
        {0, "CF"}, {2, "PF"}, {4, "AF"}, {6, "ZF"}, {7, "SF"}, {8, "TF"},
        {9, "IF"}, {10, "DF"}, {11, "OF"}, {14, "NT"}, {16, "RF"},
        {17, "VM"}, {18, "AC"}, {19, "VF"}, {20, "VP"}, {21, "ID"}
    };
    kprintf("  FLAGS:");
    for (uint32_t i = 0; i < sizeof(flags) / sizeof(flags[0]); ++i) {
        if (rflags & (1ull << flags[i].bit)) {
            kprintf(" %s", flags[i].name);
        }
    }
    kprintf(" IOPL=%lu\n", (unsigned long)((rflags >> 12) & 3));
}

static void dump_stack(uint64_t rsp) {
    if (rsp == 0 || (rsp & 7) != 0 || rsp > 0xFFFFFFC0ull) {
        kprintf("  STACK: UNREADABLE\n");
        return;
    }
    kprintf("  STACK:\n");
    const uint64_t *stack = (const uint64_t *)(uintptr_t)rsp;
    for (uint32_t i = 0; i < 8; i += 2) {
        kprintf("    %016lx: %016lx %016lx\n",
                (unsigned long)(rsp + i * 8),
                (unsigned long)stack[i],
                (unsigned long)stack[i + 1]);
    }
}

static void dump_frame(const exception_frame_t *f) {
    kprintf("  RAX=%016lx RBX=%016lx RCX=%016lx\n",
            (unsigned long)f->rax, (unsigned long)f->rbx, (unsigned long)f->rcx);
    kprintf("  RDX=%016lx RSI=%016lx RDI=%016lx\n",
            (unsigned long)f->rdx, (unsigned long)f->rsi, (unsigned long)f->rdi);
    kprintf("  RBP=%016lx RSP=%016lx R8 =%016lx\n",
            (unsigned long)f->rbp, (unsigned long)f->rsp, (unsigned long)f->r8);
    kprintf("  R9 =%016lx R10=%016lx R11=%016lx\n",
            (unsigned long)f->r9, (unsigned long)f->r10, (unsigned long)f->r11);
    kprintf("  R12=%016lx R13=%016lx R14=%016lx\n",
            (unsigned long)f->r12, (unsigned long)f->r13, (unsigned long)f->r14);
    kprintf("  R15=%016lx RIP=%016lx\n",
            (unsigned long)f->r15, (unsigned long)f->rip);
    kprintf("  CS=%04lx SS=%04lx CPL=%lu RFLAGS=%016lx\n",
            (unsigned long)f->cs, (unsigned long)f->ss,
            (unsigned long)(f->cs & 3), (unsigned long)f->rflags);
    print_rflags(f->rflags);
    kprintf("  CR0=%016lx CR2=%016lx\n",
            (unsigned long)read_cr0(), (unsigned long)read_cr2());
    kprintf("  CR3=%016lx CR4=%016lx\n",
            (unsigned long)read_cr3(), (unsigned long)read_cr4());
}

static volatile uint32_t exception_depth;

void exception_handler(exception_frame_t *frame) {
    const uint64_t vector = frame->vector;

    if (vector == 3 || vector == 1) {
        kprintf("\nEXC %s AT RIP %016lx\n", exception_names[vector],
                (unsigned long)frame->rip);
        return;
    }

    __asm__ volatile ("cli");
    kprintf_force_unlock();

    if (exception_depth++ != 0) {
        for (;;) {
            __asm__ volatile ("cli; hlt");
        }
    }

    text_set_color(0x4F);
    kprintf("\n*** CPU EXCEPTION %lu: %s ***\n",
            (unsigned long)vector,
            vector < IDT_EXCEPTION_COUNT ? exception_names[vector] : "UNKNOWN");
    text_set_color(0x0C);

    if (vector_has_error_code(vector)) {
        kprintf("  ERROR CODE: %016lx\n", (unsigned long)frame->error);
        if (vector == 14) {
            kprintf("  FAULT ADDRESS: %016lx\n", (unsigned long)read_cr2());
            print_page_fault_error(frame->error);
        } else if (vector == 10 || vector == 11 || vector == 12 || vector == 13) {
            print_selector_error(frame->error);
        }
    }

    if (vector == 8) {
        kprintf("  DOUBLE FAULT, STATE IS UNRECOVERABLE\n");
    }

    dump_frame(frame);
    dump_stack(frame->rsp);

    text_set_color(0x4F);
    kprintf("*** SYSTEM HALTED ***\n");

    for (;;) {
        __asm__ volatile ("cli; hlt");
    }
}
