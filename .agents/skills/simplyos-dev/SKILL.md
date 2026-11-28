---
name: simplyos-dev
description: >-
  Architecture, directory layout, coding conventions, build rules, and QEMU
  verification workflow for SimplyOS (32-bit x86 Multiboot kernel). Use this
  skill whenever adding, refactoring, or debugging any kernel subsystem,
  hardware driver, architecture code, library utility, shell command, or build
  configuration in SimplyOS.
---

# SimplyOS Development Conventions

Follow these project-specific conventions whenever modifying or extending SimplyOS.

## 1. Directory Layout & File Placement

Keep `src/` strictly source-only; compiled objects always go under `build/`.

```text
src/
├── include/                 # All public headers (on include path via -Isrc/include)
│   ├── arch/i386/           # CPU, boot, port I/O, GDT, IDT, PIC, paging, TSS
│   ├── drivers/             # Hardware device drivers (screen, keyboard, PIT, serial, ATA)
│   ├── kernel/              # Core kernel subsystems (shell, mm, fs, proc)
│   └── lib/                 # Freestanding C utilities (string, stdio, stdlib)
├── arch/i386/               # 32-bit x86 C and GAS (.s) implementations
├── drivers/                 # Device driver implementations
├── kernel/                  # Kernel entry (kernel.c) and high-level subsystems
└── lib/                     # Freestanding utility implementations
```

### Placement Rules
- **Architecture-specific code** (assembly stubs, CPU descriptor tables, interrupt controller, paging, syscalls) -> `src/arch/i386/` with public headers in `src/include/arch/i386/`.
- **Hardware drivers** (VGA, PS/2 keyboard, PIT timer, serial/UART, disk, RTC) -> `src/drivers/` with public headers in `src/include/drivers/`.
- **Core kernel subsystems** (entry point, shell, memory manager `mm/`, filesystem `fs/`, scheduler `proc/`) -> `src/kernel/` (or `src/kernel/<subsystem>/`) with public headers in `src/include/kernel/`.
- **Freestanding utilities** (string/memory functions, formatting) -> `src/lib/` with public headers in `src/include/lib/`.
- **Private helpers**: Keep internal structs and functions `static` inside the `.c` file; only expose the minimal public API in `src/include/`.

## 2. Headers & Layering Rules

- Always include project headers using subsystem-qualified paths relative to `src/include/`:
  ```c
  #include "arch/i386/io.h"
  #include "drivers/screen.h"
  #include "kernel/shell.h"
  #include "lib/string.h"
  ```
- Respect dependency direction:
  - `lib/` depends only on freestanding compiler headers (`<stdint.h>`, `<stddef.h>`, `<stdbool.h>`).
  - `arch/i386/` must not depend on high-level `kernel/` subsystems like `shell`.
  - `drivers/` talk to hardware via `arch/i386/io.h`, `arch/i386/idt.h`, and `arch/i386/pic.h`.
  - `kernel/kernel.c` orchestrates subsystem initialization order before executing `sti`.
- Never use hosted libc headers (`<stdio.h>`, `<stdlib.h>`, `<string.h>`); SimplyOS builds with `-ffreestanding -nostdlib -fno-builtin`.

## 3. Coding, Interrupt, and Assembly Conventions

- **Zero warnings**: All C code must compile cleanly under `-m32 -std=gnu99 -O2 -Wall -Wextra -fno-pie -fno-pic -fno-stack-protector -mno-sse -mno-mmx -msoft-float`.
- **Assembly syntax**: Use GAS AT&T syntax (`.s`, assembled with `as --32`). Every `.s` file must end with:
  ```gas
  .section .note.GNU-stack,"",@progbits
  ```
- **Hardware IRQs**:
  - Never hardcode driver calls inside `src/arch/i386/idt.c`.
  - Register handlers dynamically with `irq_register_handler(irq, handler)` and enable the line with `pic_unmask_irq(irq)` during `<driver>_init()`.
  - Keep ISR handlers short (read hardware, push to a `volatile` ring buffer or set a flag, return); `idt.c` sends the PIC EOI automatically.
  - Guard blocking wait loops against lost-wakeup races using atomic `cli` / check / `sti; hlt`.
- **Port I/O**: Use `inb()`, `outb()`, and `io_wait()` from `arch/i386/io.h`; never duplicate inline `inb`/`outb` definitions in drivers.

## 4. Adding New Source Files to the Build

1. Add new `.s` files to `ASM_SRCS` in `Makefile` (keep `$(SRC_DIR)/arch/i386/boot.s` first).
2. Add new `.c` files to `C_SRCS` in `Makefile`.
3. Never place `.o` files inside `src/`; `Makefile` mirrors `src/` into `build/`.
4. Keep `*(.multiboot)` first inside `.text` in `linker.ld` so GRUB always finds the Multiboot header within the first 8 KB.

## 5. Verification Workflow

After any code or build change, run both verification steps before finishing:

1. **Clean build & Multiboot check** (must exit 0 with zero warnings):
   ```bash
   make clean && make check && make iso
   ```
2. **Headless QEMU regression test** using [verify_qemu.py](./scripts/verify_qemu.py):
   ```bash
   python3 .agents/skills/simplyos-dev/scripts/verify_qemu.py
   ```
   Pass `--screenshot <out.png>` if you also want a VGA framebuffer capture. When adding a new subsystem or shell command, extend `verify_qemu.py` to cover it.
