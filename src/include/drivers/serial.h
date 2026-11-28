#ifndef SERIAL_H
#define SERIAL_H

#include <stdbool.h>

bool serial_init(void);
bool serial_is_ready(void);
void serial_putc(char c);
void serial_write(const char* str);
void serial_printf(const char* fmt, ...)
    __attribute__((format(printf, 1, 2)));

#endif
