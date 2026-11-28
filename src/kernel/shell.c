#include "kernel/shell.h"
#include "drivers/keyboard.h"
#include "drivers/screen.h"
#include "lib/string.h"
#include <stddef.h>

#define MAX_CMD_LEN 256

static void print_prompt(void)
{
    set_color(LIGHT_GREEN, BLACK);
    print("SimplyOS> ");
    set_color(WHITE, BLACK);
}

static void read_line(char* buffer, size_t max_len)
{
    size_t len = 0;

    while (1)
    {
        char c = keyboard_getchar();

        if (c == '\n')
        {
            put_char('\n');
            buffer[len] = '\0';
            return;
        }
        else if (c == '\b')
        {
            if (len > 0)
            {
                len--;
                put_char('\b');
            }
        }
        else if (c >= ' ' && c <= '~')
        {
            if (len < max_len - 1)
            {
                buffer[len++] = c;
                put_char(c);
            }
        }
    }
}

static char* trim_whitespace(char* str)
{
    while (*str == ' ' || *str == '\t')
    {
        str++;
    }

    size_t len = strlen(str);
    while (len > 0 && (str[len - 1] == ' ' || str[len - 1] == '\t'))
    {
        str[--len] = '\0';
    }

    return str;
}

static void execute_command(char* line)
{
    char* cmd = trim_whitespace(line);
    if (*cmd == '\0')
    {
        return;
    }

    set_color(LIGHT_GREY, BLACK);

    if (strcmp(cmd, "help") == 0)
    {
        print("Available commands:\n");
        print("  help         - Show this help message\n");
        print("  clear        - Clear the terminal screen\n");
        print("  echo <text>  - Print text to the terminal\n");
        print("  about        - Show SimplyOS system information\n");
        print("  reboot       - Reboot the system\n");
        print("  halt         - Halt the CPU\n");
    }
    else if (strcmp(cmd, "clear") == 0)
    {
        clear_screen();
    }
    else if (strcmp(cmd, "echo") == 0)
    {
        put_char('\n');
    }
    else if (strncmp(cmd, "echo ", 5) == 0)
    {
        print(cmd + 5);
        put_char('\n');
    }
    else if (strcmp(cmd, "about") == 0)
    {
        set_color(LIGHT_CYAN, BLACK);
        print("SimplyOS v0.1\n");
        set_color(LIGHT_GREY, BLACK);
        print("  Architecture: x86 (32-bit Protected Mode, Multiboot)\n");
        print("  Display:      VGA Text Mode (80x25)\n");
        print("  Input:        PS/2 Keyboard Driver (IRQ1)\n");
    }
    else if (strcmp(cmd, "reboot") == 0)
    {
        set_color(YELLOW, BLACK);
        print("Rebooting...\n");
        keyboard_reboot();
    }
    else if (strcmp(cmd, "halt") == 0)
    {
        set_color(YELLOW, BLACK);
        print("System halted.\n");
        while (1)
        {
            __asm__ volatile ("cli; hlt");
        }
    }
    else
    {
        set_color(LIGHT_RED, BLACK);
        print("Unknown command: '");
        print(cmd);
        print("'. Type 'help' for a list of commands.\n");
    }
}

void shell_run(void)
{
    char line[MAX_CMD_LEN];

    while (1)
    {
        print_prompt();
        read_line(line, sizeof(line));
        execute_command(line);
    }
}
