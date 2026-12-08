#ifndef POINT_DRIVERS_SERIAL_H
#define POINT_DRIVERS_SERIAL_H

#include <stdint.h>

#define SERIAL_COM1 0x3F8u
#define SERIAL_COM2 0x2F8u

int serial_init(uint16_t port);
int serial_is_available(void);
void serial_putc(char character);
void serial_write(const char *string);
int serial_data_ready(void);
int serial_getc(void);

#endif