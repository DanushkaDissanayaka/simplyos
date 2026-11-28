CC = gcc
AS = as
LD = ld

SRC_DIR   = src
BUILD_DIR = build

CFLAGS = -m32 -std=gnu99 -ffreestanding \
         -O2 -Wall -Wextra -fno-pie -fno-pic \
         -fno-stack-protector -fno-builtin \
         -mno-sse -mno-mmx -msoft-float \
         -I$(SRC_DIR)/include

ASM_SRCS = $(SRC_DIR)/arch/i386/boot.s \
           $(SRC_DIR)/arch/i386/gdt_flush.s \
           $(SRC_DIR)/arch/i386/isr.s

C_SRCS   = $(SRC_DIR)/arch/i386/gdt.c \
           $(SRC_DIR)/arch/i386/pic.c \
           $(SRC_DIR)/arch/i386/idt.c \
           $(SRC_DIR)/drivers/screen.c \
           $(SRC_DIR)/drivers/serial.c \
           $(SRC_DIR)/drivers/timer.c \
           $(SRC_DIR)/drivers/keyboard.c \
           $(SRC_DIR)/lib/string.c \
           $(SRC_DIR)/lib/stdio.c \
           $(SRC_DIR)/kernel/shell.c \
           $(SRC_DIR)/kernel/kernel.c

OBJS     = $(patsubst $(SRC_DIR)/%.s,$(BUILD_DIR)/%.o,$(ASM_SRCS)) \
           $(patsubst $(SRC_DIR)/%.c,$(BUILD_DIR)/%.o,$(C_SRCS))

HEADERS  = $(shell find $(SRC_DIR)/include -name '*.h')

all: iso

# Assemble .s files into build/
$(BUILD_DIR)/%.o: $(SRC_DIR)/%.s
	@mkdir -p $(dir $@)
	$(AS) --32 $< -o $@

# Compile .c files into build/
$(BUILD_DIR)/%.o: $(SRC_DIR)/%.c $(HEADERS)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

# Link kernel
iso/boot/kernel.bin: $(OBJS) linker.ld
	$(LD) -m elf_i386 -T linker.ld -nostdlib -o $@ $(OBJS)

# Verify Multiboot header
check: iso/boot/kernel.bin
	grub-file --is-x86-multiboot $<

# Create bootable ISO
iso: iso/boot/kernel.bin
	grub-file --is-x86-multiboot $<
	grub-mkrescue -o SimplyOS.iso iso

# Run in QEMU
run: iso
	env -i \
	    PATH=/usr/bin:/bin \
	    HOME="$(HOME)" \
	    DISPLAY="$(DISPLAY)" \
	    XDG_RUNTIME_DIR="$(XDG_RUNTIME_DIR)" \
	    /usr/bin/qemu-system-i386 \
	    -cdrom SimplyOS.iso \
	    -m 128M \
	    -serial stdio

clean:
	rm -rf $(BUILD_DIR)
	rm -f iso/boot/kernel.bin
	rm -f SimplyOS.iso

.PHONY: all iso run clean check
