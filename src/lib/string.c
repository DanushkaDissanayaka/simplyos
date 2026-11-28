#include "lib/string.h"
#include <stdint.h>

size_t strlen(const char* str)
{
    size_t len = 0;
    while (str[len] != '\0')
    {
        len++;
    }
    return len;
}

int strcmp(const char* a, const char* b)
{
    while (*a != '\0' && (*a == *b))
    {
        a++;
        b++;
    }
    return (int)(unsigned char)(*a) - (int)(unsigned char)(*b);
}

int strncmp(const char* a, const char* b, size_t n)
{
    for (size_t i = 0; i < n; i++)
    {
        if (a[i] != b[i] || a[i] == '\0')
        {
            return (int)(unsigned char)a[i] - (int)(unsigned char)b[i];
        }
    }
    return 0;
}

char* strcpy(char* dest, const char* src)
{
    char* out = dest;
    while (*src != '\0')
    {
        *out++ = *src++;
    }
    *out = '\0';
    return dest;
}

char* strncpy(char* dest, const char* src, size_t n)
{
    size_t i = 0;
    for (; i < n && src[i] != '\0'; i++)
    {
        dest[i] = src[i];
    }
    for (; i < n; i++)
    {
        dest[i] = '\0';
    }
    return dest;
}

void* memset(void* dest, int value, size_t count)
{
    uint8_t* ptr = (uint8_t*)dest;
    uint8_t byte = (uint8_t)value;
    for (size_t i = 0; i < count; i++)
    {
        ptr[i] = byte;
    }
    return dest;
}

void* memcpy(void* dest, const void* src, size_t count)
{
    uint8_t* d = (uint8_t*)dest;
    const uint8_t* s = (const uint8_t*)src;
    for (size_t i = 0; i < count; i++)
    {
        d[i] = s[i];
    }
    return dest;
}

void* memmove(void* dest, const void* src, size_t count)
{
    uint8_t* d = (uint8_t*)dest;
    const uint8_t* s = (const uint8_t*)src;

    if (d == s || count == 0)
    {
        return dest;
    }

    if (d < s)
    {
        for (size_t i = 0; i < count; i++)
        {
            d[i] = s[i];
        }
    }
    else
    {
        for (size_t i = count; i > 0; i--)
        {
            d[i - 1] = s[i - 1];
        }
    }

    return dest;
}

int memcmp(const void* a, const void* b, size_t count)
{
    const uint8_t* pa = (const uint8_t*)a;
    const uint8_t* pb = (const uint8_t*)b;
    for (size_t i = 0; i < count; i++)
    {
        if (pa[i] != pb[i])
        {
            return (int)pa[i] - (int)pb[i];
        }
    }
    return 0;
}
