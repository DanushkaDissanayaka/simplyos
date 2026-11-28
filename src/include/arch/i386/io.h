#ifndef IO_H
#define IO_H

#include <stdint.h>

// Write one byte to an x86 I/O port
static inline void outb(uint16_t port, uint8_t value)
{
    __asm__ volatile (
        "outb %0, %1"
        :
        : "a"(value), "Nd"(port)
    );
}

// Read one byte from an x86 I/O port
static inline uint8_t inb(uint16_t port)
{
    uint8_t value;
    __asm__ volatile (
        "inb %1, %0"
        : "=a"(value)
        : "Nd"(port)
    );
    return value;
}

// Short I/O delay (~1-4 us) used during legacy PIC programming
static inline void io_wait(void)
{
    outb(0x80, 0);
}

#endif
