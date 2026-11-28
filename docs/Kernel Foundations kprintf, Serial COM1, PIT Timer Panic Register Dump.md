# Milestone 1: Kernel Foundations (`kprintf`, Serial COM1, PIT Timer & Panic Register Dump)

## Goal Description

SimplyOS v0.1 currently boots via Multiboot into a 32-bit protected-mode kernel with GDT, IDT, PIC, VGA text output, a PS/2 keyboard driver, and a minimal interactive shell. Before adding memory management, a filesystem, or multitasking, the kernel needs foundational diagnostic and timing infrastructure:

1. **Freestanding formatted output & memory helpers** (`lib/stdio`, `lib/string`): `kprintf`, `snprintf`, `kvformat`, and `memcpy`/`memmove`/`memcmp`/`strcpy`/`strncpy` so every subsystem can format integers, hex addresses, and pointers cleanly.
2. **COM1 Serial UART driver** (`drivers/serial`): Hardware serial output (`0x3F8`, 38400 baud 8N1) for live kernel logging in QEMU (`-serial stdio`) and automated log capture during headless tests.
3. **Programmable Interval Timer (PIT) driver** (`drivers/timer`): 100 Hz system tick on IRQ0 with overflow-safe uptime tracking and race-free `timer_sleep_ms()` / `timer_sleep_ticks()`.
4. **Structured CPU Exception Panic Dumps** (`arch/i386/idt.c`): Detailed register and fault dumps (`EIP`, `CS`, `EFLAGS`, `err_code`, `CR2`, and `EAX`–`ESP`) emitted to both VGA and COM1 on CPU exceptions.
5. **Shell diagnostics & automated tests**: New `uptime`, `sleep <ms>`, and `panic` commands plus expanded headless QEMU verification.

### Architecture & Dependency Flow

All additions strictly respect the SimplyOS layering rules (`lib/` has zero kernel/driver dependencies; `arch/i386/` never depends on high-level `kernel/` subsystems):

```mermaid
flowchart TD
    subgraph Kernel["src/kernel/"]
        KMAIN["kernel.c (init & boot)"]
        SHELL["shell.c (uptime, sleep, panic)"]
    end

    subgraph Drivers["src/drivers/"]
        SCR["screen.c (VGA 80x25)"]
        KBD["keyboard.c (PS/2 IRQ1)"]
        SER["serial.c (COM1 0x3F8) [NEW]"]
        TMR["timer.c (PIT IRQ0 @ 100Hz) [NEW]"]
    end

    subgraph Arch["src/arch/i386/"]
        IO["io.h (inb/outb/io_wait)"]
        IDT["idt.c (exceptions + panic dump)"]
        PIC["pic.c (8259A mask/EOI)"]
        GDT["gdt.c"]
    end

    subgraph Lib["src/lib/ (Freestanding only)"]
        STR["string.c (+memcpy/memmove/memcmp)"]
        STDIO["stdio.c (kvformat, snprintf, kprintf) [NEW]"]
    end

    KMAIN --> GDT & IDT & SCR & SER & TMR & KBD & SHELL & STDIO
    SHELL --> SCR & KBD & TMR & STDIO & STR
    TMR --> IO & IDT & PIC
    SER --> IO & STDIO
    IDT --> PIC & SCR & SER & STDIO & STR
```

---

## User Review Required

> [!NOTE]
> **Pluggable `kprintf` sink keeps `lib/` pure**: To preserve the layering rule that `lib/` depends only on freestanding compiler headers (`<stdint.h>`, `<stddef.h>`, `<stdbool.h>`, `<stdarg.h>`), `src/lib/stdio.c` will implement `kvformat()` and `vsnprintf()` purely, and `kprintf()` will route characters through a callback registered at boot via `stdio_set_putchar(put_char)`.

> [!NOTE]
> **32-bit tick counter (no `libgcc` dependency)**: Because SimplyOS links with `-m32 -nostdlib` without `libgcc`, 64-bit integer division emits undefined `__udivdi3`/`__umoddi3` symbols. The PIT driver uses a `volatile uint32_t` tick counter (wrapping after ~497 days at 100 Hz) with wrap-safe unsigned arithmetic and overflow-safe millisecond conversion.

> [!IMPORTANT]
> **`panic` shell command**: The plan adds a `panic` command that executes `ud2` (`#6 Invalid Opcode`) so the new exception register dump can be verified both interactively and in headless QEMU tests. Let me know if you prefer a different command name (e.g., `testpanic`) or omitting it from the shell.

---

## Proposed Changes

### 1. Freestanding Library (`src/lib/` & `src/include/lib/`)

