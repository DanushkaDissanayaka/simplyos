#ifndef STDIO_H
#define STDIO_H

#include <stdarg.h>
#include <stddef.h>

typedef void (*stdio_emit_fn)(char c, void* ctx);
typedef void (*stdio_putc_fn)(char c);

size_t kvformat(stdio_emit_fn emit, void* ctx, const char* fmt, va_list args);
int vsnprintf(char* buf, size_t size, const char* fmt, va_list args);
int snprintf(char* buf, size_t size, const char* fmt, ...)
    __attribute__((format(printf, 3, 4)));

void stdio_set_putchar(stdio_putc_fn fn);
int kvprintf(const char* fmt, va_list args);
int kprintf(const char* fmt, ...)
    __attribute__((format(printf, 1, 2)));

#endif
