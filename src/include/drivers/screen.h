
#ifndef SCREEN_H
#define SCREEN_H

#include <stdint.h>

// VGA text-mode colours
enum VGA_COLOR {
    BLACK = 0,
    BLUE = 1,
    GREEN = 2,
    CYAN = 3,
    RED = 4,
    MAGENTA = 5,
    BROWN = 6,
    LIGHT_GREY = 7,
    DARK_GREY = 8,
    LIGHT_BLUE = 9,
    LIGHT_GREEN = 10,
    LIGHT_CYAN = 11,
    LIGHT_RED = 12,
    LIGHT_MAGENTA = 13,
    YELLOW = 14,
    WHITE = 15
};

void clear_screen(void);
void put_char(char character);
void print(const char* message);
void set_color(uint8_t foreground, uint8_t background);

#endif
