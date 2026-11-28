# SimplyOS

A minimal, freestanding 32-bit x86 (`i386`) operating system kernel written in C and GNU Assembler (GAS), booted via GRUB using the Multiboot specification.

## Features

- **Multiboot Bootloader Support**: Multiboot-compliant entry point loaded at `1 MiB` with a 16 KiB kernel stack and bootable GRUB ISO generation.
- **CPU & Interrupt Architecture (`i386`)**:
  - **GDT**: Flat 4 GiB Ring 0 code (`0x08`) and data (`0x10`) segments.
  - **IDT**: 256-entry Interrupt Descriptor Table handling CPU exceptions (`0–31`) with panic output and hardware IRQs (`32–47`) via dynamic handler registration.
  - **8259 PIC**: Master/Slave PIC remapped to `0x20` and `0x28`, per-IRQ masking/unmasking, and automatic End-of-Interrupt (EOI) signaling.
- **Hardware Drivers**:
  - **VGA Text Mode (`80x25`)**: Direct framebuffer output at `0xB8000` with foreground/background colors, scrolling, backspace handling, and hardware cursor updates.
  - **PS/2 Keyboard (IRQ1)**: Interrupt-driven US QWERTY (Scan Code Set 1) driver with Shift/Caps Lock support, 128-byte ring buffer, atomic `sti; hlt` idle wait, and PS/2 controller reboot.
- **Interactive Kernel Shell**: Built-in command-line shell (`SimplyOS> `) running on top of the VGA and PS/2 drivers.
- **Freestanding C Library**: Zero-dependency utilities (`strlen`, `strcmp`, `strncmp`, `memset`) built with `-ffreestanding -nostdlib -fno-builtin`.

## Shell Commands

| Command | Description |
| --- | --- |
| `help` | List all available commands |
| `clear` | Clear the terminal screen |
| `echo <text>` | Print `<text>` to the terminal |
| `about` | Display SimplyOS version and hardware information |
| `reboot` | Reboot the machine via the PS/2 controller |
| `halt` | Disable interrupts and halt the CPU |

## Project Structure

```text
SimplyOS/
├── Makefile                    # Build, Multiboot verification, ISO & QEMU targets
├── linker.ld                   # ELF32 linker script (loads kernel at 1 MiB)
├── run.sh                      # Standalone QEMU launch script
├── iso/
│   └── boot/grub/grub.cfg      # GRUB Multiboot menu configuration
└── src/
    ├── include/                # Public headers (-Isrc/include)
    │   ├── arch/i386/          # gdt.h, idt.h, io.h, pic.h
    │   ├── drivers/            # keyboard.h, screen.h
    │   ├── kernel/             # shell.h
    │   └── lib/                # string.h
    ├── arch/i386/              # boot.s, gdt.c, gdt_flush.s, idt.c, isr.s, pic.c
    ├── drivers/                # screen.c, keyboard.c
    ├── kernel/                 # kernel.c, shell.c
    └── lib/                    # string.c
```

All compiled object files are placed under `build/` (mirroring `src/`), the linked kernel binary is written to `iso/boot/kernel.bin`, and the final bootable image is `SimplyOS.iso`.

## Prerequisites

To build and run SimplyOS on Linux (e.g., Debian/Ubuntu), install:

```bash
sudo apt update
sudo apt install build-essential gcc-multilib grub-pc-bin grub-common xorriso qemu-system-x86 python3
```

## Building & Running

```bash
# Build the kernel and bootable ISO (SimplyOS.iso)
make

# Verify the Multiboot header on iso/boot/kernel.bin
make check

# Build and boot SimplyOS in QEMU (128 MiB RAM)
make run

# Remove build artifacts, kernel binary, and ISO
make clean
```

You can also boot an already-built `SimplyOS.iso` directly with:

```bash
./run.sh
```

### Automated Headless Verification

To run the headless QEMU end-to-end regression test (boots `SimplyOS.iso`, exercises shell commands, and checks VGA memory output):

```bash
python3 .agents/skills/simplyos-dev/scripts/verify_qemu.py
```

Pass `--screenshot <path.png>` to also capture a PNG snapshot of the VGA display.

## Boot & Initialization Flow

1. **GRUB** loads `iso/boot/kernel.bin` using the Multiboot header in `src/arch/i386/boot.s` and jumps to `_start`.
2. **`_start`** sets up the 16 KiB kernel stack and calls `kernel_main()`.
3. **`kernel_main()`** clears the VGA screen and initializes core subsystems in order:
   - `gdt_init()` — loads the flat 32-bit GDT
   - `idt_init()` — remaps the 8259 PIC and loads the IDT
   - `keyboard_init()` — drains stale PS/2 data, registers IRQ1, and unmasks it
4. Interrupts are enabled (`sti`) and control passes to `shell_run()`.