#### [MODIFY] [string.h](file:///media/shawn/Local%20Disk/Project/SimplyOS/src/include/lib/string.h) & [string.c](file:///media/shawn/Local%20Disk/Project/SimplyOS/src/lib/string.c)
Add standard freestanding memory and string routines required by upcoming subsystems:
- `void* memcpy(void* dest, const void* src, size_t count);`
- `void* memmove(void* dest, const void* src, size_t count);` (overlap-safe forward/backward copy)
- `int memcmp(const void* a, const void* b, size_t count);`
- `char* strcpy(char* dest, const char* src);`
- `char* strncpy(char* dest, const char* src, size_t n);`

#### [NEW] [stdio.h](file:///media/shawn/Local%20Disk/Project/SimplyOS/src/include/lib/stdio.h) & [stdio.c](file:///media/shawn/Local%20Disk/Project/SimplyOS/src/lib/stdio.c)
Implement a lightweight, zero-allocation freestanding formatter supporting `%%`, `%c`, `%s`, `%d`/`%i`, `%u`, `%x`/`%X`, `%p`, optional `l` length modifier, minimum field width, and `0`-padding (e.g., `%08x`, `%02u`, `%4d`).

```c
typedef void (*stdio_emit_fn)(char c, void* ctx);
typedef void (*stdio_putc_fn)(char c);

size_t kvformat(stdio_emit_fn emit, void* ctx, const char* fmt, va_list args);
int vsnprintf(char* buf, size_t size, const char* fmt, va_list args);
int snprintf(char* buf, size_t size, const char* fmt, ...)
    __attribute__((format(printf, 3, 4)));

void stdio_set_putchar(stdio_putc_fn fn);
int kvprintf(const char* fmt, va_list args);
int kprintf(const char* fmt, ...)
    __attribute__((format(printf, 1, 2)));
```

Key edge cases handled:
- `INT32_MIN` (`-2147483648`) converted via unsigned negation without signed overflow UB.
- `NULL` pointer passed to `%s` prints `(null)`.
- `vsnprintf` always NUL-terminates when `size > 0` and returns the total character count that would have been written.

---

### 2. Serial UART Driver (`src/drivers/` & `src/include/drivers/`)

#### [NEW] [serial.h](file:///media/shawn/Local%20Disk/Project/SimplyOS/src/include/drivers/serial.h) & [serial.c](file:///media/shawn/Local%20Disk/Project/SimplyOS/src/drivers/serial.c)
Implement a polled 16550/8250 COM1 (`0x3F8`) serial output driver:
- `bool serial_init(void)`:
  - Disables UART interrupts (`0x3F9 = 0x00`).
  - Sets DLAB and baud divisor `3` (38400 baud), 8N1 (`0x3FB = 0x03`), enables/clears 14-byte FIFO (`0x3FA = 0xC7`).
  - Runs hardware loopback self-test (`MCR = 0x1E`, send `0xAE`, verify `0xAE`); if absent/faulty, disables serial gracefully without hanging.
  - Restores normal operation (`MCR = 0x0F`).
- `bool serial_is_ready(void)`
- `void serial_putc(char c)` — expands `\n` to `\r\n`, waits for `LSR & 0x20` with a bounded spin timeout.
- `void serial_write(const char* str)`
- `void serial_printf(const char* fmt, ...) __attribute__((format(printf, 1, 2)))` — formats directly via `kvformat()`.

---

### 3. PIT Timer Driver (`src/drivers/` & `src/include/drivers/`)

#### [NEW] [timer.h](file:///media/shawn/Local%20Disk/Project/SimplyOS/src/include/drivers/timer.h) & [timer.c](file:///media/shawn/Local%20Disk/Project/SimplyOS/src/drivers/timer.c)
Implement an 8253/8254 PIT driver on IRQ0:
- `void timer_init(uint32_t frequency_hz)`:
  - Programs PIT Channel 0 (`0x43 = 0x36`, lobyte/hibyte to `0x40`) with divisor `1193182 / frequency_hz` (clamped to `[1, 65535]`, defaulting to 100 Hz if 0).
  - Registers `timer_irq_handler` via `irq_register_handler(0, timer_irq_handler)` and unmasks IRQ0 via `pic_unmask_irq(0)`.
- `uint32_t timer_get_ticks(void)` & `uint32_t timer_get_frequency(void)`
- `uint32_t timer_get_uptime_ms(void)` — computes `(ticks / freq) * 1000 + ((ticks % freq) * 1000) / freq` to avoid 32-bit overflow.
- `void timer_sleep_ticks(uint32_t ticks)` — race-free wait loop following `simplyos-dev` rules:
  ```c
  uint32_t start = tick_count;
  while (1) {
      __asm__ volatile ("cli");
      if ((uint32_t)(tick_count - start) >= ticks) {
          __asm__ volatile ("sti");
          return;
      }
      __asm__ volatile ("sti; hlt");
  }
  ```
