#include "../include/kernel/kprintf.h"

#include <stdarg.h>
#include <stdint.h>

#include "../include/graphics/text.h"
#include "../include/serial/serial.h"

#define FLAG_LEFT   0x01u
#define FLAG_ZERO   0x02u
#define FLAG_PLUS   0x04u
#define FLAG_SPACE  0x08u
#define FLAG_ALT    0x10u
#define FLAG_UPPER  0x20u

#define LEN_INT     0
#define LEN_LONG    1
#define LEN_LLONG   2
#define LEN_SIZE    3
#define LEN_CHAR    4
#define LEN_SHORT   5

static volatile uint32_t kprintf_lock;
static int log_level = KLOG_INFO;
static uint8_t screen_enabled = 1;

static void lock_output(void) {
    while (__sync_lock_test_and_set(&kprintf_lock, 1)) {
        while (kprintf_lock != 0) {
            __asm__ volatile ("pause");
        }
    }
}

static void unlock_output(void) {
    __sync_lock_release(&kprintf_lock);
}

void kprintf_init(void) {
    kprintf_lock = 0;
    log_level = KLOG_INFO;
    screen_enabled = 1;
    serial_init(SERIAL_COM1);
}

void kprintf_force_unlock(void) {
    kprintf_lock = 0;
}

void kputc(char character) {
    if (screen_enabled) {
        text_putc(character);
    }
    serial_putc(character);
}

void kputs(const char *string) {
    if (string == 0) {
        string = "(null)";
    }
    while (*string != '\0') {
        kputc(*string++);
    }
}

static int emit_padded(const char *prefix, uint32_t prefix_length,
                       const char *digits, uint32_t digit_length,
                       int width, uint32_t flags, char pad_override) {
    uint32_t total = prefix_length + digit_length;
    int pad = width > (int)total ? width - (int)total : 0;
    int written = 0;

    if ((flags & FLAG_LEFT) == 0 && pad_override != '0') {
        for (int i = 0; i < pad; ++i) {
            kputc(' ');
            ++written;
        }
    }
    for (uint32_t i = 0; i < prefix_length; ++i) {
        kputc(prefix[i]);
        ++written;
    }
    if ((flags & FLAG_LEFT) == 0 && pad_override == '0') {
        for (int i = 0; i < pad; ++i) {
            kputc('0');
            ++written;
        }
    }
    for (uint32_t i = 0; i < digit_length; ++i) {
        kputc(digits[i]);
        ++written;
    }
    if ((flags & FLAG_LEFT) != 0) {
        for (int i = 0; i < pad; ++i) {
            kputc(' ');
            ++written;
        }
    }
    return written;
}

static int format_unsigned(uint64_t value, uint32_t base, int negative,
                           int width, int precision, uint32_t flags) {
    char digits[72];
    char prefix[4];
    uint32_t prefix_length = 0;
    uint32_t count = 0;
    const char *alphabet = (flags & FLAG_UPPER) != 0
                               ? "0123456789ABCDEF"
                               : "0123456789abcdef";

    if (value == 0) {
        digits[count++] = '0';
    }
    while (value != 0) {
        digits[count++] = alphabet[value % base];
        value /= base;
    }
    while ((int)count < precision && count < sizeof(digits)) {
        digits[count++] = '0';
    }

    char reversed[72];
    for (uint32_t i = 0; i < count; ++i) {
        reversed[i] = digits[count - 1 - i];
    }

    if (negative) {
        prefix[prefix_length++] = '-';
    } else if ((flags & FLAG_PLUS) != 0) {
        prefix[prefix_length++] = '+';
    } else if ((flags & FLAG_SPACE) != 0) {
        prefix[prefix_length++] = ' ';
    }
    if ((flags & FLAG_ALT) != 0 && base == 16) {
        prefix[prefix_length++] = '0';
        prefix[prefix_length++] = (flags & FLAG_UPPER) != 0 ? 'X' : 'x';
    }

    char pad = ((flags & FLAG_ZERO) != 0 && precision < 0) ? '0' : ' ';
    return emit_padded(prefix, prefix_length, reversed, count, width, flags, pad);
}

static int format_string(const char *string, int width, int precision,
                         uint32_t flags) {
    if (string == 0) {
        string = "(null)";
    }
    uint32_t length = 0;
    while (string[length] != '\0' &&
           (precision < 0 || (int)length < precision)) {
        ++length;
    }
    return emit_padded("", 0, string, length, width, flags, ' ');
}

static uint64_t fetch_unsigned(va_list *args, int length) {
    switch (length) {
    case LEN_LLONG:
        return va_arg(*args, unsigned long long);
    case LEN_LONG:
        return va_arg(*args, unsigned long);
    case LEN_SIZE:
        return va_arg(*args, uintptr_t);
    case LEN_CHAR:
        return (unsigned char)va_arg(*args, unsigned int);
    case LEN_SHORT:
        return (unsigned short)va_arg(*args, unsigned int);
    default:
        return va_arg(*args, unsigned int);
    }
}

static int64_t fetch_signed(va_list *args, int length) {
    switch (length) {
    case LEN_LLONG:
        return va_arg(*args, long long);
    case LEN_LONG:
        return va_arg(*args, long);
    case LEN_SIZE:
        return (int64_t)va_arg(*args, intptr_t);
    case LEN_CHAR:
        return (signed char)va_arg(*args, int);
    case LEN_SHORT:
        return (short)va_arg(*args, int);
    default:
        return va_arg(*args, int);
    }
}

