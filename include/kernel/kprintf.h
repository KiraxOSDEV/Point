#ifndef POINT_KERNEL_KPRINTF_H
#define POINT_KERNEL_KPRINTF_H

#include <stdarg.h>
#include <stdint.h>

#define KLOG_DEBUG 0
#define KLOG_INFO  1
#define KLOG_WARN  2
#define KLOG_ERROR 3

void kprintf_init(void);
void kprintf_force_unlock(void);
void kputc(char character);
void kputs(const char *string);
int kprintf(const char *format, ...) __attribute__((format(printf, 1, 2)));
int kvprintf(const char *format, va_list args);
void klog(int level, const char *format, ...) __attribute__((format(printf, 2, 3)));
void klog_set_level(int level);
void kpanic(const char *format, ...) __attribute__((noreturn, format(printf, 1, 2)));

#define kdebug(...) klog(KLOG_DEBUG, __VA_ARGS__)
#define kinfo(...)  klog(KLOG_INFO, __VA_ARGS__)
#define kwarn(...)  klog(KLOG_WARN, __VA_ARGS__)
#define kerror(...) klog(KLOG_ERROR, __VA_ARGS__)

#endif