#include "drivers/timer.h"
#include "arch/i386/idt.h"
#include "arch/i386/io.h"
#include "arch/i386/pic.h"

#define PIT_BASE_FREQ_HZ   1193182U
#define PIT_DEFAULT_HZ     100U
#define PIT_CHANNEL0_DATA  0x40
#define PIT_COMMAND_PORT   0x43
#define PIT_CMD_CH0_MODE3  0x36

static volatile uint32_t tick_count = 0;
static uint32_t timer_freq_hz = 0;

static void timer_irq_handler(registers_t* regs)
{
    (void)regs;
    tick_count++;
}

void timer_init(uint32_t frequency_hz)
{
    if (frequency_hz == 0)
    {
        frequency_hz = PIT_DEFAULT_HZ;
    }

    uint32_t divisor = PIT_BASE_FREQ_HZ / frequency_hz;
    if (divisor == 0)
    {
        divisor = 1;
    }
    else if (divisor > 65535U)
    {
        divisor = 65535U;
    }

    tick_count = 0;
    timer_freq_hz = PIT_BASE_FREQ_HZ / divisor;

    outb(PIT_COMMAND_PORT, PIT_CMD_CH0_MODE3);
    outb(PIT_CHANNEL0_DATA, (uint8_t)(divisor & 0xFF));
    outb(PIT_CHANNEL0_DATA, (uint8_t)((divisor >> 8) & 0xFF));

    irq_register_handler(0, timer_irq_handler);
    pic_unmask_irq(0);
}

uint32_t timer_get_ticks(void)
{
    return tick_count;
}

uint32_t timer_get_frequency(void)
{
    return timer_freq_hz;
}

uint32_t timer_get_uptime_ms(void)
{
    if (timer_freq_hz == 0)
    {
        return 0;
    }

    uint32_t ticks = tick_count;
    uint32_t whole_sec = ticks / timer_freq_hz;
    uint32_t rem_ticks = ticks % timer_freq_hz;
    return whole_sec * 1000U + (rem_ticks * 1000U) / timer_freq_hz;
}

void timer_sleep_ticks(uint32_t ticks)
{
    if (ticks == 0 || timer_freq_hz == 0)
    {
        return;
    }

    uint32_t start = tick_count;
    while (1)
    {
        __asm__ volatile ("cli");
        if ((uint32_t)(tick_count - start) >= ticks)
        {
            __asm__ volatile ("sti");
            return;
        }
        // Atomic interrupt enable + halt avoids lost-wakeup races
        __asm__ volatile ("sti; hlt");
    }
}

void timer_sleep_ms(uint32_t ms)
{
    if (ms == 0 || timer_freq_hz == 0)
    {
        return;
    }

    uint32_t whole_sec = ms / 1000U;
    uint32_t rem_ms = ms % 1000U;
    uint32_t ticks = whole_sec * timer_freq_hz + (rem_ms * timer_freq_hz + 999U) / 1000U;
    if (ticks == 0)
    {
        ticks = 1;
    }

    timer_sleep_ticks(ticks);
}
