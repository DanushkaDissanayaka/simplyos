#include "arch/i386/pic.h"
#include "arch/i386/io.h"

#define PIC1_COMMAND 0x20
#define PIC1_DATA    0x21
#define PIC2_COMMAND 0xA0
#define PIC2_DATA    0xA1

#define PIC_EOI      0x20

#define ICW1_ICW4    0x01
#define ICW1_INIT    0x10
#define ICW4_8086    0x01

void pic_remap(uint8_t master_offset, uint8_t slave_offset)
{
    // Start initialization sequence in cascade mode
    outb(PIC1_COMMAND, ICW1_INIT | ICW1_ICW4);
    io_wait();
    outb(PIC2_COMMAND, ICW1_INIT | ICW1_ICW4);
    io_wait();

    // Set interrupt vector offsets
    outb(PIC1_DATA, master_offset);
    io_wait();
    outb(PIC2_DATA, slave_offset);
    io_wait();

    // Tell Master PIC there is a slave PIC at IRQ2 (0000 0100)
    outb(PIC1_DATA, 0x04);
    io_wait();
    // Tell Slave PIC its cascade identity (0000 0010)
    outb(PIC2_DATA, 0x02);
    io_wait();

    // Set 8086/88 mode
    outb(PIC1_DATA, ICW4_8086);
    io_wait();
    outb(PIC2_DATA, ICW4_8086);
    io_wait();

    // Mask all IRQs by default until individual drivers unmask them
    outb(PIC1_DATA, 0xFF);
    outb(PIC2_DATA, 0xFF);
}

void pic_unmask_irq(uint8_t irq)
{
    if (irq < 8)
    {
        uint8_t mask = inb(PIC1_DATA);
        outb(PIC1_DATA, mask & (uint8_t)~(1U << irq));
    }
    else if (irq < 16)
    {
        uint8_t slave_mask = inb(PIC2_DATA);
        outb(PIC2_DATA, slave_mask & (uint8_t)~(1U << (irq - 8)));

        // Ensure cascade IRQ2 on master PIC is unmasked
        uint8_t master_mask = inb(PIC1_DATA);
        outb(PIC1_DATA, master_mask & (uint8_t)~(1U << 2));
    }
}

void pic_mask_irq(uint8_t irq)
{
    if (irq < 8)
    {
        uint8_t mask = inb(PIC1_DATA);
        outb(PIC1_DATA, mask | (uint8_t)(1U << irq));
    }
    else if (irq < 16)
    {
        uint8_t mask = inb(PIC2_DATA);
        outb(PIC2_DATA, mask | (uint8_t)(1U << (irq - 8)));
    }
}

void pic_send_eoi(uint8_t irq)
{
    if (irq >= 8)
    {
        outb(PIC2_COMMAND, PIC_EOI);
    }
    outb(PIC1_COMMAND, PIC_EOI);
}
