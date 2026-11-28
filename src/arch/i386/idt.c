#include "arch/i386/idt.h"
#include "arch/i386/pic.h"
#include "drivers/screen.h"
#include "drivers/serial.h"
#include "lib/stdio.h"
#include "lib/string.h"
#include <stddef.h>

#define IDT_ENTRIES 256
#define KERNEL_CODE_SELECTOR 0x08
#define IDT_FLAG_INTERRUPT_GATE 0x8E

struct idt_entry {
    uint16_t base_low;
    uint16_t selector;
    uint8_t  zero;
    uint8_t  flags;
    uint16_t base_high;
} __attribute__((packed));

struct idt_ptr {
    uint16_t limit;
    uint32_t base;
} __attribute__((packed));

extern void idt_load(uint32_t idt_ptr_addr);

extern void isr0(void);  extern void isr1(void);  extern void isr2(void);  extern void isr3(void);
extern void isr4(void);  extern void isr5(void);  extern void isr6(void);  extern void isr7(void);
extern void isr8(void);  extern void isr9(void);  extern void isr10(void); extern void isr11(void);
extern void isr12(void); extern void isr13(void); extern void isr14(void); extern void isr15(void);
extern void isr16(void); extern void isr17(void); extern void isr18(void); extern void isr19(void);
extern void isr20(void); extern void isr21(void); extern void isr22(void); extern void isr23(void);
extern void isr24(void); extern void isr25(void); extern void isr26(void); extern void isr27(void);
extern void isr28(void); extern void isr29(void); extern void isr30(void); extern void isr31(void);

extern void irq0(void);  extern void irq1(void);  extern void irq2(void);  extern void irq3(void);
extern void irq4(void);  extern void irq5(void);  extern void irq6(void);  extern void irq7(void);
extern void irq8(void);  extern void irq9(void);  extern void irq10(void); extern void irq11(void);
extern void irq12(void); extern void irq13(void); extern void irq14(void); extern void irq15(void);

static struct idt_entry idt_entries[IDT_ENTRIES];
static struct idt_ptr idt_pointer;
static irq_handler_t irq_handlers[16];

static const char* const exception_names[32] = {
    "Division By Zero",
    "Debug",
    "Non-Maskable Interrupt",
    "Breakpoint",
    "Overflow",
    "Bound Range Exceeded",
    "Invalid Opcode",
    "Device Not Available",
    "Double Fault",
    "Coprocessor Segment Overrun",
    "Invalid TSS",
    "Segment Not Present",
    "Stack-Segment Fault",
    "General Protection Fault",
    "Page Fault",
    "Reserved",
    "x87 Floating-Point Exception",
    "Alignment Check",
    "Machine Check",
    "SIMD Floating-Point Exception",
    "Virtualization Exception",
    "Control Protection Exception",
    "Reserved",
    "Reserved",
    "Reserved",
    "Reserved",
    "Reserved",
    "Reserved",
    "Hypervisor Injection Exception",
    "VMM Communication Exception",
    "Security Exception",
    "Reserved"
};

static void idt_set_gate(uint8_t num, uint32_t base, uint16_t selector, uint8_t flags)
{
    idt_entries[num].base_low  = (uint16_t)(base & 0xFFFF);
    idt_entries[num].selector  = selector;
    idt_entries[num].zero      = 0;
    idt_entries[num].flags     = flags;
    idt_entries[num].base_high = (uint16_t)((base >> 16) & 0xFFFF);
}

void irq_register_handler(uint8_t irq, irq_handler_t handler)
{
    if (irq < 16)
    {
        irq_handlers[irq] = handler;
    }
}

void idt_init(void)
{
    memset(idt_entries, 0, sizeof(idt_entries));
    memset(irq_handlers, 0, sizeof(irq_handlers));

    pic_remap(0x20, 0x28);

    void (*isr_stubs[32])(void) = {
        isr0,  isr1,  isr2,  isr3,  isr4,  isr5,  isr6,  isr7,
        isr8,  isr9,  isr10, isr11, isr12, isr13, isr14, isr15,
        isr16, isr17, isr18, isr19, isr20, isr21, isr22, isr23,
        isr24, isr25, isr26, isr27, isr28, isr29, isr30, isr31
    };

    void (*irq_stubs[16])(void) = {
        irq0,  irq1,  irq2,  irq3,  irq4,  irq5,  irq6,  irq7,
        irq8,  irq9,  irq10, irq11, irq12, irq13, irq14, irq15
    };

    for (uint8_t i = 0; i < 32; i++)
    {
        idt_set_gate(i, (uint32_t)isr_stubs[i], KERNEL_CODE_SELECTOR, IDT_FLAG_INTERRUPT_GATE);
    }

    for (uint8_t i = 0; i < 16; i++)
    {
        idt_set_gate((uint8_t)(32 + i), (uint32_t)irq_stubs[i], KERNEL_CODE_SELECTOR, IDT_FLAG_INTERRUPT_GATE);
    }

    idt_pointer.limit = (uint16_t)(sizeof(idt_entries) - 1);
    idt_pointer.base  = (uint32_t)&idt_entries;

    idt_load((uint32_t)&idt_pointer);
}

void interrupt_handler(registers_t* regs)
{
    if (regs->int_no < 32)
    {
        uint32_t cr2 = 0;
        __asm__ volatile ("mov %%cr2, %0" : "=r"(cr2));

        const char* name = exception_names[regs->int_no];

        set_color(LIGHT_RED, BLACK);
        kprintf("\n[KERNEL PANIC] CPU Exception #%u: %s\n", regs->int_no, name);
        set_color(WHITE, BLACK);
        kprintf("  ERR=0x%08X  EIP=0x%08X  CS =0x%08X  EFLAGS=0x%08X\n",
                regs->err_code, regs->eip, regs->cs, regs->eflags);
        kprintf("  EAX=0x%08X  EBX=0x%08X  ECX=0x%08X  EDX=0x%08X\n",
                regs->eax, regs->ebx, regs->ecx, regs->edx);
        kprintf("  ESI=0x%08X  EDI=0x%08X  EBP=0x%08X  ESP=0x%08X\n",
                regs->esi, regs->edi, regs->ebp, regs->esp);
        kprintf("  DS =0x%08X  CR2=0x%08X\n", regs->ds, cr2);
        set_color(LIGHT_RED, BLACK);
        kprintf("System halted.\n");

        serial_printf("\n[KERNEL PANIC] CPU Exception #%u: %s\n", regs->int_no, name);
        serial_printf("  ERR=0x%08X  EIP=0x%08X  CS =0x%08X  EFLAGS=0x%08X\n",
                      regs->err_code, regs->eip, regs->cs, regs->eflags);
        serial_printf("  EAX=0x%08X  EBX=0x%08X  ECX=0x%08X  EDX=0x%08X\n",
                      regs->eax, regs->ebx, regs->ecx, regs->edx);
        serial_printf("  ESI=0x%08X  EDI=0x%08X  EBP=0x%08X  ESP=0x%08X\n",
                      regs->esi, regs->edi, regs->ebp, regs->esp);
        serial_printf("  DS =0x%08X  CR2=0x%08X\n", regs->ds, cr2);
        serial_printf("System halted.\n");

        while (1)
        {
            __asm__ volatile ("cli; hlt");
        }
    }

    if (regs->int_no >= 32 && regs->int_no < 48)
    {
        uint8_t irq = (uint8_t)(regs->int_no - 32);
        if (irq_handlers[irq] != NULL)
        {
            irq_handlers[irq](regs);
        }
        pic_send_eoi(irq);
    }
}
