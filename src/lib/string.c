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
