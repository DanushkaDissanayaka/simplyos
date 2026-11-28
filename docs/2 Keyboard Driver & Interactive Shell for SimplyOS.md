# Interrupt-Driven PS/2 Keyboard Driver & Interactive Shell for SimplyOS

## Goal Description
Enable interactive command input in SimplyOS by building the foundational x86 interrupt infrastructure (GDT, IDT, 8259 PIC remapping), a PS/2 Scan Code Set 1 keyboard driver on IRQ1 with a race-free ring buffer, and a minimal interactive command shell (`SimplyOS> `) with line editing and starter commands (`help`, `clear`, `echo`, `about`, `reboot`, `halt`).

### Architecture Overview

```mermaid
flowchart TD
    HW["PS/2 Keyboard Hardware"] -->|"IRQ1 (Port 0x60 / 0x64)"| PIC["8259 PIC (Remapped to 0x20-0x2F)"]
    PIC -->|"INT 0x21 (Vector 33)"| IDT["IDT + Assembly Stub (isr.s)"]
    IDT -->|"C Dispatch (idt.c)"| KBD["Keyboard Driver (keyboard.c)"]
    KBD -->|"Decoded ASCII char"| BUF["Circular Ring Buffer (128 bytes)"]
    BUF -->|"keyboard_getchar() with atomic sti;hlt"| SHELL["Interactive Shell (shell.c)"]
    SHELL -->|"put_char() / print()"| VGA["VGA Screen Driver (screen.c)"]
```

## User Review Required

> [!IMPORTANT]
> **Interrupt Infrastructure Foundation**: Because GRUB leaves the CPU in 32-bit protected mode with a transient GDT and interrupts disabled (`IF=0`), enabling hardware interrupts safely requires installing our own **GDT** (known selectors `0x08` code / `0x10` data), remapping the **8259 PIC** (so IRQs `0..15` map to vectors `32..47` instead of colliding with CPU exceptions `0..31`), and loading an **IDT**. All IRQs except **IRQ1 (keyboard)** will stay masked until future drivers (e.g., PIT timer) need them.