- `void timer_sleep_ms(uint32_t ms)` — rounds up to ticks (minimum 1 tick when `ms > 0`).

---

### 4. Structured CPU Exception Panic Handler (`src/arch/i386/`)

#### [MODIFY] [idt.c](file:///media/shawn/Local%20Disk/Project/SimplyOS/src/arch/i386/idt.c)
Upgrade the `regs->int_no < 32` exception branch in `interrupt_handler()` to:
1. Read `CR2` via inline assembly (`mov %%cr2, %0`).
2. Format and output a complete crash report to **both** VGA (via `kprintf` with red header / white values) and COM1 serial (via `serial_printf`):
   ```text
   [KERNEL PANIC] CPU Exception #6: Invalid Opcode
     ERR=0x00000000  EIP=0x00101234  CS =0x00000008  EFLAGS=0x00000202
     EAX=0x00000000  EBX=0x00000000  ECX=0x00000000  EDX=0x00000000
     ESI=0x00000000  EDI=0x00000000  EBP=0x00105F10  ESP=0x00105ED4
     DS =0x00000010  CR2=0x00000000
   System halted.
   ```
3. Halt permanently in a `cli; hlt` loop.

---

### 5. Kernel Boot, Shell Commands & Build Configuration

#### [MODIFY] [kernel.c](file:///media/shawn/Local%20Disk/Project/SimplyOS/src/kernel/kernel.c)
Update boot initialization sequence (all before `sti`):
1. `clear_screen()`
2. `stdio_set_putchar(put_char)`
3. `bool serial_ok = serial_init()`
4. Print boot banner to VGA and log to COM1 via `serial_printf`
5. `gdt_init()` -> `idt_init()` -> `timer_init(100)` -> `keyboard_init()`
6. `__asm__ volatile ("sti")`
7. Print initialized subsystem summary (`GDT, IDT, PIC, PIT (100 Hz), COM1 serial, and PS/2 keyboard initialized.`) and launch `shell_run()`.

#### [MODIFY] [shell.c](file:///media/shawn/Local%20Disk/Project/SimplyOS/src/kernel/shell.c)
- Add new commands:
  - `uptime` — prints elapsed time (`HH:MM:SS.mmm`) and raw PIT tick count/frequency using `kprintf`.
  - `sleep <ms>` — parses an unsigned millisecond duration (rejecting empty/non-numeric input, capping at a reasonable max such as `60000` ms to avoid accidental multi-minute freezes), calls `timer_sleep_ms()`, and reports completion and elapsed ticks.
  - `panic` — executes `__asm__ volatile ("ud2")` to trigger `#6 Invalid Opcode` and demonstrate the register-dump panic handler.
- Update `help` and `about` outputs to document the new commands, PIT timer, and COM1 serial driver.

#### [MODIFY] [Makefile](file:///media/shawn/Local%20Disk/Project/SimplyOS/Makefile)
- Add `$(SRC_DIR)/lib/stdio.c`, `$(SRC_DIR)/drivers/serial.c`, and `$(SRC_DIR)/drivers/timer.c` to `C_SRCS`.
- Add `-serial stdio` to the `run` target so serial debug logs appear live in the terminal when launching QEMU via `make run`.

---

## Verification Plan

### Automated Tests

1. **Clean build & Multiboot compliance (zero warnings)**:
   ```bash
   make clean && make check && make iso
   ```
2. **Expanded Headless QEMU Regression Suite**:
   Update [verify_qemu.py](file:///media/shawn/Local%20Disk/Project/SimplyOS/.agents/skills/simplyos-dev/scripts/verify_qemu.py) to pass `-serial file:<tmp_dir>/serial.log` to QEMU and execute:
   ```bash
   python3 .agents/skills/simplyos-dev/scripts/verify_qemu.py
   ```
   Test coverage (preserving all 9 existing tests + adding Milestone 1 tests):
   - Boot banner & updated subsystem init line on VGA **and** boot log entries in `serial.log`.
   - `help`, `echo` (Shift + punctuation), Caps Lock, backspace/arrow handling, `about`, unknown command.
   - `uptime` renders formatted `HH:MM:SS.mmm` and non-zero advancing tick counts across two invocations.
   - `sleep 200` completes and advances tick count by at least 15 ticks; `sleep abc` prints usage error.
   - `clear`, `reboot` (verifying clean re-init of PIT/serial/keyboard), and `halt`.
   - QEMU `system_reset` -> `panic` command triggers `[KERNEL PANIC] CPU Exception #6: Invalid Opcode`, prints `EIP=0x`, `EAX=0x`, `EFLAGS=0x`, `CR2=0x` to **both** VGA and `serial.log`, and halts input processing.

### Manual Verification
- Optionally run `make run` to visually inspect VGA color output, live COM1 serial output in the terminal, and interactive `uptime`, `sleep 500`, and `panic` commands.
