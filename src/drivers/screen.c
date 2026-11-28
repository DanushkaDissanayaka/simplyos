
#include "drivers/screen.h"
#include "arch/i386/io.h"

#define VGA_MEMORY ((volatile uint16_t*)0xB8000)

#define SCREEN_WIDTH  80
#define SCREEN_HEIGHT 25

#define VGA_CONTROL_PORT 0x3D4
#define VGA_DATA_PORT    0x3D5

static uint8_t current_color = 0x0F;
static int cursor_row = 0;
static int cursor_column = 0;

// Update the physical VGA cursor
static void update_cursor(void)
{
    uint16_t position =
        cursor_row * SCREEN_WIDTH + cursor_column;

    // Set high byte
    outb(VGA_CONTROL_PORT, 0x0E);
    outb(VGA_DATA_PORT, (position >> 8) & 0xFF);

    // Set low byte
    outb(VGA_CONTROL_PORT, 0x0F);
    outb(VGA_DATA_PORT, position & 0xFF);
}

static uint8_t make_color(uint8_t foreground, uint8_t background)
{
    return (background << 4) | (foreground & 0x0F);
}

static uint16_t make_entry(char character)
{
    return ((uint16_t)current_color << 8) | (uint8_t)character;
}

void set_color(uint8_t foreground, uint8_t background)
{
    current_color = make_color(foreground, background);
}

void clear_screen(void)
{
    for (int i = 0; i < SCREEN_WIDTH * SCREEN_HEIGHT; i++)
    {
        VGA_MEMORY[i] = make_entry(' ');
    }

    cursor_row = 0;
    cursor_column = 0;

    update_cursor();
}

static void scroll_screen(void)
{
    for (int row = 1; row < SCREEN_HEIGHT; row++)
    {
        for (int col = 0; col < SCREEN_WIDTH; col++)
        {
            int current = row * SCREEN_WIDTH + col;
            int previous = (row - 1) * SCREEN_WIDTH + col;

            VGA_MEMORY[previous] = VGA_MEMORY[current];
        }
    }

    for (int col = 0; col < SCREEN_WIDTH; col++)
    {
        int index = (SCREEN_HEIGHT - 1) * SCREEN_WIDTH + col;
        VGA_MEMORY[index] = make_entry(' ');
    }

    cursor_row = SCREEN_HEIGHT - 1;
}

void put_char(char character)
{
    if (character == '\n')
    {
        cursor_column = 0;
        cursor_row++;
    }
    else if (character == '\r')
    {
        cursor_column = 0;
    }
    else if (character == '\b')
    {
        if (cursor_column > 0)
        {
            cursor_column--;
            int index = cursor_row * SCREEN_WIDTH + cursor_column;
            VGA_MEMORY[index] = make_entry(' ');
        }
        else if (cursor_row > 0)
        {
            cursor_row--;
            cursor_column = SCREEN_WIDTH - 1;
            int index = cursor_row * SCREEN_WIDTH + cursor_column;
            VGA_MEMORY[index] = make_entry(' ');
        }
    }
    else
    {
        int index = cursor_row * SCREEN_WIDTH + cursor_column;

        VGA_MEMORY[index] = make_entry(character);

        cursor_column++;

        if (cursor_column >= SCREEN_WIDTH)
        {
            cursor_column = 0;
            cursor_row++;
        }
    }

    if (cursor_row >= SCREEN_HEIGHT)
    {
        scroll_screen();
    }

    update_cursor();
}

void print(const char* message)
{
    for (int i = 0; message[i] != '\0'; i++)
    {
        put_char(message[i]);
    }
}