> [!NOTE]
> **Makefile Bug Fix**: [Makefile](file:///media/shawn/Local Disk/Project/SimplyOS/Makefile#L40-L41) currently contains a duplicated `run: iso` command line inside the `run` recipe. Updating the Makefile for the new object files will also clean this up so `make run` works directly.

---

## Proposed Changes

### 1. Low-Level Port I/O & String Utilities
Extract shared x86 port I/O primitives into a reusable header and add minimal freestanding string functions (since SimplyOS compiles with `-ffreestanding -nostdlib -fno-builtin`).

#### [NEW] [io.h](file:///media/shawn/Local Disk/Project/SimplyOS/src/io.h)
Provides inline assembly wrappers for x86 I/O ports:
```c
#ifndef IO_H
#define IO_H

#include <stdint.h>

static inline void outb(uint16_t port, uint8_t value) {
    __asm__ volatile ("outb %0, %1" : : "a"(value), "Nd"(port));
}

static inline uint8_t inb(uint16_t port) {
    uint8_t ret;
    __asm__ volatile ("inb %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}

static inline void io_wait(void) {
    /* Port 0x80 is an unused diagnostic port; writing takes ~1-4 us for PIC settling */
    outb(0x80, 0);
}

#endif
```

#### [NEW] [string.h](file:///media/shawn/Local Disk/Project/SimplyOS/src/string.h) & [string.c](file:///media/shawn/Local Disk/Project/SimplyOS/src/string.c)
Freestanding helpers for command parsing and memory initialization:
- `size_t strlen(const char* str)`
- `int strcmp(const char* a, const char* b)`
- `int strncmp(const char* a, const char* b, size_t n)`
- `void* memset(void* dest, int value, size_t count)`

---

### 2. Screen Driver Updates
Expose single-character output and VGA color constants for the shell and exception handler, and share `io.h`.

#### [MODIFY] [screen.h](file:///media/shawn/Local Disk/Project/SimplyOS/src/screen.h)
- Move `enum VGA_COLOR` from `screen.c` into `screen.h` so `kernel.c`, `idt.c`, and `shell.c` can use named colors (keeping full compatibility with numeric calls).
- Declare `void put_char(char character);`.

#### [MODIFY] [screen.c](file:///media/shawn/Local Disk/Project/SimplyOS/src/screen.c)
- Replace the local `static inline void outb(...)` with `#include "io.h"`.
- Rename `static void put_character(char character)` to `void put_char(char character)` so the shell can echo individual keystrokes without temporary strings.
- Guard `\b` at `(row=0, col=0)` so it does not overwrite cell `(0, 0)` when already at the origin.

---

### 3. Global Descriptor Table (GDT)
Install a deterministic flat 32-bit Ring 0 GDT so IDT gate selectors (`0x08`) and interrupt segment reloads (`0x10`) are guaranteed valid.

#### [NEW] [gdt.h](file:///media/shawn/Local Disk/Project/SimplyOS/src/gdt.h) & [gdt.c](file:///media/shawn/Local Disk/Project/SimplyOS/src/gdt.c)
- Packed `struct gdt_entry` (8 bytes) and `struct gdt_ptr` (6 bytes).
- 3 descriptors:
  - `0x00`: Null descriptor
  - `0x08`: Kernel Code (`base=0`, `limit=0xFFFFF`, `access=0x9A`, `granularity=0xCF`)
  - `0x10`: Kernel Data (`base=0`, `limit=0xFFFFF`, `access=0x92`, `granularity=0xCF`)
- `void gdt_init(void)` populates the table and calls `gdt_flush(&gdt_pointer)`.

#### [NEW] [gdt_flush.s](file:///media/shawn/Local Disk/Project/SimplyOS/src/gdt_flush.s)
GAS AT&T syntax (matching [boot.s](file:///media/shawn/Local Disk/Project/SimplyOS/src/boot.s)):
- Loads `lgdt (%eax)` from the stack argument.
- Reloads `0x10` into `%ds`, `%es`, `%fs`, `%gs`, `%ss`.
- Executes `ljmp $0x08, $.flush` to reload `%cs`, then returns.
- Includes `.section .note.GNU-stack,"",@progbits`.

---

### 4. 8259 PIC & Interrupt Descriptor Table (IDT)
Set up hardware interrupt routing and CPU exception safety.

#### [NEW] [pic.h](file:///media/shawn/Local Disk/Project/SimplyOS/src/pic.h) & [pic.c](file:///media/shawn/Local Disk/Project/SimplyOS/src/pic.c)
- `void pic_remap(uint8_t master_offset, uint8_t slave_offset)`: Sends ICW1–ICW4 with `io_wait()` delays to remap Master PIC IRQs `0..7` to `0x20..0x27` and Slave PIC IRQs `8..15` to `0x28..0x2F`. Masks all IRQs (`0xFF` on both PICs) initially.
- `void pic_unmask_irq(uint8_t irq)` / `void pic_mask_irq(uint8_t irq)`: Clears/sets individual IRQ mask bits (automatically unmasking cascade IRQ2 if a slave IRQ `8..15` is unmasked).
- `void pic_send_eoi(uint8_t irq)`: Sends `0x20` to Slave (`0xA0`) if `irq >= 8`, then to Master (`0x20`).

#### [NEW] [isr.s](file:///media/shawn/Local Disk/Project/SimplyOS/src/isr.s)
- GAS macros `ISR_NOERR`, `ISR_ERR` (for exceptions `8, 10, 11, 12, 13, 14, 17, 21, 29, 30`), and `IRQ` (vectors `32..47`).
- Common stub `isr_common_stub`:
  - Saves registers (`pusha` + `%ds`), loads kernel data selector `0x10` into segment registers, clears direction flag (`cld`), pushes `%esp` (`registers_t*`), calls `interrupt_handler`, restores segments & `pusha`, cleans `int_no` + `err_code` (`add $8, %esp`), and executes `iret`.
- Exports `idt_load` (`lidt (%eax)`).

#### [NEW] [idt.h](file:///media/shawn/Local Disk/Project/SimplyOS/src/idt.h) & [idt.c](file:///media/shawn/Local Disk/Project/SimplyOS/src/idt.c)
- Defines `registers_t` matching exact stack layout from `isr_common_stub`, plus `typedef void (*irq_handler_t)(registers_t*);`.
- `void idt_init(void)`: Clears the 256-entry IDT, remaps the PIC (`0x20`, `0x28`), installs 32-bit Ring 0 interrupt gates (`flags = 0x8E`, selector `0x08`) for ISRs `0..31` and IRQs `0..15`, and calls `idt_load`.
- `void irq_register_handler(uint8_t irq, irq_handler_t handler)`: Registers a driver callback for an IRQ line.
- `void interrupt_handler(registers_t* regs)`:
  - If `regs->int_no < 32`: prints a red exception diagnostic banner (exception name) and halts (`cli; hlt`) so faults never silently triple-fault.
  - If `regs->int_no >= 32 && regs->int_no < 48`: invokes registered IRQ handler (if present) and calls `pic_send_eoi(irq)`.

---

### 5. PS/2 Keyboard Driver
Decodes Scan Code Set 1 keystrokes on IRQ1 and buffers ASCII characters for the shell.

#### [NEW] [keyboard.h](file:///media/shawn/Local Disk/Project/SimplyOS/src/keyboard.h) & [keyboard.c](file:///media/shawn/Local Disk/Project/SimplyOS/src/keyboard.c)
- **Initialization (`void keyboard_init(void)`)**:
  - Drains any stale bytes from the PS/2 output buffer (`while (inb(0x64) & 0x01) { (void)inb(0x60); }`).
  - Registers `keyboard_irq_handler` on IRQ 1 via `irq_register_handler(1, keyboard_irq_handler)`.
  - Unmasks IRQ 1 via `pic_unmask_irq(1)`.
- **Scancode Set 1 Decoder**:
  - Tracks modifier state: `left_shift`, `right_shift`, and `caps_lock`.
  - Handles `0xE0` extended prefix cleanly by discarding the following extended scancode byte (prevents arrow/navigation keys from emitting stray ASCII characters).
  - Ignores break/release scancodes (`scancode & 0x80`) after updating Shift release state (`0xAA`, `0xB6`).
  - Uses US QWERTY normal and shifted lookup tables:
    - Letters `a-z` / `A-Z` toggle case via `(shift ^ caps_lock)`.
    - Digits and punctuation obey `shift` only (Caps Lock does not shift numbers/symbols).
    - Maps Enter (`0x1C` -> `'\n'`), Backspace (`0x0E` -> `'\b'`), Space (`0x39` -> `' '`), and Tab (`0x0F` -> `'\t'`).
- **Circular Ring Buffer & Race-Free Blocking Read**:
  - 128-byte ring buffer (`volatile uint8_t head, tail`).
  - `char keyboard_getchar(void)` uses atomic `cli` / check / `sti; hlt` so an IRQ1 arriving right before `hlt` cannot cause a lost wakeup:
    ```c
    char keyboard_getchar(void) {
        while (1) {
            __asm__ volatile ("cli");
            if (buf_head != buf_tail) {
                char c = key_buf[buf_tail];
                buf_tail = (buf_tail + 1) % KEYBOARD_BUFFER_SIZE;
                __asm__ volatile ("sti");
                return c;
            }
            __asm__ volatile ("sti; hlt");
        }
    }
    ```
  - `void keyboard_reboot(void)`: Pulses CPU reset via PS/2 controller (`0xFE` to port `0x64` after waiting for input buffer clear).

---

### 6. Minimal Interactive Shell & Kernel Integration

#### [NEW] [shell.h](file:///media/shawn/Local Disk/Project/SimplyOS/src/shell.h) & [shell.c](file:///media/shawn/Local Disk/Project/SimplyOS/src/shell.c)
- `void shell_run(void)`: Infinite prompt/read/execute loop.
- **Line Editing**:
  - Prints prompt `SimplyOS> ` (light green prompt, white user input).
  - Buffers up to `255` characters per command line.
  - Echoes printable ASCII (`0x20..0x7E`) via `put_char()`.
  - Handles Backspace (`'\b'`) only when `len > 0` (protects the prompt from being erased).
  - On Enter (`'\n'`), echoes newline, trims leading/trailing whitespace, and dispatches the command.
- **Built-in Commands**:
  - `help`: Lists available commands and descriptions.
  - `clear`: Clears the VGA screen.
  - `echo <text>`: Prints `<text>` (or a blank line if no arguments).
  - `about`: Prints SimplyOS version, architecture (`i386 32-bit`), and active drivers.
  - `reboot`: Resets the machine via `keyboard_reboot()`.
  - `halt`: Prints a shutdown notice and halts the CPU (`cli; hlt`).
  - Unknown commands display a light-red error message pointing to `help`.

#### [MODIFY] [kernel.c](file:///media/shawn/Local Disk/Project/SimplyOS/src/kernel.c)
Update `kernel_main()` to initialize all subsystems in order, enable interrupts, and launch the shell:
```c
void kernel_main(void) {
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
```

---

### 7. Build System & Linker Script

#### [MODIFY] [linker.ld](file:///media/shawn/Local Disk/Project/SimplyOS/linker.ld)
Update section wildcards from `*(.text)` / `*(.rodata)` / `*(.data)` / `*(.bss)` to `*(.text*)` / `*(.rodata*)` / `*(.data*)` / `*(.bss*)` (keeping `*(.multiboot)` first) so GCC `-O2` string literal subsections (`.rodata.str1.1`, etc.) always link cleanly into `.rodata`.

#### [MODIFY] [Makefile](file:///media/shawn/Local Disk/Project/SimplyOS/Makefile)
- Define `OBJS` list for all assembly and C modules (`boot.o`, `gdt_flush.o`, `isr.o`, `screen.o`, `string.o`, `gdt.o`, `pic.o`, `idt.o`, `keyboard.o`, `shell.o`, `kernel.o`).
- Use clean pattern rules for `src/%.o: src/%.s` and `src/%.o: src/%.c` (with header dependencies so edits recompile cleanly).
- Fix the stray duplicated `run: iso` line inside the `run` target recipe.

---

## Verification Plan

### Automated Tests
1. **Clean Build & Multiboot Verification**:
   ```bash
   make clean && make check && make iso
   ```
   Verify zero compiler/assembler/linker warnings under `-Wall -Wextra` and valid Multiboot header (`grub-file --is-x86-multiboot iso/boot/kernel.bin`).

2. **Headless QEMU End-to-End Keyboard & Shell Verification**:
   Boot `SimplyOS.iso` in headless QEMU (`-display none -monitor stdio`) and inject real PS/2 keystrokes via QEMU monitor `sendkey` commands, then inspect VGA text memory (`0xB8000`) via `pmemsave 0xb8000 4000 /tmp/vga.bin` to verify:
   - Boot banner and `SimplyOS> ` prompt appear with no CPU exceptions.
   - Typing `help` + `ret` prints the command list.
   - Typing `echo Hello, World!` (testing Shift + uppercase + punctuation) prints `Hello, World!`.
   - Testing `caps_lock` toggles uppercase letters while leaving digits unshifted.
   - Testing `backspace` deletes typed characters without erasing the `SimplyOS> ` prompt.
   - Testing arrow keys (`up`, `left`) produces no stray characters on screen.
   - Typing `clear` + `ret` clears the screen and redraws `SimplyOS> ` at the top.
   - Typing an unknown command prints the expected error message.

### Manual Verification
1. Launch SimplyOS interactively with `./run.sh` (or `make run`).
2. Verify normal typing, Shift symbols (`!@#$%^&*()`), Caps Lock toggle, Backspace (including attempting to backspace past `SimplyOS> `), and arrow keys.
3. Run each built-in command: `help`, `about`, `echo test 123`, `clear`, `reboot` (confirm QEMU resets back to GRUB/SimplyOS), and `halt`.
