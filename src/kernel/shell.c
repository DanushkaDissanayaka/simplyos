#include "kernel/shell.h"
#include "drivers/keyboard.h"
#include "drivers/screen.h"
#include "drivers/serial.h"
#include "drivers/timer.h"
#include "lib/stdio.h"
#include "lib/string.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define MAX_CMD_LEN  256
#define MAX_SLEEP_MS 60000U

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

static bool parse_u32(const char* str, uint32_t* out)
{
    if (str == NULL || *str == '\0')
    {
        return false;
    }

    uint32_t value = 0;
    for (size_t i = 0; str[i] != '\0'; i++)
    {
        if (str[i] < '0' || str[i] > '9')
        {
            return false;
        }
        uint32_t digit = (uint32_t)(str[i] - '0');
        if (value > (0xFFFFFFFFU - digit) / 10U)
        {
            return false;
        }
        value = value * 10U + digit;
    }

    *out = value;
    return true;
}

static void cmd_uptime(void)
{
    uint32_t ticks = timer_get_ticks();
    uint32_t freq = timer_get_frequency();
    uint32_t ms = timer_get_uptime_ms();

    uint32_t total_sec = ms / 1000U;
    uint32_t hours = total_sec / 3600U;
    uint32_t mins = (total_sec % 3600U) / 60U;
    uint32_t secs = total_sec % 60U;
    uint32_t rem_ms = ms % 1000U;

    kprintf("Uptime: %02u:%02u:%02u.%03u (%u ticks @ %u Hz)\n",
            hours, mins, secs, rem_ms, ticks, freq);
}

static void cmd_sleep(const char* arg)
{
    while (*arg == ' ' || *arg == '\t')
    {
        arg++;
    }

    uint32_t ms = 0;
    if (!parse_u32(arg, &ms) || ms > MAX_SLEEP_MS)
    {
        set_color(LIGHT_RED, BLACK);
        kprintf("Usage: sleep <ms> (0-%u)\n", MAX_SLEEP_MS);
        return;
    }

    kprintf("Sleeping for %u ms...\n", ms);
    uint32_t start_ticks = timer_get_ticks();
    timer_sleep_ms(ms);
    uint32_t elapsed_ticks = (uint32_t)(timer_get_ticks() - start_ticks);
    kprintf("Awake after %u ticks.\n", elapsed_ticks);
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
        print("  uptime       - Show system uptime and PIT tick count\n");
        print("  sleep <ms>   - Sleep for <ms> milliseconds\n");
        print("  panic        - Trigger a test CPU exception (#6)\n");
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
        kprintf("  Timer:        PIT 8253/8254 (IRQ0, %u Hz)\n", timer_get_frequency());
        kprintf("  Serial:       COM1 UART (0x3F8, %s)\n",
                serial_is_ready() ? "ready" : "unavailable");
    }
    else if (strcmp(cmd, "uptime") == 0)
    {
        cmd_uptime();
    }
    else if (strcmp(cmd, "sleep") == 0)
    {
        set_color(LIGHT_RED, BLACK);
        kprintf("Usage: sleep <ms> (0-%u)\n", MAX_SLEEP_MS);
    }
    else if (strncmp(cmd, "sleep ", 6) == 0)
    {
        cmd_sleep(cmd + 6);
    }
    else if (strcmp(cmd, "panic") == 0)
    {
        set_color(YELLOW, BLACK);
        print("Triggering test CPU exception (#6 Invalid Opcode)...\n");
        __asm__ volatile ("ud2");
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
        kprintf("Unknown command: '%s'. Type 'help' for a list of commands.\n", cmd);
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
