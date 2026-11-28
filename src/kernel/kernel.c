#include "arch/i386/gdt.h"
#include "arch/i386/idt.h"
#include "drivers/keyboard.h"
#include "drivers/screen.h"
#include "kernel/shell.h"

void kernel_main(void)
{
    clear_screen();

    set_color(WHITE, BLACK);
    print("SimplyOS v0.1 (x86 32-bit)\n");

    gdt_init();
    idt_init();
    keyboard_init();

    __asm__ volatile ("sti");

    set_color(LIGHT_GREEN, BLACK);
    print("GDT, IDT, PIC, and PS/2 keyboard initialized.\n");
    set_color(LIGHT_GREY, BLACK);
    print("Type 'help' for a list of commands.\n\n");

    shell_run();
}
