#include "drivers/serial.h"
#include "arch/i386/io.h"
#include "lib/stdio.h"
#include <stdarg.h>
#include <stdint.h>

#define COM1_PORT 0x3F8

#define SERIAL_DATA_REG(base) ((uint16_t)((base) + 0))
#define SERIAL_IER_REG(base)  ((uint16_t)((base) + 1))
#define SERIAL_FCR_REG(base)  ((uint16_t)((base) + 2))
#define SERIAL_LCR_REG(base)  ((uint16_t)((base) + 3))
#define SERIAL_MCR_REG(base)  ((uint16_t)((base) + 4))
#define SERIAL_LSR_REG(base)  ((uint16_t)((base) + 5))

#define SERIAL_LSR_TX_EMPTY   0x20
#define SERIAL_TX_TIMEOUT     100000U

static bool serial_ready = false;

static void serial_putc_raw(char c)
{
    for (uint32_t spin = 0; spin < SERIAL_TX_TIMEOUT; spin++)
    {
        if (inb(SERIAL_LSR_REG(COM1_PORT)) & SERIAL_LSR_TX_EMPTY)
        {
            break;
        }
    }
    outb(SERIAL_DATA_REG(COM1_PORT), (uint8_t)c);
}

bool serial_init(void)
{
    // Disable all UART interrupts
    outb(SERIAL_IER_REG(COM1_PORT), 0x00);

    // Enable DLAB (set baud rate divisor)
    outb(SERIAL_LCR_REG(COM1_PORT), 0x80);
    // Set divisor to 3 (38400 baud)
    outb(SERIAL_DATA_REG(COM1_PORT), 0x03);
    outb(SERIAL_IER_REG(COM1_PORT), 0x00);

    // 8 bits, no parity, one stop bit (8N1)
    outb(SERIAL_LCR_REG(COM1_PORT), 0x03);

    // Enable FIFO, clear TX/RX queues, 14-byte threshold
    outb(SERIAL_FCR_REG(COM1_PORT), 0xC7);

    // IRQs enabled, RTS/DSR set
    outb(SERIAL_MCR_REG(COM1_PORT), 0x0B);

    // Set loopback mode to verify UART hardware responds
    outb(SERIAL_MCR_REG(COM1_PORT), 0x1E);
    outb(SERIAL_DATA_REG(COM1_PORT), 0xAE);

    if (inb(SERIAL_DATA_REG(COM1_PORT)) != 0xAE)
    {
        serial_ready = false;
        return false;
    }

    // Return to normal operation mode (not loopback, IRQs enabled, OUT1/OUT2 set)
    outb(SERIAL_MCR_REG(COM1_PORT), 0x0F);
    serial_ready = true;
    return true;
}

bool serial_is_ready(void)
{
    return serial_ready;
}

void serial_putc(char c)
{
    if (!serial_ready)
    {
        return;
    }

    if (c == '\n')
    {
        serial_putc_raw('\r');
    }
    serial_putc_raw(c);
}

void serial_write(const char* str)
{
    if (!serial_ready || str == NULL)
    {
        return;
    }

    for (size_t i = 0; str[i] != '\0'; i++)
    {
        serial_putc(str[i]);
    }
}

static void serial_emit(char c, void* ctx)
{
    (void)ctx;
    serial_putc(c);
}

void serial_printf(const char* fmt, ...)
{
    if (!serial_ready)
    {
        return;
    }

    va_list args;
    va_start(args, fmt);
    kvformat(serial_emit, NULL, fmt, args);
    va_end(args);
}