static int vformat(const char *format, va_list args) {
    int written = 0;
    va_list ap;
    va_copy(ap, args);

    while (*format != '\0') {
        if (*format != '%') {
            kputc(*format++);
            ++written;
            continue;
        }
        ++format;

        uint32_t flags = 0;
        for (;;) {
            if (*format == '-') {
                flags |= FLAG_LEFT;
            } else if (*format == '0') {
                flags |= FLAG_ZERO;
            } else if (*format == '+') {
                flags |= FLAG_PLUS;
            } else if (*format == ' ') {
                flags |= FLAG_SPACE;
            } else if (*format == '#') {
                flags |= FLAG_ALT;
            } else {
                break;
            }
            ++format;
        }

        int width = 0;
        if (*format == '*') {
            width = va_arg(ap, int);
            if (width < 0) {
                flags |= FLAG_LEFT;
                width = -width;
            }
            ++format;
        } else {
            while (*format >= '0' && *format <= '9') {
                width = width * 10 + (*format - '0');
                ++format;
            }
        }

        int precision = -1;
        if (*format == '.') {
            ++format;
            precision = 0;
            if (*format == '*') {
                precision = va_arg(ap, int);
                ++format;
            } else {
                while (*format >= '0' && *format <= '9') {
                    precision = precision * 10 + (*format - '0');
                    ++format;
                }
            }
        }

        int length = LEN_INT;
        for (;;) {
            if (*format == 'l') {
                length = length == LEN_LONG ? LEN_LLONG : LEN_LONG;
            } else if (*format == 'z' || *format == 't' || *format == 'j') {
                length = LEN_SIZE;
            } else if (*format == 'h') {
                length = length == LEN_SHORT ? LEN_CHAR : LEN_SHORT;
            } else {
                break;
            }
            ++format;
        }

        const char specifier = *format;
        if (specifier == '\0') {
            break;
        }
        ++format;

        switch (specifier) {
        case '%':
            kputc('%');
            ++written;
            break;
        case 'c': {
            char character = (char)va_arg(ap, int);
            written += emit_padded("", 0, &character, 1, width, flags, ' ');
            break;
        }
        case 's':
            written += format_string(va_arg(ap, const char *), width,
                                     precision, flags);
            break;
        case 'd':
        case 'i': {
            int64_t value = fetch_signed(&ap, length);
            int negative = value < 0;
            uint64_t magnitude = negative ? (uint64_t)0 - (uint64_t)value
                                          : (uint64_t)value;
            written += format_unsigned(magnitude, 10, negative, width,
                                       precision, flags);
            break;
        }
        case 'u':
            written += format_unsigned(fetch_unsigned(&ap, length), 10, 0,
                                       width, precision,
                                       flags & ~(FLAG_PLUS | FLAG_SPACE));
            break;
        case 'o':
            written += format_unsigned(fetch_unsigned(&ap, length), 8, 0,
                                       width, precision,
                                       flags & ~(FLAG_PLUS | FLAG_SPACE));
            break;
        case 'X':
            flags |= FLAG_UPPER;
            __attribute__((fallthrough));
        case 'x':
            written += format_unsigned(fetch_unsigned(&ap, length), 16, 0,
                                       width, precision,
                                       flags & ~(FLAG_PLUS | FLAG_SPACE));
            break;
        case 'p': {
            uint64_t value = (uint64_t)(uintptr_t)va_arg(ap, void *);
            if (value == 0) {
                written += format_string("(nil)", width, -1, flags);
            } else {
                written += format_unsigned(value, 16, 0, width, precision,
                                           (flags | FLAG_ALT) & ~(FLAG_PLUS | FLAG_SPACE));
            }
            break;
        }
        default:
            kputc('%');
            kputc(specifier);
            written += 2;
            break;
        }
    }

    va_end(ap);
    return written;
}

int kvprintf(const char *format, va_list args) {
    lock_output();
    int written = vformat(format, args);
    unlock_output();
    return written;
}

int kprintf(const char *format, ...) {
    va_list args;
    va_start(args, format);
    int written = kvprintf(format, args);
    va_end(args);
    return written;
}

void klog_set_level(int level) {
    log_level = level;
}

void klog(int level, const char *format, ...) {
    if (level < log_level) {
        return;
    }

    static const char *const names[] = { "DEBUG", "INFO ", "WARN ", "ERROR" };
    static const uint8_t colors[] = { 0x08, 0x0A, 0x0E, 0x0C };
    if (level < KLOG_DEBUG || level > KLOG_ERROR) {
        level = KLOG_INFO;
    }

    va_list args;
    va_start(args, format);
    lock_output();
    text_set_color(colors[level]);
    kputc('[');
    kputs(names[level]);
    kputc(']');
    text_set_color(0x07);
    kputc(' ');
    vformat(format, args);
    kputc('\n');
    unlock_output();
    va_end(args);
}

void kpanic(const char *format, ...) {
    va_list args;
    va_start(args, format);
    __asm__ volatile ("cli");
    kprintf_lock = 0;
    text_set_color(0x4F);
    kputs("\n*** KERNEL PANIC ***\n");
    vformat(format, args);
    kputc('\n');
    va_end(args);
    for (;;) {
        __asm__ volatile ("hlt");
    }
}