#include "lib/stdio.h"
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    char* buf;
    size_t size;
    size_t pos;
} buf_sink_t;

static stdio_putc_fn kprintf_putc = NULL;

static void emit_char(stdio_emit_fn emit, void* ctx, char c, size_t* count)
{
    emit(c, ctx);
    (*count)++;
}

static void emit_repeat(stdio_emit_fn emit, void* ctx, char c, size_t n, size_t* count)
{
    for (size_t i = 0; i < n; i++)
    {
        emit_char(emit, ctx, c, count);
    }
}

static size_t format_uint_digits(char* out, uint32_t value, uint32_t base, bool uppercase)
{
    const char* digits = uppercase ? "0123456789ABCDEF" : "0123456789abcdef";
    char tmp[16];
    size_t len = 0;

    if (value == 0)
    {
        out[0] = '0';
        return 1;
    }

    while (value > 0)
    {
        tmp[len++] = digits[value % base];
        value /= base;
    }

    for (size_t i = 0; i < len; i++)
    {
        out[i] = tmp[len - 1 - i];
    }

    return len;
}

static void emit_number(
    stdio_emit_fn emit,
    void* ctx,
    uint32_t value,
    uint32_t base,
    bool uppercase,
    const char* prefix,
    size_t width,
    bool zero_pad,
    size_t* count)
{
    char digits[16];
    size_t digits_len = format_uint_digits(digits, value, base, uppercase);

    size_t prefix_len = 0;
    while (prefix[prefix_len] != '\0')
    {
        prefix_len++;
    }

    size_t total_len = prefix_len + digits_len;
    size_t pad_len = (width > total_len) ? (width - total_len) : 0;

    if (!zero_pad)
    {
        emit_repeat(emit, ctx, ' ', pad_len, count);
    }

    for (size_t i = 0; i < prefix_len; i++)
    {
        emit_char(emit, ctx, prefix[i], count);
    }

    if (zero_pad)
    {
        emit_repeat(emit, ctx, '0', pad_len, count);
    }

    for (size_t i = 0; i < digits_len; i++)
    {
        emit_char(emit, ctx, digits[i], count);
    }
}

size_t kvformat(stdio_emit_fn emit, void* ctx, const char* fmt, va_list args)
{
    size_t count = 0;

    if (emit == NULL || fmt == NULL)
    {
        return 0;
    }

    while (*fmt != '\0')
    {
        if (*fmt != '%')
        {
            emit_char(emit, ctx, *fmt++, &count);
            continue;
        }

        fmt++; // Skip '%'

        if (*fmt == '\0')
        {
            break;
        }

        if (*fmt == '%')
        {
            emit_char(emit, ctx, '%', &count);
            fmt++;
            continue;
        }

        bool zero_pad = false;
        if (*fmt == '0')
        {
            zero_pad = true;
            fmt++;
        }

        size_t width = 0;
        while (*fmt >= '0' && *fmt <= '9')
        {
            width = width * 10 + (size_t)(*fmt - '0');
            fmt++;
        }

        bool is_long = false;
        if (*fmt == 'l')
        {
            is_long = true;
            fmt++;
        }

        char spec = *fmt;
        if (spec == '\0')
        {
            break;
        }
        fmt++;

        switch (spec)
        {
            case 'c':
            {
                char ch = (char)va_arg(args, int);
                if (width > 1)
                {
                    emit_repeat(emit, ctx, ' ', width - 1, &count);
                }
                emit_char(emit, ctx, ch, &count);
                break;
            }

            case 's':
            {
                const char* s = va_arg(args, const char*);
                if (s == NULL)
                {
                    s = "(null)";
                }

                size_t len = 0;
                while (s[len] != '\0')
                {
                    len++;
                }

                if (width > len)
                {
                    emit_repeat(emit, ctx, ' ', width - len, &count);
                }

                for (size_t i = 0; i < len; i++)
                {
                    emit_char(emit, ctx, s[i], &count);
                }
                break;
            }

            case 'd':
            case 'i':
            {
                int32_t val = is_long ? (int32_t)va_arg(args, long) : (int32_t)va_arg(args, int);
                uint32_t mag;
                const char* prefix = "";

                if (val < 0)
                {
                    prefix = "-";
                    mag = (uint32_t)(-(val + 1)) + 1U;
                }
                else
                {
                    mag = (uint32_t)val;
                }

                emit_number(emit, ctx, mag, 10, false, prefix, width, zero_pad, &count);
                break;
            }

            case 'u':
            {
                uint32_t val = is_long
                    ? (uint32_t)va_arg(args, unsigned long)
                    : (uint32_t)va_arg(args, unsigned int);
                emit_number(emit, ctx, val, 10, false, "", width, zero_pad, &count);
                break;
            }

            case 'x':
            case 'X':
            {
                uint32_t val = is_long
                    ? (uint32_t)va_arg(args, unsigned long)
                    : (uint32_t)va_arg(args, unsigned int);
                emit_number(emit, ctx, val, 16, spec == 'X', "", width, zero_pad, &count);
                break;
            }

            case 'p':
            {
                uint32_t ptr_val = (uint32_t)(uintptr_t)va_arg(args, void*);
                size_t ptr_width = (width > 10) ? width : 10;
                emit_number(emit, ctx, ptr_val, 16, false, "0x", ptr_width, true, &count);
                break;
            }

            default:
                emit_char(emit, ctx, '%', &count);
                emit_char(emit, ctx, spec, &count);
                break;
        }
    }

    return count;
}

static void buf_emit(char c, void* ctx)
{
    buf_sink_t* sink = (buf_sink_t*)ctx;
    if (sink->size > 0 && sink->pos < sink->size - 1)
    {
        sink->buf[sink->pos] = c;
    }
    sink->pos++;
}

int vsnprintf(char* buf, size_t size, const char* fmt, va_list args)
{
    buf_sink_t sink = {
        .buf = buf,
        .size = size,
        .pos = 0
    };

    size_t total = kvformat(buf_emit, &sink, fmt, args);

    if (buf != NULL && size > 0)
    {
        size_t nul_pos = (sink.pos < size - 1) ? sink.pos : (size - 1);
        buf[nul_pos] = '\0';
    }

    return (int)total;
}

int snprintf(char* buf, size_t size, const char* fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    int written = vsnprintf(buf, size, fmt, args);
    va_end(args);
    return written;
}

void stdio_set_putchar(stdio_putc_fn fn)
{
    kprintf_putc = fn;
}

static void kprintf_emit(char c, void* ctx)
{
    (void)ctx;
    if (kprintf_putc != NULL)
    {
        kprintf_putc(c);
    }
}

int kvprintf(const char* fmt, va_list args)
{
    return (int)kvformat(kprintf_emit, NULL, fmt, args);
}

int kprintf(const char* fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    int written = kvprintf(fmt, args);
    va_end(args);
    return written;
}
