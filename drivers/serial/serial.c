#include "../include/serial/serial.h"

#include <stdint.h>

#include "../include/io/ports.h"

#define REG_DATA        0u
#define REG_IER         1u
#define REG_FCR         2u
#define REG_LCR         3u
#define REG_MCR         4u
#define REG_LSR         5u

#define LSR_DATA_READY  0x01u
#define LSR_TX_EMPTY    0x20u

#define SERIAL_TX_SPIN  200000u

static uint16_t serial_port;
static uint8_t serial_ready;

int serial_init(uint16_t port) {
    outb(port + REG_IER, 0x00);
    outb(port + REG_LCR, 0x80);
    outb(port + REG_DATA, 0x01);
    outb(port + REG_IER, 0x00);
    outb(port + REG_LCR, 0x03);
    outb(port + REG_FCR, 0xC7);
    outb(port + REG_MCR, 0x0B);

    outb(port + REG_MCR, 0x1E);
    outb(port + REG_DATA, 0xAE);
    if (inb(port + REG_DATA) != 0xAE) {
        serial_ready = 0;
        return 0;
    }

    outb(port + REG_MCR, 0x0F);
    serial_port = port;
    serial_ready = 1;
    return 1;
}

int serial_is_available(void) {
    return serial_ready;
}

void serial_putc(char character) {
    if (!serial_ready) {
        return;
    }
    if (character == '\n') {
        serial_putc('\r');
    }
    for (uint32_t spin = 0; spin < SERIAL_TX_SPIN; ++spin) {
        if ((inb(serial_port + REG_LSR) & LSR_TX_EMPTY) != 0) {
            break;
        }
    }
    outb(serial_port + REG_DATA, (uint8_t)character);
}

void serial_write(const char *string) {
    while (*string != '\0') {
        serial_putc(*string++);
    }
}

int serial_data_ready(void) {
    if (!serial_ready) {
        return 0;
    }
    return (inb(serial_port + REG_LSR) & LSR_DATA_READY) != 0;
}

int serial_getc(void) {
    if (!serial_data_ready()) {
        return -1;
    }
    return inb(serial_port + REG_DATA);
}