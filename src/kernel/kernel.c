#include "arch/i386/gdt.h"
#include "arch/i386/idt.h"
#include "drivers/keyboard.h"
#include "drivers/screen.h"
#include "drivers/serial.h"
#include "drivers/timer.h"
#include "kernel/shell.h"
#include "lib/stdio.h"
#include <stdbool.h>

#define SYSTEM_TIMER_HZ 100U

void kernel_main(void)
{
    clear_screen();
    stdio_set_putchar(put_char);

    bool serial_ok = serial_init();

    set_color(WHITE, BLACK);
    kprintf("SimplyOS v0.1 (x86 32-bit)\n");
    serial_printf("[BOOT] SimplyOS v0.1 (x86 32-bit)\n");

    gdt_init();
    idt_init();
    timer_init(SYSTEM_TIMER_HZ);
    keyboard_init();

    __asm__ volatile ("sti");

    set_color(LIGHT_GREEN, BLACK);
    kprintf("GDT, IDT, PIC, PIT (%u Hz), COM1 serial (%s), and PS/2 keyboard initialized.\n",
            timer_get_frequency(), serial_ok ? "ok" : "unavailable");
    serial_printf("[BOOT] Subsystems ready: GDT, IDT, PIC, PIT (%u Hz), COM1 serial, PS/2 keyboard\n",
                  timer_get_frequency());

    set_color(LIGHT_GREY, BLACK);
    kprintf("Type 'help' for a list of commands.\n\n");

    shell_run();
}
